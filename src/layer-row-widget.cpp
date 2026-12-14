#include "layer-row-widget.hpp"
#include "clip-cell-widget.hpp"
#include "switcher-bridge.hpp"
#include "thumbnail-cache.hpp"

#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace vjdeck {

LayerRowWidget::LayerRowWidget(obs_source_t *switcher, ThumbnailCache *thumbnailCache, QWidget *parent)
	: QFrame(parent), thumbnailCache_(thumbnailCache)
{
	setObjectName("VJLayerRow");
	if (switcher) {
		weakSwitcher_ = OBSGetWeakRef(switcher);
	}

	auto *rowLayout = new QHBoxLayout(this);
	rowLayout->setContentsMargins(6, 6, 6, 6);
	rowLayout->setSpacing(6);

	// Left control panel (Source name + Eject + Opacity + Transition Speed)
	auto *ctrlPanel = new QFrame(this);
	ctrlPanel->setObjectName("VJRowControlPanel");
	ctrlPanel->setFixedWidth(kControlPanelWidth);

	auto *ctrlLayout = new QVBoxLayout(ctrlPanel);
	ctrlLayout->setContentsMargins(8, 6, 8, 6);
	ctrlLayout->setSpacing(5);

	// Top strip: Source name + Eject button
	auto *topStrip = new QHBoxLayout();
	topStrip->setContentsMargins(0, 0, 0, 0);
	topStrip->setSpacing(6);

	nameLabel_ = new QLabel(ctrlPanel);
	nameLabel_->setObjectName("VJRowName");

	ejectBtn_ = new QPushButton(QString::fromUtf8("\xC3\x97"), ctrlPanel);
	ejectBtn_->setObjectName("VJEjectBtn");
	ejectBtn_->setFixedSize(20, 18);
	ejectBtn_->setToolTip(QStringLiteral("Clear layer (Switch to None)"));
	ejectBtn_->setCursor(Qt::PointingHandCursor);
	connect(ejectBtn_, &QPushButton::clicked, this, &LayerRowWidget::onEjectClicked);

	topStrip->addWidget(nameLabel_, 1);
	topStrip->addWidget(ejectBtn_, 0);
	ctrlLayout->addLayout(topStrip);

	// Sliders grid
	auto *slidersGrid = new QGridLayout();
	slidersGrid->setContentsMargins(0, 0, 0, 0);
	slidersGrid->setHorizontalSpacing(6);
	slidersGrid->setVerticalSpacing(4);
	slidersGrid->setColumnMinimumWidth(0, 22);
	slidersGrid->setColumnStretch(1, 1);
	slidersGrid->setColumnMinimumWidth(2, 36);

	// Opacity row (0..100%)
	auto *opLbl = new QLabel(QStringLiteral("OP"), ctrlPanel);
	opLbl->setObjectName("VJSliderLabel");
	opLbl->setToolTip(QStringLiteral("Layer Opacity (color_filter_v2)"));

	opacitySlider_ = new QSlider(Qt::Horizontal, ctrlPanel);
	opacitySlider_->setObjectName("VJOpacitySlider");
	opacitySlider_->setRange(0, 100);
	opacitySlider_->setValue(100);
	connect(opacitySlider_, &QSlider::valueChanged, this, &LayerRowWidget::onOpacitySliderChanged);

	opacityValLabel_ = new QLabel(QStringLiteral("100%"), ctrlPanel);
	opacityValLabel_->setObjectName("VJSliderValue");
	opacityValLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

	slidersGrid->addWidget(opLbl, 0, 0);
	slidersGrid->addWidget(opacitySlider_, 0, 1);
	slidersGrid->addWidget(opacityValLabel_, 0, 2);

	// Transition speed row (0..5000 ms in 50 ms steps)
	auto *trLbl = new QLabel(QStringLiteral("TR"), ctrlPanel);
	trLbl->setObjectName("VJSliderLabel");
	trLbl->setToolTip(QStringLiteral("Transition Duration (seconds)"));

	transitionSlider_ = new QSlider(Qt::Horizontal, ctrlPanel);
	transitionSlider_->setObjectName("VJTransitionSlider");
	transitionSlider_->setRange(0, kMaxTransitionMs / kTransitionStepMs);
	transitionSlider_->setValue(1000 / kTransitionStepMs);
	connect(transitionSlider_, &QSlider::valueChanged, this, &LayerRowWidget::onTransitionSliderChanged);

	transitionValLabel_ = new QLabel(QStringLiteral("1.0s"), ctrlPanel);
	transitionValLabel_->setObjectName("VJSliderValue");
	transitionValLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

	slidersGrid->addWidget(trLbl, 1, 0);
	slidersGrid->addWidget(transitionSlider_, 1, 1);
	slidersGrid->addWidget(transitionValLabel_, 1, 2);

	// Audio Volume + Mute row (0..100%)
	muteBtn_ = new QPushButton(QStringLiteral("M"), ctrlPanel);
	muteBtn_->setObjectName("VJMuteBtn");
	muteBtn_->setCheckable(true);
	muteBtn_->setFixedSize(20, 16);
	muteBtn_->setCursor(Qt::PointingHandCursor);
	muteBtn_->setToolTip(QStringLiteral("Mute / Unmute layer audio"));
	connect(muteBtn_, &QPushButton::toggled, this, &LayerRowWidget::onMuteToggled);

	volumeSlider_ = new QSlider(Qt::Horizontal, ctrlPanel);
	volumeSlider_->setObjectName("VJVolumeSlider");
	volumeSlider_->setRange(0, 100);
	volumeSlider_->setValue(100);
	volumeSlider_->setToolTip(QStringLiteral("Layer Audio Volume"));
	connect(volumeSlider_, &QSlider::valueChanged, this, &LayerRowWidget::onVolumeSliderChanged);

	volumeValLabel_ = new QLabel(QStringLiteral("100%"), ctrlPanel);
	volumeValLabel_->setObjectName("VJSliderValue");
	volumeValLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

	slidersGrid->addWidget(muteBtn_, 2, 0, Qt::AlignLeft | Qt::AlignVCenter);
	slidersGrid->addWidget(volumeSlider_, 2, 1);
	slidersGrid->addWidget(volumeValLabel_, 2, 2);

	ctrlLayout->addLayout(slidersGrid);
	rowLayout->addWidget(ctrlPanel, 0);

	// Clip cells track
	cellsLayout_ = new QHBoxLayout();
	cellsLayout_->setContentsMargins(0, 0, 0, 0);
	cellsLayout_->setSpacing(6);
	rowLayout->addLayout(cellsLayout_, 0);
	rowLayout->addStretch(1);
}

std::string LayerRowWidget::switcherName() const
{
	OBSSource sw = lockSwitcher();
	if (!sw)
		return {};
	const char *name = obs_source_get_name(sw);
	return name ? std::string(name) : std::string();
}

OBSSource LayerRowWidget::lockSwitcher() const
{
	return OBSGetStrongRef(weakSwitcher_);
}

void LayerRowWidget::ensureCellCount(int columnCount)
{
	while (static_cast<int>(cells_.size()) < columnCount) {
		const int idx = static_cast<int>(cells_.size());
		auto *cell = new ClipCellWidget(idx, this);
		connect(cell, &ClipCellWidget::clipClicked, this, &LayerRowWidget::onClipClicked);
		connect(cell, &ClipCellWidget::emptyCellClicked, this, &LayerRowWidget::onEjectClicked);
		connect(cell, &ClipCellWidget::filesDropped, this, [this](int startCol, const QStringList &paths) {
			const std::string swName = switcherName();
			if (!swName.empty()) {
				emit filesDroppedOnRow(QString::fromUtf8(swName.c_str()), startCol, paths);
			}
		});
		connect(cell, &ClipCellWidget::addClipsRequested, this, [this](int startCol) {
			const std::string swName = switcherName();
			if (!swName.empty()) {
				emit addClipsOnRow(QString::fromUtf8(swName.c_str()), startCol);
			}
		});
		connect(cell, &ClipCellWidget::replaceClipRequested, this,
			[this](int colIdx, const QString &currentClipName) {
				const std::string swName = switcherName();
				if (!swName.empty()) {
					emit replaceClipOnRow(QString::fromUtf8(swName.c_str()), colIdx,
							      currentClipName);
				}
			});
		connect(cell, &ClipCellWidget::removeClipRequested, this, [this](int colIdx, const QString &clipName) {
			const std::string swName = switcherName();
			if (!swName.empty()) {
				emit removeClipFromRow(QString::fromUtf8(swName.c_str()), colIdx, clipName);
			}
		});
		connect(cell, &ClipCellWidget::openPropertiesRequested, this, [](const QString &clipName) {
			SwitcherBridge::OpenClipProperties(clipName.toUtf8().toStdString());
		});
		connect(cell, &ClipCellWidget::toggleLoopRequested, this, [this](const QString &clipName, bool looping) {
			SwitcherBridge::SetClipLooping(clipName.toUtf8().toStdString(), looping);
			emit statusMessage(QStringLiteral("[%1] Loop %2")
						   .arg(clipName, looping ? QStringLiteral("ON") : QStringLiteral("OFF")));
		});

		cellsLayout_->addWidget(cell);
		cells_.push_back(cell);
	}

	while (static_cast<int>(cells_.size()) > columnCount) {
		ClipCellWidget *cell = cells_.back();
		cells_.pop_back();
		cellsLayout_->removeWidget(cell);
		cell->deleteLater();
	}
}

void LayerRowWidget::syncFromObs(const DeckRowLayout &rowLayout, int columnCount)
{
	OBSSource sw = lockSwitcher();
	if (!sw)
		return;

	const QString swName = QString::fromUtf8(obs_source_get_name(sw));
	const QFontMetrics fm(nameLabel_->font());
	nameLabel_->setText(fm.elidedText(swName, Qt::ElideRight, kControlPanelWidth - 46));
	nameLabel_->setToolTip(swName);

	if (!opacitySlider_->isSliderDown()) {
		const int pct = static_cast<int>(std::lround(SwitcherBridge::GetOpacity(sw) * 100.0f));
		const QSignalBlocker blocker(opacitySlider_);
		opacitySlider_->setValue(pct);
		opacityValLabel_->setText(QString::number(pct) + "%");
	}

	if (!transitionSlider_->isSliderDown()) {
		const int durMs = SwitcherBridge::GetTransitionDurationMs(sw);
		const int clampedMs = std::min(durMs, kMaxTransitionMs);
		const int ticks = static_cast<int>(std::lround(static_cast<double>(clampedMs) / kTransitionStepMs));
		const QSignalBlocker blocker(transitionSlider_);
		transitionSlider_->setValue(ticks);
		transitionValLabel_->setText(QString::fromStdString(FormatTransitionSeconds(durMs)));
	}

	const bool muted = SwitcherBridge::IsMuted(sw);
	int volPct = volumeSlider_->value();
	if (!volumeSlider_->isSliderDown()) {
		volPct = VolumeGainToSliderPercent(SwitcherBridge::GetVolume(sw));
		const QSignalBlocker blocker(volumeSlider_);
		volumeSlider_->setValue(volPct);
	}
	{
		const QSignalBlocker blocker(muteBtn_);
		muteBtn_->setChecked(muted);
	}
	applyMuteVisual(muted, volPct);

	ensureCellCount(columnCount);

	const std::string activeName = SwitcherBridge::GetActiveSourceName(sw);
	for (int c = 0; c < columnCount; ++c) {
		auto it = rowLayout.cells.find(c);
		if (it == rowLayout.cells.end() || it->second.empty()) {
			cells_[static_cast<size_t>(c)]->clearClip();
		} else {
			const std::string &clipName = it->second;
			const bool isActive = (!activeName.empty() && activeName == clipName);
			const QString badge = QString::fromStdString(SwitcherBridge::GetClipBadge(clipName));
			const QString clipNameQ = QString::fromUtf8(clipName.c_str());
			const QPixmap thumb = thumbnailCache_ ? thumbnailCache_->thumbnailForSource(clipNameQ) : QPixmap();
			cells_[static_cast<size_t>(c)]->setClip(clipNameQ, badge, isActive, thumb);
		}
	}
}

void LayerRowWidget::pollActiveState()
{
	OBSSource sw = lockSwitcher();
	if (!sw)
		return;

	const std::string activeName = SwitcherBridge::GetActiveSourceName(sw);
	const QString activeQ = QString::fromUtf8(activeName.c_str());

	for (ClipCellWidget *cell : cells_) {
		const bool shouldBeActive = (!cell->isEmpty() && cell->sourceName() == activeQ);
		cell->setActive(shouldBeActive);
	}

	if (!opacitySlider_->isSliderDown()) {
		const int pct = static_cast<int>(std::lround(SwitcherBridge::GetOpacity(sw) * 100.0f));
		if (opacitySlider_->value() != pct) {
			const QSignalBlocker blocker(opacitySlider_);
			opacitySlider_->setValue(pct);
			opacityValLabel_->setText(QString::number(pct) + "%");
		}
	}

	if (!transitionSlider_->isSliderDown()) {
		const int durMs = SwitcherBridge::GetTransitionDurationMs(sw);
		const int clampedMs = std::min(durMs, kMaxTransitionMs);
		const int ticks = static_cast<int>(std::lround(static_cast<double>(clampedMs) / kTransitionStepMs));
		if (transitionSlider_->value() != ticks) {
			const QSignalBlocker blocker(transitionSlider_);
			transitionSlider_->setValue(ticks);
			transitionValLabel_->setText(QString::fromStdString(FormatTransitionSeconds(durMs)));
		}
	}

	const bool muted = SwitcherBridge::IsMuted(sw);
	int volPct = volumeSlider_->value();
	bool volChanged = false;
	if (!volumeSlider_->isSliderDown()) {
		const int obsVolPct = VolumeGainToSliderPercent(SwitcherBridge::GetVolume(sw));
		if (volPct != obsVolPct) {
			volPct = obsVolPct;
			const QSignalBlocker blocker(volumeSlider_);
			volumeSlider_->setValue(volPct);
			volChanged = true;
		}
	}
	if (muteBtn_->isChecked() != muted || volChanged) {
		const QSignalBlocker blocker(muteBtn_);
		muteBtn_->setChecked(muted);
		applyMuteVisual(muted, volPct);
	}
}

void LayerRowWidget::applyThumbnail(const QString &sourceName, const QPixmap &pixmap)
{
	if (sourceName.isEmpty() || pixmap.isNull())
		return;
	for (ClipCellWidget *cell : cells_) {
		if (!cell->isEmpty() && cell->sourceName() == sourceName) {
			cell->setThumbnail(pixmap);
		}
	}
}

bool LayerRowWidget::triggerColumn(int colIndex)
{
	if (colIndex < 0 || colIndex >= static_cast<int>(cells_.size()))
		return false;
	ClipCellWidget *cell = cells_[static_cast<size_t>(colIndex)];
	if (cell->isEmpty())
		return false;

	onClipClicked(colIndex, cell->sourceName());
	return true;
}

void LayerRowWidget::onOpacitySliderChanged(int value)
{
	opacityValLabel_->setText(QString::number(value) + "%");
	OBSSource sw = lockSwitcher();
	if (!sw)
		return;

	SwitcherBridge::SetOpacity(sw, static_cast<float>(value) / 100.0f);
	emit statusMessage(
		QStringLiteral("[%1] Opacity %2%").arg(QString::fromUtf8(obs_source_get_name(sw))).arg(value));
}

void LayerRowWidget::onTransitionSliderChanged(int value)
{
	const int durationMs = value * kTransitionStepMs;
	const QString formatted = QString::fromStdString(FormatTransitionSeconds(durationMs));
	transitionValLabel_->setText(formatted);

	OBSSource sw = lockSwitcher();
	if (!sw)
		return;

	SwitcherBridge::SetTransitionDurationMs(sw, durationMs);
	emit statusMessage(
		QStringLiteral("[%1] Transition %2").arg(QString::fromUtf8(obs_source_get_name(sw)), formatted));
}

void LayerRowWidget::applyMuteVisual(bool muted, int volumePct)
{
	volumeSlider_->setProperty("muted", muted);
	volumeSlider_->style()->unpolish(volumeSlider_);
	volumeSlider_->style()->polish(volumeSlider_);
	volumeSlider_->update();

	volumeValLabel_->setProperty("muted", muted);
	volumeValLabel_->setText(muted ? QStringLiteral("MUTE") : (QString::number(volumePct) + "%"));
	volumeValLabel_->style()->unpolish(volumeValLabel_);
	volumeValLabel_->style()->polish(volumeValLabel_);
	volumeValLabel_->update();
}

void LayerRowWidget::onVolumeSliderChanged(int value)
{
	OBSSource sw = lockSwitcher();
	if (!sw)
		return;

	// Moving the volume slider above 0 automatically unmutes for responsive live mixing.
	if (value > 0 && muteBtn_->isChecked()) {
		const QSignalBlocker blocker(muteBtn_);
		muteBtn_->setChecked(false);
		SwitcherBridge::SetMuted(sw, false);
	}

	const bool muted = muteBtn_->isChecked();
	applyMuteVisual(muted, value);
	SwitcherBridge::SetVolume(sw, SliderPercentToVolumeGain(value));
	emit statusMessage(
		QStringLiteral("[%1] Volume %2%").arg(QString::fromUtf8(obs_source_get_name(sw))).arg(value));
}

void LayerRowWidget::onMuteToggled(bool muted)
{
	applyMuteVisual(muted, volumeSlider_->value());
	OBSSource sw = lockSwitcher();
	if (!sw)
		return;

	SwitcherBridge::SetMuted(sw, muted);
	emit statusMessage(QStringLiteral("[%1] %2")
				   .arg(QString::fromUtf8(obs_source_get_name(sw)),
					muted ? QStringLiteral("Muted") : QStringLiteral("Unmuted")));
}

void LayerRowWidget::onEjectClicked()
{
	OBSSource sw = lockSwitcher();
	if (!sw)
		return;

	SwitcherBridge::ClearRow(sw);
	for (ClipCellWidget *cell : cells_) {
		cell->setActive(false);
	}
	emit statusMessage(QStringLiteral("[%1] Cleared").arg(QString::fromUtf8(obs_source_get_name(sw))));
}

void LayerRowWidget::onClipClicked(int colIndex, const QString &sourceName)
{
	OBSSource sw = lockSwitcher();
	if (!sw)
		return;

	const std::string clipUtf8 = sourceName.toUtf8().toStdString();
	if (SwitcherBridge::TriggerClip(sw, clipUtf8, true)) {
		for (int i = 0; i < static_cast<int>(cells_.size()); ++i) {
			cells_[static_cast<size_t>(i)]->setActive(i == colIndex);
		}
		const int durMs = SwitcherBridge::GetTransitionDurationMs(sw);
		emit statusMessage(QStringLiteral("[%1] -> %2 (%3)")
					   .arg(QString::fromUtf8(obs_source_get_name(sw)), sourceName,
						QString::fromStdString(FormatTransitionSeconds(durMs))));
	}
}

} // namespace vjdeck
