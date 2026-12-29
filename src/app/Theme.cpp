// SPDX-License-Identifier: GPL-3.0-only
#include "app/Theme.h"
#include "app/IconProvider.h"
#include <QPushButton>
#include <QLabel>
#include <QIconEngine>
#include <QPainter>
#include <QApplication>
#include <QRegularExpression>
#include <QSettings>
#include <QWidget>
#include <QStyle>

namespace {
struct Style { const char *accent, *left, *right, *canvas, *side; int radius; };
constexpr Style presets[] = {
    {"#00768F","#132E55","#075A79","#F1F8FA","#E4F3F6",16},
    {"#D63746","#C8253B","#E34150","#FCF7F8","#F9EFF0",10},
    {"#087A61","#12463F","#156853","#F2F7F3","#E4EFE9",5},
    {"#7550B7","#302655","#613899","#F6F4FC","#ECE9F7",12}
};
Theme::Options active;
const Style &preset() { return presets[active.preset]; }
QColor mix(const QColor &a, const QColor &b, int percent)
{
    const auto part = [percent](int x,int y){return (x*(100-percent)+y*percent)/100;};
    return QColor(part(a.red(),b.red()),part(a.green(),b.green()),part(a.blue(),b.blue()));
}
QColor paper() { return active.dark ? mix("#171D2B",Theme::header(),14) : QColor("#FFFFFF"); }
QColor canvas() { return active.dark ? mix("#0B111E",Theme::header(),9) : QColor(preset().canvas); }
QColor text() { return active.dark ? "#EDF4FF" : "#16273E"; }
QColor accent() { return active.accent.isValid() ? active.accent : QColor(preset().accent); }
QColor action() {
    QColor c = accent();
    while (qGray(c.rgb()) > 119) c = c.darker(108);
    return c;
}

// 全局及局部样式共用语义颜色。保留未着色的样式源，可原位换肤，不重建列表或清空选择。
QString mapped(QString source)
{
    const bool hero = source.contains("QFrame#heroCard") || source.contains("QFrame#aboutHero");
    static const QRegularExpression hex("#[a-fA-F0-9]{6}(?![a-zA-Z0-9])");
    QString out;
    int last = 0;
    auto it = hex.globalMatch(source);
    while (it.hasNext()) {
        const auto m = it.next();
        const auto code = m.captured().toUpper();
        out += source.mid(last,m.capturedStart()-last);
        const auto before = source.left(m.capturedStart()).right(18);
        QColor mappedColor;
        if (code == "#FFFFFF" && before.endsWith("color: ")) mappedColor = Qt::white;
        else if (hero && code == "#EC4141") mappedColor = Theme::header();
        else if (code == "#EC4141" && before.endsWith("background: ")) mappedColor = action();
        else mappedColor = Theme::ink(QColor(code));
        out += mappedColor.name();
        last = m.capturedEnd();
    }
    out += source.mid(last);
    static const QRegularExpression radius(R"(border-radius:\s*(?:10|12|14|16|17|18|19)px)");
    out.replace(radius,"border-radius: "+QString::number(Theme::corners())+"px");
    return out.replace("%CANVAS%",canvas().name()).replace("%BUTTON%",action().name());
}
}

Theme::Options Theme::current() { return active; }
int Theme::corners() { return active.radius < 0 ? preset().radius : active.radius; }
QColor Theme::swatch(int i,bool top) { return top ? presets[qBound(0,i,3)].left : presets[qBound(0,i,3)].accent; }
QString Theme::presetName(int i)
{
    const QStringList names{QCoreApplication::translate("CloudClean","云净伙伴"),
        QCoreApplication::translate("CloudClean","云朵红"), QCoreApplication::translate("CloudClean","薄荷工作台"),
        QCoreApplication::translate("CloudClean","星夜紫")};
    return names.value(i);
}
QColor Theme::header(bool right)
{
    QColor c = active.header.isValid() ? active.header : QColor(right ? preset().right : preset().left);
    if (right && active.header.isValid()) c = mix(c,action(),36);
    while (qGray(c.rgb())>122) c = c.darker(108);
    return active.dark ? mix(c,"#0A1020",38) : c;
}
QColor Theme::primary()
{
    if (!active.dark) return action();
    QColor c = accent();
    while (qGray(c.rgb()) < 174) c = mix(c,Qt::white,18);
    return c;
}
QColor Theme::ink(const QColor &base)
{
    const auto hex = base.name().toUpper();
    if (hex=="#EC4141") return primary();
    if (hex=="#E0343C" || hex=="#84282D") return header();
    if (hex=="#F46A6E" || hex=="#B0262E") return header(true);
    if (hex=="#D7353D" || hex=="#C93038" || hex=="#AD343A") return action().darker(117);
    if (hex=="#F25555") return action().lighter(108);
    if (hex=="#F3B4B4") return mix(action(),paper(),active.dark?40:54);
    if (hex=="#F7F7F8") return active.dark ? mix(paper(),canvas(),54) : QColor(preset().side);
    if (hex=="#FFFFFF") return paper();
    if (hex.startsWith("#FF")) {
        const int ratio = base.green()<226 ? 30 : base.green()<237 ? 18 : base.green()<246 ? 11 : 5;
        return mix(paper(),primary(),ratio);
    }
    if (hex=="#2FA36B") return active.dark ? QColor("#68D5A6") : base;
    const int y = qGray(base.rgb());
    if (y < 56) return text();
    if (y < 112) return active.dark ? "#C5CFDF" : "#425268";
    if (y < 185) return active.dark ? "#9AAAC0" : "#61738A";
    if (y < 224) return active.dark ? "#52637C" : "#ABBBCC";
    if (y < 241) return active.dark ? "#334157" : "#DAE4EA";
    return mix(paper(),primary(),active.dark?9:5);
}
void Theme::set(QWidget *widget,const QString &source)
{
    widget->setProperty("themeSource",source);
    widget->setStyleSheet(mapped(source));
}
// 图标按绘制时的主题取色，保留原有树节点和选择状态。
namespace {
class ThemeIcon final : public QIconEngine {
    QString name;
    QColor base;
    int size;
public:
    ThemeIcon(const QString &n,int s,const QColor &c) : name(n),base(c),size(s) {}
    ThemeIcon *clone() const override { return new ThemeIcon(name,size,base); }
    QPixmap pixmap(const QSize &,QIcon::Mode mode,QIcon::State) override {
        return IconProvider::pixmap(name,size,Theme::ink(mode==QIcon::Disabled?QColor("#BFBFC3"):base));
    }
    void paint(QPainter *p,const QRect &rect,QIcon::Mode mode,QIcon::State state) override {
        p->drawPixmap(rect,pixmap(rect.size(),mode,state));
    }
};
}
QIcon Theme::icon(const QString &name,int size,const QColor &base)
{
    return QIcon(new ThemeIcon(name,size,base));
}

void Theme::labelIcon(QLabel *label,const QString &name,int size,const QColor &base)
{
    label->setProperty("themeGlyph",name);
    label->setProperty("themeSize",size);
    label->setProperty("themeTint",base);
    label->setPixmap(IconProvider::pixmap(name,size,ink(base)));
}
void Theme::apply(const Options &options)
{
    active=options;
    active.preset=qBound(0,active.preset,3);
    active.radius=qBound(-1,active.radius,16);
    QPalette pal = qApp->style()->standardPalette();
    pal.setColor(QPalette::Window,canvas());
    pal.setColor(QPalette::Base,paper());
    pal.setColor(QPalette::Button,paper());
    pal.setColor(QPalette::WindowText,text());
    pal.setColor(QPalette::ButtonText,text());
    pal.setColor(QPalette::Text,text());
    pal.setColor(QPalette::Highlight,action());
    pal.setColor(QPalette::HighlightedText,Qt::white);
    qApp->setPalette(pal);
    qApp->setStyleSheet(styleSheet());
    for (auto *w: QApplication::allWidgets()) {
        const auto source = w->property("themeSource");
        if (source.isValid()) w->setStyleSheet(mapped(source.toString()));
        if (auto *nav=qobject_cast<QPushButton *>(w); nav && nav->property("navIcon").isValid())
            nav->setIcon(IconProvider::dualIcon(nav->property("navIcon").toString(),18,color("#5A5A5F"),primary()));
        if (auto *label=qobject_cast<QLabel *>(w); label && label->property("themeGlyph").isValid())
            label->setPixmap(IconProvider::pixmap(label->property("themeGlyph").toString(),
                label->property("themeSize").toInt(),ink(label->property("themeTint").value<QColor>())));
        if (w->property("buddy").toBool()) w->setVisible(active.preset==0);
        w->update();
    }
}
void Theme::load(const QString &file)
{
    QSettings p(file,QSettings::IniFormat);
    Options opts;
    opts.preset=p.value("theme/preset",0).toInt();
    opts.dark=p.value("theme/dark",false).toBool();
    opts.accent=QColor(p.value("theme/accent").toString());
    opts.header=QColor(p.value("theme/header").toString());
    opts.radius=p.value("theme/radius",-1).toInt();
    apply(opts);
}
void Theme::save(const QString &file,const Options &o)
{
    QSettings p(file,QSettings::IniFormat);
    p.setValue("theme/preset",o.preset);
    p.setValue("theme/dark",o.dark);
    p.setValue("theme/accent",o.accent.isValid()?o.accent.name():QString());
    p.setValue("theme/header",o.header.isValid()?o.header.name():QString());
    p.setValue("theme/radius",o.radius);
    apply(o);
}


QString Theme::styleSheet()
{
    // 说明：界面中的主要按钮使用 objectName 约定：
    //   pillPrimary  主操作（红底白字药丸按钮）
    //   pillGhost    次要操作（白底灰边药丸按钮）
    //   linkButton   红色文字链接按钮
    //   navButton    左侧导航项（可选中）
    // 其余局部样式（标题字号、卡片边框等）由各页面在自身控件上设置，保持解耦。
    auto sheet = QStringLiteral(R"QSS(
* {
    font-family: "Microsoft YaHei UI", "Microsoft YaHei", "Segoe UI", sans-serif;
    font-size: 13px;
    color: %TEXT%;
    outline: none;
}
QMainWindow, QWidget#rootWindow {
    background: %CANVAS%;
}
QWidget#pageRoot {
    background: %CANVAS%;
}
QToolTip {
    background: %BUTTON%;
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
    background: %BUTTON%;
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
    background: #FFE4E4;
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
    background: %BUTTON%;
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
    sheet += QStringLiteral(R"QSS(
QDialog, QMenu { background: %CANVAS%; }
QComboBox, QSpinBox, QPlainTextEdit, QAbstractItemView, QTreeWidget, QListView, QTabWidget::pane {
    background: #FFFFFF; alternate-background-color: #FAFAFB;
    selection-background-color: #FFE4E4; selection-color: #1F1F1F;
}
QComboBox,QSpinBox { border:1px solid #DCDCDE; border-radius:6px; padding:3px 7px; }
QTabBar::tab {background: #F7F7F8; color:#55555A; padding:8px 16px;}
QTabBar::tab:selected { background:#FFE4E4; color:#EC4141; }
QTabWidget::pane {border:1px solid #EDEDEF;}
QPushButton#themeToggle { border:1px solid #E4E4E7; border-radius:9px; padding:6px 10px; background:#FFFFFF; color:#333333; }
QPushButton#themeToggle:hover { border-color:#EC4141; color:#EC4141; }
)QSS");
    return mapped(sheet);
}
