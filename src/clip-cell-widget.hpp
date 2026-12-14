#pragma once

#include <QFrame>
#include <QPixmap>
#include <QString>
#include <QStringList>

class QLabel;
class QMimeData;

namespace vjdeck {

class ThumbnailCanvas;

class ClipCellWidget : public QFrame {
	Q_OBJECT

public:
	static constexpr int kCellWidth = 114;
	static constexpr int kCellHeight = 82;

	explicit ClipCellWidget(int colIndex, QWidget *parent = nullptr);

	int columnIndex() const { return colIndex_; }
	const QString &sourceName() const { return sourceName_; }
	bool isEmpty() const { return sourceName_.isEmpty(); }
	bool isActive() const { return active_; }

	void setClip(const QString &sourceName, const QString &badge, bool active, const QPixmap &thumbnail = {});
	void setThumbnail(const QPixmap &thumbnail);
	void clearClip();
	void setActive(bool active);

signals:
	void clipClicked(int colIndex, const QString &sourceName);
	void emptyCellClicked(int colIndex);
	void filesDropped(int colIndex, const QStringList &filePaths);
	void addClipsRequested(int colIndex);
	void replaceClipRequested(int colIndex, const QString &currentSourceName);
	void removeClipRequested(int colIndex, const QString &sourceName);
	void openPropertiesRequested(const QString &sourceName);
	void toggleLoopRequested(const QString &sourceName, bool looping);

protected:
	void mousePressEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	void refreshVisualState();
	void setDragOver(bool dragOver);
	QStringList extractSupportedFiles(const QMimeData *mimeData) const;

	int colIndex_ = 0;
	QString sourceName_;
	QString badge_;
	bool active_ = false;
	bool dragOver_ = false;

	QWidget *loadedContainer_ = nullptr;
	ThumbnailCanvas *thumbCanvas_ = nullptr;
	QFrame *footerBar_ = nullptr;
	QLabel *plusLabel_ = nullptr;
	QLabel *badgeLabel_ = nullptr;
	QLabel *dotLabel_ = nullptr;
	QLabel *nameLabel_ = nullptr;
	QFrame *accentBar_ = nullptr;
};

} // namespace vjdeck
