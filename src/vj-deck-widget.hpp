#pragma once

#include "deck-utils.hpp"

#include <obs.hpp>

#include <QString>
#include <QStringList>
#include <QWidget>
#include <vector>

class QHBoxLayout;
class QLabel;
class QPixmap;
class QPushButton;
class QTimer;
class QVBoxLayout;

namespace vjdeck {

class LayerRowWidget;
class ThumbnailCache;

class VJDeckWidget : public QWidget {
	Q_OBJECT

public:
	static constexpr int kDefaultColumns = 8;
	static constexpr int kMinColumns = 4;
	static constexpr int kMaxColumns = 32;

	explicit VJDeckWidget(QWidget *parent = nullptr);
	~VJDeckWidget() override;

	void rebuildFromScene();
	void handleSourceRenamed(const QString &oldName, const QString &newName);
	void saveToObsData(obs_data_t *saveData) const;
	void loadFromObsData(obs_data_t *saveData);
	void shutdown();

private:
	void rebuildColumnHeaders();
	void updateMetaLabel();
	void setStatus(const QString &text);
	void pollRows();

	void onAddLayerClicked();
	void onAddColumnClicked();
	void onSyncClicked();
	void onColumnHeaderClicked(int colIndex);
	void onFilesDroppedOnRow(const QString &switcherName, int startCol, const QStringList &filePaths);
	void onAddClipsOnRow(const QString &switcherName, int startCol);
	void onReplaceClipOnRow(const QString &switcherName, int colIndex, const QString &currentClipName);
	void onRemoveClipFromRow(const QString &switcherName, int colIndex, const QString &clipName);
	void onThumbnailReady(const QString &sourceName, const QPixmap &pixmap);

	DeckLayoutState layoutState_;
	ThumbnailCache *thumbnailCache_ = nullptr;
	QString lastBrowseDir_;

	QLabel *metaLabel_ = nullptr;
	QLabel *statusLabel_ = nullptr;
	QLabel *emptyStateLabel_ = nullptr;

	QWidget *colHeaderBar_ = nullptr;
	QHBoxLayout *colHeadersLayout_ = nullptr;
	std::vector<QPushButton *> colButtons_;

	QVBoxLayout *rowsLayout_ = nullptr;
	std::vector<LayerRowWidget *> rowWidgets_;

	QTimer *pollTimer_ = nullptr;
	std::vector<OBSSource> pendingKeepAlive_;
	bool shuttingDown_ = false;
};

} // namespace vjdeck
