/**
 * GUI 自动化冒烟测试（QtTest）
 *
 * 在临时沙盒目录中真实构造 MainWindow，并通过 QTest 向控件发送鼠标事件：
 *   1. 等待后台扫描完成，检查清理树（分类 → 文件夹 → 文件，文件夹默认收起、懒加载）；
 *   2. 点击文件夹展开箭头，验证文件行按大小降序出现；
 *   3. 取消勾选单个文件，验证汇总金额、分类/文件夹半选状态联动；
 *   4. 点击“全不选”，再点击文件夹复选框（仅选中该文件夹），验证“一键清理”按钮大小与可用状态；
 *   5. 点击“一键清理”，自动确认弹窗与关闭结果弹窗，验证沙盒文件删除、未勾选文件保留、历史写入；
 *   6. 验证搜索过滤、清理后手动重新扫描，以及注册表页 / 硬件页的后台管线。
 *
 * 控制台只输出 ASCII 的 PASS/FAIL 行，中文明细写入 Markdown 报告文件。
 */
#include <QApplication>
#include <QCheckBox>
#include "ui/AppearanceDialog.h"
#include "ui/SceneControls.h"
#include <QSlider>
#include "ui/UpdatePanel.h"
#include "app/AppPages.h"
#include "ui/widgets/WindowScene.h"
#include "ui/widgets/ArtworkMotion.h"
#include "ui/widgets/ArtworkLayers.h"
#include "ui/widgets/VillageMotion.h"
#include <QScrollArea>
#include <QScrollBar>
#include <QContextMenuEvent>
#include <QScreen>
#include "ui/widgets/SceneRaster.h"
#include <QStackedWidget>
#include <QProgressDialog>
#ifdef Q_OS_WIN
#include <windows.h>
static quint64 cpuTime()
{
    FILETIME create,exit,kernel,user;
    GetProcessTimes(GetCurrentProcess(),&create,&exit,&kernel,&user);
    auto units=[](FILETIME v){return (quint64(v.dwHighDateTime)<<32)+v.dwLowDateTime;};
    return units(kernel)+units(user);
}
#endif
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include "ui/widgets/ControlStyle.h"
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QToolTip>
#include <QSemaphore>
#include <algorithm>
#include <cmath>
#include <memory>
#include "app/WorkPools.h"
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QtTest/QTest>

#include "app/MainWindow.h"
#include "app/Theme.h"
#include "core/AppConfig.h"
#include "core/CleanModels.h"
#include "core/CleanRules.h"
#include "core/HardwareModels.h"
#include "core/RegistryModels.h"
#include "ui/CleanPage.h"
#include "ui/CleanupDialogs.h"
#include "ui/ToolsPages.h"
#include "ui/widgets/UninstallIcons.h"
#include "ui/widgets/ContextMenus.h"
#include <QMenu>
#include <QDesktopServices>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QUrl>
#include "app/IconProvider.h"
#include <QSpinBox>
#include <QComboBox>
#include <QTabWidget>
#include <QSettings>
#include "ui/HardwareContent.h"
#include "ui/HardwareDetailWidget.h"
#include "ui/HardwarePage.h"
#include "ui/HistoryPage.h"
#include <QListWidget>
#include "ui/RegistryPage.h"
#include "ui/widgets/CheckDelegate.h"
#include "app/Sidebar.h"
#include <QPainter>
#include <QBitArray>
#include "ui/widgets/ThemeCanvas.h"
#include <QTreeWidgetItemIterator>
#include "ui/widgets/MessageDialog.h"

static int g_pass = 0;
static int g_fail = 0;
static QString g_report;

static void section(const QString &title)
{
    g_report += QStringLiteral("\n## %1\n\n").arg(title);
    QTextStream(stdout) << "\n== " << title << " ==\n";
}

static void check(bool ok, const QString &name, const QString &detail = QString())
{
    if (ok) {
        ++g_pass;
    } else {
        ++g_fail;
    }
    QTextStream(stdout) << (ok ? "[PASS] " : "[FAIL] ") << name << "\n";
    g_report += QStringLiteral("- %1 **%2**%3\n")
                    .arg(ok ? QStringLiteral("✅") : QStringLiteral("❌"), name,
                         detail.isEmpty() ? QString() : QStringLiteral(" — ") + detail);
}

template <typename Predicate>
static bool waitFor(Predicate predicate, int timeoutMs = 30000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (predicate()) {
            return true;
        }
        QTest::qWait(40);
    }
    return predicate();
}

static void makeFile(const QString &path, qint64 size)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (size > 0) {
            QByteArray block(64 * 1024, 'g');
            qint64 left = size;
            while (left > 0) {
                const qint64 n = qMin<qint64>(left, block.size());
                f.write(block.constData(), n);
                left -= n;
            }
        }
        f.flush();
        f.setFileTime(QDateTime::currentDateTimeUtc().addDays(-2), QFileDevice::FileModificationTime);
        f.close();
    }
}

static QPushButton *findButtonByPrefix(QWidget *root, const QString &prefix)
{
    for (QPushButton *button : root->findChildren<QPushButton *>()) {
        if (button->text().startsWith(prefix)) {
            return button;
        }
    }
    return nullptr;
}

static QTreeWidgetItem *findTopItemByName(QTreeWidget *tree, const QString &name)
{
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        if (tree->topLevelItem(i)->text(0) == name) {
            return tree->topLevelItem(i);
        }
    }
    return nullptr;
}

static QTreeWidgetItem *findChildItemByName(QTreeWidgetItem *parent, const QString &name)
{
    for (int i = 0; i < parent->childCount(); ++i) {
        if (parent->child(i)->text(0) == name) {
            return parent->child(i);
        }
    }
    return nullptr;
}

static int visibleChildCount(QTreeWidgetItem *parent)
{
    int count = 0;
    for (int i = 0; i < parent->childCount(); ++i) {
        if (!parent->child(i)->isHidden()) {
            ++count;
        }
    }
    return count;
}

/// 自动点击任意模态弹窗的红色主按钮（确认 / 知道了），并记录弹窗文本供断言。
class DialogAutoCloser : public QObject {
public:
    DialogAutoCloser()
    {
        m_timer.setInterval(60);
        connect(&m_timer, &QTimer::timeout, this, [this]() { tick(); });
        m_timer.start();
    }

    void stop() { m_timer.stop(); }

    QStringList titles;
    QStringList allTexts;
    int clicked = 0;

private:
    void tick()
    {
        QWidget *modal = QApplication::activeModalWidget();
        auto *dialog = qobject_cast<QDialog *>(modal);
        if (!dialog || !dialog->isVisible() || m_handled.contains(dialog)) {
            return;
        }
        const QList<QLabel *> labels = dialog->findChildren<QLabel *>();
        if (!labels.isEmpty()) {
            titles << labels.first()->text();
        }
        QStringList texts;
        for (QLabel *label : labels) {
            texts << label->text();
        }
        allTexts << texts.join(QStringLiteral(" | "));
        if (QPushButton *primary = dialog->findChild<QPushButton *>(QStringLiteral("dialogPrimary"))) {
            m_handled.insert(dialog);
            ++clicked;
            QTest::mouseClick(primary, Qt::LeftButton);
        }
    }

    QTimer m_timer;
    QSet<QDialog *> m_handled;
};

// 接管测试进程的 file: 请求，核对实际发给资源管理器的 URL，不打开外部窗口。
class FolderReceiver : public QObject {
    Q_OBJECT
public:
    QUrl opened;
public slots:
    void accept(const QUrl &url) { opened=url; }
};

static QMenu *showMenu(QWidget *control,const QPoint &pos)
{
    control->customContextMenuRequested(pos);
    QTest::qWait(60);
    return qobject_cast<QMenu *>(QApplication::activePopupWidget());
}

static void testScrollMenus(QWidget *window,bool english)
{
    for (auto axis:{Qt::Vertical,Qt::Horizontal}) {
        QScrollBar bar(axis,window);
        bar.setRange(0,100);
        bar.setPageStep(20);
        bar.resize(axis==Qt::Vertical ? QSize(12,220) : QSize(220,12));
        bar.show();
        const auto pos=bar.rect().center();
        QContextMenuEvent event(QContextMenuEvent::Mouse,pos,bar.mapToGlobal(pos));
        QApplication::sendEvent(&bar,&event);
        auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        bool ok=menu && menu->objectName()=="cloudMenu" && menu->actions().size()==10;
        if (ok) {
            auto actions=menu->actions();
            ok=actions.first()->text()==(english ? "Scroll here" : "滚动到此处")
                && actions.last()->text()==(axis==Qt::Vertical ? (english ? "Scroll down" : "向下滚动")
                                                               : (english ? "Scroll right" : "向右滚动"))
                && !actions.at(2)->isEnabled() && actions.at(3)->isEnabled();
            actions.first()->trigger();
            ok &= qAbs(bar.value()-50)<=2;
            actions.at(3)->trigger();
            ok &= bar.value()==100;
        }
        if (menu) menu->close();
        check(ok,axis==Qt::Vertical ? "纵向滚动菜单语言、定位和边界" : "横向滚动菜单语言、定位和边界");
    }
}

// 独立检查实际调色板，防止极亮或极暗的自定义色令文字消失。
static double contrastRatio(QColor a,QColor b)
{
    const auto luminance=[](QColor c) {
        const auto linear=[](double v){return v<=.04045 ? v/12.92 : std::pow((v+.055)/1.055,2.4);};
        return .2126*linear(c.redF())+.7152*linear(c.greenF())+.0722*linear(c.blueF())+.05;
    };
    const auto x=luminance(a),y=luminance(b);
    return qMax(x,y)/qMin(x,y);
}

// 直接检查弹出窗的像素。仅测试 palette 无法发现透明标题覆盖提示背景的问题。
static void testStorageTips(QWidget *rows)
{
    QLabel *heading=nullptr;
    for (auto *label:rows->findChildren<QLabel *>())
        if (label->text()=="Windows 更新清理") heading=label;
    check(heading && !heading->toolTip().isEmpty(),"更新清理标题提供后果提示");
    if (!heading) return;
    const auto original=Theme::current();
    for (bool dark:{false,true}) {
        auto options=original;
        options.preset=dark ? Artwork::Team : 0;
        options.dark=dark;
        Theme::apply(options);
        QTest::qWait(40);
        QToolTip::showText(heading->mapToGlobal(QPoint(5,5)),heading->toolTip(),heading);
        QTest::qWait(90);
        QImage image;
        for (auto *w:QApplication::topLevelWidgets())
            if (w->windowType()==Qt::ToolTip && w->isVisible()) image=w->grab().toImage();
        const auto base=qApp->palette().toolTipBase().color();
        int background=0,ink=0;
        for (int y=3;y<image.height()-3;++y) for (int x=5;x<image.width()-5;++x) {
            const auto pixel=image.pixelColor(x,y);
            if (pixel==base) ++background;
            if (pixel.alpha()==255 && contrastRatio(pixel,base)>=4.5) ++ink;
        }
        if (qEnvironmentVariableIsSet("CLOUDCLEAN_TIP_PREVIEW"))
            image.save(dark ? "build/storage-tip-dark.png" : "build/storage-tip-light.png");
        check(background>image.width()*image.height()/2 && ink>60,
              dark ? "动态深色提示实底与文字对比度" : "浅色提示实底与文字对比度",
              QString("background=%1 ink=%2").arg(background).arg(ink));
        QToolTip::hideText();
        QTest::qWait(340);
    }
    Theme::apply(original);
}

static void testCleanupWarnings(CleanPage *page,const QString &settings)
{
    const auto enabled=[&]{return QSettings(settings,QSettings::IniFormat).value("cleanup/showConsequences",true).toBool();};
    int warnings=0,finals=0;
    QString lastWarning;
    bool impactShown=false;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,page,[&]{
        auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d) return;
        auto *each=d->findChild<QCheckBox *>("warnEachTime");
        if (each && d->objectName()=="cleanupWarning") {
            auto *body=d->findChild<QPlainTextEdit *>();
            lastWarning=body ? body->toPlainText() : QString();
            impactShown=each->isChecked() && lastWarning.contains("后果示例");
            each->setChecked(false);
            if (++warnings==1) d->reject(); else d->accept();
        } else if (each && d->objectName()=="cleanupScope") {
            each->setChecked(true);
            d->accept();
        } else {
            if (qobject_cast<MessageDialog *>(d)) ++finals;
            d->reject();
        }
    });
    timer.start(45);
    const auto prompt=[&]{return CleanupDialogs::confirmAction(page,settings,"模拟操作","后果示例");};
    check(page->findChild<QFrame *>("storageCard") && findButtonByPrefix(page,"选择推荐项")
        && findButtonByPrefix(page,"清理范围"),"系统空间卡片与推荐选择分离");
    auto *open=findButtonByPrefix(page,"分析与管理");
    auto *back=findButtonByPrefix(page,"返回垃圾清理");
    auto *view=page->findChild<QFrame *>("storageView");
    auto *rows=page->findChild<QFrame *>("storageRows");
    if (open && back) {
        open->click();
        back->click();
        check(open->isVisible() && page->isBusy(),"空间只读分析可在后台继续，支持立即返回");
        open->click();
    }
    check(view && view->isVisible() && back && rows && waitFor([&]{return !page->isBusy();},5000)
        && !QApplication::activeModalWidget(),"在清理页内异步分析，不跳转或弹出系统窗口");
    if (rows) {
        testStorageTips(rows);
        const auto actions=rows->findChildren<QPushButton *>();
        check(actions.size()==9 && std::all_of(actions.begin(),actions.end(),[](auto *b){return !b->isEnabled();}),
            "沙盒禁止全部九个系统操作");
        if (qEnvironmentVariableIsSet("CLOUDCLEAN_CONTROL_PREVIEW")) page->window()->grab().save("build/storage-view.png");
    }
    if (back) back->click();
    check(open && open->isVisible() && !page->isBusy(),"返回后保留原有文件清理视图");
    check(!prompt() && enabled() && warnings==1 && finals==0 && impactShown,"取消敏感操作不会关闭提示");
    check(prompt() && !enabled() && finals==0 && warnings==2,"后果说明和执行合并为一次确认");
    check(!prompt() && finals==1 && warnings==2,"关闭后果说明后仍仅确认一次");
    CleanupDialogs::showScope(page,settings);
    check(enabled(),"可从清理范围恢复敏感项后果提示");
    CleanScanResult mixed;
    CleanCategory category;
    CleanTarget target;
    target.name="崩溃日志";
    target.impact="失去历史诊断资料";
    target.risk=CleanRisk::Deep;
    target.files.append(JunkFile{});
    category.targets.append(target);
    target.name="隐藏记录";
    target.files[0].matches=false;
    category.targets.append(target);
    target.name="普通缓存";
    target.files[0].matches=true;
    target.risk=CleanRisk::Recommended;
    category.targets.append(target);
    mixed.categories.append(category);
    check(CleanupDialogs::confirmFiles(page,settings,mixed,"模拟勾选") && finals==1 && warnings==3
        && lastWarning.contains("深度清理") && lastWarning.contains("崩溃日志") && lastWarning.contains("失去历史诊断资料")
        && !lastWarning.contains("普通缓存") && !lastWarning.contains("隐藏记录"),"后果提示只列出已选且符合筛选的敏感项");
    CleanupDialogs::showScope(page,settings);
}

static void testControlThemes(QWidget *window,const QString &settings)
{
    const auto original=Theme::current();
    const bool capture=qEnvironmentVariableIsSet("CLOUDCLEAN_CONTROL_PREVIEW");
    for (bool dark:{false,true}) {
        auto options=original;
        options.dark=dark;
        options.preset=dark ? Artwork::Team : 0;
        options.scene.card=SceneStyle::maxCard;
        Theme::apply(options);
        const QString prefix=dark ? "build/controls-dark-" : "build/controls-light-";
        AppearanceDialog picker(settings,window);
        picker.show();
        QTest::qWait(capture ? 480 : 50);
        auto *box=picker.findChild<QCheckBox *>("motionEnabled");
        const auto before=box->isChecked();
        const auto first=box->grab().toImage();
        QTest::keyClick(box,Qt::Key_Space);
        check(box->isChecked()!=before && first!=box->grab().toImage()
              && box->style()->pixelMetric(QStyle::PM_IndicatorWidth,nullptr,box)==18,
              "主题复选框键盘切换与矢量标记");
        QTest::keyClick(box,Qt::Key_Space);
        testScrollMenus(&picker,false);
        if (capture) {
            picker.grab().save(prefix+"picker.png");
            // 用独立编辑框截取菜单，避免触发主窗口搜索并展开懒加载的清理树。
            QLineEdit edit(&picker);
            ContextMenus::attach(&edit);
            edit.setText("CloudClean");
            edit.selectAll();
            edit.customContextMenuRequested({4,4});
            if (auto *menu=edit.findChild<QMenu *>("cloudMenu")) {
                menu->setActiveAction(menu->actions().at(4));
                menu->grab().save(prefix+"menu.png");
                menu->close();
            }
        }
        picker.reject();
        const QString details=QString("C:/CloudClean/Temp/preview.log\n").repeated(45);
        bool inspected=false;
        QTimer::singleShot(60,window,[&] {
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto *body=dialog->findChild<QPlainTextEdit *>("dialogDetails");
            auto *primary=dialog->findChild<QPushButton *>("dialogPrimary");
            inspected=body && body->isReadOnly() && body->toPlainText()==details
                && body->verticalScrollBar()->maximum()>0 && primary && primary->isVisible()
                && dialog->height()<=dialog->screen()->availableGeometry().height();
            if (capture) dialog->grab().save(prefix+"long.png");
            dialog->reject();
        });
        MessageDialog::detailed(window,"清理完成","已完成清理，以下是文件明细",details);
        check(inspected,"长明细可滚动且保留完整文本和操作按钮");
        if (capture) {
            QTimer::singleShot(60,window,[prefix] {
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                dialog->grab().save(prefix+"confirm.png");
                dialog->reject();
            });
            MessageDialog::confirm(window,"确认清空全部清理记录？","将删除本地历史记录文件，不会影响已经清理的文件，也不会删除注册表备份。","清空记录","取消");
        }
    }
    bool readable=true;
    for (bool night:{false,true}) {
        auto custom=original;
        custom.preset=Artwork::Team;
        custom.dark=night;
        for (const auto &color:{Qt::green,Qt::white,Qt::black}) {
            custom.accent=custom.header=QColor(color);
            Theme::apply(custom);
            const auto palette=qApp->palette();
            readable &= contrastRatio(palette.highlight().color(),palette.highlightedText().color())>=4.5
                && contrastRatio(Theme::primary(),palette.base().color())>=4.5
                && contrastRatio(palette.toolTipText().color(),palette.toolTipBase().color())>=4.5
                && contrastRatio(Theme::header(),Qt::white)>=4.5;
        }
    }
    check(readable,"深浅模式的自定义亮绿、纯白和纯黑配色保留文字对比度");
    Theme::apply(original);
    window->activateWindow();
}

static void testTextMenus(QWidget *window,bool english,bool capture)
{
    QLabel label("192.0.2.1  192.0.2.2",window);
    label.setTextFormat(Qt::PlainText);
    ContextMenus::attach(&label);
    label.move(320,240);
    label.adjustSize();
    label.show();
    label.setSelection(0,9);
    auto *menu=showMenu(&label,QPoint(0,label.height()));
    check(menu && menu->actions().size()==2
          && menu->actions().first()->text().startsWith(english?"Copy":"复制")
          && menu->actions().last()->text().startsWith(english?"Select all":"全选")
          && menu->actions().first()->isEnabled(),QStringLiteral("可选文字右键菜单跟随应用语言和选区"));
    if (menu) {
        if (capture) menu->grab().save(Theme::current().dark?"build/menu-dark.png":"build/menu-light.png");
        menu->actions().last()->trigger();
        menu->close();
        check(label.selectedText()==label.text(),QStringLiteral("右键全选保留完整文本"));
    }
    auto *search=window->findChild<QLineEdit *>("searchEdit");
    menu=search ? showMenu(search,QPoint(5,5)) : nullptr;
    check(menu && menu->actions().first()->text().startsWith(english?"Undo":"撤销"),
          QStringLiteral("搜索框编辑菜单使用当前语言"));
    if (menu) menu->close();
    QPlainTextEdit details(window);
    details.setReadOnly(true);
    ContextMenus::attach(&details);
    details.setPlainText("demo");
    menu=showMenu(&details,{2,2});
    check(menu && !menu->actions().first()->isEnabled() && menu->actions().last()->isEnabled(),
          QStringLiteral("只读明细无选区时禁用复制"));
    if (menu) menu->close();
}

static void testInstallDetails()
{
    QTemporaryDir dir;
    if (!dir.isValid()) { check(false,"fixture"); return; }
    const auto exe=dir.filePath("Sample.exe");
    QFile::copy(QCoreApplication::applicationFilePath(),exe);
    InstalledApp app;
    app.name="Sample 1.2 (x64)";
    app.location=dir.path();
    app.displayIcon=dir.filePath("missing.ico");
    app.installDate="20240229";
    auto info=InstallDetails::resolve(app,{});
    check(info.icons.value(1)==exe && !info.inferred && info.installed==QDate(2024,2,29)
          && !InstallDetails::date("20230229").isValid() && !InstallDetails::date("02/03/2023").isValid(),
          QStringLiteral("安装目录按软件名定位主程序，严格解析安装日期"));
    app.location.clear();
    const auto icon=dir.filePath("sample.ico");
    info=InstallDetails::resolve(app,{{"Sample",exe,icon}});
    check(info.icons.contains(icon) && info.icons.contains(exe) && info.inferred
          && info.folder==dir.path() && app.location.isEmpty(),
          QStringLiteral("快捷方式图标与目标目录仅用于展示，不修改卸载记录"));
    check(InstallDetails::resolve(app,{{"Sample","//server/remote.exe",{}}}).folder.isEmpty()
          && !InstallDetails::canOpen(exe) && !InstallDetails::canOpen("//server/share")
          && !InstallDetails::canOpen(dir.filePath("missing")),
          QStringLiteral("拒绝远程、文件及不存在的安装目录"));
    AppConfig config;
    UninstallPage page(config); // 不调用 ensureLoaded，不读取系统软件。
    auto *table=page.findChild<QTreeWidget *>("uninstallTable");
    auto *row=new QTreeWidgetItem(table,{"Sample"});
    row->setData(6,Qt::UserRole,dir.path());
    row->setCheckState(0,Qt::Unchecked);
    page.resize(1000,580);
    page.show();
    QTest::qWait(100);
    FolderReceiver receiver;
    QDesktopServices::setUrlHandler("file",&receiver,"accept");
    auto *menu=showMenu(table,table->visualItemRect(row).center());
    if (menu) {
        menu->actions().first()->trigger();
        menu->close();
    }
    QDesktopServices::unsetUrlHandler("file");
    check(receiver.opened.toLocalFile()==dir.path() && row->checkState(0)==Qt::Unchecked,
          QStringLiteral("右键打开安装目录发送对应本地 URL 且不勾选行"));
    page.close();
}

// 沙盒只注入测试行，所有操作都走真实视图和委托，不枚举或运行本机卸载程序。
static void testUninstallRows(UninstallPage *page,bool capture)
{
    auto *table=page->findChild<QTreeWidget *>("uninstallTable");
    auto *view=table->viewport();
    auto *one=new QTreeWidgetItem(table,{"Archive Demo","24.08","Demo Tools","5 MB","所有用户"});
    auto *two=new QTreeWidgetItem(table,{"Notepad Demo","8.7","Demo Studio","18 MB","当前用户"});
    auto *three=new QTreeWidgetItem(table,{"Web Demo","17.0","Demo Browser","83 MB","当前用户"});
    auto *blocked=new QTreeWidgetItem(table,{"系统管理的应用","1.0","Windows","—","所有用户"});
    QTemporaryDir icons;
    int i=0;
    for (auto *item:{one,two,three}) {
        const auto file=icons.filePath(QStringLiteral("sample icon,%1.ico").arg(i));
        const QStringList names{"registry","log","browser"}, colors{"#F09D3F","#22B984","#518CFF"};
        IconProvider::pixmap(names[i],48,colors[i]).save(file);
        item->setData(0,UninstallIcons::SourceRole,"\""+file+"\",0");
        item->setCheckState(0,Qt::Unchecked);
        ++i;
    }
    check(!UninstallIcons::extract(one->data(0,UninstallIcons::SourceRole).toString()).isNull()
          && UninstallIcons::extract("//server/share/test.exe,0").isNull()
          && UninstallIcons::extract("relative.exe").isNull()
          && UninstallIcons::extract("msi:invalid").isNull()
          && UninstallIcons::extract("C:/missing.ico").isNull(),
          QStringLiteral("本地图标支持空格、引号、逗号和编号，拒绝远程、相对和无效路径"));
    blocked->setDisabled(true);
    for (auto *item:{one,two,three}) {
        item->setText(5,"2026-06-18");
        item->setText(6,"C:\\Apps\\"+item->text(0));
    }
    const auto initial=Theme::current();
    auto opts=initial;
    opts.preset=7;
    opts.dark=true;
    opts.motion=false;
    Theme::apply(opts);
    QTest::qWait(250);
    testTextMenus(page->window(),false,capture);
    auto *menu=showMenu(table,table->visualItemRect(one).center());
    check(menu && menu->actions().first()->text()=="打开安装目录" && !menu->actions().first()->isEnabled()
          && table->headerItem()->text(5)=="安装时间" && table->headerItem()->text(6)=="安装路径",
          QStringLiteral("卸载列表展示安装信息并禁用未知目录操作"));
    if (menu) menu->close();
    const auto pos=[&](QTreeWidgetItem *item,int column) {
        return QPoint(table->columnViewportPosition(column)+table->columnWidth(column)/2,
                      table->visualItemRect(item).center().y());
    };
    bool all=true;
    for (int c=0;c<table->columnCount();++c) {
        QTest::mouseClick(view,Qt::LeftButton,{},pos(one,c));
        all &= one->checkState(0)==Qt::Checked;
        QTest::mouseClick(view,Qt::LeftButton,{},pos(one,c));
        all &= one->checkState(0)==Qt::Unchecked;
    }
    check(all,QStringLiteral("卸载列表任意列单击勾选，再次单击取消"));
    const auto point=view->mapTo(view->window(),pos(one,0));
    QTest::mouseDClick(view->window()->windowHandle(),Qt::LeftButton,{},point);
    check(one->checkState(0)==Qt::Unchecked,QStringLiteral("快速双击也能勾选后取消"));
    QTest::mouseDClick(view->window()->windowHandle(),Qt::RightButton,{},point);
    check(one->checkState(0)==Qt::Unchecked,QStringLiteral("右键双击不勾选"));
    one->setCheckState(0,Qt::Unchecked);
    const auto box=QPoint(15,pos(one,0).y());
    QTest::mouseClick(view,Qt::LeftButton,{},box);
    check(one->checkState(0)==Qt::Checked,QStringLiteral("点击复选框只切换一次"));
    QTest::mouseClick(view,Qt::LeftButton,{},pos(three,2));
    QTest::mouseClick(view,Qt::RightButton,{},pos(two,0));
    QTest::mouseClick(view,Qt::LeftButton,{},pos(blocked,1));
    QTest::mouseClick(view,Qt::LeftButton,{},QPoint(40,view->height()-5));
    check(one->checkState(0)==Qt::Checked && three->checkState(0)==Qt::Checked
          && two->checkState(0)==Qt::Unchecked && !blocked->data(0,Qt::CheckStateRole).isValid(),
          QStringLiteral("独立多选，右键、空白区和不可用行不会改变勾选"));
    if (capture) {
        const int y=page->findChild<QWidget *>("selectionStrip")->y();
        const QRect sample(table->x(),y,table->width(),table->y()-y+table->visualItemRect(blocked).bottom()+view->y()+5);
        page->grab(sample).save("build/uninstall-dark.png");
        opts.preset=0;
        opts.dark=false;
        Theme::apply(opts);
        QTest::qWait(100);
        page->grab(sample).save("build/uninstall-light.png");
    }
    table->setCurrentItem(three,2);
    QTest::keyClick(table,Qt::Key_Space);
    check(three->checkState(0)==Qt::Unchecked && one->checkState(0)==Qt::Checked,
          QStringLiteral("键盘空格键可以切换当前行"));
    table->setEnabled(false);
    QTest::mouseClick(view,Qt::LeftButton,{},pos(one,0));
    check(one->checkState(0)==Qt::Checked,QStringLiteral("卸载列表禁用期间不切换勾选"));
    table->setEnabled(true);
    page->filter("Notepad");
    QTest::mouseClick(view,Qt::LeftButton,{},pos(two,1));
    check(one->isHidden() && one->checkState(0)==Qt::Checked && two->checkState(0)==Qt::Checked,
          QStringLiteral("筛选后按实际可见行切换，保留其他行勾选"));
    auto *allButton=findButtonByPrefix(page,"全选");
    auto *invert=findButtonByPrefix(page,"反选");
    auto *clear=findButtonByPrefix(page,"取消全选");
    check(allButton && invert && clear,QStringLiteral("卸载列表提供全选、反选、取消全选"));
    if (allButton && invert && clear) {
        clear->click();
        check(one->checkState(0)==Qt::Checked && two->checkState(0)==Qt::Unchecked
              && !clear->isEnabled(),QStringLiteral("取消全选只影响筛选结果"));
        allButton->click();
        check(two->checkState(0)==Qt::Checked && three->checkState(0)==Qt::Unchecked
              && !allButton->isEnabled(),QStringLiteral("全选不会选入隐藏项"));
        page->filter("");
        invert->click();
        check(one->checkState(0)==Qt::Unchecked && two->checkState(0)==Qt::Unchecked
              && three->checkState(0)==Qt::Checked && !blocked->data(0,Qt::CheckStateRole).isValid(),
              QStringLiteral("对混合选择反选并跳过禁用项"));
        allButton->click();
        check(one->checkState(0)==Qt::Checked && two->checkState(0)==Qt::Checked
              && three->checkState(0)==Qt::Checked && !blocked->data(0,Qt::CheckStateRole).isValid()
              && !findButtonByPrefix(page,"卸载所选")->isEnabled(),QStringLiteral("全选不触发卸载，不绕过沙盒"));
        page->filter("no-such-fixture");
        check(!allButton->isEnabled() && !invert->isEnabled() && !clear->isEnabled(),
              QStringLiteral("空列表禁用批量选择"));
    }
    page->filter("");
    table->clear();
    Theme::apply(initial);
}

int main(int argc, char *argv[])
{
    if (qEnvironmentVariableIsSet("CLOUDCLEAN_CAPTURE_TESTS")) qputenv("USERNAME","CloudClean");
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("CloudCleanGuiTests"));
    if (qEnvironmentVariableIsSet("CLOUDCLEAN_CONTROL_PREVIEW") || qEnvironmentVariableIsSet("CLOUDCLEAN_TIP_PREVIEW")) {
        const auto fonts=qEnvironmentVariable("QT_QPA_FONTDIR");
        for (auto name:{"/msyh.ttc","/msyhbd.ttc"}) QFontDatabase::addApplicationFont(fonts+name);
        QFont font("Microsoft YaHei UI");
        font.setPixelSize(13);
        app.setFont(font);
    }
    ControlStyle::install();
    app.setStyleSheet(Theme::styleSheet());
    qRegisterMetaType<CleanScanResult>("CleanScanResult");
    qRegisterMetaType<CleanReport>("CleanReport");
    qRegisterMetaType<RegistryScanResult>("RegistryScanResult");
    qRegisterMetaType<RegistryCleanReport>("RegistryCleanReport");
    qRegisterMetaType<HardwareInfo>("HardwareInfo");

    g_report = QStringLiteral("# 云净清理 · GUI 自动化冒烟测试报告\n\n");
    g_report += QStringLiteral("- 测试程序：`bin/gui_tests.exe`（QtTest 鼠标事件驱动真实主窗口，全部操作发生在临时沙盒内）\n");

    QTemporaryDir temp;
    if (!temp.isValid()) {
        QTextStream(stderr) << "cannot create temp dir\n";
        return 2;
    }

    // ---------------- 构建测试沙盒 ----------------
    CleanEnvironment env = CleanEnvironment::sandboxAt(QDir(temp.path()).absoluteFilePath(QStringLiteral("C")));
    const QString winTemp = env.windowsDir + QStringLiteral("/Temp");
    const QString serviceTemp = env.windowsDir + QStringLiteral("/ServiceProfiles/LocalService/AppData/Local/Temp/service.tmp");
    const QString localTemp = env.localAppData + QStringLiteral("/Temp/user.tmp");
    const QString chromeCache = env.localAppData + QStringLiteral("/Google/Chrome/User Data/Default/Cache/f_000001");
    const QString bookmarks = env.localAppData + QStringLiteral("/Google/Chrome/User Data/Default/Bookmarks");

    makeFile(winTemp + QStringLiteral("/alpha.tmp"), 2 * 1024 * 1024);       // 2.0 MB
    makeFile(winTemp + QStringLiteral("/beta.tmp"), 1024 * 1024);            // 1.0 MB
    makeFile(winTemp + QStringLiteral("/sub/gamma.tmp"), 512 * 1024);        // 0.5 MB
    makeFile(winTemp + QStringLiteral("/sample.tmp"), 100);                  // 仅允许明确的临时文件类型
    makeFile(serviceTemp, 8 * 1024);
    makeFile(localTemp, 3 * 1024 * 1024);
    makeFile(chromeCache, 4 * 1024 * 1024);
    makeFile(bookmarks, 4 * 1024); // 用户数据，绝不能被清理

    AppConfig config;
    config.sandbox = true;
    config.env = env;
    config.appDataDir = env.root + QStringLiteral("AppData");
    config.historyFile = config.appDataDir + QStringLiteral("/history.json");
    config.backupRoot = config.appDataDir + QStringLiteral("/backups");

    // ---------------- 启动主窗口 ----------------
    section(QStringLiteral("1. 主窗口启动与清理树初始状态"));
    MainWindow window(config);
    window.show();
    QTest::qWait(300);

    CleanPage *cleanPage = window.findChild<CleanPage *>();
    QTreeWidget *tree = window.findChild<QTreeWidget *>(QStringLiteral("cleanTree"));
    check(cleanPage != nullptr && tree != nullptr, QStringLiteral("主窗口成功构造并包含清理页与清理树"));
    if (!cleanPage || !tree) {
        return 1;
    }

    auto *startScan = findButtonByPrefix(cleanPage, "开始扫描");
    QTest::qWait(1400);
    check(startScan && startScan->isVisible() && !cleanPage->isBusy() && !tree->topLevelItemCount()
          && !findButtonByPrefix(cleanPage, "  一键清理")->isEnabled(),
          QStringLiteral("启动后等待手动扫描，不创建结果或启用清理"));
    if (!startScan) return 1;
    if (qEnvironmentVariableIsSet("CLOUDCLEAN_CAPTURE_TESTS")) window.grab().save("build/idle.png");
    QTest::mouseClick(startScan, Qt::LeftButton);
    check(cleanPage->isBusy(),QStringLiteral("点击开始扫描才启动后台工作"));
    const bool scanDone = waitFor([cleanPage]() { return !cleanPage->isBusy(); }, 20000);
    check(scanDone, QStringLiteral("后台扫描完成且界面恢复空闲"));
    QTest::qWait(150);

    const bool capture = qEnvironmentVariableIsSet("CLOUDCLEAN_CAPTURE_TESTS");
    if (capture) {
        // 只调整截图所用的显示文字，不暴露测试机的临时目录。
        for (QTreeWidgetItemIterator it(tree); *it; ++it) {
            auto label = (*it)->data(0,CheckDelegate::SecondaryRole).toString();
            if (label.contains(env.root))
                (*it)->setData(0,CheckDelegate::SecondaryRole,label.replace(env.root,"C:/"));
        }
    }
    const auto configFile=config.appDataDir+"/settings.ini";
    testCleanupWarnings(cleanPage,configFile);
    testControlThemes(&window,configFile);
    auto *startup = window.findChild<QCheckBox *>("startupUpdates");
    auto *pages = window.findChild<QStackedWidget *>("mainPages");
    check(startup && !startup->isChecked() && pages && pages->count()==PageCount,
          QStringLiteral("默认关闭启动检查，设置页独立"));
    {
        QSettings(configFile,QSettings::IniFormat).setValue("updates/startup",true);
        UpdatePanel upgraded(nullptr);
        upgraded.configure(configFile,false,[]{return false;});
        upgraded.startup();
        QTest::qWait(1850);
        check(!upgraded.busy() && !upgraded.findChild<QCheckBox *>("startupUpdates")->isChecked()
              && !upgraded.findChild<QDialog *>() && !window.findChild<QProgressDialog *>()
              && !window.findChild<QDialog *>("downloadDialog") && !qApp->activeModalWidget(),
              QStringLiteral("旧版默认开启配置升级后不再检查，不构造空白进度窗口"));
    }
    if (startup) {
        findButtonByPrefix(&window,"  设置")->click();
        check(pages->currentIndex()==PageSettings && startup->isVisible() &&
              findButtonByPrefix(pages->currentWidget(),"检查更新"),QStringLiteral("设置页提供手动检查更新"));
        startup->click();
        check(QSettings(configFile,QSettings::IniFormat).value("updates/optIn").toBool(),QStringLiteral("主动开启启动检查并保存"));
        startup->click();
        check(!QSettings(configFile,QSettings::IniFormat).value("updates/optIn",true).toBool(),QStringLiteral("关闭启动检查并保存"));
        findButtonByPrefix(&window,"  垃圾清理")->click();
    }
    const auto waitSaved=[](AppearanceDialog &dialog) {
        check(waitFor([&]{ return dialog.result()==QDialog::Accepted; },10000),QStringLiteral("后台保存主题后应用并关闭"));
    };
    // 先验证出厂状态，再用真实对话框切换主题，不重建页面。
    check(Theme::current().preset==0 && !Theme::current().dark,QStringLiteral("默认浅色 A"));
    {
        AppearanceDialog dialog(configFile,&window);
        auto *toggle=dialog.findChild<QCheckBox *>("darkMode");
        toggle->click();
        check(Theme::current().dark && Theme::current().preset==3,QStringLiteral("默认深色 D"));
        toggle->click();
        check(!Theme::current().dark && Theme::current().preset==0,QStringLiteral("浅色和深色各自记忆"));
        dialog.reject();
    }
    {
        // 占满页面计算队列，验证主题预览和主线程事件不依赖它释放工作线程。
        auto gate=std::make_shared<QSemaphore>();
        auto started=std::make_shared<QSemaphore>();
        const auto count=WorkPools::pages()->maxThreadCount();
        for (int n=0;n<count;++n) WorkPools::pages()->start([gate,started] {
            started->release();
            gate->tryAcquire(1,8000);
        });
        const bool occupied=waitFor([&]{return started->available()==count;},2000);
        AppearanceDialog dialog(configFile,&window);
        dialog.show();
        dialog.findChild<QTabWidget *>("themeTabs")->setCurrentIndex(1);
        auto *preview=dialog.findChild<ThemeCanvas *>("scenePreview");
        auto *scene=window.findChild<WindowScene *>();
        QElapsedTimer timer;
        timer.start();
        for (int id:{6,8,11,4,9,7,5}) dialog.findChild<QPushButton *>("preset"+QString::number(id))->click();
        const auto clicks=timer.elapsed();
        bool responded=false;
        QTimer::singleShot(0,&dialog,[&]{ responded=true; });
        const auto expectedStyle=Theme::compile(Theme::current());
        const bool ready=waitFor([&]{return responded && preview->previewReady() &&
            !scene->backdropSize().isEmpty() && dialog.styleSheet()==expectedStyle;},4000);
        gate->release(count);
        qInfo()<<"Theme rapid clicks ms"<<clicks<<"ready ms"<<timer.elapsed();
        check(occupied && ready && Theme::current().preset==5,
              QStringLiteral("页面队列繁忙时主题预览独立运行，快速连点只显示最终选择"));
        dialog.reject();
        check(Theme::current().preset==0,QStringLiteral("取消快速预览后恢复原主题"));
    }
    if (capture) QDir().mkpath("build/gallery15");
    {
        auto *buddy=window.findChild<ThemeCanvas *>("buddy");
        const auto before=buddy->grab().toImage();
        QTest::mouseClick(buddy,Qt::LeftButton);
        QTest::qWait(200);
        check(buddy->isVisible() && before!=buddy->grab().toImage(),QStringLiteral("A 方案互动小伙伴响应点击"));
    }
    {
        QTemporaryDir tmp;
        const auto file=tmp.filePath("settings.ini");
        const auto photo=tmp.filePath("我的背景.png");
        check(SceneRaster::target({1920,1080},1,0)==QSize(1920,1080)
              && SceneRaster::target({1280,720},1.5,0)==QSize(1920,1080)
              && SceneRaster::target({1920,1080},2,0)==QSize(3840,2160)
              && SceneRaster::target({3840,2160},2,0)==QSize(3840,2160)
              && SceneRaster::target({3840,2160},1,1440)==QSize(2560,1440)
              && SceneRaster::target({3840,2160},1,1080)==QSize(1920,1080),
              QStringLiteral("按实际像素适配 100%、150%、200% 显示缩放和清晰度上限"));
        const auto art=SceneRaster::source(4);
        check(art.width()==1983 && art.height()==793,QStringLiteral("整窗渲染保留内置插画原始像素"));
        {
            QElapsedTimer rasterTimer;
            rasterTimer.start();
            const auto rendered=SceneRaster::render(art,{3840,2160},{1920,1080},false);
            qWarning()<<"4K raster ms"<<rasterTimer.elapsed();
            check(rendered.size()==QSize(3840,2160) &&
                rendered.pixel(1600,1000)!=rendered.pixel(2200,1000),QStringLiteral("4K 高清背景真实渲染"));
        }
        QImage sample(3840,2160,QImage::Format_RGB32);
        sample.fill(QColor("#1C3954"));
        QPainter paint(&sample);
        paint.fillRect(1920,0,1920,2160,QColor("#F6E4DB"));
        paint.end();
        check(sample.save(photo) && SceneStyle::decode(photo).size()==QSize(3840,2160),
              QStringLiteral("导入中文路径原生 4K 图片，不损失分辨率"));
        for(const auto &suffix:{"bmp","jpg"}) {
            const auto path=tmp.filePath("image."+QString(suffix));
            check(sample.save(path) && !SceneStyle::decode(path).isNull(),QStringLiteral("导入 %1").arg(suffix));
        }
        const auto initial=Theme::current();
        for (bool save:{false,true}) {
            AppearanceDialog dialog(file,&window);
            dialog.show();
            dialog.findChild<QTabWidget *>("themeTabs")->setCurrentIndex(1);
            auto *controls=dialog.findChild<SceneControls *>();
            auto *preview=dialog.findChild<ThemeCanvas *>("scenePreview");
            QTest::qWait(100);
            auto *bg=dialog.findChild<QSlider *>("sceneBackground");
            auto *card=dialog.findChild<QSlider *>("sceneCard");
            auto *speed=dialog.findChild<QSlider *>("sceneSpeed");
            auto *motion=dialog.findChild<QCheckBox *>("motionEnabled");
            motion->click();
            const auto before=window.grab().toImage();
            controls->importPicture(photo);
            check(waitFor([&]{return !controls->importing() && !Theme::current().scene.picture.isNull()
                      && preview->previewReady() && !window.findChild<WindowScene *>()->backdropSize().isEmpty();},5000)
                      && window.grab().toImage()!=before,
                  QStringLiteral("自定义图片即时预览到主窗口"));
            const auto picture=preview->grab().toImage();
            bg->setValue(32);
            const auto faded=preview->grab().toImage();
            auto *treeCard=cleanPage->findChild<QFrame *>("treeCard");
            const auto style=treeCard->styleSheet();
            card->setValue(13);
            qInfo()<<"Preview checks"<<(picture!=faded)<<(faded!=preview->grab().toImage())<<(treeCard->styleSheet()!=style);
            check(picture!=faded && faded!=preview->grab().toImage() && treeCard->styleSheet()!=style,
                  QStringLiteral("背景和卡片滑块分别实时预览，未应用也能看到变化"));
            motion->click();
            speed->setValue(155);
            auto *quality=dialog.findChild<QComboBox *>("sceneQuality");
            // 点击右侧图标必须仍能打开 Qt 原生选项列表，键盘选择同步更新预览。
            QTest::mouseClick(quality,Qt::LeftButton,Qt::NoModifier,
                              QPoint(quality->width()-17,quality->height()/2));
            const bool opened=quality->view()->isVisible();
            if (opened) {
                QTest::keyClick(quality->view(),Qt::Key_Home);
                QTest::keyClick(quality->view(),Qt::Key_Down);
                QTest::keyClick(quality->view(),Qt::Key_Return);
            }
            check(opened && !quality->view()->isVisible() && quality->currentIndex()==1
                      && Theme::current().scene.limit==1440,
                  QStringLiteral("点击清晰度箭头展开列表，键盘选择 1440p 并即时预览"));
            check(Theme::current().scene.rate()==1.55 && speed->isEnabled() && card->maximum()==35,
                  QStringLiteral("动画倍速独立于刷新率，文字区域限制最大透明度"));
            dialog.findChild<QPushButton *>("preset6")->click();
            auto *dark=dialog.findChild<QCheckBox *>("darkMode");
            dark->click();
            check(Theme::current().scene.picture.isNull(),QStringLiteral("深浅模式独立配置背景"));
            dark->click();
            const auto originalKey=Theme::current().scene.picture.cacheKey();
            controls->importPicture(tmp.filePath("missing.png"));
            check(waitFor([&]{return !controls->importing();},2000) && originalKey
                  && Theme::current().scene.picture.cacheKey()==originalKey,
                  QStringLiteral("更换动效和导入失败均保留原图"));
            if (!save) {
                dialog.reject();
                check(Theme::current().preset==initial.preset && Theme::current().scene.picture.isNull() &&
                    QDir(tmp.path()).entryList({"scene-*.png"}).isEmpty(),QStringLiteral("取消预览恢复原主题且不留下副本"));
            } else { dialog.accept(); waitSaved(dialog); }
        }
        QFile::rename(photo,tmp.filePath("moved.png"));
        Theme::load(file);
        const auto saved=Theme::current().scene;
        check(saved.picture.size()==QSize(3840,2160) && saved.limit==1440 && saved.card==13 && saved.background==32 && saved.speed==155
              && Theme::current().preset==6,QStringLiteral("应用后重载设置，移动原图不影响背景"));
        {
            AppearanceDialog dialog(file,&window);
            findButtonByPrefix(&dialog,"使用内置背景")->click();
            dialog.accept();
            waitSaved(dialog);
        }
        check(Theme::profile(file,false).scene.picture.isNull() && QFileInfo::exists(tmp.filePath("moved.png"))
              && !QFileInfo::exists(tmp.filePath(saved.storedName)),QStringLiteral("恢复内置背景，仅移除应用副本"));
        Theme::apply(initial);
    }
    {
        // 用坐标纹理验证位移、遮罩、裁切和整周期闭合。
        QImage pattern(550,309,QImage::Format_RGB32);
        for (int y=0;y<pattern.height();++y)
            for (int x=0;x<pattern.width();++x)
                pattern.setPixel(x,y,qRgb(7*x%256,11*y%256,(x+y)%256));
        bool loop=true,embedded=true;
        for (int i=Artwork::Team;i<Artwork::End;++i) {
            // 资源丢失必须让测试失败，避免仅在开发目录里能看到所有主题。
            embedded &= Artwork::path(i).startsWith(":/") && !SceneRaster::source(i).isNull()
                        && !Theme::presetName(i).isEmpty() && !Theme::series(i).isEmpty();
            const ArtworkMotion::Field field(i,pattern);
            const auto frame=field.render(.5);
            loop &= !frame.image.isNull() && !frame.dirty.isEmpty()
                && frame.image==field.render(24.5).image && frame.image!=field.render(1.5).image;
        }
        check(embedded && Theme::presetCount-Theme::traditionalCount==19,
              QStringLiteral("19 套动态主题中新增的 11 张内置插画可直接解码"));
        check(loop,QStringLiteral("分层插画的 11 组运动轨迹均随时间变化且 24 秒循环闭合"));
        const ArtworkMotion::Field portrait(Artwork::Peaks,pattern);
        const auto a=portrait.render(.5).image,b=portrait.render(1.5).image;
        const auto changed=[&](QRect r){
            int count=0;
            for(int y=r.top();y<=r.bottom();++y)
                for(int x=r.left();x<=r.right();++x) count+=a.pixel(x,y)!=b.pixel(x,y);
            return count;
        };
        check(changed({422,149,40,16})>420 && changed({95,40,36,18})>400 &&
              changed({288,58,38,24})<100,QStringLiteral("发梢与云层移动，人脸保留锚区"));
        check(changed({85,101,44,8})>240 && changed({75,154,55,20})>800 &&
              changed({45,270,40,15})>450 && changed({296,147,40,32})<110 &&
              changed({187,251,56,10})<90,QStringLiteral("云海流岚的远中近云层均流动，肩膀和手保持稳定"));
        // 用纵向灰阶反推发梢和披帛的实际摆幅。对小块求均值，排除偶然飘过的花瓣。
        QImage bands(550,309,QImage::Format_RGB32);
        for (int y=0;y<bands.height();++y) {
            int v=qMin(255,qMax(0,y-50));
            std::fill_n(reinterpret_cast<QRgb *>(bands.scanLine(y)),bands.width(),qRgb(v,v,v));
        }
        const ArtworkMotion::Field wind(Artwork::Peaks,bands);
        int low[2]={255,255},high[2]={0,0};
        for (double t:{0.,1.5,3.,4.5,6.,7.5}) {
            const auto frame=wind.render(t).image;
            for (int k=0;k<2;++k) {
                int sum=0;
                for (int y=170+k*80;y<182+k*80;++y)
                    for (int x=485;x<505;++x) sum+=qRed(frame.pixel(x,y));
                low[k]=qMin(low[k],sum/240);
                high[k]=qMax(high[k],sum/240);
            }
        }
        check(high[0]-low[0]>=9 && high[0]-low[0]<=17 && high[1]-low[1]>=12,
              QStringLiteral("云海流岚的发尾收小摆幅，披帛保持原有摆幅"));
        // 在风场内部放入有明显纹理的蓝色山体，两侧留灰色发束。少量前景花瓣可以经过。
        for (int y=128;y<165;++y)
            for (int x=476;x<538;++x) {
                const int gray=(x*17+y*23)%120;
                bands.setPixel(x,y,qRgb(gray,gray+32,gray+52));
            }
        const ArtworkMotion::Field ridge(Artwork::Peaks,bands);
        bool fixed=true;
        for (double t:{.5,2.,4.,8.,15.,22.}) {
            const auto frame=ridge.render(t).image;
            int moved=0;
            for (int y=134;y<152;++y)
                for (int x=482;x<532;++x) moved+=frame.pixel(x,y)!=bands.pixel(x,y);
            fixed &= moved<90;
        }
        check(fixed,QStringLiteral("云海流岚发束之间的山体纹理固定，不跟随风场移动"));
        // 上方散发与山景的蓝红色差相同，仅亮度不同。使用原图局部裁切，
        // 同时检查暗发、反光发丝的位移和原位置的残影，避免仅靠色键通过。
        for (int sign:{-1,1}) {
            QImage patch(270,240,QImage::Format_RGB32);
            patch.fill(qRgb(100,132,152));
            const int delta=sign*75;
            for (int x=90;x<140;++x)
                patch.setPixel(x,112,qRgb(100+delta,132+delta,152+delta));
            const ArtworkMotion::Field wisps(Artwork::Peaks,patch,{1450./1920,280./1080,270./1920,240./1080});
            int up=0,down=0;
            for (double t:{0.,1.,2.,3.,4.,5.}) {
                const auto frame=wisps.render(t).image;
                for (int x=95;x<135;++x) {
                    if (qAbs(qRed(frame.pixel(x,112))-100)>4) continue;
                    for (int y=80;y<145;++y) {
                        if (sign*(qRed(frame.pixel(x,y))-100)<30) continue;
                        if (y<108) ++up;
                        if (y>116) ++down;
                    }
                }
            }
            check(up>25 && down>25,sign<0 ? QStringLiteral("山脊前的细暗发丝上下摆动，原位无静止副本")
                                         : QStringLiteral("山脊前的逆光细发上下摆动，原位无静止副本"));
        }
        // 月下金叶的保护区也约束落叶，防止只固定了底图，前景仍遮住五官或手。
        const ArtworkMotion::Field moon(Artwork::Moon,pattern);
        const QRect anchors[]={{220,67,64,92},{275,99,71,87},{140,152,72,32},
                               {164,192,67,32},{177,229,93,73},{282,193,52,31}};
        const auto moonStart=moon.render(0).image;
        bool anchoredMoon=true;
        int hairFrames=0,sleeveFrames=0,starFrames=0;
        for (int step=0;step<48;++step) {
            const auto frame=moon.render(step*.5).image;
            for (const QRect &r:anchors)
                anchoredMoon &= frame.copy(r)==pattern.copy(r);
            const auto moved=[&](QRect r){return frame.copy(r)!=moonStart.copy(r);};
            hairFrames+=moved({240,187,11,14}) && moved({394,221,16,24});
            sleeveFrames+=moved({94,242,33,35}) && moved({309,269,14,24});
            starFrames+=moved({94,63,3,3});
        }
        check(anchoredMoon,QStringLiteral("月下金叶两人脸部、肩甲、手和躯干整周期保持原图"));
        check(hairFrames>36 && sleeveFrames>36 && starFrames>30,
              QStringLiteral("月下金叶两人发束和衣袖随风摆动，星光明暗变化"));
        const ArtworkMotion::Field frost(Artwork::Frost,pattern);
        const auto frostStart=frost.render(0).image;
        const QRect fixedFrost[]={{305,32,103,99},{310,137,64,46},{290,188,87,82},
                                  {269,170,35,13},{391,162,24,36}};
        const QRect windFrost[]={{147,174,53,28},{445,205,21,21},{408,267,19,16},
                                 {242,226,27,27},{472,291,17,14},{20,278,43,21},{529,223,17,42}};
        bool frostStill=true;
        int breezeFrames=0;
        for (int step=0;step<48;++step) {
            const auto frame=frost.render(step*.5).image;
            for (const QRect &r:fixedFrost)
                frostStill &= frame.copy(r)==pattern.copy(r);
            bool moving=true;
            for (const QRect &r:windFrost)
                moving &= frame.copy(r)!=frostStart.copy(r);
            breezeFrames+=moving;
        }
        check(frostStill,QStringLiteral("霜华回澜脸部、脖颈、两肩和胸前保持原图"));
        check(breezeFrames>36,QStringLiteral("霜华回澜发束、两束流苏、两袖和左右水带随风变化"));
        // 用带竖纹的墙面和一枚亮点验证原画光斑确实移走，原位没有重复亮点。
        QImage wall(pattern.size(),QImage::Format_RGB32);
        for (int x=0;x<wall.width();++x)
            for (int y=0;y<wall.height();++y)
                wall.setPixel(x,y,qRgb(20+x%11,32+x%11,58+x%11));
        const auto cleanWall=wall.copy();
        for (int x=119;x<=123;++x)
            for (int y=89;y<=93;++y) wall.setPixel(x,y,qRgb(190,206,236));
        const ArtworkMotion::Field lights(Artwork::Frost,wall);
        const auto floated=lights.render(6).image;
        int brightPixels=0;
        for (int y=80;y<=104;++y)
            for (int x=98;x<114;++x) brightPixels+=qBlue(floated.pixel(x,y))>145;
        check(brightPixels>8 && qBlue(floated.pixel(121,91))<=qBlue(cleanWall.pixel(121,91))+3,
              QStringLiteral("霜华回澜原有光斑向左漂移，原位置恢复立柱底色"));
        // 头部保护区包含相邻衣袖的插值边缘，火叶和余烬也不能侵入。
        const ArtworkMotion::Field village(Artwork::Village,pattern);
        const QRect heads[]={{51,144,83,76},{426,185,66,67},{419,271,51,37}};
        bool fixedHeads=true;
        for (int step=0;step<48;++step) {
            const auto image=village.render(step*.5).image;
            for (const auto &r:heads) fixedHeads &= image.copy(r)==pattern.copy(r);
        }
        check(fixedHeads,QStringLiteral("木叶晴风左下粉发、右下黑发和白犬头部整周期保持原图"));
        bool ash=false,partial=false,late=false;
        for (int i=0;i<12;++i) {
            const auto first=VillageMotion::burn(i,.35),last=VillageMotion::burn(i,.94);
            ash |= first.heat>0 && last.consumed==1 && last.heat==0 && last.sparks==0;
            partial |= first.heat>0 && last.consumed<1 && last.heat>0;
            late |= first.heat==0 && last.heat>0 && last.consumed<.25;
        }
        check(ash && partial && late,QStringLiteral("木叶晴风红叶分别在途中燃尽、带火飞出和后程点燃"));
        QImage blackSky(pattern.size(),QImage::Format_RGB32);
        blackSky.fill(Qt::black);
        const ArtworkMotion::Field redLeaves(Artwork::Village,blackSky);
        const auto lit=redLeaves.render(6).image;
        int redCount=0,fireCount=0,greenCount=0;
        for (int y=0;y<lit.height();++y) {
            const auto *row=reinterpret_cast<const QRgb *>(lit.constScanLine(y));
            for (int x=0;x<lit.width();++x) {
                const auto rgb=row[x];
                redCount+=qRed(rgb)>135 && qGreen(rgb)<65;
                fireCount+=qRed(rgb)>165 && qGreen(rgb)>95;
                greenCount+=qGreen(rgb)>qRed(rgb)+20;
            }
        }
        check(redCount>90 && fireCount>30 && !greenCount,
              QStringLiteral("木叶晴风同时显示火红叶片和明亮火焰，无旧版绿叶"));
        const ArtworkMotion::Field team(Artwork::Team,pattern);
        const QRect protectedTeam[]={{66,131,46,46},{232,91,70,69},{418,117,38,39},
                                     {51,195,68,103},{213,172,101,53},{237,235,27,67},
                                     {401,171,76,124}};
        const QRect teamWind[]={{37,136,19,28},{239,55,51,21},{478,114,19,23},
                                {15,218,14,20},{151,195,25,36},{333,199,34,42},{506,234,23,27}};
        bool teamStill=true;
        int windFrames=0;
        const auto teamStart=team.render(0).image;
        for (int step=0;step<48;++step) {
            const auto frame=team.render(step*.5).image;
            for (const auto &r:protectedTeam) teamStill &= frame.copy(r)==pattern.copy(r);
            bool moving=true;
            for (const auto &r:teamWind) moving &= frame.copy(r)!=teamStart.copy(r);
            windFrames+=moving;
        }
        check(teamStill,QStringLiteral("焰光集结三张脸、躯干及结印的双手保持原图"));
        check(windFrames>36,QStringLiteral("焰光集结三人发梢和四处衣袖随风起伏"));
        // 黑底隔离火焰与火星。比较相邻帧亮点的上下邻域，避免只有亮灭、没有升腾。
        const ArtworkMotion::Field flames(Artwork::Team,blackSky);
        int rising=0,falling=0,fireFrames=0;
        auto prevFire=flames.render(0).image;
        for (int i=1;i<=48;++i) {
            const auto next=flames.render(i/12.).image;
            int hot=0,changedHeat=0;
            for (int y=7;y<81;++y) {
                for (int x=145;x<201;++x) {
                    const auto pixel=next.pixel(x,y);
                    hot+=qRed(pixel)>170 && qGreen(pixel)>95;
                    changedHeat+=qAbs(qGreen(pixel)-qGreen(prevFire.pixel(x,y)))>24;
                }
                if (y>56) continue;
                for (int x=226;x<306;++x) {
                    if (qRed(prevFire.pixel(x,y))<65) continue;
                    for (int dx=-1;dx<=1;++dx) {
                        rising+=qRed(next.pixel(x+dx,y-2));
                        falling+=qRed(next.pixel(x+dx,y+2));
                    }
                }
            }
            fireFrames+=hot>25 && changedHeat>45;
            prevFire=next;
        }
        check(fireFrames>36 && rising>2*falling,
              QStringLiteral("焰光集结火舌持续变亮变暗，火星总体向上飘动"));
        // 暮色微尘的两眉不等高，分别检查刘海下缘、鸟、首饰以及胸前背带。
        const ArtworkMotion::Field ember(Artwork::Ember,pattern);
        const QRect portraitStill[]={{226,82,76,63},{225,76,19,5},{266,70,28,9},
                                    {188,76,22,66},{224,117,98,70},{189,192,133,109},
                                    {322,165,36,33},{15,9,39,45},{225,1,72,17}};
        const QRect portraitWind[]={{241,51,21,17},{196,44,12,18},{324,44,22,50},
                                   {347,228,30,30},{366,300,25,8}};
        const auto calm=ember.render(0).image;
        bool fixedPortrait=true;
        int movingPortrait=0;
        for (int step=0;step<48;++step) {
            const auto frame=ember.render(step*.5).image;
            for (const auto &r:portraitStill) fixedPortrait &= frame.copy(r)==pattern.copy(r);
            bool moved=true;
            for (const auto &r:portraitWind) moved &= frame.copy(r)!=calm.copy(r);
            movingPortrait+=moved;
        }
        check(fixedPortrait,QStringLiteral("暮色微尘眉眼、脸、躯干、小鸟和左上标识整周期保持原图"));
        check(movingPortrait>36,QStringLiteral("暮色微尘刘海、两侧发梢和袖带上下的布料迎风摆动"));
        // 斜向的刘海下缘不能带动右眉，肩巾的位移需止于手指及上衣领口。
        const ArtworkMotion::Field dawn(Artwork::Dawn,pattern);
        const QRect dawnStill[]={{282,84,57,10},{311,78,24,6},{318,73,12,4},
                                 {297,97,41,30},{344,66,8,12},{347,108,19,27},
                                 {372,151,26,45},{226,173,45,52},{248,148,24,27},
                                 {324,195,44,46},{283,219,66,85},{95,258,72,48}};
        const QRect dawnWind[]={{281,56,24,18},{265,71,9,20},{358,71,7,21},{289,177,16,16}};
        const auto dawnStart=dawn.render(0).image;
        bool fixedDawn=true;
        int dawnFrames=0;
        for (int step=0;step<48;++step) {
            const auto frame=dawn.render(step*.5).image;
            for (const auto &r:dawnStill) fixedDawn &= frame.copy(r)==pattern.copy(r);
            bool moved=true;
            for (const auto &r:dawnWind) moved &= frame.copy(r)!=dawnStart.copy(r);
            dawnFrames+=moved;
        }
        check(fixedDawn,QStringLiteral("晨光浮影脸部、耳朵、手臂、躯干、腰带和水壶保持原图"));
        check(dawnFrames>36,QStringLiteral("晨光浮影刘海、耳边碎发和肩巾末端随风摆动"));
        // 黑底上比较两侧亮点的分布和总亮度，排除只在原地闪烁的情况。
        const auto dustDrifts=[&](int id,const QRect &side) {
            const ArtworkMotion::Field dust(id,blackSky);
            QBitArray trail(side.width()*side.height());
            int dim=side.width()*side.height()*255,bright=0,largest=0;
            for (double t:{0.,3.,6.,9.,12.,15.,18.,21.}) {
                const auto pixels=dust.render(t).image.copy(side);
                int total=0,points=0;
                for (int y=0;y<pixels.height();++y) {
                    const auto *row=reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
                    for (int x=0;x<pixels.width();++x) {
                        total+=qRed(row[x]);
                        if (qRed(row[x])>80) { trail.setBit(y*pixels.width()+x); ++points; }
                    }
                }
                dim=qMin(dim,total); bright=qMax(bright,total); largest=qMax(largest,points);
            }
            return largest>10 && trail.count(true)>2*largest && bright>1.1*dim;
        };
        check(dustDrifts(Artwork::Ember,{0,0,180,309}) && dustDrifts(Artwork::Ember,{410,0,140,309}),
              QStringLiteral("暮色微尘左右背景的暖色光点缓慢漂移，明暗交替"));
        check(dustDrifts(Artwork::Dawn,{0,0,170,309}) && dustDrifts(Artwork::Dawn,{450,0,100,309}),
              QStringLiteral("晨光浮影左右背景的金色光点缓慢漂移，明暗交替"));
        // 绯衣星河使用 4:3 的原图坐标，同时验证主窗口宽屏裁切。坐标纹理避开夜空色键。
        QImage bondPattern(800,600,QImage::Format_RGB32);
        for (int y=0;y<600;++y)
            for (int x=0;x<800;++x)
                bondPattern.setPixel(x,y,qRgb(165+7*x%87,11*y%256,(x+y)%95));
        const QRect fixedBond[]={{96,205,154,109},{147,319,100,75},{363,112,42,37},
            {364,164,42,42},{355,254,98,50},{370,344,46,109},{605,238,95,95},
            {607,348,36,50},{220,407,51,29},{521,251,20,116}};
        const QRect movingBond[]={{23,148,45,95},{745,116,44,107},{340,164,10,38},
                                  {425,169,10,40},{302,316,34,105},{454,330,24,80}};
        bool anchoredBond=true,windBond=true;
        for (const QRect &crop:{bondPattern.rect(),QRect(0,12,800,450)}) {
            const auto base=bondPattern.copy(crop);
            const ArtworkMotion::Field bond(Artwork::Bond,base,{0,crop.y()/600.,1,crop.height()/600.});
            const auto start=bond.render(0).image;
            int moving=0;
            for (int step=0;step<24;++step) {
                const auto frame=bond.render(step).image;
                for (auto r:fixedBond) {
                    r.translate(-crop.topLeft());
                    anchoredBond &= frame.copy(r)==base.copy(r);
                }
                bool all=true;
                for (auto r:movingBond) {
                    r.translate(-crop.topLeft());
                    all &= frame.copy(r)!=start.copy(r);
                }
                moving+=all;
            }
            windBond &= moving>18;
        }
        check(anchoredBond,QStringLiteral("绯衣星河原构图和宽屏中三张脸、躯干、双手和腰结保持静止"));
        check(windBond,QStringLiteral("绯衣星河两侧黑发、中央银发和双袖在两种画幅下均随风摆动"));
        // 在夜空中放入原画光斑，检查光心移动、原位消退和明暗变化。
        QImage night(800,600,QImage::Format_RGB32);
        night.fill(qRgb(28,48,88));
        {
            QPainter p(&night);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawEllipse(QPoint(51,415),11,11);
        }
        const ArtworkMotion::Field starsBond(Artwork::Bond,night);
        const auto lowStar=starsBond.render(0).image,highStar=starsBond.render(12).image;
        const auto peak=starsBond.render(2).image,dimStar=starsBond.render(6).image;
        check(qRed(lowStar.pixel(51,437))>130 && qRed(lowStar.pixel(51,415))<80 &&
              qRed(highStar.pixel(51,393))>130 && qRed(highStar.pixel(51,437))<80 &&
              qRed(peak.pixel(58,434))>qRed(dimStar.pixel(66,415))+60,
              QStringLiteral("绯衣星河原有光斑漂移并交替明灭，原位置没有静止副本"));
        // 乘风启航的动作按完整原画定位。整片橙发都要静止，仅测眼睛会漏掉头部缩放。
        QImage voyagePattern(960,600,QImage::Format_RGB32);
        for (int y=0;y<voyagePattern.height();++y)
            for (int x=0;x<voyagePattern.width();++x)
                voyagePattern.setPixel(x,y,qRgb(x*11%255,y*17%255,(x+y)*7%255));
        const QRect fixedVoyage[]={{473,16,99,97},{577,44,66,83},{230,20,72,75},
            // 右上侧脸与长鼻分开比对，鼻梁上方露出的云属于背景。
            {405,111,69,75},{744,45,49,72},{790,61,27,12},{644,307,49,48},{242,114,85,55},
            {519,113,31,39},{581,207,27,36},{359,192,53,39},{519,211,36,48},
            {664,437,76,64},{759,152,66,110},{523,428,9,11},
            // 覆盖整段手臂和宽袖，并检查云层旁的刀柄、海鸥及两侧画框。
            {175,112,192,116},{448,184,109,98},{487,157,164,46},{609,179,77,72},
            {483,369,367,174},{755,161,100,43},{104,93,35,17},{807,82,34,28},
            {39,58,6,141},{931,76,5,91}};
        const QRect movingVoyage[]={{680,124,43,17},{707,178,26,28}};
        bool anchoredVoyage=true,windVoyage=true;
        for (const auto &crop:{voyagePattern.rect(),QRect(0,5,960,540)}) {
            const auto base=voyagePattern.copy(crop);
            const ArtworkMotion::Field voyage(Artwork::Voyage,base,{0,crop.y()/600.,1,crop.height()/600.});
            const auto first=voyage.render(0).image;
            int changed=0;
            for (int step=0;step<24;++step) {
                const auto frame=voyage.render(step).image;
                for (const auto &r:fixedVoyage)
                    anchoredVoyage &= frame.copy(r.translated(-crop.topLeft()))==voyagePattern.copy(r);
                bool moving=true;
                for (const auto &r:movingVoyage) {
                    const auto rect=r.translated(-crop.topLeft());
                    moving &= frame.copy(rect)!=first.copy(rect);
                }
                changed+=moving;
            }
            windVoyage &= changed>=20 && first==voyage.render(24).image;
        }
        check(anchoredVoyage,QStringLiteral("乘风启航头部、衣袖、手臂及云层边缘的前景取样区静止"));
        check(windVoyage,QStringLiteral("乘风启航两种画幅的蓝发随风摆动并无缝循环"));
        // 在左右两片云中标记竖线。跨越循环点后亮线应继续右移，不能只是原地明灭。
        voyagePattern.fill(Qt::black);
        for (int y=80;y<=108;++y)
            for (int x:{74,889}) voyagePattern.setPixel(x,y,qRgb(255,0,0));
        const ArtworkMotion::Field clouds(Artwork::Voyage,voyagePattern);
        const auto before=clouds.render(22).image,after=clouds.render(2).image;
        auto cloudPeak=[](const QImage &frame,int center) {
            int best=0,pos=-1;
            for (int x=center-8;x<=center+8;++x) {
                const auto pixel=frame.pixel(x,94);
                const int signal=qRed(pixel)-qBlue(pixel);
                if (signal>best) { best=signal; pos=x; }
            }
            return pos;
        };
        bool drifting=true;
        for (int x:{74,889}) {
            const int start=cloudPeak(before,x);
            drifting &= start>=0 && cloudPeak(after,x)>=start+1;
        }
        check(drifting,QStringLiteral("乘风启航左右云层跨循环接缝持续向右流动"));
        // 发梢下方的留白只有一颗光点。在纯色背景上独立检测光心行程和峰值变化。
        voyagePattern.fill(Qt::black);
        const ArtworkMotion::Field glints(Artwork::Voyage,voyagePattern);
        int brightest=0,dimmest=255,leftmost=960,rightmost=0;
        for (int step=0;step<24;++step) {
            const auto frame=glints.render(step).image;
            int peak=0,center=0;
            for (int y=216;y<258;++y)
                for (int x=683;x<720;++x) {
                    const int value=qBlue(frame.pixel(x,y));
                    if (value>peak) { peak=value; center=x; }
                }
            brightest=qMax(brightest,peak);
            dimmest=qMin(dimmest,peak);
            if (peak>32) { leftmost=qMin(leftmost,center); rightmost=qMax(rightmost,center); }
        }
        check(brightest-dimmest>120 && rightmost-leftmost>7,
              QStringLiteral("乘风启航背景光点在留白内缓慢漂移并明灭"));
        const ArtworkMotion::Field sea(Artwork::Surf,pattern);
        check(SceneRaster::crop({800,600},{1920,1080},Artwork::Bond)==QRect(0,12,800,450),
              QStringLiteral("四比三原图宽屏裁切保留头顶"));
        // 整周期检查星光以外的所有像素，避免再次带动人物、云层或浪面。
        const auto stars=ArtworkMotion::layers(Artwork::Surf).stars;
        QRegion fixedArea(pattern.rect());
        for (const auto &point:stars)
            fixedArea-=QRect(point.toPoint()-QPoint(6,6),QSize(13,13));
        const auto firstSky=sea.render(0);
        bool still=true,anchored=true;
        for (int step=0;step<48;++step) {
            const auto frame=sea.render(step*.5);
            anchored &= frame.dirty==firstSky.dirty;
            for (const auto &rect:fixedArea) {
                for (int y=rect.top();y<=rect.bottom();++y) {
                    const auto *row=reinterpret_cast<const QRgb *>(frame.image.constScanLine(y));
                    const auto *src=reinterpret_cast<const QRgb *>(pattern.constScanLine(y));
                    still &= std::equal(row+rect.left(),row+rect.right()+1,src+rect.left());
                }
            }
        }
        check(still,QStringLiteral("逐浪晴空星光以外的画面整周期保持原图"));
        check(anchored && !stars.isEmpty() && firstSky.image!=sea.render(1).image,
              QStringLiteral("逐浪晴空仅星光明暗变化，光晕位置和范围不变"));
    }
    for(int i=4;i<Theme::presetCount;++i){
        const auto id=QString::number(i);
        AppearanceDialog dialog(configFile,&window);
        dialog.show();
        auto *tabs=dialog.findChild<QTabWidget *>("themeTabs");
        auto *toggle=dialog.findChild<QCheckBox *>("darkMode");
        if (i%2) toggle->click();
        tabs->setCurrentIndex(1);
        dialog.findChild<QPushButton *>("preset"+id)->click();
        auto *preview=dialog.findChild<ThemeCanvas *>("scenePreview");
        QTest::qWait(110);
        auto *backdrop=window.findChild<WindowScene *>();
        check(waitFor([&]{return backdrop->backdropSize()==SceneRaster::target(window.size(),
                      window.devicePixelRatioF(),0);},3500),
              QStringLiteral("异步背景缓存达到窗口物理分辨率 %1").arg(i));
        // Windows 在切换模态窗口时可能先发送失焦事件。只有前台预览才应该播放。
        dialog.activateWindow();
        const bool active=QTest::qWaitForWindowActive(&dialog,2500);
        const auto first=preview->grab().toImage();
        const bool moving=waitFor([&]{return first!=preview->grab().toImage();},1200);
        if (!active || !moving) qWarning()<<"Preview"<<i<<"active"<<active<<"moving"<<moving;
        check(active && Theme::current().preset==i && preview->previewReady() &&
              preview->isVisible() && moving,
              QStringLiteral("动态主题资源可用，画面随时间变化 %1").arg(i));
        if (i==Artwork::Surf) {
            auto *gallery=dialog.findChild<QScrollArea *>("themeGallery");
            auto *chosen=dialog.findChild<QPushButton *>("preset"+id);
            check(gallery && gallery->viewport()->rect().contains(chosen->mapTo(gallery->viewport(),chosen->rect().center())),
                  QStringLiteral("主题画廊自动滚动到最后一组插画"));
        }
        if (capture) {
            constexpr quint64 gb=1ULL<<30;
            window.findChild<Sidebar *>()->setDiskUsage({500*gb,180*gb,320*gb,64.0});
            window.grab().save("build/gallery15/window-"+id+".jpg","JPEG",90);
            if(i==4 || i==7 || i==13 || i==22) dialog.grab().save("build/gallery15/picker-"+id+".png");
        }
        if (capture && !Artwork::layered(i)) {
            // 只导出实际 Qt 动效的透明图层，预览页复用原始插画。
            QImage sheet(480*12,192*6,QImage::Format_ARGB32_Premultiplied);
            sheet.fill(Qt::transparent);
            QPainter painter(&sheet);
            painter.setRenderHint(QPainter::Antialiasing);
            for(int frame=0;frame<72;++frame) {
                painter.save();
                painter.translate(frame%12*480,frame/12*192);
                painter.setClipRect(0,0,480,192);
                ThemeCanvas::motion(painter,i,480,192,frame/12.);
                painter.restore();
            }
            painter.end();
            sheet.save("build/gallery15/motion-"+id+".png");
        }
        auto *motion=dialog.findChild<QCheckBox *>("motionEnabled");
        motion->click();
        const auto still=preview->grab().toImage();
        if (i==7) {
            window.resize(1120,720);
            QTest::qWait(100);
            check(window.width()==1120 && window.height()==720 &&
                  !window.findChild<ThemeCanvas *>("summaryView")->isVisible() &&
                  !window.findChild<ThemeCanvas *>("sidebarView")->isVisible() &&
                  window.findChild<WindowScene *>()->size()==window.size(),
                  QStringLiteral("最小窗口保留动态场景和操作区"));
            if (capture) window.grab().save("build/gallery15/small.png");
            window.resize(1280,820);
        }
        QTest::qWait(100);
        check(!Theme::current().motion && still==preview->grab().toImage(),
              QStringLiteral("关闭动效后画面静止 %1").arg(i));
        dialog.reject();
    }
    {
        const auto original=Theme::current();
        auto opts=original;
        // 在真实前台窗口验证动态帧能够从工作线程交回界面，且关闭后没有迟到的帧。
        {
            opts.preset=Artwork::Surf;
            Theme::apply(opts);
            window.activateWindow();
            auto *layer=window.findChild<WindowScene *>();
            bool ready=waitFor([&]{return layer->running() && !layer->backdropSize().isEmpty();},4000);
            const auto first=layer->grab().toImage();
            check(ready && waitFor([&]{return first!=layer->grab().toImage();},2000),
                  QStringLiteral("内置分层画面在主窗口异步合成并持续播放"));
            opts.motion=false;
            Theme::apply(opts);
            const auto still=layer->grab().toImage();
            QTest::qWait(200);
            check(!layer->running() && still==layer->grab().toImage(),QStringLiteral("关闭分层插画动效后异步帧不会覆盖静态图"));
            opts.motion=true;
        }
        opts.preset=6;
        Theme::apply(opts);
        window.activateWindow();
        auto *scene=window.findChild<WindowScene *>();
        QTest::qWait(300);
        check(scene && scene->running() && window.findChildren<WindowScene *>().size()==1,
              QStringLiteral("主窗口仅有一个动态背景，前台启动"));
        bool animated=true;
        for(int page=0;page<PageCount;++page) {
            // 只切换视图，避免触发真实硬件探测和卸载项枚举。
            pages->setCurrentIndex(page);
            window.findChild<Sidebar *>()->setCurrentPage(page);
            QTest::qWait(80);
            // 单独 grab 透明子控件会丢失父窗口的背景，需在合成后比较各自区域。
            const auto side=window.findChild<Sidebar *>()->geometry();
            const auto body=pages->geometry();
            const auto first=window.grab().toImage();
            QTest::qWait(320);
            const auto second=window.grab().toImage();
            const bool sideMoves=first.copy(side)!=second.copy(side);
            const bool bodyMoves=first.copy(body)!=second.copy(body);
            if (!sideMoves || !bodyMoves) qWarning()<<"page"<<page<<"sidebar"<<sideMoves<<"body"<<bodyMoves;
            animated &= sideMoves && bodyMoves;
            if(capture) {
                constexpr quint64 gb=1ULL<<30;
                window.findChild<Sidebar *>()->setDiskUsage({500*gb,180*gb,320*gb,64.0});
                window.grab().save("build/gallery15/page-"+QString::number(page)+".png");
            }
        }
        check(animated,QStringLiteral("八个功能页和侧栏均有可见动效"));
        pages->setCurrentIndex(PageClean);
        window.findChild<Sidebar *>()->setCurrentPage(PageClean);
#ifdef Q_OS_WIN
        if (capture) {
            for (bool play:{true,false}) {
                opts.motion=play;
                Theme::apply(opts);
                QTest::qWait(300);
                QElapsedTimer elapsed;
                elapsed.start();
                const auto cpu=cpuTime();
                QTest::qWait(3000);
                const auto used=cpuTime()-cpu;
                qWarning()<<"CPU sample: motion"<<play<<"running"<<scene->running()
                          <<"CPU ms"<<used/10000.0<<"wall ms"<<elapsed.elapsed();
            }
        }
#endif
        opts.motion=false;
        Theme::apply(opts);
        QTest::qWait(120);
        const auto still=window.grab(pages->geometry()).toImage();
        QTest::qWait(200);
        check(!scene->running() && still==window.grab(pages->geometry()).toImage(),QStringLiteral("关闭动效保留静态全景，计时器停止"));
        opts.motion=true;
        Theme::apply(opts);
        window.showMinimized();
        QTest::qWait(150);
        check(!scene->running(),QStringLiteral("最小化暂停背景"));
        window.showNormal();
        window.activateWindow();
        QTest::qWait(240);
        check(scene->running(),QStringLiteral("恢复到前台继续播放"));
        Theme::apply(original);
        check(!scene->running(),QStringLiteral("传统主题释放动态全景"));
    }
    {
        AppearanceDialog dialog(configFile,&window);
        dialog.findChild<QTabWidget *>("themeTabs")->setCurrentIndex(1);
        dialog.findChild<QPushButton *>("preset8")->click();
        dialog.findChild<QCheckBox *>("motionEnabled")->click();
        dialog.findChild<QCheckBox *>("darkMode")->click();
        dialog.findChild<QPushButton *>("preset2")->click();
        dialog.accept();
        waitSaved(dialog);
        Theme::load(configFile);
        check(Theme::current().preset==2 && !Theme::current().motion &&
              Theme::profile(configFile,false).preset==8,QStringLiteral("两种模式预设与动效开关持久化"));
        Theme::Options night;
        night.dark=true; night.preset=3;
        Theme::storeProfile(configFile,night);
        Theme::save(configFile,{});
    }
    for (int i=0;i<4;i++) {
        AppearanceDialog dialog(configFile,&window);
        dialog.show();
        QTest::qWait(70);
        dialog.findChild<QPushButton *>("preset"+QString::number(i))->click();
        auto *box=dialog.findChild<QCheckBox *>("darkMode");
        if (box->isChecked()!=(i==3)) box->click();
        check(Theme::current().preset==i && Theme::current().dark==(i==3),QStringLiteral("主题预览 %1").arg(i));
        if (qEnvironmentVariableIsSet("CLOUDCLEAN_CAPTURE_TESTS") && i==0)
            dialog.grab().save("build/appearance.png");
        findButtonByPrefix(&dialog,"应用主题")->click();
        waitSaved(dialog);
        QTest::qWait(120);
        if (capture) {
            constexpr quint64 gb = 1ULL<<30;
            window.findChild<Sidebar *>()->setDiskUsage({500*gb,180*gb,320*gb,64.0});
            window.grab().save("build/theme-"+QString::number(i)+".png");
        }
    }
    Theme::load(configFile);
    check(Theme::current().dark && Theme::current().preset==3,QStringLiteral("深色预设保存与重载"));
    {
        const auto actual=window.grab().toImage();
        const auto pos=pages->mapTo(&window,QPoint(10,10))*window.devicePixelRatioF();
        check(actual.rect().contains(pos) && qGray(actual.pixel(pos))<80 &&
              cleanPage->styleSheet()==Theme::compile(Theme::current()) &&
              window.findChild<Sidebar *>()->styleSheet()==cleanPage->styleSheet(),
              QStringLiteral("深色标题区、当前页面和侧边栏同步换肤"));
    }
    auto custom=Theme::current();
    custom.accent=QColor("#C65F2D"); custom.header=QColor("#162A39"); custom.radius=4;
    Theme::save(configFile,custom);
    Theme::load(configFile);
    check(Theme::current().accent==custom.accent && Theme::corners()==4,QStringLiteral("自定义强调色与圆角保存"));
    {
        AppearanceDialog dialog(configFile,&window);
        dialog.findChild<QTabWidget *>("themeTabs")->setCurrentIndex(1);
        dialog.findChild<QTabWidget *>("themeTabs")->setCurrentIndex(0);
        check(Theme::current().header==custom.header && Theme::corners()==4,QStringLiteral("跨主题分栏预览保留草稿"));
        dialog.findChild<QPushButton *>("preset1")->click();
        dialog.reject();
        check(Theme::current().header==custom.header && Theme::corners()==4,QStringLiteral("取消预览恢复原自定义配色"));
    }
    Theme::save(configFile,{});
    check(tree->topLevelItemCount() == 3, QStringLiteral("清理树包含 3 个非空分类"), QString::number(tree->topLevelItemCount()));
    QTreeWidgetItem *sysTemp = findTopItemByName(tree, QStringLiteral("系统临时文件"));
    QTreeWidgetItem *userTemp = findTopItemByName(tree, QStringLiteral("用户临时文件"));
    QTreeWidgetItem *browser = findTopItemByName(tree, QStringLiteral("浏览器缓存"));
    check(sysTemp && userTemp && browser, QStringLiteral("分类名称与规则顺序一致（系统临时文件 / 用户临时文件 / 浏览器缓存）"));

    // 注意：必须在 cleanPage 范围内查找，注册表页也有一个隐藏的“一键清理”按钮。
    QPushButton *cleanButton = findButtonByPrefix(cleanPage, QStringLiteral("  一键清理"));
    QPushButton *selectNoneButton = findButtonByPrefix(cleanPage, QStringLiteral("全不选"));
    check(cleanButton != nullptr && selectNoneButton != nullptr, QStringLiteral("找到“一键清理”与“全不选”按钮"));
    check(cleanButton && cleanButton->isEnabled() && cleanButton->text() == QStringLiteral("  一键清理 (10.5 MB)"),
          QStringLiteral("初始汇总：已全选 10.5 MB（含 sample.tmp 共 7 个文件）"),
          cleanButton ? cleanButton->text() : QString());

    QTreeWidgetItem *winTempFolder = sysTemp ? findChildItemByName(sysTemp, QStringLiteral("Windows 临时文件夹")) : nullptr;
    check(winTempFolder != nullptr, QStringLiteral("系统临时文件下包含“Windows 临时文件夹”"));
    check(winTempFolder && winTempFolder->childCount() == 1 && !winTempFolder->isExpanded(),
          QStringLiteral("文件夹默认收起，仅带 1 个占位子项（懒加载，尚未创建 4,500+ 文件行中的任何一行）"));
    check(sysTemp && sysTemp->isExpanded(), QStringLiteral("分类默认展开"));
    check(winTempFolder && winTempFolder->data(0, CheckDelegate::SecondaryRole).toString().contains(QStringLiteral("Temp")),
          QStringLiteral("文件夹行展示实际清理目录"), winTempFolder ? winTempFolder->data(0, CheckDelegate::SecondaryRole).toString() : QString());

    // ---------------- 展开文件夹 ----------------
    section(QStringLiteral("2. 点击箭头展开文件夹（懒加载文件行）"));
    QTreeWidgetItem *userFolder = userTemp ? userTemp->child(0) : nullptr;
    check(userFolder != nullptr && userFolder->childCount() == 1, QStringLiteral("用户临时文件夹初始同样只有占位子项"));

    auto clickRow = [tree](QTreeWidgetItem *item, int x) {
        const QRect rect = tree->visualRect(tree->indexFromItem(item));
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(x, rect.center().y()));
        QTest::qWait(80);
    };
    // 文件夹行：箭头中心 x = 42；复选框中心 x = 62（与 CheckDelegate::layoutRow 的布局常量一致）
    clickRow(winTempFolder, 42);
    check(winTempFolder->isExpanded(), QStringLiteral("点击箭头后文件夹展开"));
    check(winTempFolder->childCount() == 4, QStringLiteral("展开后列出文件夹内全部 4 个文件"), QString::number(winTempFolder->childCount()));
    const QStringList fileOrder = [winTempFolder]() {
        QStringList names;
        for (int i = 0; i < winTempFolder->childCount(); ++i) {
            names << winTempFolder->child(i)->text(0);
        }
        return names;
    }();
    check(fileOrder.size() == 4 && fileOrder.at(0) == QStringLiteral("alpha.tmp") && fileOrder.at(1) == QStringLiteral("beta.tmp")
              && fileOrder.at(2) == QStringLiteral("gamma.tmp") && fileOrder.at(3) == QStringLiteral("sample.tmp"),
          QStringLiteral("文件按大小降序展示（alpha 2.0 MB → beta 1.0 MB → gamma 512 KB → sample.tmp）"),
          fileOrder.join(QStringLiteral(" / ")));
    QTreeWidgetItem *gammaItem = winTempFolder->child(2);
    check(gammaItem->data(0, CheckDelegate::SecondaryRole).toString().startsWith(QStringLiteral("…/")),
          QStringLiteral("子目录文件显示相对子目录（…/sub）"), gammaItem->data(0, CheckDelegate::SecondaryRole).toString());
    check(winTempFolder->child(0)->data(0, CheckDelegate::SecondaryRole).toString().isEmpty(),
          QStringLiteral("根目录下的文件不重复显示目录"));

    // ---------------- 勾选联动 ----------------
    section(QStringLiteral("3. 单个文件 / 文件夹 / 全不选的勾选联动"));

    // 取消勾选 alpha.tmp（2.0 MB）
    clickRow(winTempFolder->child(0), 62);
    check(winTempFolder->child(0)->data(0, CheckDelegate::CheckRole).toInt() == 0, QStringLiteral("点击复选框取消勾选 alpha.tmp"));
    check(winTempFolder->data(0, CheckDelegate::CheckRole).toInt() == 2, QStringLiteral("文件夹行变为半选状态"));
    check(sysTemp && sysTemp->data(0, CheckDelegate::CheckRole).toInt() == 2, QStringLiteral("所属分类行同步变为半选状态"));
    check(cleanButton && cleanButton->text() == QStringLiteral("  一键清理 (8.5 MB)"),
          QStringLiteral("汇总大小随勾选实时更新为 8.5 MB"), cleanButton ? cleanButton->text() : QString());

    // 点击“全不选”
    QTest::mouseClick(selectNoneButton, Qt::LeftButton);
    QTest::qWait(100);
    check(cleanButton && !cleanButton->isEnabled(), QStringLiteral("全不选后“一键清理”按钮禁用"));
    check(winTempFolder->data(0, CheckDelegate::CheckRole).toInt() == 0
              && sysTemp->data(0, CheckDelegate::CheckRole).toInt() == 0,
          QStringLiteral("全不选后文件夹与分类复选框均为未选状态"));

    // 只点击文件夹复选框（62, center）→ 全选该文件夹内 4 个文件（2 MB + 1 MB + 512 KB + 100 B ≈ 3.5 MB）
    clickRow(winTempFolder, 62);
    check(winTempFolder->data(0, CheckDelegate::CheckRole).toInt() == 1, QStringLiteral("点击文件夹复选框全选该文件夹"));
    check(winTempFolder->child(2)->data(0, CheckDelegate::CheckRole).toInt() == 1, QStringLiteral("文件夹内文件行同步变为已勾选"));
    check(cleanButton && cleanButton->isEnabled() && cleanButton->text() == QStringLiteral("  一键清理 (3.5 MB)"),
          QStringLiteral("仅选中 Windows 临时文件夹时按钮显示 3.5 MB"),
          cleanButton ? cleanButton->text() : QString());
    check(userFolder && userFolder->data(0, CheckDelegate::CheckRole).toInt() == 0, QStringLiteral("其他文件夹保持未选状态"));

    // ---------------- 一键清理完整流程 ----------------
    section(QStringLiteral("4. 一键清理：确认弹窗 → 清理进度 → 结果弹窗 → 手动重新扫描"));
    DialogAutoCloser closer;
    const QString alphaPath = QDir::cleanPath(winTemp + QStringLiteral("/alpha.tmp"));
    const QString betaPath = QDir::cleanPath(winTemp + QStringLiteral("/beta.tmp"));
    const QString gammaPath = QDir::cleanPath(winTemp + QStringLiteral("/sub/gamma.tmp"));
    const QString samplePath = QDir::cleanPath(winTemp + QStringLiteral("/sample.tmp"));

    QTest::mouseClick(cleanButton, Qt::LeftButton);
    const bool cleaned = waitFor([&]() {
        return !QFileInfo::exists(alphaPath) && !QFileInfo::exists(betaPath) && !QFileInfo::exists(gammaPath)
               && !QFileInfo::exists(samplePath) && closer.clicked >= 2;
    }, 25000);
    check(cleaned, QStringLiteral("确认弹窗与结果弹窗均被自动确认，所选文件完成清理"), QStringLiteral("自动点击弹窗 %1 次").arg(closer.clicked));
    const bool idle=waitFor([&]() { return !cleanPage->isBusy() && startScan->isVisible(); }, 5000);
    if (!idle || tree->topLevelItemCount()) qWarning()<<"After cleanup window"<<window.isVisible()
        <<"page"<<pages->currentIndex()<<"busy"<<cleanPage->isBusy()<<"rows"<<tree->topLevelItemCount()
        <<"start visible to page"<<startScan->isVisibleTo(cleanPage);
    check(idle && tree->topLevelItemCount()==0,QStringLiteral("清理后清空旧快照，等待用户手动扫描"));
    QTest::mouseClick(startScan, Qt::LeftButton);
    check(waitFor([&]() { return !cleanPage->isBusy() && tree->topLevelItemCount() > 0; }, 20000),
          QStringLiteral("手动重新扫描后结果可用"));

    check(closer.titles.contains(QStringLiteral("确认清理垃圾文件？")), QStringLiteral("清理前弹出确认对话框（标题：确认清理垃圾文件？）"),
          closer.titles.join(QStringLiteral(" / ")));
    check(closer.titles.contains(QStringLiteral("清理完成")), QStringLiteral("清理后弹出结果对话框（标题：清理完成）"));
    bool headlineOk = false;
    for (const QString &text : closer.allTexts) {
        if (text.contains(QStringLiteral("已清理 4 个文件，释放 3.5 MB"))) {
            headlineOk = true;
        }
    }
    check(headlineOk, QStringLiteral("结果摘要准确：已清理 4 个文件，释放 3.5 MB"));

    check(!QFileInfo::exists(alphaPath) && !QFileInfo::exists(betaPath) && !QFileInfo::exists(gammaPath) && !QFileInfo::exists(samplePath),
          QStringLiteral("Windows 临时文件夹内 4 个文件全部被删除"));
    check(!QDir(winTemp + QStringLiteral("/sub")).exists() && QDir(winTemp).exists(),
          QStringLiteral("空的 sub 子目录被回收，清理目标根目录 Temp 保留"));
    check(QFileInfo::exists(serviceTemp), QStringLiteral("未勾选的 service.tmp 保持不变"));
    check(QFileInfo::exists(localTemp) && QFileInfo::exists(chromeCache) && QFileInfo::exists(bookmarks),
          QStringLiteral("未勾选的用户临时文件、浏览器缓存与书签文件全部保留"));

    waitFor([&]{return QFile::exists(config.historyFile);},3000);
    QFile historyFile(config.historyFile);
    bool historyOk = false;
    qint64 recordedFreed = 0;
    if (historyFile.open(QIODevice::ReadOnly)) {
        const QJsonArray array = QJsonDocument::fromJson(historyFile.readAll()).array();
        for (const QJsonValue &value : array) {
            const QJsonObject obj = value.toObject();
            if (obj.value(QStringLiteral("type")).toString() == QStringLiteral("垃圾清理")) {
                historyOk = true;
                recordedFreed = static_cast<qint64>(obj.value(QStringLiteral("freedBytes")).toDouble());
            }
        }
        historyFile.close();
    }
    const qint64 expectedFreedBytes = 2LL * 1024 * 1024 + 1024 * 1024 + 512 * 1024 + 100;
    check(historyOk && recordedFreed == expectedFreedBytes,
          QStringLiteral("清理历史写入 history.json，freedBytes 与实际释放字节一致"),
          QStringLiteral("%1 字节（预期 %2）").arg(recordedFreed).arg(expectedFreedBytes));

    // 重新扫描后的界面状态：只剩 3 个文件（serviceTemp 8 KB + user.tmp 3 MB + f_000001 4 MB = 7.0 MB）
    QTest::qWait(300);
    check(tree->topLevelItemCount() == 3, QStringLiteral("重扫后分类数量仍为 3（系统临时文件仅剩 服务临时文件）"));
    check(cleanButton && cleanButton->isEnabled() && cleanButton->text() == QStringLiteral("  一键清理 (7.0 MB)"),
          QStringLiteral("重扫后汇总大小更新为 7.0 MB"),
          cleanButton ? cleanButton->text() : QString());

    // ---------------- 搜索过滤 ----------------
    section(QStringLiteral("5. 搜索过滤"));
    cleanPage->setFilterText(QStringLiteral("user.tmp"));
    QTest::qWait(150);
    check(cleanButton->text().contains("3.0 MB"), QStringLiteral("搜索时清理按钮仅统计命中文件"));
    QTreeWidgetItem *sysTempAfter = tree->topLevelItem(0);
    QTreeWidgetItem *userTempAfter = tree->topLevelItem(1);
    QTreeWidgetItem *browserAfter = tree->topLevelItem(2);
    check(sysTempAfter->isHidden() && browserAfter->isHidden() && !userTempAfter->isHidden(),
          QStringLiteral("输入 user.tmp 后仅显示命中的“用户临时文件”分类"));
    QTreeWidgetItem *userFolderAfter = userTempAfter->child(0);
    check(userFolderAfter->isExpanded() && visibleChildCount(userFolderAfter) == 1
              && userFolderAfter->child(0)->text(0) == QStringLiteral("user.tmp"),
          QStringLiteral("命中的文件夹自动展开，只保留 user.tmp 行"), QString::number(visibleChildCount(userFolderAfter)));

    cleanPage->setFilterText(QString());
    QTest::qWait(150);
    check(cleanButton->text().contains("7.0 MB"), QStringLiteral("清空搜索后恢复完整勾选范围"));
    check(!sysTempAfter->isHidden() && !userTempAfter->isHidden() && !browserAfter->isHidden(),
          QStringLiteral("清空搜索后所有分类恢复显示"));
    check(!userFolderAfter->isExpanded(), QStringLiteral("清空搜索后文件夹恢复收起状态"));

    // ---------------- 注册表页（只读扫描）与硬件页（后台检测） ----------------
    section(QStringLiteral("6. 注册表页与硬件页的后台管线"));
    RegistryPage *registryPage = window.findChild<RegistryPage *>();
    QTreeWidget *registryTree = window.findChild<QTreeWidget *>(QStringLiteral("registryTree"));
    check(registryPage != nullptr && registryTree != nullptr, QStringLiteral("主窗口包含注册表清理页与注册表树"));
    if (registryPage) {
        registryPage->startScan();
        const bool regDone = waitFor([registryPage]() { return !registryPage->isBusy(); }, 25000);
        QTest::qWait(150);
        check(regDone && registryTree && !registryTree->topLevelItemCount(),
              QStringLiteral("沙盒禁用真实注册表，列表为空"));
    }

    HardwarePage *hardwarePage = window.findChild<HardwarePage *>();
    QTabBar *hwTabs = window.findChild<QTabBar *>(QStringLiteral("hwTabs"));
    check(hardwarePage != nullptr && hwTabs != nullptr && hwTabs->count() == 10,
          QStringLiteral("硬件页包含 10 个子标签（概览 / 处理器 / 内存条 / 显卡 / 声卡 / 网卡 / 主板 / 显示器 / 硬盘 / Systeminfo）"));
    if (hardwarePage) {
        hardwarePage->ensureDetected();
        const bool hwDone = waitFor([hardwarePage]() {
            for (QLabel *label : hardwarePage->findChildren<QLabel *>()) {
                if (label->text().contains(QStringLiteral("Build"))) {
                    return true; // 概览卡片的系统行（如 "Microsoft Windows 10 专业版 Build 19045.6093 64 位"）已填充
                }
            }
            return false;
        }, 20000);
        check(hwDone, QStringLiteral("硬件后台检测完成并填充到界面（概览系统行已更新）"));
    }

    // ---------------- 历史页展示 ----------------
    section(QStringLiteral("7. 清理记录页展示"));
    HistoryPage *historyPage = window.findChild<HistoryPage *>();
    check(historyPage != nullptr, QStringLiteral("主窗口包含清理记录页"));
    if (historyPage) {
        historyPage->reload();
        auto *list=historyPage->findChild<QListWidget *>("historyList");
        const bool hasRecordLabel=list && waitFor([&] {
            return !list->findItems(QStringLiteral("已清理 4 个文件"),Qt::MatchContains).isEmpty();
        },3000);
        check(hasRecordLabel, QStringLiteral("清理记录页展示刚写入的“已清理 4 个文件，释放 3.5 MB”记录"));
    }

    // ---------------- 硬件详情页排版数据（第 2 次优化需求的回归检查） ----------------
    section(QStringLiteral("8. 硬件详情页排版数据（内存/显示器分栏、显卡/网卡/硬盘分组、IP 每行 4 个、分区归属）"));
    {
        HardwareInfo hw;

        // 内存：2 根 → 2 张并排卡片（每根一栏）
        MemoryModule m1;
        m1.slot = QStringLiteral("ChannelA-DIMM1");
        m1.bank = QStringLiteral("BANK 1");
        m1.manufacturer = QStringLiteral("Hynix/Hyundai");
        m1.partNumber = QStringLiteral("HMT41GU6MFR8C-PB");
        m1.serial = QStringLiteral("1111");
        m1.type = QStringLiteral("DDR3");
        m1.formFactor = QStringLiteral("DIMM");
        m1.capacityBytes = 8ULL * 1024 * 1024 * 1024;
        m1.configuredSpeedMhz = 1600;
        MemoryModule m2 = m1;
        m2.slot = QStringLiteral("ChannelB-DIMM1");
        m2.bank = QStringLiteral("BANK 3");
        m2.serial = QStringLiteral("2222");
        hw.memory.modules << m1 << m2;
        hw.memory.totalBytes = 16ULL * 1024 * 1024 * 1024;
        hw.memory.totalSlots = 4;
        hw.memory.usedSlots = 2;
        const HardwareDetail memDetail = HardwareContent::buildDetail(TabMemory, hw);
        const bool memOk = !memDetail.sections.isEmpty() && memDetail.sections.first().cards.size() == 2
                           && memDetail.sections.first().cards.at(0).title == QStringLiteral("内存条 1")
                           && memDetail.sections.first().cards.at(1).title == QStringLiteral("内存条 2")
                           && memDetail.sections.first().cards.at(1).subtitle.contains(QStringLiteral("ChannelB-DIMM1"));
        check(memOk, QStringLiteral("内存详情：2 根内存拆成 2 张并排卡片（每根一栏，含独立子项）"),
              QStringLiteral("内存条（共 %1 条）→ %2 张卡片")
                  .arg(memDetail.sections.value(0).cards.size())
                  .arg(memDetail.sections.value(0).cards.size()));

        // 显卡：2 块 → 2 个分组，标题 "显卡 1：..." 下方列出各自子项
        GpuInfo g1;
        g1.name = QStringLiteral("Intel(R) HD Graphics 4600");
        g1.vendor = QStringLiteral("Intel Corporation");
        g1.vramBytes = 1ULL * 1024 * 1024 * 1024;
        g1.driverVersion = QStringLiteral("20.19.15.4463");
        GpuInfo g2 = g1;
        g2.name = QStringLiteral("NVIDIA GeForce GTX 1050");
        g2.vendor = QStringLiteral("NVIDIA");
        hw.gpus << g1 << g2;
        const HardwareDetail gpuDetail = HardwareContent::buildDetail(TabGpu, hw);
        const KvSection *gpuList = nullptr;
        for (const KvSection &s : gpuDetail.sections) {
            if (s.title == QStringLiteral("显卡列表")) {
                gpuList = &s;
            }
        }
        const bool gpuOk = gpuList && gpuList->groups.size() == 2 && gpuList->rows.isEmpty()
                           && gpuList->groups.at(0).title == QStringLiteral("显卡 1：Intel(R) HD Graphics 4600")
                           && gpuList->groups.at(1).title == QStringLiteral("显卡 2：NVIDIA GeForce GTX 1050")
                           && gpuList->groups.at(0).rows.first().first == QStringLiteral("显卡厂商")
                           && gpuList->groups.at(1).rows.first().first == QStringLiteral("显卡厂商");
        check(gpuOk, QStringLiteral("显卡详情：每块显卡为独立分组（显卡N：名称）+ 下方子项，不再平铺为“显卡N xx”行"));

        // 网卡：分组标题 + IP 地址每行 4 个、以 ; 分隔
        NetAdapterInfo net;
        net.name = QStringLiteral("Realtek PCIe GbE Family Controller");
        net.manufacturer = QStringLiteral("Realtek");
        net.physical = true;
        net.ipAddresses = QStringLiteral("192.168.1.10, 192.168.2.10, 192.168.3.10, 192.168.4.10, 192.168.5.10, 10.0.0.8");
        hw.networks << net;
        const HardwareDetail netDetail = HardwareContent::buildDetail(TabNetwork, hw);
        const KvSection *netList = nullptr;
        for (const KvSection &s : netDetail.sections) {
            if (s.title == QStringLiteral("网卡列表")) {
                netList = &s;
            }
        }
        QString ipValue;
        if (netList && !netList->groups.isEmpty()) {
            for (const auto &pair : netList->groups.first().rows) {
                if (pair.first == QStringLiteral("IP 地址")) {
                    ipValue = pair.second;
                }
            }
        }
        const QString expectedIp = QStringLiteral("192.168.1.10; 192.168.2.10; 192.168.3.10; 192.168.4.10\n192.168.5.10; 10.0.0.8");
        check(netList && netList->groups.size() == 1
                  && netList->groups.first().title == QStringLiteral("网卡 1：Realtek PCIe GbE Family Controller")
                  && ipValue == expectedIp,
              QStringLiteral("网卡详情：按“网卡N：名称”分组，IP 地址每行 4 个并以“; ”分隔"),
              ipValue);

        // 显示器：2 台 → 2 张卡片；文本中不再出现缺字形的乘号
        MonitorDeviceInfo d1;
        d1.deviceName = QStringLiteral("Generic PnP Monitor");
        d1.width = 1920;
        d1.height = 1080;
        d1.bpp = 32;
        d1.refreshRate = 60;
        d1.primary = true;
        d1.manufacturerCode = QStringLiteral("ACR");
        d1.productCode = QStringLiteral("0x0471");
        d1.sizeInch = 21.6;
        d1.widthCm = 48;
        d1.heightCm = 27;
        d1.year = 2015;
        d1.week = 22;
        d1.edidVersion = QStringLiteral("1.3");
        MonitorDeviceInfo d2 = d1;
        d2.primary = false;
        d2.deviceName = QStringLiteral("DELL U2414H");
        d2.width = 2560;
        d2.height = 1440;
        d2.manufacturerCode = QStringLiteral("DEL");
        hw.monitor.monitors << d1 << d2;
        hw.monitor.activeMonitors = 2;
        hw.monitor.width = 1920;
        hw.monitor.height = 1080;
        hw.monitor.bpp = 32;
        hw.monitor.refreshRate = 60;
        hw.monitor.modes << QStringLiteral("1920x1080 32位@60Hz");
        const HardwareDetail monDetail = HardwareContent::buildDetail(TabMonitor, hw);
        const KvSection *monCards = nullptr;
        for (const KvSection &s : monDetail.sections) {
            if (s.title.startsWith(QStringLiteral("显示器（共"))) {
                monCards = &s;
            }
        }
        const QString monText = HardwareContent::detailToPlainText(monDetail);
        const bool monOk = monCards && monCards->cards.size() == 2
                           && monCards->cards.at(0).title.contains(QStringLiteral("主显示器"))
                           && monCards->cards.at(1).subtitle == QStringLiteral("DELL U2414H")
                           && monCards->cards.at(0).rows.first().second == QStringLiteral("1920 x 1080")
                           && monText.contains(QStringLiteral("1920 x 1080")) && monText.contains(QStringLiteral("48cm x 27cm"))
                           && !monText.contains(QChar(0x00D7));
        check(monOk, QStringLiteral("显示器详情：每台显示器一栏分栏显示，乘号改为 ASCII x（修复缺字形）"),
              QStringLiteral("卡片数 %1，超宽/缺字字符检查通过").arg(monCards ? monCards->cards.size() : 0));

        // 长标签不裁字回归：真实构建详情控件，检查“显示模式及其它信息”卡片中的长键列宽度足够完整显示
        HardwareDetailWidget detailWidget(&window);
        detailWidget.resize(860, 640);
        detailWidget.setDetail(monDetail);
        int checkedKeys = 0;
        bool keysFit = true;
        for (QLabel *label : detailWidget.findChildren<QLabel *>()) {
            const QString text = label->text();
            if (text == QStringLiteral("当前显示模式（主显示器）") || text == QStringLiteral("支持的显示模式（32 位色）")) {
                QFont keyFont = label->font();
                keyFont.setPixelSize(13);
                const QFontMetrics metrics(keyFont);
                ++checkedKeys;
                if (metrics.horizontalAdvance(text) > label->width()) {
                    keysFit = false;
                }
            }
        }
        check(checkedKeys == 2 && keysFit, QStringLiteral("长键标签完整显示：键列按最长标签自动加宽，不再裁掉首字"),
              QStringLiteral("检查 %1 个标签，最长“支持的显示模式（32 位色）”宽度 %2px").arg(checkedKeys).arg(
                  QFontMetrics([] { QFont f; f.setPixelSize(13); return f; }()).horizontalAdvance(QStringLiteral("支持的显示模式（32 位色）"))));

        // 硬盘：2 块 → 2 个分组；分区信息注明所属硬盘
        DiskInfo disk1;
        disk1.model = QStringLiteral("TOSHIBA DT01ACA050");
        disk1.interfaceType = QStringLiteral("IDE");
        disk1.sizeBytes = 500105249280ULL;
        disk1.heads = 255;
        disk1.cylinders = 60801;
        disk1.sectors = 976768065ULL;
        disk1.partitions = 3;
        DiskInfo disk2 = disk1;
        disk2.model = QStringLiteral("WDC WD10EZEX");
        disk2.sizeBytes = 1000202273280ULL;
        disk2.cylinders = 121601;
        disk2.sectors = 1953520065ULL;
        hw.disks << disk1 << disk2;
        PartitionInfo p1;
        p1.letter = QStringLiteral("C:");
        p1.label = QStringLiteral("系统");
        p1.fileSystem = QStringLiteral("NTFS");
        p1.sizeBytes = 100ULL * 1024 * 1024 * 1024;
        p1.freeBytes = 8ULL * 1024 * 1024 * 1024;
        p1.diskOrdinal = 1;
        p1.diskModel = disk1.model;
        PartitionInfo p2 = p1;
        p2.letter = QStringLiteral("F:");
        p2.label = QStringLiteral("虚拟机系统");
        p2.diskOrdinal = 2;
        p2.diskModel = disk2.model;
        hw.partitions << p1 << p2;
        const HardwareDetail diskDetail = HardwareContent::buildDetail(TabDisk, hw);
        const KvSection *diskList = nullptr;
        const KvSection *partSec = nullptr;
        for (const KvSection &s : diskDetail.sections) {
            if (s.title == QStringLiteral("硬盘列表")) {
                diskList = &s;
            }
            if (s.title == QStringLiteral("分区信息")) {
                partSec = &s;
            }
        }
        bool part1Ok = false;
        bool part2Ok = false;
        if (partSec) {
            for (const auto &r : partSec->rows) {
                if (r.first == QStringLiteral("分区 C: 系统") && r.second.contains(QStringLiteral("所属硬盘：硬盘 1（TOSHIBA DT01ACA050）"))) {
                    part1Ok = true;
                }
                if (r.first == QStringLiteral("分区 F: 虚拟机系统") && r.second.contains(QStringLiteral("所属硬盘：硬盘 2（WDC WD10EZEX）"))) {
                    part2Ok = true;
                }
            }
        }
        const bool diskOk = diskList && diskList->groups.size() == 2
                            && diskList->groups.at(0).title == QStringLiteral("硬盘 1：TOSHIBA DT01ACA050")
                            && diskList->groups.at(1).title == QStringLiteral("硬盘 2：WDC WD10EZEX")
                            && diskList->rows.isEmpty() && part1Ok && part2Ok;
        check(diskOk, QStringLiteral("硬盘详情：每块硬盘独立分组；分区信息注明所属硬盘（硬盘序号 + 型号）"));
    }

    section(QStringLiteral("8. 大文件查找、卸载隔离与语言切换"));
    auto *large = window.findChild<LargeFilesPage *>();
    auto *apps = window.findChild<UninstallPage *>();
    check(large && apps, QStringLiteral("新增两个独立功能页"));
    if (large && apps) {
        apps->ensureLoaded();
        check(apps->findChild<QTreeWidget *>()->topLevelItemCount() == 0
              && !findButtonByPrefix(apps, "卸载所选")->isEnabled(), QStringLiteral("沙盒不允许卸载本机应用"));
        findButtonByPrefix(&window, "  软件卸载")->click();
        testUninstallRows(apps,capture);
        testInstallDetails();
        window.activateWindow();
        findButtonByPrefix(&window, "  大文件查找")->click();
        auto *size=large->findChild<QSpinBox *>();
        QStyleOptionSpinBox opt;
        opt.initFrom(size);
        const auto minus=size->style()->subControlRect(QStyle::CC_SpinBox,&opt,QStyle::SC_SpinBoxDown,size);
        const auto plus=size->style()->subControlRect(QStyle::CC_SpinBox,&opt,QStyle::SC_SpinBoxUp,size);
        QTest::mouseClick(size,Qt::LeftButton,Qt::NoModifier,plus.center());
        const int incremented=size->value();
        QTest::mouseClick(size,Qt::LeftButton,Qt::NoModifier,minus.center());
        check(minus.right()<plus.left() && minus.center().y()==plus.center().y()
                  && incremented==101 && size->value()==100,
              QStringLiteral("大文件大小框的减号和加号独立命中，单击只调整一次"));
        size->setValue(size->maximum());
        QTest::mouseClick(size,Qt::LeftButton,Qt::NoModifier,plus.center());
        const bool upperBound=size->value()==size->maximum();
        size->selectAll();
        QTest::keyClick(size,Qt::Key_1);
        QTest::keyClick(size,Qt::Key_Return);
        QTest::mouseClick(size,Qt::LeftButton,Qt::NoModifier,minus.center());
        check(upperBound && size->value()==1 && size->text()=="1 MB",
              QStringLiteral("大小框支持直接输入，增减不越界且保留 MB 单位"));
        QContextMenuEvent context(QContextMenuEvent::Mouse,plus.center(),size->mapToGlobal(plus.center()));
        QApplication::sendEvent(size,&context);
        auto *numberMenu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        bool numberOk=numberMenu && numberMenu->objectName()=="cloudMenu" && numberMenu->actions().size()>=2;
        if (numberOk) {
            auto *increase=numberMenu->actions().at(numberMenu->actions().size()-2);
            numberOk=increase->text()=="增大数值" && !numberMenu->actions().last()->isEnabled();
            increase->trigger();
            numberOk &= size->value()==2;
            size->setValue(1);
        }
        if (numberMenu) numberMenu->close();
        check(numberOk,"右键加减按钮使用中文菜单，数值下限禁用减小操作");
        findButtonByPrefix(large, "开始扫描")->click();
        auto *results = large->findChild<QTreeWidget *>("largeFilesTable");
        check(waitFor([large] { return !large->busy(); }, 8000)
              && results->topLevelItemCount() == 2 && results->topLevelItem(0)->text(0) == "f_000001",
              QStringLiteral("大文件阈值、降序和沙盒范围"));
        if (qEnvironmentVariableIsSet("CLOUDCLEAN_CAPTURE_TESTS"))
            window.grab().save("build/large-zh.png");
        large->filter("user.tmp");
        check(results->topLevelItemCount() && results->topLevelItem(0)->isHidden(),
              QStringLiteral("大文件搜索隐藏不匹配项"));
        auto *modes = apps->findChild<QComboBox *>("uninstallMode");
        check(modes && modes->count() == 3 && modes->itemText(2) == "强制卸载" && !modes->isEnabled(),
              QStringLiteral("沙盒禁用普通、静默与强制卸载"));
        auto *diskTabs = large->findChild<QTabWidget *>("diskTabs");
        auto *usage = large->findChild<QTreeWidget *>("usageTree");
        auto *map = large->findChild<QWidget *>("folderMap");
        check(diskTabs && usage && map && usage->topLevelItemCount() == 1
              && usage->topLevelItem(0)->text(1) == "7.0 MB",
              QStringLiteral("目录树汇总包含阈值以下文件"));
        if (diskTabs && usage && map) {
            const QStringList dirs{"Projects", "Media", "Documents", "Downloads", "Archive", "Photos", "Backup"};
            int size = 850;
            for (const auto &dir : dirs) {
                makeFile(env.root + dir + "/sample.bin", size * 1024);
                size -= 93;
            }
            large->filter("");
            findButtonByPrefix(large, "开始扫描")->click();
            waitFor([&] { return !large->busy(); }, 10000);
            diskTabs->setCurrentIndex(1);
            QTest::qWait(180);
            check(usage->topLevelItemCount() && usage->topLevelItem(0)->childCount() >= 9,
                  QStringLiteral("重新扫描后目录树重建"));
            if (qEnvironmentVariableIsSet("CLOUDCLEAN_CAPTURE_TESTS"))
                window.grab().save("build/usage-zh.png");
            QTest::mouseClick(map, Qt::LeftButton, Qt::NoModifier, QPoint(12,12));
            check(usage->currentItem() && usage->currentItem()->parent()
                  && usage->currentItem()->text(0) == "Users",QStringLiteral("点击树状图联动选中最大子目录"));
        }
        check(findButtonByPrefix(&window, "检查更新") && !QIcon(":/brand/cloudclean.ico").pixmap(32,32).isNull(),
              QStringLiteral("关于页更新入口和多尺寸程序图标"));
        findButtonByPrefix(&window, "English")->click();
        check(waitFor([&] { return window.windowTitle() == "CloudClean"; }, 4000)
            && findButtonByPrefix(&window, "  Uninstall apps")
            && findButtonByPrefix(&window, "Start scan")
            && QSettings(config.appDataDir + "/settings.ini", QSettings::IniFormat).value("language") == "en",
            QStringLiteral("英文翻译资源生效并保存语言偏好"));
        waitFor([&] { return !window.findChild<CleanPage *>()->isBusy(); }, 4000);
        {
            AppearanceDialog dialog(configFile,&window);
            auto *tabs=dialog.findChild<QTabWidget *>("themeTabs");
            if (capture) {
                dialog.show();
                tabs->setCurrentIndex(1);
                QTest::qWait(120);
                dialog.grab().save("build/gallery15/picker-en.png");
                dialog.reject();
            }
            check(tabs->tabText(0)=="Traditional themes" && tabs->tabText(1)=="Dynamic themes"
                  && findButtonByPrefix(&dialog,"Import image") && findButtonByPrefix(&dialog,"Use built-in image")
                  && dialog.findChild<QSlider *>("sceneSpeed")->accessibleName()=="Animation speed"
                  && dialog.findChild<QComboBox *>("sceneQuality")->itemText(0)=="Auto (up to 4K)"
                  && Theme::presetName(7)=="Moonlit Dash",QStringLiteral("动态和传统主题标签英文切换"));
            bool translated=true;
            for (int id=Artwork::Team;id<Artwork::End;++id) {
                const auto *tile=dialog.findChild<QPushButton *>("preset"+QString::number(id));
                const auto name=Theme::presetName(id),series=Theme::series(id);
                translated &= tile && !name.isEmpty() && !series.isEmpty() && tile->text()==name
                              && tile->accessibleName()==series+" "+name
                              && name==QString::fromLatin1(name.toLatin1())
                              && series==QString::fromLatin1(series.toLatin1());
            }
            check(translated,QStringLiteral("11 套新增动态主题的按钮及辅助功能名称均切换为英文"));
        }
        testTextMenus(&window,true,capture);
        testScrollMenus(&window,true);
        auto *englishTable=window.findChild<QTreeWidget *>("uninstallTable");
        check(englishTable && englishTable->headerItem()->text(5)=="Installed on"
              && englishTable->headerItem()->text(6)=="Install path",QStringLiteral("卸载安装信息列英文切换"));
        auto *englishModes = window.findChild<QComboBox *>("uninstallMode");
        check(englishModes && englishModes->itemText(1) == "Quiet uninstall"
              && window.findChild<QTabWidget *>("diskTabs")->tabText(1) == "Disk usage and treemap"
              && findButtonByPrefix(&window, "  Settings")
              && window.findChild<QCheckBox *>("startupUpdates")->text().contains("startup")
              && findButtonByPrefix(&window, "Appearance") && findButtonByPrefix(&window, "Check for updates")
              && findButtonByPrefix(&window, "Restore backup"), QStringLiteral("新增卸载、磁盘和还原控件英文切换"));
        if (auto *clean = findButtonByPrefix(&window, "  Disk cleanup")) clean->click();
        QTest::qWait(100);
        auto *englishPage = window.findChild<CleanPage *>();
        check(findButtonByPrefix(englishPage,"Select recommended") && findButtonByPrefix(englishPage,"Cleanup scope")
            && findButtonByPrefix(englishPage,"Analyze storage") && CleanRules::riskName(CleanRisk::Recommended)=="Recommended",
            "清理风险、范围与系统操作英文切换");
        makeFile(env.localAppData+"/Tencent/QQBrowser/User Data/Default/Cache/Cache_Data/f_012abc",256);
        makeFile(env.roaming+"/Tencent/xwechat/radium/web/profiles/multitab/GPUCache/data_1",256);
        auto *manual = findButtonByPrefix(englishPage,"Start scan");
        auto *englishApps = window.findChild<UninstallPage *>();
        check(manual && manual->isVisible() && !englishPage->isBusy()
              && window.findChild<QTreeWidget *>("cleanTree")->topLevelItemCount() == 0
              && findButtonByPrefix(englishApps,"Select all") && findButtonByPrefix(englishApps,"Invert selection")
              && findButtonByPrefix(englishApps,"Clear selection"),QStringLiteral("切换英文保留手动扫描模式和三个批量选择按钮"));
        if (manual) manual->click();
        check(waitFor([&] { return !englishPage->isBusy(); },4000)
            && window.findChild<QTreeWidget *>("cleanTree")->topLevelItemCount() > 0
            && findTopItemByName(window.findChild<QTreeWidget *>("cleanTree"), "User temporary files")
            && window.findChild<QTabBar *>("hwTabs")->tabText(0) == "Overview",
            QStringLiteral("后台清理规则和硬件标签使用英文"));
        const auto cacheRow=[&](const QString &name,const QString &impact,bool checked) {
            const auto matches=window.findChild<QTreeWidget *>("cleanTree")->findItems(name,Qt::MatchContains|Qt::MatchRecursive);
            return matches.size()==1 && matches.first()->data(0,CheckDelegate::CheckRole).toInt()==(checked ? 1 : 0)
                && matches.first()->toolTip(0).contains(impact);
        };
        check(cacheRow("QQ Browser cache","24 hours",true)
              && cacheRow("WeChat web cache","Chat history",false),"浏览器与微信缓存的英文提示及默认勾选状态");
        if (qEnvironmentVariableIsSet("CLOUDCLEAN_CAPTURE_TESTS"))
            window.grab().save("build/clean-en.png");
        if (auto *language = findButtonByPrefix(&window, "中文")) language->click();
        check(waitFor([&] { return window.windowTitle() == "云净清理"; }, 4000)
            && findButtonByPrefix(&window, "  软件卸载") && Theme::presetName(Artwork::Voyage)=="乘风启航"
            && Theme::series(Artwork::Voyage)=="海贼王", QStringLiteral("切回中文后界面和插画名称恢复"));
    }
    closer.stop();
    window.close();
    QTest::qWait(100);

    g_report += QStringLiteral("\n## 总结\n\n");
    g_report += QStringLiteral("- 通过：**%1** 项\n- 失败：**%2** 项\n- 结果：%3\n")
                    .arg(g_pass).arg(g_fail).arg(g_fail == 0 ? QStringLiteral("✅ 全部通过") : QStringLiteral("❌ 存在失败项"));

    const int reportArg = QCoreApplication::arguments().indexOf(QStringLiteral("--report"));
    if (reportArg >= 0 && reportArg + 1 < QCoreApplication::arguments().size()) {
        const QString path = QCoreApplication::arguments().at(reportArg + 1);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile out(path);
        if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            out.write(g_report.toUtf8());
            out.close();
        }
    }

    QTextStream(stdout) << "\nTOTAL PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}

#include "test_gui.moc"
