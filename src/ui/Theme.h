#pragma once

#include <QString>

namespace Theme {

inline constexpr const char *kCanvasHex      = "#000000";
inline constexpr const char *kHeaderHex      = "#050608";
inline constexpr const char *kControlBgHex   = "#0B0E14";
inline constexpr const char *kHeaderLineHex  = "#8A94A3";
inline constexpr const char *kDottedLineHex  = "#525B68";
inline constexpr const char *kTextPrimaryHex = "#F4F7FB";
inline constexpr const char *kTextSecondary  = "#B8C2CF";
inline constexpr const char *kTextMutedHex   = "#8490A0";
inline constexpr const char *kAccentCyanHex  = "#00CCFF";
inline constexpr const char *kAccentGreenHex = "#00FF53";
inline constexpr const char *kAccentAmberHex = "#FFB800";
inline constexpr const char *kAccentRedHex   = "#FF3B30";

inline QString mainStylesheet() {
    return QStringLiteral(R"QSS(
* {
    font-family: "Segoe UI", "Noto Sans", "Inter", sans-serif;
    color: #E8EEF5;
    selection-background-color: #00CCFF;
    selection-color: #000000;
}

QMainWindow, QWidget#CentralRoot {
    background-color: #000000;
}

QFrame#TitleBar {
    background-color: #050608;
    border-bottom: 1px solid #1E242E;
}

QLabel#AppCaption {
    color: #DDE4EE;
    font-size: 13px;
    font-weight: 400;
    letter-spacing: 0.4px;
}

QFrame#ModuleNavBar {
    background-color: #000000;
    border-bottom: 1px solid #181D24;
}

QToolButton#ModuleNavBtn {
    background-color: transparent;
    border: none;
    border-radius: 0px;
    color: #96A1B0;
    font-size: 10px;
    padding: 3px 6px;
}

QToolButton#ModuleNavBtn:hover {
    background-color: #0D1117;
    color: #E8EEF5;
}

QToolButton#ModuleNavBtn:checked {
    background-color: transparent;
    color: #00CCFF;
    font-weight: 600;
}

QPushButton#ModeTabBtn {
    background-color: transparent;
    border: none;
    border-radius: 0px;
    color: #7D8897;
    font-size: 15px;
    font-weight: 400;
    padding: 6px 14px 10px 14px;
}

QPushButton#ModeTabBtn:hover {
    color: #C8D3E0;
}

QPushButton#ModeTabBtn:checked {
    color: #00CCFF;
    font-weight: 500;
    border-bottom: 2px solid #00CCFF;
}

QLabel#PageHeroTitle {
    color: #F4F7FB;
    font-size: 22px;
    font-weight: 300;
}

QLabel#PageSubLine {
    color: #8490A0;
    font-size: 11px;
    font-weight: 400;
}

QLabel#HeroMetricValue {
    color: #F4F7FB;
    font-size: 31px;
    font-weight: 300;
}

QLabel#HeroMetricUnit {
    color: #B8C2CF;
    font-size: 12px;
    font-weight: 400;
}

QLabel#HeroCyanSub {
    color: #00CCFF;
    font-size: 11px;
    font-weight: 400;
}

QLabel#CardTitle {
    color: #E8EEF5;
    font-size: 12px;
    font-weight: 500;
}

QLabel#MutedText {
    color: #8490A0;
    font-size: 11px;
}

QLabel#TelemetryReadout {
    color: #F4F7FB;
    font-size: 19px;
    font-weight: 300;
}

QScrollArea {
    border: none;
    background-color: #000000;
}

QScrollArea > QWidget > QWidget {
    background-color: #000000;
}

QPushButton#PrimaryButton {
    background-color: #041923;
    border: 1px solid #00CCFF;
    border-radius: 0px;
    padding: 6px 14px;
    color: #00CCFF;
    font-size: 12px;
    font-weight: 600;
}

QPushButton#PrimaryButton:hover {
    background-color: #092B3B;
    color: #FFFFFF;
}

QPushButton#PrimaryButton:pressed {
    background-color: #00CCFF;
    color: #000000;
}

QPushButton#PrimaryButton:disabled {
    background-color: #080A0D;
    border-color: #2A303A;
    color: #4D5663;
}

QPushButton#SecondaryButton {
    background-color: #06080B;
    border: 1px solid #3C4450;
    border-radius: 0px;
    padding: 5px 12px;
    color: #D2DCE8;
    font-size: 12px;
    font-weight: 400;
}

QPushButton#SecondaryButton:hover {
    border-color: #00CCFF;
    background-color: #0D141C;
    color: #FFFFFF;
}

QPushButton#SecondaryButton:checked {
    border: 1px solid #00CCFF;
    background-color: #041A24;
    color: #00CCFF;
    font-weight: 600;
}

QPushButton#SecondaryButton:disabled {
    background-color: #050608;
    border-color: #222730;
    color: #464E5B;
}

QPushButton#PresetChip {
    background-color: #05070A;
    border: 1px solid #4A5464;
    border-radius: 0px;
    padding: 6px 12px;
    color: #CFD8E3;
    font-size: 12px;
}

QPushButton#PresetChip:hover {
    border-color: #00CCFF;
    color: #FFFFFF;
}

QPushButton#PresetChip:checked {
    border: 1px solid #00CCFF;
    background-color: #031B26;
    color: #00CCFF;
    font-weight: 600;
}

QPushButton#ArrowPagerBtn {
    background-color: #000000;
    border: 1px solid #3A424E;
    border-radius: 0px;
    color: #B8C2CF;
    font-size: 13px;
    font-weight: 600;
    padding: 2px 8px;
}

QPushButton#ArrowPagerBtn:hover {
    border-color: #00CCFF;
    color: #00CCFF;
}

QCheckBox, QRadioButton {
    spacing: 8px;
    color: #DCE4EE;
    font-size: 12px;
    background-color: transparent;
}

QCheckBox:hover, QRadioButton:hover {
    color: #FFFFFF;
}

QCheckBox:disabled, QRadioButton:disabled {
    color: #515A68;
}

QCheckBox::indicator, QRadioButton::indicator {
    width: 16px;
    height: 16px;
    border: none;
    background-color: transparent;
    image: url(:/icons/cb_unchecked.svg);
}

QCheckBox::indicator:hover, QRadioButton::indicator:hover {
    image: url(:/icons/cb_unchecked.svg);
}

QCheckBox::indicator:checked, QRadioButton::indicator:checked {
    image: url(:/icons/cb_checked.svg);
}

QCheckBox::indicator:disabled, QRadioButton::indicator:disabled {
    image: url(:/icons/cb_unchecked.svg);
}

QComboBox, QLineEdit, QSpinBox {
    background-color: #07090D;
    border: 1px solid #485260;
    border-radius: 0px;
    padding: 5px 9px;
    color: #F4F7FB;
    font-size: 12px;
}

QComboBox:hover, QLineEdit:hover, QSpinBox:hover {
    border-color: #79879A;
}

QComboBox:focus, QLineEdit:focus, QSpinBox:focus {
    border-color: #00CCFF;
}

QComboBox::drop-down {
    border: none;
    width: 20px;
}

QComboBox QAbstractItemView {
    background-color: #07090D;
    border: 1px solid #00CCFF;
    selection-background-color: #042533;
    selection-color: #00CCFF;
}

QSlider::groove:horizontal {
    height: 6px;
    background: #1B2029;
    border: none;
    border-radius: 0px;
}

QSlider::sub-page:horizontal {
    background: #00CCFF;
    border-radius: 0px;
}

QSlider::handle:horizontal {
    width: 10px;
    height: 14px;
    margin: -4px 0px;
    background: #F4F7FB;
    border: 1px solid #00CCFF;
    border-radius: 0px;
}

QTableWidget, QTextEdit {
    background-color: #030406;
    border: 1px solid #39424E;
    border-radius: 0px;
    gridline-color: #1D222B;
    color: #DCE4EE;
    font-size: 12px;
}

QHeaderView::section {
    background-color: #0A0D12;
    color: #9AA6B5;
    padding: 6px 8px;
    border: none;
    border-bottom: 1px solid #8A94A3;
    border-right: 1px solid #1E242E;
    font-size: 11px;
    font-weight: 600;
}

QScrollBar:vertical {
    background: #000000;
    width: 8px;
}

QScrollBar::handle:vertical {
    background: #2C3440;
    border-radius: 0px;
    min-height: 24px;
}

QScrollBar::handle:vertical:hover {
    background: #00CCFF;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}

QTabWidget::pane {
    border: 1px solid #3C4552;
    background: #000000;
}

QTabBar::tab {
    background: #050608;
    border: 1px solid #2A313C;
    padding: 6px 14px;
    color: #8490A0;
}

QTabBar::tab:selected {
    border-color: #00CCFF;
    color: #00CCFF;
}
)QSS");
}

}  // namespace Theme

inline QString buildDarkThemeQss() {
    return Theme::mainStylesheet();
}
