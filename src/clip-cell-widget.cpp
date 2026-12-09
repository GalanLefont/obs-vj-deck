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
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>

namespace vjdeck {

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
	loadedLayout->setContentsMargins(7, 6, 7, 5);
	loadedLayout->setSpacing(4);

	auto *topRow = new QHBoxLayout();
	topRow->setContentsMargins(0, 0, 0, 0);
	topRow->setSpacing(4);

	badgeLabel_ = new QLabel("VID", loadedContainer_);
	badgeLabel_->setObjectName("VJCellBadge");

	dotLabel_ = new QLabel(loadedContainer_);
	dotLabel_->setObjectName("VJCellDot");

	topRow->addWidget(badgeLabel_, 0, Qt::AlignLeft | Qt::AlignVCenter);
	topRow->addStretch(1);
	topRow->addWidget(dotLabel_, 0, Qt::AlignRight | Qt::AlignVCenter);

	nameLabel_ = new QLabel(loadedContainer_);
	nameLabel_->setObjectName("VJCellName");
	nameLabel_->setWordWrap(false);

	loadedLayout->addLayout(topRow);
	loadedLayout->addStretch(1);
	loadedLayout->addWidget(nameLabel_);

	rootLayout->addWidget(loadedContainer_, 1);

	accentBar_ = new QFrame(this);
	accentBar_->setObjectName("VJCellAccentBar");
	rootLayout->addWidget(accentBar_);

	clearClip();
}

void ClipCellWidget::setClip(const QString &sourceName, const QString &badge, bool active)
{
	if (sourceName.isEmpty()) {
		clearClip();
		return;
	}

	sourceName_ = sourceName;
	badge_ = badge.isEmpty() ? QStringLiteral("SRC") : badge;
	active_ = active;

	badgeLabel_->setText(badge_);

	const QFontMetrics fm(nameLabel_->font());
	const QString elided = fm.elidedText(sourceName_, Qt::ElideRight, kCellWidth - 16);
	nameLabel_->setText(elided);
	setToolTip(sourceName_);

	plusLabel_->hide();
	loadedContainer_->show();
	accentBar_->show();
	refreshVisualState();
}

void ClipCellWidget::clearClip()
{
	sourceName_.clear();
	badge_.clear();
	active_ = false;
	setToolTip(QStringLiteral("Click to clear layer · Drop video or image clip here"));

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
	if (sourceName_.isEmpty()) {
		event->ignore();
		return;
	}

	QMenu menu(this);
	const std::string nameUtf8 = sourceName_.toUtf8().toStdString();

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
