#pragma once

#include "deck-utils.hpp"

#include <obs.hpp>

#include <QFrame>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <vector>

class QHBoxLayout;
class QLabel;
class QPushButton;
class QSlider;

namespace vjdeck {

class ClipCellWidget;
class ThumbnailCache;

class LayerRowWidget : public QFrame {
	Q_OBJECT

public:
	static constexpr int kControlPanelWidth = 218;
	static constexpr int kMaxTransitionMs = 5000;
	static constexpr int kTransitionStepMs = 50;

	explicit LayerRowWidget(obs_source_t *switcher, ThumbnailCache *thumbnailCache, QWidget *parent = nullptr);
	~LayerRowWidget() override = default;

	std::string switcherName() const;
	OBSSource lockSwitcher() const;

	void syncFromObs(const DeckRowLayout &rowLayout, int columnCount);
	void pollActiveState();
	void applyThumbnail(const QString &sourceName, const QPixmap &pixmap);
	bool triggerColumn(int colIndex);

signals:
	void filesDroppedOnRow(const QString &switcherName, int startCol, const QStringList &filePaths);
	void addClipsOnRow(const QString &switcherName, int startCol);
	void replaceClipOnRow(const QString &switcherName, int colIndex, const QString &currentClipName);
	void removeClipFromRow(const QString &switcherName, int colIndex, const QString &clipName);
	void statusMessage(const QString &msg);

private:
	void ensureCellCount(int columnCount);
	void onOpacitySliderChanged(int value);
	void onTransitionSliderChanged(int value);
	void onVolumeSliderChanged(int value);
	void onMuteToggled(bool muted);
	void applyMuteVisual(bool muted, int volumePct);
	void onEjectClicked();
	void onClipClicked(int colIndex, const QString &sourceName);

	OBSWeakSource weakSwitcher_;
	ThumbnailCache *thumbnailCache_ = nullptr;
	QLabel *nameLabel_ = nullptr;
	QPushButton *ejectBtn_ = nullptr;

	QSlider *opacitySlider_ = nullptr;
	QLabel *opacityValLabel_ = nullptr;

	QSlider *transitionSlider_ = nullptr;
	QLabel *transitionValLabel_ = nullptr;

	QPushButton *muteBtn_ = nullptr;
	QSlider *volumeSlider_ = nullptr;
	QLabel *volumeValLabel_ = nullptr;

	QHBoxLayout *cellsLayout_ = nullptr;
	std::vector<ClipCellWidget *> cells_;
};

} // namespace vjdeck
