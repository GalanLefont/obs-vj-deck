#include "thumbnail-cache.hpp"
#include "switcher-bridge.hpp"

#include <graphics/graphics.h>
#include <graphics/vec4.h>

#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QMetaObject>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace vjdeck {

namespace {

constexpr int kProbePollIntervalMs = 60;
constexpr qint64 kProbeTimeoutMs = 2000;

QImage CropToFill(const QImage &src, int targetW, int targetH)
{
	if (src.isNull() || targetW <= 0 || targetH <= 0)
		return {};

	QImage scaled = src.scaled(targetW, targetH, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
	const int x = std::max(0, (scaled.width() - targetW) / 2);
	const int y = std::max(0, (scaled.height() - targetH) / 2);
	return scaled.copy(x, y, std::min(targetW, scaled.width()), std::min(targetH, scaled.height()));
}

struct GraphicsCaptureTask {
	OBSSource source;
	QString sourceName;
	QString cacheKey;
	bool isActiveProbe = false;
	QPointer<ThumbnailCache> owner;
	std::shared_ptr<std::atomic<bool>> alive;
};

} // namespace

ThumbnailCache::ThumbnailCache(QObject *parent)
	: QObject(parent), alive_(std::make_shared<std::atomic<bool>>(true))
{
	pollTimer_ = new QTimer(this);
	pollTimer_->setInterval(kProbePollIntervalMs);
	connect(pollTimer_, &QTimer::timeout, this, &ThumbnailCache::pollActiveVideoProbe);
}

ThumbnailCache::~ThumbnailCache()
{
	shutdown();
}

void ThumbnailCache::shutdown()
{
	if (alive_) {
		alive_->store(false);
	}
	if (pollTimer_) {
		pollTimer_->stop();
	}
	videoQueue_.clear();
	hasActiveJob_ = false;
	captureInFlight_ = false;
	activeProbe_ = nullptr;
	pendingKeys_.clear();
}

QString ThumbnailCache::buildCacheKey(const QString &sourceName, const QString &filePath) const
{
	return sourceName + QLatin1Char('|') + filePath;
}

QPixmap ThumbnailCache::loadImageThumbnail(const QString &filePath) const
{
	if (filePath.isEmpty() || !QFileInfo::exists(filePath))
		return {};

	QImageReader reader(filePath);
	reader.setAutoTransform(true);
	const QSize origSize = reader.size();
	if (origSize.isValid() && origSize.width() > 0 && origSize.height() > 0) {
		QSize scaled = origSize.scaled(kThumbWidth, kThumbHeight, Qt::KeepAspectRatioByExpanding);
		reader.setScaledSize(scaled);
	}

	QImage img = reader.read();
	if (img.isNull())
		return {};

	return QPixmap::fromImage(CropToFill(img, kThumbWidth, kThumbHeight));
}

QPixmap ThumbnailCache::thumbnailForSource(const QString &sourceName)
{
	if (!alive_ || !alive_->load() || sourceName.isEmpty())
		return {};

	const std::string nameUtf8 = sourceName.toUtf8().toStdString();
	const std::string fileUtf8 = SwitcherBridge::GetClipFilePath(nameUtf8);
	const QString fileQ = QString::fromUtf8(fileUtf8.c_str());
	const QString key = buildCacheKey(sourceName, fileQ);

	auto it = cache_.find(key);
	if (it != cache_.end())
		return it.value();

	if (pendingKeys_.contains(key) || failedKeys_.contains(key))
		return {};

	OBSSourceAutoRelease src = obs_get_source_by_name(nameUtf8.c_str());
	if (!src)
		return {};

	const char *id = obs_source_get_id(src);
	if (!id)
		return {};

	// Path 1: Static/animated image file -> direct Qt decode (instant, zero GPU overhead).
	if (std::strcmp(id, "image_source") == 0 && !fileQ.isEmpty()) {
		QPixmap pm = loadImageThumbnail(fileQ);
		if (!pm.isNull()) {
			cache_.insert(key, pm);
			return pm;
		}
		failedKeys_.insert(key);
		return {};
	}

	// Path 2: Local video file -> single-keyframe preload via private muted ffmpeg_source.
	if (std::strcmp(id, "ffmpeg_source") == 0 && !fileQ.isEmpty()) {
		if (obs_source_get_width(src) > 0 && obs_source_get_height(src) > 0) {
			pendingKeys_.insert(key);
			captureSourceOnGraphicsThread(src, sourceName, key, false);
			return {};
		}

		pendingKeys_.insert(key);
		videoQueue_.push_back(VideoJob{sourceName, key, fileQ});
		if (!hasActiveJob_) {
			startNextVideoJob();
		}
		return {};
	}

	// Path 3: Any other active OBS source (camera, browser, color, scene, text, etc.).
	if (obs_source_get_width(src) > 0 && obs_source_get_height(src) > 0) {
		pendingKeys_.insert(key);
		captureSourceOnGraphicsThread(src, sourceName, key, false);
	}
	return {};
}

void ThumbnailCache::invalidateSource(const QString &sourceName)
{
	if (sourceName.isEmpty())
		return;
	const QString prefix = sourceName + QLatin1Char('|');

	for (auto it = cache_.begin(); it != cache_.end();) {
		if (it.key().startsWith(prefix))
			it = cache_.erase(it);
		else
			++it;
	}
	for (auto it = failedKeys_.begin(); it != failedKeys_.end();) {
		if (it->startsWith(prefix))
			it = failedKeys_.erase(it);
		else
			++it;
	}
}

void ThumbnailCache::startNextVideoJob()
{
	if (!alive_ || !alive_->load())
		return;

	while (!videoQueue_.empty()) {
		activeJob_ = std::move(videoQueue_.front());
		videoQueue_.pop_front();

		if (cache_.contains(activeJob_.cacheKey) || !QFileInfo::exists(activeJob_.filePath)) {
			pendingKeys_.remove(activeJob_.cacheKey);
			continue;
		}

		// With restart_on_activate=true, close_when_inactive=false, looping=true:
		// obs-ffmpeg opens the file, decodes ONLY 1 single keyframe into async_preload_frame,
		// and immediately sleeps (0% CPU, no continuous video playback).
		OBSDataAutoRelease settings = obs_data_create();
		const std::string pathUtf8 = activeJob_.filePath.toUtf8().toStdString();
		obs_data_set_bool(settings, "is_local_file", true);
		obs_data_set_string(settings, "local_file", pathUtf8.c_str());
		obs_data_set_bool(settings, "looping", true);
		obs_data_set_bool(settings, "restart_on_activate", true);
		obs_data_set_bool(settings, "close_when_inactive", false);
		obs_data_set_bool(settings, "clear_on_media_end", false);
		obs_data_set_int(settings, "buffering_mb", 2);
		obs_data_set_int(settings, "speed_percent", 100);
		obs_data_set_bool(settings, "hw_decode", false);
		obs_data_set_bool(settings, "log_changes", false);

		OBSSourceAutoRelease probe =
			obs_source_create_private("ffmpeg_source", "vj_deck_thumb_probe", settings);
		if (!probe) {
			pendingKeys_.remove(activeJob_.cacheKey);
			failedKeys_.insert(activeJob_.cacheKey);
			continue;
		}

		obs_source_set_muted(probe, true);
		obs_source_set_volume(probe, 0.0f);

		activeProbe_ = OBSSource(probe.Get());
		hasActiveJob_ = true;
		captureInFlight_ = false;
		probeTimer_.restart();
		pollTimer_->start();
		return;
	}

	hasActiveJob_ = false;
	pollTimer_->stop();
}

void ThumbnailCache::pollActiveVideoProbe()
{
	if (!alive_ || !alive_->load() || !hasActiveJob_ || !activeProbe_) {
		finishActiveVideoJob();
		return;
	}

	if (captureInFlight_)
		return;

	if (probeTimer_.elapsed() >= kProbeTimeoutMs) {
		pendingKeys_.remove(activeJob_.cacheKey);
		failedKeys_.insert(activeJob_.cacheKey);
		finishActiveVideoJob();
		return;
	}

	captureInFlight_ = true;
	captureSourceOnGraphicsThread(activeProbe_, activeJob_.sourceName, activeJob_.cacheKey, true);
}

void ThumbnailCache::finishActiveVideoJob()
{
	activeProbe_ = nullptr;
	hasActiveJob_ = false;
	captureInFlight_ = false;

	if (alive_ && alive_->load() && !videoQueue_.empty()) {
		startNextVideoJob();
	} else if (pollTimer_) {
		pollTimer_->stop();
	}
}

void ThumbnailCache::captureSourceOnGraphicsThread(obs_source_t *source, const QString &sourceName,
						   const QString &cacheKey, bool isActiveProbe)
{
	if (!source || !alive_ || !alive_->load())
		return;

	auto *task = new GraphicsCaptureTask{
		OBSSource(source),
		sourceName,
		cacheKey,
		isActiveProbe,
		QPointer<ThumbnailCache>(this),
		alive_,
	};

	obs_queue_task(
		OBS_TASK_GRAPHICS,
		[](void *param) {
			std::unique_ptr<GraphicsCaptureTask> t(static_cast<GraphicsCaptureTask *>(param));
			QImage captured;
			bool sourceHadFrame = false;

			if (t->alive && t->alive->load() && t->source) {
				if (t->isActiveProbe) {
					obs_source_show_preloaded_video(t->source);
				}

				const uint32_t srcW = obs_source_get_width(t->source);
				const uint32_t srcH = obs_source_get_height(t->source);

				if (srcW > 0 && srcH > 0) {
					sourceHadFrame = true;
					const double scaleX = static_cast<double>(kThumbWidth) / static_cast<double>(srcW);
					const double scaleY = static_cast<double>(kThumbHeight) / static_cast<double>(srcH);
					const double scale = std::max(scaleX, scaleY);
					const uint32_t dstW =
						std::clamp(static_cast<uint32_t>(srcW * scale + 0.5), 16u, 512u);
					const uint32_t dstH =
						std::clamp(static_cast<uint32_t>(srcH * scale + 0.5), 16u, 512u);

					const enum gs_color_space space = GS_CS_SRGB;
					const enum gs_color_format format = gs_get_format_from_space(space);

					obs_enter_graphics();

					gs_texrender_t *texrender = gs_texrender_create(format, GS_ZS_NONE);
					gs_stagesurf_t *stagesurf = gs_stagesurface_create(dstW, dstH, format);

					if (texrender && stagesurf) {
						gs_texrender_reset(texrender);
						if (gs_texrender_begin_with_color_space(texrender, dstW, dstH, space)) {
							vec4 clearColor;
							vec4_zero(&clearColor);
							gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);

							gs_viewport_push();
							gs_projection_push();
							gs_matrix_push();
							gs_blend_state_push();

							gs_ortho(0.0f, static_cast<float>(srcW), 0.0f,
								 static_cast<float>(srcH), -100.0f, 100.0f);
							gs_set_viewport(0, 0, static_cast<int>(dstW),
									static_cast<int>(dstH));
							gs_matrix_identity();
							gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);

							obs_source_inc_showing(t->source);
							obs_source_video_render(t->source);
							obs_source_dec_showing(t->source);

							gs_blend_state_pop();
							gs_matrix_pop();
							gs_projection_pop();
							gs_viewport_pop();

							gs_texrender_end(texrender);

							gs_texture_t *tex = gs_texrender_get_texture(texrender);
							if (tex) {
								gs_stage_texture(stagesurf, tex);
								uint8_t *data = nullptr;
								uint32_t linesize = 0;
								if (gs_stagesurface_map(stagesurf, &data, &linesize)) {
									// OBS SDR video textures use opaque RGBX (alpha channel
									// may be 0 on YUV->RGB output); match OBS ScreenshotObj.
									QImage img(static_cast<int>(dstW),
										   static_cast<int>(dstH),
										   QImage::Format_RGBX8888);
									const size_t rowBytes =
										static_cast<size_t>(dstW) * 4u;
									for (uint32_t y = 0; y < dstH; ++y) {
										std::memcpy(
											img.scanLine(
												static_cast<int>(y)),
											data + static_cast<size_t>(y) *
													linesize,
											rowBytes);
									}
									gs_stagesurface_unmap(stagesurf);
									captured = CropToFill(img, kThumbWidth,
											      kThumbHeight);
								}
							}
						}
					}

					if (stagesurf)
						gs_stagesurface_destroy(stagesurf);
					if (texrender)
						gs_texrender_destroy(texrender);

					obs_leave_graphics();

					if (!captured.isNull()) {
						blog(LOG_INFO, "[obs-vj-deck] captured thumbnail for '%s' (%ux%u -> %dx%d)",
						     t->sourceName.toUtf8().constData(), srcW, srcH,
						     captured.width(), captured.height());
					} else {
						blog(LOG_WARNING, "[obs-vj-deck] failed to capture thumbnail for '%s' (%ux%u)",
						     t->sourceName.toUtf8().constData(), srcW, srcH);
					}
				}
			}

			t->source = nullptr;

			if (!t->alive || !t->alive->load() || !t->owner)
				return;

			QPointer<ThumbnailCache> owner = t->owner;
			const QString srcName = t->sourceName;
			const QString key = t->cacheKey;
			const bool probeJob = t->isActiveProbe;
			auto aliveFlag = t->alive;

			QMetaObject::invokeMethod(
				owner.data(),
				[owner, aliveFlag, srcName, key, probeJob, sourceHadFrame, captured]() {
					if (!aliveFlag || !aliveFlag->load() || !owner)
						return;

					// Probe still decoding its single preloaded keyframe — wait for next timer tick.
					if (probeJob && !sourceHadFrame && owner->hasActiveJob_ &&
					    owner->activeJob_.cacheKey == key &&
					    owner->probeTimer_.elapsed() < kProbeTimeoutMs) {
						owner->captureInFlight_ = false;
						return;
					}

					owner->pendingKeys_.remove(key);
					if (!captured.isNull()) {
						QPixmap pm = QPixmap::fromImage(captured);
						owner->cache_.insert(key, pm);
						emit owner->thumbnailReady(srcName, pm);
					} else {
						owner->failedKeys_.insert(key);
					}

					if (probeJob) {
						owner->finishActiveVideoJob();
					}
				},
				Qt::QueuedConnection);
		},
		task, false);
}

} // namespace vjdeck
