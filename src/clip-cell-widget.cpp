#include "clip-cell-widget.hpp"
#include "deck-utils.hpp"
#include "switcher-bridge.hpp"

#include <QAction>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace vjdeck {

class ThumbnailCanvas : public QWidget {
public:
	explicit ThumbnailCanvas(QWidget *parent = nullptr) : QWidget(parent)
	{
		setAttribute(Qt::WA_StyledBackground, false);
	}

	void setPixmap(const QPixmap &pixmap)
	{
		pixmap_ = pixmap;
		update();
	}

	void clear()
	{
		if (!pixmap_.isNull()) {
			pixmap_ = QPixmap();
			update();
		}
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), QColor(0x16, 0x19, 0x20));
		if (pixmap_.isNull())
			return;

		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		const QSize dstSize = size();
		const QSize srcSize = pixmap_.size();
		if (srcSize.width() <= 0 || srcSize.height() <= 0 || dstSize.width() <= 0 || dstSize.height() <= 0)
			return;

		// Center-crop fill so the thumbnail covers the full gap cleanly with no letterboxing.
		const double scale = std::max(static_cast<double>(dstSize.width()) / srcSize.width(),
					      static_cast<double>(dstSize.height()) / srcSize.height());
		const int drawW = static_cast<int>(srcSize.width() * scale + 0.5);
		const int drawH = static_cast<int>(srcSize.height() * scale + 0.5);
		const int drawX = (dstSize.width() - drawW) / 2;
		const int drawY = (dstSize.height() - drawH) / 2;
		p.drawPixmap(QRect(drawX, drawY, drawW, drawH), pixmap_);
	}

private:
	QPixmap pixmap_;
};

namespace {

void Repolish(QWidget *w)
{
	if (!w)
		return;
	w->style()->unpolish(w);
	w->style()->polish(w);
	w->update();
}

} // namespace

ClipCellWidget::ClipCellWidget(int colIndex, QWidget *parent) : QFrame(parent), colIndex_(colIndex)
{
	setObjectName("VJClipCell");
	setFixedSize(kCellWidth, kCellHeight);
	setAcceptDrops(true);
	setCursor(Qt::PointingHandCursor);

	auto *rootLayout = new QVBoxLayout(this);
	rootLayout->setContentsMargins(0, 0, 0, 0);
	rootLayout->setSpacing(0);

	// Empty "+" label
	plusLabel_ = new QLabel("+", this);
	plusLabel_->setObjectName("VJCellPlus");
	plusLabel_->setAlignment(Qt::AlignCenter);
	rootLayout->addWidget(plusLabel_, 1);

	// Loaded clip container
	loadedContainer_ = new QWidget(this);
	auto *loadedLayout = new QVBoxLayout(loadedContainer_);
	loadedLayout->setContentsMargins(0, 0, 0, 0);
	loadedLayout->setSpacing(0);

	// Upper thumbnail area fills the gap cleanly above the name bar
	thumbCanvas_ = new ThumbnailCanvas(loadedContainer_);
	auto *thumbOverlay = new QVBoxLayout(thumbCanvas_);
	thumbOverlay->setContentsMargins(5, 4, 5, 4);
	thumbOverlay->setSpacing(0);

	auto *topRow = new QHBoxLayout();
	topRow->setContentsMargins(0, 0, 0, 0);
	topRow->setSpacing(4);

	badgeLabel_ = new QLabel("VID", thumbCanvas_);
	badgeLabel_->setObjectName("VJCellBadge");

	dotLabel_ = new QLabel(thumbCanvas_);
	dotLabel_->setObjectName("VJCellDot");

	topRow->addWidget(badgeLabel_, 0, Qt::AlignLeft | Qt::AlignTop);
	topRow->addStretch(1);
	topRow->addWidget(dotLabel_, 0, Qt::AlignRight | Qt::AlignTop);

	thumbOverlay->addLayout(topRow);
	thumbOverlay->addStretch(1);

	// Solid dark footer strip keeps clip name 100% readable
	footerBar_ = new QFrame(loadedContainer_);
	footerBar_->setObjectName("VJCellFooter");
	footerBar_->setFixedHeight(21);
	auto *footerLayout = new QHBoxLayout(footerBar_);
	footerLayout->setContentsMargins(6, 0, 6, 0);
	footerLayout->setSpacing(0);

	nameLabel_ = new QLabel(footerBar_);
	nameLabel_->setObjectName("VJCellName");
	nameLabel_->setWordWrap(false);
	footerLayout->addWidget(nameLabel_, 1, Qt::AlignVCenter);

	loadedLayout->addWidget(thumbCanvas_, 1);
	loadedLayout->addWidget(footerBar_, 0);

	rootLayout->addWidget(loadedContainer_, 1);

	accentBar_ = new QFrame(this);
	accentBar_->setObjectName("VJCellAccentBar");
	rootLayout->addWidget(accentBar_);

	clearClip();
}

void ClipCellWidget::setClip(const QString &sourceName, const QString &badge, bool active, const QPixmap &thumbnail)
{
	if (sourceName.isEmpty()) {
		clearClip();
		return;
	}

	const bool changedSource = (sourceName_ != sourceName);
	sourceName_ = sourceName;
	badge_ = badge.isEmpty() ? QStringLiteral("SRC") : badge;
	active_ = active;

	badgeLabel_->setText(badge_);

	const QFontMetrics fm(nameLabel_->font());
	const QString elided = fm.elidedText(sourceName_, Qt::ElideRight, kCellWidth - 14);
	nameLabel_->setText(elided);
	setToolTip(sourceName_);

	if (!thumbnail.isNull()) {
		thumbCanvas_->setPixmap(thumbnail);
	} else if (changedSource) {
		thumbCanvas_->clear();
	}

	plusLabel_->hide();
	loadedContainer_->show();
	accentBar_->show();
	refreshVisualState();
}

void ClipCellWidget::setThumbnail(const QPixmap &thumbnail)
{
	if (sourceName_.isEmpty() || !thumbCanvas_)
		return;
	thumbCanvas_->setPixmap(thumbnail);
}

void ClipCellWidget::clearClip()
{
	sourceName_.clear();
	badge_.clear();
	active_ = false;
	if (thumbCanvas_) {
		thumbCanvas_->clear();
	}
	setToolTip(QStringLiteral("Click to clear layer · Drag & drop or right-click to add clips"));

	loadedContainer_->hide();
	accentBar_->hide();
	plusLabel_->show();
	refreshVisualState();
}

void ClipCellWidget::setActive(bool active)
{
	if (active_ == active)
		return;
	active_ = active;
	refreshVisualState();
}

void ClipCellWidget::refreshVisualState()
{
	const char *stateStr = "empty";
	if (!sourceName_.isEmpty()) {
		stateStr = active_ ? "active" : "loaded";
	}

	setProperty("cellState", stateStr);
	setProperty("dragOver", dragOver_);
	Repolish(this);

	badgeLabel_->setProperty("active", active_);
	Repolish(badgeLabel_);

	dotLabel_->setProperty("active", active_);
	Repolish(dotLabel_);

	footerBar_->setProperty("active", active_);
	Repolish(footerBar_);

	accentBar_->setProperty("active", active_);
	Repolish(accentBar_);
}

void ClipCellWidget::setDragOver(bool dragOver)
{
	if (dragOver_ == dragOver)
		return;
	dragOver_ = dragOver;
	setProperty("dragOver", dragOver_);
	Repolish(this);
}

QStringList ClipCellWidget::extractSupportedFiles(const QMimeData *mimeData) const
{
	QStringList paths;
	if (!mimeData || !mimeData->hasUrls())
		return paths;

	for (const QUrl &url : mimeData->urls()) {
		if (!url.isLocalFile())
			continue;
		const QString localPath = url.toLocalFile();
		const QFileInfo fi(localPath);
		if (!fi.exists() || !fi.isFile())
			continue;
		const std::string utf8 = localPath.toUtf8().toStdString();
		if (ClassifyFileExtension(utf8) != ClipMediaKind::Unknown) {
			paths.push_back(localPath);
		}
	}
	return paths;
}

void ClipCellWidget::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		if (!sourceName_.isEmpty()) {
			emit clipClicked(colIndex_, sourceName_);
		} else {
			emit emptyCellClicked(colIndex_);
		}
		event->accept();
		return;
	}
	QFrame::mousePressEvent(event);
}

void ClipCellWidget::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);

	if (sourceName_.isEmpty()) {
		QAction *addAct = menu.addAction(QStringLiteral("Add Clip(s)..."));
		connect(addAct, &QAction::triggered, this, [this]() { emit addClipsRequested(colIndex_); });
		menu.exec(event->globalPos());
		event->accept();
		return;
	}

	const std::string nameUtf8 = sourceName_.toUtf8().toStdString();

	QAction *replaceAct = menu.addAction(QStringLiteral("Replace Clip..."));
	connect(replaceAct, &QAction::triggered, this,
		[this]() { emit replaceClipRequested(colIndex_, sourceName_); });

	menu.addSeparator();

	if (SwitcherBridge::IsVideoClip(nameUtf8)) {
		QAction *loopAct = menu.addAction(QStringLiteral("Loop Video"));
		loopAct->setCheckable(true);
		loopAct->setChecked(SwitcherBridge::IsClipLooping(nameUtf8));
		connect(loopAct, &QAction::toggled, this,
			[this](bool checked) { emit toggleLoopRequested(sourceName_, checked); });
	}

	QAction *propsAct = menu.addAction(QStringLiteral("Source Properties..."));
	connect(propsAct, &QAction::triggered, this, [this]() { emit openPropertiesRequested(sourceName_); });

	menu.addSeparator();

	QAction *removeAct = menu.addAction(QStringLiteral("Remove Clip"));
	connect(removeAct, &QAction::triggered, this,
		[this]() { emit removeClipRequested(colIndex_, sourceName_); });

	menu.exec(event->globalPos());
	event->accept();
}

void ClipCellWidget::dragEnterEvent(QDragEnterEvent *event)
{
	const QStringList files = extractSupportedFiles(event->mimeData());
	if (!files.isEmpty()) {
		event->acceptProposedAction();
		setDragOver(true);
		return;
	}
	event->ignore();
}

void ClipCellWidget::dragLeaveEvent(QDragLeaveEvent *event)
{
	setDragOver(false);
	QFrame::dragLeaveEvent(event);
}

void ClipCellWidget::dropEvent(QDropEvent *event)
{
	setDragOver(false);
	const QStringList files = extractSupportedFiles(event->mimeData());
	if (!files.isEmpty()) {
		event->acceptProposedAction();
		emit filesDropped(colIndex_, files);
		return;
	}
	event->ignore();
}

} // namespace vjdeck
