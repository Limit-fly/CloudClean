// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QString>

namespace Theme {
// 只包含可在工作线程编译的样式源。这里的颜色和页面颜色统一由 Theme 映射。
inline QString controlRules()
{
    return QStringLiteral(R"QSS(
QCheckBox {
    spacing:7px; padding:4px 6px; border:1px solid transparent; border-radius:7px;
    background:transparent; color:#1F1F1F;
}
QCheckBox:focus { border-color:#EC4141; background:#FFF8F8; }
QCheckBox:hover:enabled { background:#FFF1F1; }
QCheckBox:disabled { color:%MUTED%; background:#FAFAFB; }

/* 统一两轴的命中宽度。滑块两侧保留轨道，在明暗混合的插画上仍有清晰轮廓。 */
QScrollBar { background:#FAFAFB; border:none; border-radius:6px; margin:0; }
QScrollBar:vertical { width:12px; }
QScrollBar:horizontal { height:12px; }
QScrollBar::handle { background:%SCROLL%; border-radius:4px; }
QScrollBar::handle:vertical { min-height:30px; margin:2px; }
QScrollBar::handle:horizontal { min-width:30px; margin:2px; }
QScrollBar::handle:hover { background:#EC4141; }
QScrollBar::handle:pressed { background:#1F1F1F; }
QScrollBar::handle:disabled { background:#CECED1; }
QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; border:none; background:transparent; }
QScrollBar::add-page, QScrollBar::sub-page, QAbstractScrollArea::corner { background:transparent; }

/* 选区用成对的实色前景和底色，避免背景图透过文字或标题栏的白字选区。 */
QLabel, QLineEdit, QPlainTextEdit, QSpinBox {
    selection-background-color:%BUTTON%; selection-color:white;
}
QTabBar::tab {
    background:#F7F7F8; color:#444448; padding:8px 16px; margin-right:4px;
    border:1px solid #E4E4E7; border-top-left-radius:9px; border-top-right-radius:9px;
}
QTabBar::tab:hover:!selected { background:#FFF1F1; }
QTabBar::tab:selected { background:%BUTTON%; color:white; border-color:%BUTTON%; }
QTabWidget::pane { border:1px solid #E4E4E7; border-radius:10px; border-top-left-radius:0; }
QDialog { background:%CANVAS%; }
QDialog QTreeWidget, QDialog QPlainTextEdit {
    background:#FFFFFF; color:#1F1F1F; border:1px solid #E1E1E4; border-radius:10px;
}
QDialog QPlainTextEdit { padding:9px; }
QDialog QTreeWidget:focus, QDialog QPlainTextEdit:focus { border-color:#EC4141; }
QDialog QTreeWidget::item:selected { background:#FFE9E9; color:#1F1F1F; }
QDialog QTreeWidget::item:hover:!selected { background:#FFF1F1; }
QPushButton#dialogPrimary:pressed { background:#D7353D; }
QPushButton#dialogGhost:pressed { background:#FFE4E4; }
QPushButton#dialogGhost:focus, QPushButton#pillGhost:focus { border:1px solid #EC4141; }
QPushButton#dialogPrimary:focus, QPushButton#pillPrimary:focus { border:2px solid #FFD9D9; }
)QSS");
}
}
