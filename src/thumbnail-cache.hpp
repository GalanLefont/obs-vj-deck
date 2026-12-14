#pragma once

#include <obs.hpp>

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QString>
#include <atomic>
#include <deque>
#include <memory>

class QTimer;

namespace vjdeck {

class ThumbnailCache : public QObject {
	Q_OBJECT

public:
	// HiDPI thumbnail target dimensions (2x of 114x58 cell thumbnail area)
	static constexpr int kThumbWidth = 228;
	static constexpr int kThumbHeight = 116;

	explicit ThumbnailCache(QObject *parent = nullptr);
	~ThumbnailCache() override;

	// Returns cached pixmap if ready; otherwise returns a null QPixmap and
	// schedules asynchronous generation if not already queued.
	QPixmap thumbnailForSource(const QString &sourceName);

	void invalidateSource(const QString &sourceName);
	void shutdown();

signals:
	void thumbnailReady(const QString &sourceName, const QPixmap &pixmap);

private:
	struct VideoJob {
		QString sourceName;
		QString cacheKey;
		QString filePath;
	};

	QString buildCacheKey(const QString &sourceName, const QString &filePath) const;
	QPixmap loadImageThumbnail(const QString &filePath) const;
	void startNextVideoJob();
	void pollActiveVideoProbe();
	void finishActiveVideoJob();
	void captureSourceOnGraphicsThread(obs_source_t *source, const QString &sourceName, const QString &cacheKey,
					   bool isActiveProbe);

	QHash<QString, QPixmap> cache_;
	QSet<QString> pendingKeys_;
	QSet<QString> failedKeys_;

	std::deque<VideoJob> videoQueue_;
	bool hasActiveJob_ = false;
	VideoJob activeJob_;
	OBSSource activeProbe_;
	QElapsedTimer probeTimer_;
	int readyTicks_ = 0;
	bool captureInFlight_ = false;

	QTimer *pollTimer_ = nullptr;
	std::shared_ptr<std::atomic<bool>> alive_;
};

} // namespace vjdeck
