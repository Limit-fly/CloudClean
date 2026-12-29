#include "app/Theme.h"

QString Theme::styleSheet()
{
    // 说明：界面中的主要按钮使用 objectName 约定：
    //   pillPrimary  主操作（红底白字药丸按钮）
    //   pillGhost    次要操作（白底灰边药丸按钮）
    //   linkButton   红色文字链接按钮
    //   navButton    左侧导航项（可选中）
    // 其余局部样式（标题字号、卡片边框等）由各页面在自身控件上设置，保持解耦。
    return QStringLiteral(R"QSS(
* {
    font-family: "Microsoft YaHei UI", "Microsoft YaHei", "Segoe UI", sans-serif;
    font-size: 13px;
    color: %TEXT%;
    outline: none;
}
QMainWindow, QWidget#rootWindow {
    background: %BG%;
}
QWidget#pageRoot {
    background: %BG%;
}
QToolTip {
    background: #2B2B2E;
    color: #FFFFFF;
    border: none;
    padding: 6px 9px;
    font-size: 12px;
}
QScrollArea {
    border: none;
    background: transparent;
}
QScrollArea > QWidget > QWidget {
    background: transparent;
}
QScrollBar:vertical {
    width: 8px;
    background: transparent;
    margin: 2px 0 2px 0;
}
QScrollBar::handle:vertical {
    background: #DCDCDE;
    border-radius: 4px;
    min-height: 36px;
}
QScrollBar::handle:vertical:hover {
    background: #C2C2C6;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
}
QScrollBar:horizontal {
    height: 8px;
    background: transparent;
}
QScrollBar::handle:horizontal {
    background: #DCDCDE;
    border-radius: 4px;
    min-width: 36px;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}

/* ---------- 药丸按钮 ---------- */
QPushButton#pillPrimary {
    background: %PRIMARY%;
    color: #FFFFFF;
    border: none;
    border-radius: 19px;
    padding: 0 24px;
    min-height: 38px;
    max-height: 38px;
    font-size: 14px;
    font-weight: 600;
}
QPushButton#pillPrimary:hover {
    background: %PRIMARY_HOVER%;
}
QPushButton#pillPrimary:pressed {
    background: %PRIMARY_DARK%;
}
QPushButton#pillPrimary:disabled {
    background: #F3B4B4;
    color: #FFFFFF;
}

QPushButton#pillGhost {
    background: #FFFFFF;
    color: %TEXT_REGULAR%;
    border: 1px solid #E1E1E4;
    border-radius: 19px;
    padding: 0 20px;
    min-height: 36px;
    max-height: 36px;
    font-size: 13px;
}
QPushButton#pillGhost:hover {
    color: %PRIMARY%;
    border-color: %PRIMARY%;
    background: #FFF8F8;
}
QPushButton#pillGhost:pressed {
    background: %PRIMARY_SOFT%;
}
QPushButton#pillGhost:disabled {
    color: #BFBFC3;
    border-color: #EDEDEF;
    background: #FAFAFB;
}

QPushButton#pillSoft {
    background: %PRIMARY_SOFT%;
    color: %PRIMARY%;
    border: none;
    border-radius: 17px;
    padding: 0 18px;
    min-height: 34px;
    max-height: 34px;
    font-size: 13px;
    font-weight: 600;
}
QPushButton#pillSoft:hover {
    background: #FFE4E4;
}

QPushButton#linkButton {
    background: transparent;
    border: none;
    color: %PRIMARY%;
    padding: 2px 4px;
    font-size: 13px;
}
QPushButton#linkButton:hover {
    color: %PRIMARY_DARK%;
    text-decoration: underline;
}
QPushButton#linkButton:disabled {
    color: #C6C6CA;
    text-decoration: none;
}

QPushButton#mutedLink {
    background: transparent;
    border: none;
    color: %TEXT_SECONDARY%;
    padding: 2px 4px;
    font-size: 13px;
}
QPushButton#mutedLink:hover {
    color: %PRIMARY%;
}
QPushButton#mutedLink:disabled {
    color: #C6C6CA;
}

/* ---------- 左侧导航 ---------- */
QPushButton[navButton="true"] {
    text-align: left;
    background: transparent;
    border: none;
    border-radius: 10px;
    padding: 0 10px 0 12px;
    min-height: 42px;
    max-height: 42px;
    color: #3A3A3D;
    font-size: 14px;
}
QPushButton[navButton="true"]:hover {
    background: #EFEFF1;
}
QPushButton[navButton="true"]:checked {
    background: #ECECEF;
    color: %PRIMARY%;
    font-weight: 700;
}

/* ---------- 顶部搜索框（红底上的半透明白） ---------- */
QLineEdit#searchEdit {
    background: rgba(255, 255, 255, 0.20);
    border: 1px solid rgba(255, 255, 255, 0.26);
    border-radius: 17px;
    padding-left: 34px;
    padding-right: 6px;
    color: #FFFFFF;
    font-size: 13px;
    selection-background-color: rgba(255, 255, 255, 0.45);
    selection-color: #FFFFFF;
}
QLineEdit#searchEdit:focus {
    background: rgba(255, 255, 255, 0.28);
    border: 1px solid rgba(255, 255, 255, 0.65);
}

/* ---------- 硬件子标签 ---------- */
QTabBar#hwTabs {
    background: transparent;
    qproperty-drawBase: 0;
}
QTabBar#hwTabs::tab {
    background: transparent;
    color: #66666A;
    border: none;
    border-bottom: 3px solid transparent;
    padding: 9px 12px 10px 12px;
    margin-right: 6px;
    font-size: 14px;
}
QTabBar#hwTabs::tab:hover:!selected {
    color: #1F1F1F;
}
QTabBar#hwTabs::tab:selected {
    color: %PRIMARY%;
    font-weight: 700;
    border-bottom: 3px solid %PRIMARY%;
}

/* ---------- 清理/注册表树 ---------- */
QTreeWidget#cleanTree, QTreeWidget#registryTree {
    background: transparent;
    border: none;
    show-decoration-selected: 0;
}
QTreeWidget#cleanTree::item, QTreeWidget#registryTree::item {
    border: none;
}
QHeaderView::section {
    background: #FAFAFB;
    color: #8A8A8E;
    border: none;
    border-bottom: 1px solid %SEPARATOR%;
    padding: 0 16px;
    height: 38px;
    font-size: 12px;
    font-weight: 600;
}
QHeaderView::section:first {
    padding-left: 14px;
}

/* ---------- 对话框 ---------- */
QPushButton#dialogPrimary {
    background: %PRIMARY%;
    color: #FFFFFF;
    border: none;
    border-radius: 18px;
    padding: 0 26px;
    min-height: 36px;
    max-height: 36px;
    font-size: 14px;
    font-weight: 600;
}
QPushButton#dialogPrimary:hover {
    background: %PRIMARY_HOVER%;
}
QPushButton#dialogGhost {
    background: #F3F3F5;
    color: #444448;
    border: none;
    border-radius: 18px;
    padding: 0 24px;
    min-height: 36px;
    max-height: 36px;
    font-size: 14px;
}
QPushButton#dialogGhost:hover {
    background: #E9E9EC;
}
)QSS")
        .replace(QStringLiteral("%TEXT%"), QString::fromLatin1(kText))
        .replace(QStringLiteral("%TEXT_REGULAR%"), QString::fromLatin1(kTextRegular))
        .replace(QStringLiteral("%TEXT_SECONDARY%"), QString::fromLatin1(kTextSecondary))
        .replace(QStringLiteral("%BG%"), QString::fromLatin1(kBackground))
        .replace(QStringLiteral("%PRIMARY%"), QString::fromLatin1(kPrimary))
        .replace(QStringLiteral("%PRIMARY_HOVER%"), QString::fromLatin1(kPrimaryHover))
        .replace(QStringLiteral("%PRIMARY_DARK%"), QString::fromLatin1(kPrimaryDark))
        .replace(QStringLiteral("%PRIMARY_SOFT%"), QString::fromLatin1(kPrimarySoft))
        .replace(QStringLiteral("%SEPARATOR%"), QString::fromLatin1(kSeparator));
}
