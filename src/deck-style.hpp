#pragma once

namespace vjdeck {

inline constexpr const char *kDeckStylesheet = R"(
QWidget#VJDeckRoot {
    background-color: #0f1013;
    color: #e4e7ee;
    font-size: 11px;
}

QFrame#VJDeckHeader {
    background-color: #15171c;
    border-bottom: 1px solid #262a34;
}

QFrame#VJDeckFooter {
    background-color: #15171c;
    border-top: 1px solid #262a34;
}

QLabel#VJDeckDot {
    background-color: #22c55e;
    border-radius: 3px;
    min-width: 7px;
    max-width: 7px;
    min-height: 7px;
    max-height: 7px;
}

QLabel#VJDeckTitle {
    color: #e4e7ee;
    font-weight: 600;
    font-size: 11px;
    letter-spacing: 1px;
}

QLabel#VJDeckMeta {
    color: #646c7e;
    font-size: 10px;
}

QLabel#VJDeckStatus {
    color: #8b93a5;
    font-size: 10px;
}

QLabel#VJDeckHint {
    color: #525969;
    font-size: 10px;
}

QLabel#VJDeckEmptyState {
    color: #6f778a;
    background-color: #15171c;
    border: 1px dashed #2a2f3b;
    border-radius: 4px;
    padding: 20px;
    font-size: 11px;
}

QPushButton#VJDeckActionBtn {
    background-color: #20242d;
    border: 1px solid #2d323e;
    border-radius: 4px;
    color: #a6aebf;
    padding: 3px 9px;
    font-size: 11px;
}

QPushButton#VJDeckActionBtn:hover {
    background-color: #2a2f3b;
    color: #e4e7ee;
    border-color: #3d4454;
}

QPushButton#VJDeckActionBtn:pressed {
    background-color: #181b22;
}

QScrollArea#VJDeckScroll {
    background-color: #0f1013;
    border: none;
}

QWidget#VJDeckScrollContent {
    background-color: #0f1013;
}

QLabel#VJColSpacer {
    color: #525969;
    font-size: 10px;
    font-weight: 600;
    letter-spacing: 0.6px;
}

QPushButton#VJColHeaderBtn {
    background-color: #17191f;
    border: 1px solid #262a34;
    border-radius: 3px;
    color: #6b7385;
    font-size: 10px;
    font-weight: 600;
    padding: 0px;
}

QPushButton#VJColHeaderBtn:hover {
    background-color: #232732;
    color: #e4e7ee;
    border-color: #3e4556;
}

QPushButton#VJColHeaderBtn:pressed {
    background-color: rgba(34, 197, 94, 0.16);
    border-color: #22c55e;
    color: #22c55e;
}

QFrame#VJLayerRow {
    background-color: #181a20;
    border: 1px solid #262a34;
    border-radius: 4px;
}

QFrame#VJRowControlPanel {
    background-color: #1c1f26;
    border: 1px solid #262a34;
    border-radius: 3px;
}

QLabel#VJRowName {
    color: #e4e7ee;
    font-size: 11px;
    font-weight: 600;
}

QPushButton#VJEjectBtn {
    background-color: #16181e;
    border: 1px solid #2d323e;
    border-radius: 3px;
    color: #8b93a5;
    font-size: 12px;
    font-weight: 600;
    padding: 0px;
}

QPushButton#VJEjectBtn:hover {
    border-color: #ef4444;
    color: #ef4444;
    background-color: rgba(239, 68, 68, 0.14);
}

QLabel#VJSliderLabel {
    color: #5c6475;
    font-size: 10px;
    font-weight: 600;
}

QLabel#VJSliderValue {
    color: #9ba3b5;
    font-size: 10px;
}

QLabel#VJSliderValue[muted="true"] {
    color: #ef4444;
    font-weight: 600;
}

QPushButton#VJMuteBtn {
    background-color: #16181e;
    border: 1px solid #2d323e;
    border-radius: 3px;
    color: #6b7385;
    font-size: 9px;
    font-weight: 700;
    padding: 0px;
}

QPushButton#VJMuteBtn:hover {
    border-color: #464e62;
    color: #e4e7ee;
}

QPushButton#VJMuteBtn:checked {
    background-color: rgba(239, 68, 68, 0.22);
    border-color: #ef4444;
    color: #ef4444;
}

QSlider#VJOpacitySlider::groove:horizontal,
QSlider#VJTransitionSlider::groove:horizontal,
QSlider#VJVolumeSlider::groove:horizontal {
    height: 4px;
    background: #101216;
    border-radius: 2px;
}

QSlider#VJOpacitySlider::sub-page:horizontal {
    background: #5b6375;
    border-radius: 2px;
}

QSlider#VJOpacitySlider::handle:horizontal {
    background: #e4e7ee;
    border: 1px solid #0f1013;
    width: 10px;
    height: 12px;
    margin: -4px 0;
    border-radius: 2px;
}

QSlider#VJTransitionSlider::sub-page:horizontal {
    background: #256f91;
    border-radius: 2px;
}

QSlider#VJTransitionSlider::handle:horizontal {
    background: #38bdf8;
    border: 1px solid #0f1013;
    width: 10px;
    height: 12px;
    margin: -4px 0;
    border-radius: 2px;
}

QSlider#VJVolumeSlider::sub-page:horizontal {
    background: #8a5b14;
    border-radius: 2px;
}

QSlider#VJVolumeSlider::handle:horizontal {
    background: #f59e0b;
    border: 1px solid #0f1013;
    width: 10px;
    height: 12px;
    margin: -4px 0;
    border-radius: 2px;
}

QSlider#VJVolumeSlider[muted="true"]::sub-page:horizontal {
    background: #3b2628;
}

QSlider#VJVolumeSlider[muted="true"]::handle:horizontal {
    background: #7f4448;
}

QFrame#VJClipCell[cellState="empty"] {
    background-color: #13151a;
    border: 1px dashed #232732;
    border-radius: 3px;
}

QFrame#VJClipCell[cellState="empty"]:hover {
    background-color: #171a21;
    border: 1px dashed #3d4456;
}

QFrame#VJClipCell[cellState="loaded"] {
    background-color: #222630;
    border: 1px solid #2d323e;
    border-radius: 3px;
}

QFrame#VJClipCell[cellState="loaded"]:hover {
    background-color: #2a2f3b;
    border: 1px solid #464e62;
}

QFrame#VJClipCell[cellState="active"] {
    background-color: #1c2824;
    border: 1px solid #22c55e;
    border-radius: 3px;
}

QFrame#VJClipCell[dragOver="true"] {
    background-color: #152533;
    border: 1px dashed #38bdf8;
    border-radius: 3px;
}

QLabel#VJCellPlus {
    color: #323846;
    font-size: 16px;
}

QLabel#VJCellBadge {
    background-color: rgba(15, 16, 19, 0.80);
    color: #b4bccd;
    border-radius: 2px;
    padding: 1px 4px;
    font-size: 9px;
    font-weight: 600;
}

QLabel#VJCellBadge[active="true"] {
    background-color: rgba(16, 36, 24, 0.88);
    color: #22c55e;
}

QLabel#VJCellDot {
    background-color: transparent;
    border-radius: 3px;
    min-width: 6px;
    max-width: 6px;
    min-height: 6px;
    max-height: 6px;
}

QLabel#VJCellDot[active="true"] {
    background-color: #22c55e;
}

QFrame#VJCellFooter {
    background-color: #1c1f27;
    border-top: 1px solid #262a34;
}

QFrame#VJCellFooter[active="true"] {
    background-color: #192921;
    border-top: 1px solid rgba(34, 197, 94, 0.45);
}

QLabel#VJCellName {
    color: #e4e7ee;
    font-size: 11px;
    background-color: transparent;
}

QFrame#VJCellAccentBar {
    background-color: transparent;
    min-height: 2px;
    max-height: 2px;
}

QFrame#VJCellAccentBar[active="true"] {
    background-color: #22c55e;
}

QScrollBar:horizontal, QScrollBar:vertical {
    background: #111318;
    width: 8px;
    height: 8px;
    border: none;
}

QScrollBar::handle:horizontal, QScrollBar::handle:vertical {
    background: #2b303c;
    border-radius: 4px;
    min-width: 24px;
    min-height: 24px;
}

QScrollBar::handle:horizontal:hover, QScrollBar::handle:vertical:hover {
    background: #3e4556;
}

QScrollBar::add-line, QScrollBar::sub-line {
    width: 0px;
    height: 0px;
}
)";

} // namespace vjdeck
