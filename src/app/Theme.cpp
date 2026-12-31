// SPDX-License-Identifier: GPL-3.0-only
#include "app/Theme.h"
#include "app/ControlRules.h"
#include <cmath>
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
#include "app/WorkPools.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QScopedValueRollback>
#include <QTimer>
#include <QToolTip>

namespace {
struct Style { const char *accent, *left, *right, *canvas, *side; int radius; };
constexpr Style presets[] = {
    {"#106EB0","#253977","#007D9A","#F3F9FF","#EBF5FF",16},
    {"#D63746","#C8253B","#E34150","#FCF7F8","#F9EFF0",10},
    {"#087A61","#12463F","#156853","#F2F7F3","#E4EFE9",5},
    {"#7550B7","#302655","#613899","#F6F4FC","#ECE9F7",12},
    // 动态预设按题材成对排列，与资源编号保持一致。
    {"#0079A2","#123E76","#008699","#F1FAFC","#DFF3FB",14},
    {"#BD4B25","#6D283F","#B75227","#FFF9F1","#FFEBDC",13},
    {"#AD3B65","#55274B","#AD4861","#FFF8FA","#FCE9EF",15},
    {"#515BC0","#15183A","#364D88","#F5F6FC","#E7EBFA",9},
    {"#087780","#0A1C32","#105364","#F2F8F9","#DCECF1",6},
    {"#A2551E","#40232B","#985426","#FBF6EF","#F6E8D6",5},
    {"#237460","#183D45","#397664","#F5FAF6","#E2F0EB",13},
    {"#704CAA","#231B4B","#52458E","#FAF7FD","#F0E9FC",16},
    // 分层插画沿用原有编号之后的独立配色。
    {"#B14239","#602136","#BA5329","#FCF6F3","#EBF1F8",13},
    {"#24677D","#163546","#557F88","#F6FAFC","#EBF1F8",13},
    {"#316597","#152E50","#406690","#F5F9FE","#EBF1F8",13},
    {"#97572D","#24233F","#825131","#FAF6F0","#EBF1F8",13},
    {"#0971AB","#164A7F","#16859B","#F0FAFF","#EBF1F8",13},
    {"#3559A1","#1D3555","#36638E","#F5F8FD","#EBF1F8",13},
    {"#9D414A","#472D36","#915040","#FBF5F0","#EBF1F8",13},
    {"#965B19","#513823","#946121","#FFF9EB","#EBF1F8",13},
    {"#A62E54","#291C42","#7A2C5F","#F9F6FE","#EBF1F8",13},
    {"#077B8D","#1E457B","#007E8C","#F1FCFC","#EBF1F8",13},
    {"#1C5CCC","#112A70","#1678C6","#F2F9FF","#EBF1F8",13}
};
static_assert(sizeof(presets)/sizeof(Style)==Theme::presetCount);
// 映射颜色时只访问本线程的选项。applied、版本号和所有控件只在 GUI 线程访问。
thread_local Theme::Options active;
Theme::Options applied;
QString currentSheet;
QColor appliedCanvas;
quint64 revision=0;
QString buildSheet();
bool initialized = false;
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
// 按线性 sRGB 亮度约束前景和底色。单纯的灰度阈值会放过饱和的亮绿、红色。
double lightness(const QColor &color)
{
    const auto linear=[](double v) {
        return v<=.04045 ? v/12.92 : std::pow((v+.055)/1.055,2.4);
    };
    return .2126*linear(color.redF())+.7152*linear(color.greenF())+.0722*linear(color.blueF());
}
QColor darken(QColor c,double limit)
{
    while (lightness(c)>limit) c=c.darker(106);
    return c;
}
struct AccentColors { QColor source,button,day,night; };
const AccentColors &colors()
{
    // 编译样式与列表绘制使用不同线程。每次更改强调色只计算一次对比度。
    thread_local AccentColors cached;
    const auto c=accent();
    if (cached.source!=c) {
        cached={c,darken(c,.16),darken(c,.115),c};
        while (lightness(cached.night)<.52) cached.night=mix(cached.night,Qt::white,14);
    }
    return cached;
}
QColor action() { return colors().button; }
QColor muted() { return active.dark ? QColor("#9CAEC6") : QColor("#566A82"); }

// 全局及局部样式共用语义颜色。保留未着色的样式源，可原位换肤，不重建列表或清空选择。
QString mapped(QString source)
{
    // 透明度仅作用于承载内容的卡片。菜单、输入框和更新对话框保持实色。
    const bool surface=source.contains("%SURFACE%");
    if (Theme::dynamic()) {
        const int alpha=active.scene.alpha();
        const QString rgb=active.dark ? "13,24,42," : "255,255,255,";
        if (surface) source.replace("%SURFACE%","rgba("+rgb+QString::number(alpha)+")");
        if ((source.startsWith("QFrame#") && !source.startsWith("QFrame#dialogCard"))
            || source.startsWith("QTreeWidget{"))
            source.replace("background: #FFFFFF;", "background: rgba("+rgb+QString::number(alpha)+");");
        if (source.startsWith("QFrame#summaryCard")) {
            static const QRegularExpression summary("background: qlineargradient[^;]+;");
            const auto edge=QString::number(160+alpha*95/255);
            const auto center=QString::number(qMax(15,255-8*active.scene.card));
            source.replace(summary,QString("background: qlineargradient(x1:0,y1:0,x2:1,y2:0,"
                "stop:0 rgba(%1%2),stop:0.39 rgba(%1%2),stop:0.55 rgba(%1%3),"
                "stop:0.74 rgba(%1%2),stop:1 rgba(%1%2));").arg(rgb,edge,center));
        }
    }
    if (surface) source.replace("%SURFACE%","transparent");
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
    return out.replace("%CANVAS%",canvas().name()).replace("%BUTTON%",action().name())
        .replace("%MUTED%",muted().name()).replace("%ACCENT%",Theme::primary().name())
        .replace("%SCROLL%",mix(muted(),Theme::primary(),32).name());
}
}

QColor Theme::background() { return appliedCanvas; }
Theme::Options Theme::current() { return active; }
int Theme::corners() { return active.radius < 0 ? preset().radius : active.radius; }
QColor Theme::swatch(int i,bool top) { return top ? presets[qBound(0,i,presetCount-1)].left : presets[qBound(0,i,presetCount-1)].accent; }
QString Theme::presetName(int i)
{
    const QStringList names{QCoreApplication::translate("CloudClean","云净伙伴"),
        QCoreApplication::translate("CloudClean","云朵红"), QCoreApplication::translate("CloudClean","薄荷工作台"),
        QCoreApplication::translate("CloudClean","星夜紫"),
        QCoreApplication::translate("CloudClean","晴海扬帆"), QCoreApplication::translate("CloudClean","落日灯塔"),
        QCoreApplication::translate("CloudClean","樱风忍里"), QCoreApplication::translate("CloudClean","月下疾影"),
        QCoreApplication::translate("CloudClean","悬城信标"), QCoreApplication::translate("CloudClean","赤沙车队"),
        QCoreApplication::translate("CloudClean","青岚洞府"), QCoreApplication::translate("CloudClean","月照莲池"),
        QCoreApplication::translate("CloudClean","焰光集结"),
        QCoreApplication::translate("CloudClean","云海流岚"),
        QCoreApplication::translate("CloudClean","霜华回澜"),
        QCoreApplication::translate("CloudClean","月下金叶"),
        QCoreApplication::translate("CloudClean","晴空金羽"),
        QCoreApplication::translate("CloudClean","木叶晴风"),
        QCoreApplication::translate("CloudClean","暮色微尘"),
        QCoreApplication::translate("CloudClean","晨光浮影"),
        QCoreApplication::translate("CloudClean","绯衣星河"),
        QCoreApplication::translate("CloudClean","乘风启航"),
        QCoreApplication::translate("CloudClean","逐浪晴空")};
    return names.value(i);
}
QString Theme::series(int i)
{
    if (Artwork::layered(i)) {
        if (i==Artwork::Team || i==Artwork::Sun || i==Artwork::Village)
            return QCoreApplication::translate("CloudClean","火影忍者");
        if (i<=Artwork::Moon) return QCoreApplication::translate("CloudClean","凡人修仙传");
        if (i<=Artwork::Dawn) return QCoreApplication::translate("CloudClean","灵笼");
        if (i==Artwork::Bond) return QCoreApplication::translate("CloudClean","犬夜叉");
        return QCoreApplication::translate("CloudClean","海贼王");
    }
    const QStringList names{QCoreApplication::translate("CloudClean","海上冒险"),
        QCoreApplication::translate("CloudClean","忍者物语"), QCoreApplication::translate("CloudClean","废土科幻"),
        QCoreApplication::translate("CloudClean","山海修仙")};
    return i < traditionalCount ? QString() : names.value((i-traditionalCount)/2);
}
QColor Theme::header(bool right)
{
    QColor c = active.header.isValid() ? active.header : QColor(right ? preset().right : preset().left);
    if (right && active.header.isValid()) c = mix(c,action(),36);
    c=darken(c,.145);
    return active.dark ? mix(c,"#0A1020",38) : c;
}
QColor Theme::primary()
{
    return active.dark ? colors().night : colors().day;
}
QColor Theme::ink(const QColor &base)
{
    const auto hex = base.name().toUpper();
    if (hex=="#EC4141") return primary();
    if (hex=="#E0343C" || hex=="#84282D") return header();
    if (hex=="#F46A6E" || hex=="#B0262E") return header(true);
    if (hex=="#D7353D" || hex=="#C93038" || hex=="#AD343A") return action().darker(117);
    if (hex=="#F25555") return action().darker(108);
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
    if (dynamic() && y < 185) return active.dark ? "#F1F5FF" : "#1C2C42";
    if (y < 112) return active.dark ? "#C5CFDF" : "#425268";
    if (y < 185) return muted();
    if (y < 224) return active.dark ? "#52637C" : "#ABBBCC";
    if (y < 241) return active.dark ? "#334157" : "#DAE4EA";
    return mix(paper(),primary(),active.dark?9:5);
}
void Theme::set(QWidget *widget,const QString &source)
{
    widget->setProperty("themeSource",source);
    widget->setProperty("themeCard",source.contains("%SURFACE%") || source.startsWith("QFrame#summaryCard")
        || ((source.startsWith("QFrame#") || source.startsWith("QTreeWidget{"))
            && source.contains("background: #FFFFFF;")));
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
namespace {
bool sameStyle(const Theme::Options &a, const Theme::Options &b)
{
    return a.dark==b.dark && a.preset==b.preset && a.radius==b.radius
        && a.accent==b.accent && a.header==b.header;
}

void updateCanvas(QWidget *w)
{
    w->setProperty("sceneState",active.preset*2+int(active.dark));
    w->setProperty("sceneMotion",active.motion);
    w->setProperty("scenePicture",active.scene.picture.cacheKey());
    w->setProperty("sceneLimit",active.scene.limit);
    w->update();
}

void refreshStyle(QWidget *w)
{
    const auto source=w->property("themeSource");
    if (!source.isValid()) return;
    const auto sheet=mapped(source.toString());
    if (sheet!=w->styleSheet()) w->setStyleSheet(sheet);
}

using namespace Theme;
void refreshScope(QWidget *scope)
{
    if (scope->property("themeRevision").toULongLong()==revision) return;
    scope->setProperty("themeRevision",revision);
    if (scope->styleSheet()!=currentSheet) scope->setStyleSheet(currentSheet);
    for (auto *w:scope->findChildren<QWidget *>()) {
        refreshStyle(w);
        if (auto *nav=qobject_cast<QPushButton *>(w); nav && nav->property("navIcon").isValid())
            nav->setIcon(IconProvider::dualIcon(nav->property("navIcon").toString(),18,color("#5A5A5F"),active.preset==0 ? QColor(Qt::white) : primary()));
        if (auto *label=qobject_cast<QLabel *>(w); label && label->property("themeGlyph").isValid())
            label->setPixmap(IconProvider::pixmap(label->property("themeGlyph").toString(),
                label->property("themeSize").toInt(),ink(label->property("themeTint").value<QColor>())));
        if (w->property("themeGap").toBool()) w->setVisible(active.preset!=0);
        if (w->objectName()=="summaryCard" && w->property("illustrated").toBool())
            w->setFixedHeight(dynamic() ? 100 : (active.preset==0 ? 102 : 86));
    }
    scope->update();
}

class ScopeFilter final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *object,QEvent *event) override
    {
        if (event->type()==QEvent::Show) refreshScope(static_cast<QWidget *>(object));
        return false;
    }
};

void normalize(Theme::Options options)
{
    options.scene.normalize();
    options.preset=qBound(0,options.preset,Theme::presetCount-1);
    options.radius=qBound(-1,options.radius,16);
    active=options;
}
}

void Theme::attach(QWidget *scope)
{
    scope->setProperty("themeScope",true);
    scope->setProperty("themeRevision",revision);
    scope->setStyleSheet(currentSheet.isEmpty() ? buildSheet() : currentSheet);
    scope->installEventFilter(new ScopeFilter(scope));
}

QString Theme::compile(const Options &options)
{
    QScopedValueRollback<Options> snapshot(active,options);
    return buildSheet();
}

// 预览只更新设置窗口和主窗口的背景图层。保留主窗口原配色，避免预览一次就
// 重设整个 QApplication 的样式，触发所有隐藏页面的字体、布局和图标重算。
void Theme::preview(QWidget *picker,const Options &options)
{
    const auto previous=active;
    normalize(options);
    const bool colors=!sameStyle(active,previous);
    if (colors && picker) {
        // 合并一帧内的连续点击。销毁窗口会自动断开回调，旧结果不能覆盖新预设。
        const auto serial=picker->property("previewSerial").toULongLong()+1;
        picker->setProperty("previewSerial",serial);
        QTimer::singleShot(12,picker,[picker,serial,draft=active] {
            if (picker->property("previewSerial").toULongLong()!=serial || !picker->isVisible()) return;
            auto *job=new QFutureWatcher<QString>(picker);
            QObject::connect(job,&QFutureWatcherBase::finished,picker,[picker,serial,job] {
                job->deleteLater();
                if (picker->property("previewSerial").toULongLong()!=serial || !picker->isVisible()) return;
                const auto sheet=job->result();
                // 深浅互换时，自绘列表和标题衬底也必须与控件同步。仅在跨模式
                // 且异步样式已就绪时应用整套配色；普通点选仍只刷新画布。
                if (active.dark!=applied.dark) {
                    Theme::apply(active,sheet);
                    return;
                }
                if (picker->styleSheet()!=sheet) picker->setStyleSheet(sheet);
                for (auto *w:picker->findChildren<QWidget *>()) refreshStyle(w);
            });
            job->setFuture(QtConcurrent::run(WorkPools::themes(),Theme::compile,draft));
        });
    }
    if (!colors && active.motion==previous.motion && active.scene.card==previous.scene.card
        && active.scene.picture.cacheKey()==previous.scene.picture.cacheKey()
        && active.scene.limit==previous.scene.limit && active.scene.background==previous.scene.background
        && active.scene.speed==previous.scene.speed) return;
    for (auto *w:QApplication::allWidgets()) {
        if (w->property("themeCanvas").toBool()) updateCanvas(w);
        if (w->property("themeCard").toBool() && (w->isVisible() || w->objectName()=="treeCard")
            && (active.scene.card!=previous.scene.card ||
                (previous.preset>=traditionalCount)!=dynamic())) {
            // 预览时只改变主窗口卡片的透明度，保留与已应用文字匹配的深浅模式。
            const auto draft=active;
            active=applied;
            active.preset=draft.preset;
            active.scene.card=draft.scene.card;
            const auto sheet=mapped(w->property("themeSource").toString());
            active=draft;
            if (sheet!=w->styleSheet()) w->setStyleSheet(sheet);
        }
    }
}

void Theme::apply(const Options &options,const QString &prepared)
{
    const auto previous=active;
    normalize(options);
    const bool styles=!initialized || !sameStyle(applied,active);
    const bool cards=active.scene.card!=previous.scene.card || active.scene.card!=applied.scene.card
        || (previous.preset>=traditionalCount)!=dynamic() || !sameStyle(previous,active);
    initialized=true;
    applied=active;
    if (!styles) {
        for (auto *w:QApplication::allWidgets()) {
            if (w->property("themeCanvas").toBool()) updateCanvas(w);
            if (cards && w->property("themeCard").toBool()) refreshStyle(w);
        }
        return;
    }
    appliedCanvas=canvas();
    QPalette pal=qApp->palette();
    pal.setColor(QPalette::Window,canvas());
    pal.setColor(QPalette::Base,paper());
    pal.setColor(QPalette::Button,paper());
    pal.setColor(QPalette::WindowText,text());
    pal.setColor(QPalette::ButtonText,text());
    pal.setColor(QPalette::Text,text());
    pal.setColor(QPalette::Highlight,action());
    pal.setColor(QPalette::HighlightedText,Qt::white);
    pal.setColor(QPalette::PlaceholderText,muted());
    pal.setColor(QPalette::ToolTipBase,paper());
    pal.setColor(QPalette::ToolTipText,text());
    pal.setColor(QPalette::Link,primary());
    for (auto role:{QPalette::WindowText,QPalette::ButtonText,QPalette::Text})
        pal.setColor(QPalette::Disabled,role,muted());
    if (pal!=qApp->palette()) qApp->setPalette(pal);
    // Qt 为提示窗单独保存非活动调色板。切换模式时关闭沿用旧配色的提示。
    QToolTip::hideText();
    QToolTip::setPalette(pal);

    // QApplication::setStyleSheet 会同步重排所有隐藏页面。仅刷新可见的独立区域。
    currentSheet=prepared.isEmpty() ? buildSheet() : prepared;
    ++revision;
    for (auto *w:QApplication::allWidgets()) {
        // 顶层窗口暂时隐藏或最小化时，当前页仍需同步。只跳过堆栈明确隐藏的页。
        if (w->property("themeScope").toBool() && !w->isHidden()) refreshScope(w);
        if (w->property("themeCanvas").toBool()) updateCanvas(w);
    }
}
// 拖动时不重设全局样式、字体或图标。只刷新画布和需要重新合成的卡片。
void Theme::previewScene(SceneStyle scene)
{
    scene.normalize();
    auto options=current();
    options.scene=scene;
    preview(nullptr,options);
}
// 每种模式单独保存配色。旧版共用的配置只迁移到原来选中的模式。
Theme::Options Theme::profile(const QString &file,bool dark,bool decodeImage)
{
    QSettings p(file,QSettings::IniFormat);
    Options o;
    o.dark=dark;
    o.motion=p.value("theme/motion",true).toBool();
    o.preset=dark ? 3 : 0;
    QString key=dark ? "theme/night/" : "theme/day/";
    if (!p.contains(key+"preset")) {
        if (p.contains("theme/day/preset") || p.contains("theme/night/preset")
            || p.value("theme/dark",false).toBool()!=dark) return o;
        key="theme/";
    }
    const int id=p.value(key+"preset",o.preset).toInt();
    if (id>=0 && id<presetCount) o.preset=id;
    o.accent=QColor(p.value(key+"accent").toString());
    o.header=QColor(p.value(key+"header").toString());
    o.radius=qBound(-1,p.value(key+"radius",-1).toInt(),16);
    p.beginGroup(key.chopped(1));
    o.scene=SceneStyle::read(p,decodeImage);
    return o;
}
void Theme::load(const QString &file)
{
    apply(profile(file,QSettings(file,QSettings::IniFormat).value("theme/dark",false).toBool()));
}
static void writeProfile(QSettings &p,const Theme::Options &o)
{
    p.beginGroup(o.dark ? "theme/night" : "theme/day");
    p.setValue("preset",o.preset);
    p.setValue("accent",o.accent.isValid()?o.accent.name():QString());
    p.setValue("header",o.header.isValid()?o.header.name():QString());
    p.setValue("radius",o.radius);
    o.scene.write(p);
    p.endGroup();
}

void Theme::storeProfile(const QString &file,const Options &o)
{
    QSettings p(file,QSettings::IniFormat);
    writeProfile(p,o);
}

// 保存两个草稿只提交一次配置文件。此路径只处理值对象，可在工作线程执行。
bool Theme::writeProfiles(const QString &file,const Options &selected,const Options &other)
{
    QSettings p(file,QSettings::IniFormat);
    p.setValue("theme/dark",selected.dark);
    p.setValue("theme/motion",selected.motion);
    writeProfile(p,selected);
    writeProfile(p,other);
    p.sync();
    return p.status()==QSettings::NoError;
}

void Theme::save(const QString &file,const Options &o)
{
    QSettings p(file,QSettings::IniFormat);
    p.setValue("theme/dark",o.dark);
    p.setValue("theme/motion",o.motion);
    writeProfile(p,o);
    apply(o);
}

QString Theme::styleSheet()
{
    return QStringLiteral("QWidget#rootWindow { background: palette(window); }"
                          "QToolTip { background: palette(tool-tip-base); color: palette(tool-tip-text);"
                          "border: 1px solid palette(mid); border-radius: 7px; padding: 6px 10px;"
                          "font-size:13px; font-weight:400; }");
}

namespace {
QString buildSheet()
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
    background: transparent;
}
QScrollArea {
    border: none;
    background: transparent;
}
QScrollArea > QWidget > QWidget {
    background: transparent;
}

/* 在透明度为零的位置也要能看见拖动手柄，焦点使用主题强调色。 */
QSlider:horizontal { min-height: 22px; }
QSlider::groove:horizontal { height: 5px; border-radius: 2px; background: #CECED1; }
QSlider::sub-page:horizontal { background: %ACCENT%; border-radius: 2px; }
QSlider::handle:horizontal {
    width: 12px; margin: -6px 0; border: 2px solid %PRIMARY%; border-radius: 8px;
    background: #FFFFFF;
}
QSlider::handle:horizontal:hover, QSlider::handle:horizontal:focus { background: %ACCENT%; }
QSlider::handle:horizontal:disabled { border-color: #CECED1; }
QSlider::sub-page:horizontal:disabled { background: #CECED1; }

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
    background: #FFF1F1;
    color: %MUTED%;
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
    color: %MUTED%;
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
    color: %TEXT%;
    text-decoration: underline;
}
QPushButton#linkButton:disabled {
    color: %MUTED%;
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
    color: %MUTED%;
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

/* ---------- 顶部搜索框（加深底色，在任意顶栏颜色上保留白字） ---------- */
QLineEdit#searchEdit {
    placeholder-text-color: rgba(255,255,255,0.90);
    background: rgba(0, 8, 24, 0.22);
    border: 1px solid rgba(255, 255, 255, 0.26);
    border-radius: 17px;
    padding-left: 34px;
    padding-right: 6px;
    color: #FFFFFF;
    font-size: 13px;
    selection-background-color: white;
    selection-color: rgb(16,24,40);
}
QLineEdit#searchEdit:focus {
    background: rgba(0, 8, 24, 0.32);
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
QMenu { background: %CANVAS%; }
QComboBox, QSpinBox, QPlainTextEdit, QAbstractItemView, QTreeWidget, QListView, QTabWidget::pane {
    background: #FFFFFF; alternate-background-color: #FAFAFB;
    selection-background-color: #FFE4E4; selection-color: #1F1F1F;
}
/* 与同一工具栏的次要按钮等高。只匹配自有控件，文件对话框仍用 Qt 的布局。 */
QComboBox[fieldControl="true"], QSpinBox[fieldControl="true"] {
    min-height:36px; padding:0 11px 0 12px;
    border:1px solid #E1E1E4; border-radius:14px; color:#1F1F1F;
}
QComboBox[fieldControl="true"]:enabled:hover, QSpinBox[fieldControl="true"]:enabled:hover,
QComboBox[fieldControl="true"]:focus, QComboBox[fieldControl="true"]:on,
QSpinBox[fieldControl="true"]:focus { border-color:#EC4141; }
QComboBox[fieldControl="true"]:disabled, QSpinBox[fieldControl="true"]:disabled {
    color:#858588; background:#F7F7F8;
}
QComboBox[fieldControl="true"]::drop-down {
    subcontrol-origin:padding; subcontrol-position:center right;
    width:34px; background:transparent; border:none;
}
/* Qt 已为两个按钮预留空间。编辑区的文字边距由内部 QLineEdit 设置。 */
QSpinBox[fieldControl="true"] { padding:0; }
QSpinBox[fieldControl="true"]::up-button, QSpinBox[fieldControl="true"]::down-button {
    subcontrol-origin:padding; subcontrol-position:center right;
    width:26px; height:26px; right:5px;
    border:none; border-radius:8px; background:#FFF1F1;
}
QSpinBox[fieldControl="true"]::down-button { right:35px; }
QSpinBox[fieldControl="true"]::up-button:hover, QSpinBox[fieldControl="true"]::down-button:hover {
    background:#FFE4E4;
}
QSpinBox[fieldControl="true"]::up-button:pressed, QSpinBox[fieldControl="true"]::down-button:pressed {
    background:#FFD9D9;
}
QSpinBox[fieldControl="true"]::up-button:off, QSpinBox[fieldControl="true"]::down-button:off,
QSpinBox[fieldControl="true"]::up-button:disabled, QSpinBox[fieldControl="true"]::down-button:disabled {
    background:transparent;
}
/* 箭头与加减号由 FieldControls 按设备像素比绘制，隐藏平台的立体按钮。 */
QComboBox[fieldControl="true"]::down-arrow, QSpinBox[fieldControl="true"]::up-arrow,
QSpinBox[fieldControl="true"]::down-arrow { image:none; border:none; width:0; height:0; }
QListView#fieldOptions {
    border:1px solid #E1E1E4; padding:4px; background:#FFFFFF; color:#1F1F1F;
    selection-color:#1F1F1F; selection-background-color:#FFE4E4;
}
QListView#fieldOptions::item { min-height:32px; padding:0 7px; border-radius:6px; }
QListView#fieldOptions::item:hover { background:#FFF1F1; }
QListView#fieldOptions::item:selected { background:#FFE4E4; color:#1F1F1F; }
QPushButton#themeToggle { border:1px solid #E4E4E7; border-radius:9px; padding:6px 10px; background:#FFFFFF; color:#333333; }
QPushButton#themeToggle:hover { border-color:#EC4141; color:#EC4141; }
)QSS");
    sheet += controlRules();
    if (active.preset == 0) {
        sheet += QStringLiteral(R"QSS(
QPushButton[navButton="true"]:checked {
    background: %BUTTON%; color: white;
}
QPushButton#themeToggle { background: #FFFFFF; border-radius: 9px; color: #EC4141; font-weight: 600; }
QPushButton#pillPrimary { border-bottom: 3px solid #D7353D; }
QPushButton#pillPrimary:pressed { border-bottom: 0px; padding-top: 3px; }
QFrame#diskCard { border: 1px solid #FFE2E2; }
)QSS");
    }
    if (dynamic()) {
        sheet += QStringLiteral(R"QSS(
QWidget#pageRoot, QTabWidget#diskTabs::pane, QTreeWidget#usageTree { background: transparent; }
QPushButton[navButton="true"]:checked { background: #FFF1F1; color: #1F1F1F; }
QPushButton#linkButton[actionId="language"] { background:#FFF8F8; color:#1F1F1F; border-radius:7px; }
QTabBar#hwTabs::tab:selected { background:#FFF8F8; color:#1F1F1F; }
)QSS");
    }
    return mapped(sheet);
}
}
