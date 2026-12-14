#include "vj-deck-widget.hpp"
#include "clip-cell-widget.hpp"
#include "deck-style.hpp"
#include "layer-row-widget.hpp"
#include "switcher-bridge.hpp"
#include "thumbnail-cache.hpp"

#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace vjdeck {

namespace {

constexpr const char *kSaveRootKey = "obs_vj_deck";

} // namespace

VJDeckWidget::VJDeckWidget(QWidget *parent) : QWidget(parent)
{
	setObjectName("VJDeckRoot");
	setMinimumSize(460, 180);
	setStyleSheet(QString::fromUtf8(kDeckStylesheet));

	auto *rootLayout = new QVBoxLayout(this);
	rootLayout->setContentsMargins(0, 0, 0, 0);
	rootLayout->setSpacing(0);

	// Header Bar
	auto *header = new QFrame(this);
	header->setObjectName("VJDeckHeader");
	header->setFixedHeight(34);
	auto *headerLayout = new QHBoxLayout(header);
	headerLayout->setContentsMargins(10, 0, 10, 0);
	headerLayout->setSpacing(8);

	auto *dot = new QLabel(header);
	dot->setObjectName("VJDeckDot");

	auto *title = new QLabel(QStringLiteral("VJ DECK"), header);
	title->setObjectName("VJDeckTitle");

	metaLabel_ = new QLabel(QStringLiteral("0 layers · 8 cols"), header);
	metaLabel_->setObjectName("VJDeckMeta");

	auto *btnAddLayer = new QPushButton(QStringLiteral("+ Layer"), header);
	btnAddLayer->setObjectName("VJDeckActionBtn");
	btnAddLayer->setCursor(Qt::PointingHandCursor);
	btnAddLayer->setToolTip(QStringLiteral("Create a new Source Switcher layer in the current scene"));
	connect(btnAddLayer, &QPushButton::clicked, this, &VJDeckWidget::onAddLayerClicked);

	auto *btnAddCol = new QPushButton(QStringLiteral("+ Col"), header);
	btnAddCol->setObjectName("VJDeckActionBtn");
	btnAddCol->setCursor(Qt::PointingHandCursor);
	btnAddCol->setToolTip(QStringLiteral("Add a clip column to the deck"));
	connect(btnAddCol, &QPushButton::clicked, this, &VJDeckWidget::onAddColumnClicked);

	auto *btnSync = new QPushButton(QStringLiteral("Sync"), header);
	btnSync->setObjectName("VJDeckActionBtn");
	btnSync->setCursor(Qt::PointingHandCursor);
	btnSync->setToolTip(QStringLiteral("Refresh layers from the current OBS scene"));
	connect(btnSync, &QPushButton::clicked, this, &VJDeckWidget::onSyncClicked);

	headerLayout->addWidget(dot);
	headerLayout->addWidget(title);
	headerLayout->addWidget(metaLabel_);
	headerLayout->addStretch(1);
	headerLayout->addWidget(btnAddLayer);
	headerLayout->addWidget(btnAddCol);
	headerLayout->addWidget(btnSync);
	rootLayout->addWidget(header);

	// Scrollable Deck Body
	auto *scrollArea = new QScrollArea(this);
	scrollArea->setObjectName("VJDeckScroll");
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);

	auto *scrollContent = new QWidget(scrollArea);
	scrollContent->setObjectName("VJDeckScrollContent");
	auto *bodyLayout = new QVBoxLayout(scrollContent);
	bodyLayout->setContentsMargins(8, 8, 8, 8);
	bodyLayout->setSpacing(6);

	// Column Trigger Header Strip
	colHeaderBar_ = new QWidget(scrollContent);
	auto *colBarLayout = new QHBoxLayout(colHeaderBar_);
	colBarLayout->setContentsMargins(6, 0, 6, 0);
	colBarLayout->setSpacing(6);

	auto *spacer = new QLabel(QStringLiteral("SOURCE SWITCHER   OP / TR / VOL"), colHeaderBar_);
	spacer->setObjectName("VJColSpacer");
	spacer->setFixedWidth(LayerRowWidget::kControlPanelWidth);
	colBarLayout->addWidget(spacer);

	colHeadersLayout_ = new QHBoxLayout();
	colHeadersLayout_->setContentsMargins(0, 0, 0, 0);
	colHeadersLayout_->setSpacing(6);
	colBarLayout->addLayout(colHeadersLayout_);
	colBarLayout->addStretch(1);

	bodyLayout->addWidget(colHeaderBar_);

	// Rows Container
	rowsLayout_ = new QVBoxLayout();
	rowsLayout_->setContentsMargins(0, 0, 0, 0);
	rowsLayout_->setSpacing(6);
	bodyLayout->addLayout(rowsLayout_);

	emptyStateLabel_ = new QLabel(
		QStringLiteral("No Source Switcher layers in the current scene.\n"
			       "Click '+ Layer' to create one, then drag & drop video or image clips onto any cell."),
		scrollContent);
	emptyStateLabel_->setObjectName("VJDeckEmptyState");
	emptyStateLabel_->setAlignment(Qt::AlignCenter);
	emptyStateLabel_->setWordWrap(true);
	bodyLayout->addWidget(emptyStateLabel_);

	bodyLayout->addStretch(1);
	scrollArea->setWidget(scrollContent);
	rootLayout->addWidget(scrollArea, 1);

	// Footer Status Bar
	auto *footer = new QFrame(this);
	footer->setObjectName("VJDeckFooter");
	footer->setFixedHeight(24);
	auto *footerLayout = new QHBoxLayout(footer);
	footerLayout->setContentsMargins(10, 0, 10, 0);
	footerLayout->setSpacing(10);

	auto *hint = new QLabel(
		QStringLiteral("Click clip to trigger · Click empty cell to clear · Drag & drop media onto cells"),
		footer);
	hint->setObjectName("VJDeckHint");

	statusLabel_ = new QLabel(QStringLiteral("Ready"), footer);
	statusLabel_->setObjectName("VJDeckStatus");
	statusLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

	footerLayout->addWidget(hint);
	footerLayout->addStretch(1);
	footerLayout->addWidget(statusLabel_);
	rootLayout->addWidget(footer);

	// Thumbnail generator / cache (images via Qt, videos via muted private ffmpeg_source probe)
	thumbnailCache_ = new ThumbnailCache(this);
	connect(thumbnailCache_, &ThumbnailCache::thumbnailReady, this, &VJDeckWidget::onThumbnailReady);

	// Lightweight active-state sync timer (keeps highlight synced if triggered externally)
	pollTimer_ = new QTimer(this);
	pollTimer_->setInterval(250);
	connect(pollTimer_, &QTimer::timeout, this, &VJDeckWidget::pollRows);
	pollTimer_->start();

	rebuildColumnHeaders();
}

VJDeckWidget::~VJDeckWidget()
{
	shutdown();
}

void VJDeckWidget::shutdown()
{
	if (shuttingDown_)
		return;
	shuttingDown_ = true;

	if (pollTimer_) {
		pollTimer_->stop();
	}

	if (thumbnailCache_) {
		thumbnailCache_->shutdown();
	}

	pendingKeepAlive_.clear();

	for (LayerRowWidget *row : rowWidgets_) {
		rowsLayout_->removeWidget(row);
		delete row;
	}
	rowWidgets_.clear();
}

void VJDeckWidget::rebuildColumnHeaders()
{
	const int count = std::clamp(layoutState_.columnCount, kMinColumns, kMaxColumns);
	layoutState_.columnCount = count;

	while (static_cast<int>(colButtons_.size()) < count) {
		const int colIdx = static_cast<int>(colButtons_.size());
		auto *btn = new QPushButton(QStringLiteral("COL %1").arg(colIdx + 1), colHeaderBar_);
		btn->setObjectName("VJColHeaderBtn");
		btn->setFixedSize(ClipCellWidget::kCellWidth, 20);
		btn->setCursor(Qt::PointingHandCursor);
		btn->setToolTip(QStringLiteral("Trigger Column %1 across all layers").arg(colIdx + 1));
		connect(btn, &QPushButton::clicked, this, [this, colIdx]() { onColumnHeaderClicked(colIdx); });
		colHeadersLayout_->addWidget(btn);
		colButtons_.push_back(btn);
	}

	while (static_cast<int>(colButtons_.size()) > count) {
		QPushButton *btn = colButtons_.back();
		colButtons_.pop_back();
		colHeadersLayout_->removeWidget(btn);
		btn->deleteLater();
	}
}

void VJDeckWidget::updateMetaLabel()
{
	const size_t layers = rowWidgets_.size();
	metaLabel_->setText(QStringLiteral("%1 %2 · %3 cols")
				    .arg(layers)
				    .arg(layers == 1 ? QStringLiteral("layer") : QStringLiteral("layers"))
				    .arg(layoutState_.columnCount));
}

void VJDeckWidget::setStatus(const QString &text)
{
	if (statusLabel_) {
		statusLabel_->setText(text);
	}
}

void VJDeckWidget::rebuildFromScene()
{
	if (shuttingDown_)
		return;

	for (LayerRowWidget *row : rowWidgets_) {
		rowsLayout_->removeWidget(row);
		row->deleteLater();
	}
	rowWidgets_.clear();

	const std::vector<OBSSource> switchers = SwitcherBridge::DiscoverSwitchersInCurrentScene();
	for (const OBSSource &sw : switchers) {
		if (!sw)
			continue;
		const char *namePtr = obs_source_get_name(sw);
		if (!namePtr || !*namePtr)
			continue;
		const std::string swName(namePtr);

		const std::vector<std::string> swSources = SwitcherBridge::GetSwitcherSources(sw);
		DeckRowLayout &rowLayout = layoutState_.rows[swName];
		ReconcileRowSlots(rowLayout, swSources, layoutState_.columnCount);
	}

	rebuildColumnHeaders();

	for (const OBSSource &sw : switchers) {
		if (!sw)
			continue;
		const char *namePtr = obs_source_get_name(sw);
		if (!namePtr || !*namePtr)
			continue;
		const std::string swName(namePtr);

		auto *rowWidget = new LayerRowWidget(sw, thumbnailCache_, this);
		connect(rowWidget, &LayerRowWidget::filesDroppedOnRow, this, &VJDeckWidget::onFilesDroppedOnRow);
		connect(rowWidget, &LayerRowWidget::addClipsOnRow, this, &VJDeckWidget::onAddClipsOnRow);
		connect(rowWidget, &LayerRowWidget::replaceClipOnRow, this, &VJDeckWidget::onReplaceClipOnRow);
		connect(rowWidget, &LayerRowWidget::removeClipFromRow, this, &VJDeckWidget::onRemoveClipFromRow);
		connect(rowWidget, &LayerRowWidget::statusMessage, this, &VJDeckWidget::setStatus);

		rowWidget->syncFromObs(layoutState_.rows[swName], layoutState_.columnCount);
		rowsLayout_->addWidget(rowWidget);
		rowWidgets_.push_back(rowWidget);
	}

	const bool hasRows = !rowWidgets_.empty();
	colHeaderBar_->setVisible(hasRows);
	emptyStateLabel_->setVisible(!hasRows);
	updateMetaLabel();
}

void VJDeckWidget::pollRows()
{
	if (shuttingDown_)
		return;

	// Detect if any bound switcher was removed from OBS externally.
	for (LayerRowWidget *row : rowWidgets_) {
		if (!row->lockSwitcher()) {
			rebuildFromScene();
			return;
		}
		row->pollActiveState();
	}
}

void VJDeckWidget::handleSourceRenamed(const QString &oldName, const QString &newName)
{
	if (shuttingDown_)
		return;
	if (thumbnailCache_) {
		thumbnailCache_->invalidateSource(oldName);
	}
	RenameSourceInLayout(layoutState_, oldName.toUtf8().toStdString(), newName.toUtf8().toStdString());
	rebuildFromScene();
}

void VJDeckWidget::onAddLayerClicked()
{
	OBSSource created = SwitcherBridge::CreateSwitcherLayer("VJ Layer");
	if (!created) {
		setStatus(QStringLiteral("Failed to create layer — ensure Source Switcher plugin is installed"));
		return;
	}

	const QString name = QString::fromUtf8(obs_source_get_name(created));
	rebuildFromScene();
	setStatus(QStringLiteral("Created layer \"%1\"").arg(name));
}

void VJDeckWidget::onAddColumnClicked()
{
	if (layoutState_.columnCount >= kMaxColumns) {
		setStatus(QStringLiteral("Maximum %1 columns reached").arg(kMaxColumns));
		return;
	}

	layoutState_.columnCount += 1;
	rebuildColumnHeaders();
	for (LayerRowWidget *row : rowWidgets_) {
		const std::string swName = row->switcherName();
		row->syncFromObs(layoutState_.rows[swName], layoutState_.columnCount);
	}
	updateMetaLabel();
	setStatus(QStringLiteral("Added Column %1").arg(layoutState_.columnCount));
}

void VJDeckWidget::onSyncClicked()
{
	rebuildFromScene();
	setStatus(QStringLiteral("Synced with active OBS scene"));
}

void VJDeckWidget::onColumnHeaderClicked(int colIndex)
{
	int triggered = 0;
	for (LayerRowWidget *row : rowWidgets_) {
		if (row->triggerColumn(colIndex)) {
			++triggered;
		}
	}
	setStatus(QStringLiteral("Column %1 triggered (%2 %3)")
			  .arg(colIndex + 1)
			  .arg(triggered)
			  .arg(triggered == 1 ? QStringLiteral("layer") : QStringLiteral("layers")));
}

void VJDeckWidget::onFilesDroppedOnRow(const QString &switcherName, int startCol, const QStringList &filePaths)
{
	if (shuttingDown_ || filePaths.isEmpty())
		return;

	const std::string swNameUtf8 = switcherName.toUtf8().toStdString();
	OBSSourceAutoRelease sw = obs_get_source_by_name(swNameUtf8.c_str());
	if (!sw)
		return;

	DeckRowLayout &rowLayout = layoutState_.rows[swNameUtf8];
	int addedCount = 0;

	for (int i = 0; i < filePaths.size(); ++i) {
		const int targetCol = startCol + i;
		if (targetCol >= kMaxColumns)
			break;

		const std::string pathUtf8 = filePaths[i].toUtf8().toStdString();
		OBSSource keepAlive;
		const std::string createdName = SwitcherBridge::AddDroppedFileToSwitcher(sw, pathUtf8, keepAlive);
		if (createdName.empty())
			continue;

		// If overwriting an existing slot, remove the previous clip from this switcher.
		auto existingIt = rowLayout.cells.find(targetCol);
		if (existingIt != rowLayout.cells.end() && !existingIt->second.empty() &&
		    existingIt->second != createdName) {
			SwitcherBridge::RemoveSourceFromSwitcher(sw, existingIt->second);
		}

		rowLayout.cells[targetCol] = createdName;
		if (targetCol + 1 > layoutState_.columnCount) {
			layoutState_.columnCount = std::min(targetCol + 1, kMaxColumns);
		}

		if (keepAlive) {
			pendingKeepAlive_.push_back(keepAlive);
			QTimer::singleShot(350, this, [this, keepAlive]() {
				if (shuttingDown_)
					return;
				auto it = std::find(pendingKeepAlive_.begin(), pendingKeepAlive_.end(), keepAlive);
				if (it != pendingKeepAlive_.end()) {
					pendingKeepAlive_.erase(it);
				}
			});
		}
		++addedCount;
	}

	if (addedCount > 0) {
		rebuildColumnHeaders();
		for (LayerRowWidget *row : rowWidgets_) {
			const std::string name = row->switcherName();
			row->syncFromObs(layoutState_.rows[name], layoutState_.columnCount);
		}
		updateMetaLabel();
		setStatus(QStringLiteral("[%1] Added %2 clip%3 at Col %4")
				  .arg(switcherName)
				  .arg(addedCount)
				  .arg(addedCount == 1 ? QString() : QStringLiteral("s"))
				  .arg(startCol + 1));
	}
}

void VJDeckWidget::onAddClipsOnRow(const QString &switcherName, int startCol)
{
	if (shuttingDown_)
		return;

	const QString filter = QString::fromStdString(MediaFileDialogFilter());
	const QStringList selected =
		QFileDialog::getOpenFileNames(this, QStringLiteral("Add Clip(s)"), lastBrowseDir_, filter);
	if (selected.isEmpty())
		return;

	lastBrowseDir_ = QFileInfo(selected.first()).absolutePath();

	QStringList supported;
	for (const QString &path : selected) {
		if (ClassifyFileExtension(path.toUtf8().toStdString()) != ClipMediaKind::Unknown) {
			supported.push_back(path);
		}
	}
	if (supported.isEmpty()) {
		setStatus(QStringLiteral("No supported video or image files selected"));
		return;
	}

	onFilesDroppedOnRow(switcherName, startCol, supported);
}

void VJDeckWidget::onReplaceClipOnRow(const QString &switcherName, int colIndex, const QString &currentClipName)
{
	if (shuttingDown_)
		return;

	const QString filter = QString::fromStdString(MediaFileDialogFilter());
	const QString selected =
		QFileDialog::getOpenFileName(this, QStringLiteral("Replace Clip"), lastBrowseDir_, filter);
	if (selected.isEmpty())
		return;

	lastBrowseDir_ = QFileInfo(selected).absolutePath();

	if (ClassifyFileExtension(selected.toUtf8().toStdString()) == ClipMediaKind::Unknown) {
		setStatus(QStringLiteral("Unsupported media file type"));
		return;
	}

	const std::string swNameUtf8 = switcherName.toUtf8().toStdString();
	const std::string oldClipUtf8 = currentClipName.toUtf8().toStdString();
	OBSSourceAutoRelease sw = obs_get_source_by_name(swNameUtf8.c_str());
	if (sw && SwitcherBridge::GetActiveSourceName(sw) == oldClipUtf8) {
		SwitcherBridge::ClearRow(sw);
	}
	if (thumbnailCache_) {
		thumbnailCache_->invalidateSource(currentClipName);
	}

	onFilesDroppedOnRow(switcherName, colIndex, QStringList{selected});

	auto rowIt = layoutState_.rows.find(swNameUtf8);
	if (rowIt != layoutState_.rows.end()) {
		auto cellIt = rowIt->second.cells.find(colIndex);
		if (cellIt != rowIt->second.cells.end()) {
			setStatus(QStringLiteral("[%1] Replaced \"%2\" with \"%3\"")
					  .arg(switcherName, currentClipName,
					       QString::fromUtf8(cellIt->second.c_str())));
		}
	}
}

void VJDeckWidget::onRemoveClipFromRow(const QString &switcherName, int colIndex, const QString &clipName)
{
	if (shuttingDown_)
		return;

	const std::string swNameUtf8 = switcherName.toUtf8().toStdString();
	const std::string clipUtf8 = clipName.toUtf8().toStdString();
	OBSSourceAutoRelease sw = obs_get_source_by_name(swNameUtf8.c_str());

	auto rowIt = layoutState_.rows.find(swNameUtf8);
	if (rowIt != layoutState_.rows.end()) {
		rowIt->second.cells.erase(colIndex);
	}

	if (sw) {
		if (SwitcherBridge::GetActiveSourceName(sw) == clipUtf8) {
			SwitcherBridge::ClearRow(sw);
		}
		SwitcherBridge::RemoveSourceFromSwitcher(sw, clipUtf8);
	}

	for (LayerRowWidget *row : rowWidgets_) {
		if (row->switcherName() == swNameUtf8) {
			row->syncFromObs(layoutState_.rows[swNameUtf8], layoutState_.columnCount);
			break;
		}
	}

	if (thumbnailCache_) {
		thumbnailCache_->invalidateSource(clipName);
	}

	setStatus(QStringLiteral("[%1] Removed \"%2\"").arg(switcherName, clipName));
}

void VJDeckWidget::onThumbnailReady(const QString &sourceName, const QPixmap &pixmap)
{
	if (shuttingDown_)
		return;
	for (LayerRowWidget *row : rowWidgets_) {
		row->applyThumbnail(sourceName, pixmap);
	}
}

void VJDeckWidget::saveToObsData(obs_data_t *saveData) const
{
	if (!saveData)
		return;

	OBSDataAutoRelease root = obs_data_create();
	obs_data_set_int(root, "version", 1);
	obs_data_set_int(root, "column_count", layoutState_.columnCount);

	OBSDataArrayAutoRelease rowsArr = obs_data_array_create();
	for (const auto &[switcherName, rowLayout] : layoutState_.rows) {
		if (rowLayout.cells.empty())
			continue;

		OBSDataAutoRelease rowObj = obs_data_create();
		obs_data_set_string(rowObj, "switcher", switcherName.c_str());

		OBSDataArrayAutoRelease slotsArr = obs_data_array_create();
		for (const auto &[col, sourceName] : rowLayout.cells) {
			OBSDataAutoRelease slotObj = obs_data_create();
			obs_data_set_int(slotObj, "col", col);
			obs_data_set_string(slotObj, "source", sourceName.c_str());
			obs_data_array_push_back(slotsArr, slotObj);
		}

		obs_data_set_array(rowObj, "slots", slotsArr);
		obs_data_array_push_back(rowsArr, rowObj);
	}

	obs_data_set_array(root, "rows", rowsArr);
	obs_data_set_obj(saveData, kSaveRootKey, root);
}

void VJDeckWidget::loadFromObsData(obs_data_t *saveData)
{
	layoutState_ = DeckLayoutState{};
	layoutState_.columnCount = kDefaultColumns;

	if (!saveData)
		return;

	OBSDataAutoRelease root = obs_data_get_obj(saveData, kSaveRootKey);
	if (!root)
		return;

	const int cols = static_cast<int>(obs_data_get_int(root, "column_count"));
	if (cols >= kMinColumns && cols <= kMaxColumns) {
		layoutState_.columnCount = cols;
	}

	OBSDataArrayAutoRelease rowsArr = obs_data_get_array(root, "rows");
	if (rowsArr) {
		const size_t rowCount = obs_data_array_count(rowsArr);
		for (size_t i = 0; i < rowCount; ++i) {
			OBSDataAutoRelease rowObj = obs_data_array_item(rowsArr, i);
			const char *swName = obs_data_get_string(rowObj, "switcher");
			if (!swName || !*swName)
				continue;

			DeckRowLayout rowLayout;
			OBSDataArrayAutoRelease slotsArr = obs_data_get_array(rowObj, "slots");
			if (slotsArr) {
				const size_t slotCount = obs_data_array_count(slotsArr);
				for (size_t j = 0; j < slotCount; ++j) {
					OBSDataAutoRelease slotObj = obs_data_array_item(slotsArr, j);
					const int col = static_cast<int>(obs_data_get_int(slotObj, "col"));
					const char *srcName = obs_data_get_string(slotObj, "source");
					if (col >= 0 && col < kMaxColumns && srcName && *srcName) {
						rowLayout.cells[col] = srcName;
					}
				}
			}
			layoutState_.rows[swName] = std::move(rowLayout);
		}
	}
}

} // namespace vjdeck
