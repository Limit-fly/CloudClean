#include <QCoreApplication>
#include "app/MainWindow.h"
#include "app/WorkPools.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

#include "app/AppPages.h"
#include "app/IconProvider.h"
#include "app/Sidebar.h"
#include "app/Theme.h"
#include "app/TitleBar.h"
#include "core/CleanHistory.h"
#include "core/SystemMetrics.h"
#include "ui/AboutPage.h"
#include "ui/UpdatePanel.h"
#include "ui/widgets/WindowScene.h"
#include <QLabel>
#include <QPushButton>
#include "ui/AppearanceDialog.h"
#include "ui/CleanPage.h"
#include "ui/HardwarePage.h"
#include "ui/HistoryPage.h"
#include "ui/RegistryPage.h"

#include "ui/ToolsPages.h"
#include "ui/widgets/MessageDialog.h"
#include <QApplication>
#include <QSettings>
#include <QHBoxLayout>
#include <QPainter>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

MainWindow::MainWindow(const AppConfig &config, QWidget *parent)
    : QWidget(parent)
    , m_config(config)
{
    setObjectName(QStringLiteral("rootWindow"));
    auto *frame = new QVBoxLayout(this);
    frame->setContentsMargins(0, 0, 0, 0);
    QSettings prefs(config.appDataDir + "/settings.ini", QSettings::IniFormat);
    Theme::load(prefs.fileName());
    changeLanguage(prefs.value("language") == "en");
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setMinimumSize(1120, 720);
    resize(1280, 820);
    setAttribute(Qt::WA_StyledBackground, true);

    m_history = new CleanHistory(m_config.historyFile);
    buildUi();

    QTimer::singleShot(1800,this,[this] { m_updates->startup(); });
    // 初始页面：--open-page 指定（默认垃圾清理）
    navigateTo(m_config.initialPage, true);

    // C 盘容量卡片：启动读取一次，之后每 15 秒刷新一次，清理完成后也会立即刷新。
    refreshDiskUsage();
    m_diskTimer = new QTimer(this);
    m_diskTimer->setInterval(15000);
    connect(m_diskTimer, &QTimer::timeout, this, &MainWindow::refreshDiskUsage);
    m_diskTimer->start();

    // 沙盒 / 自动化验收参数
    m_cleanPage->setAutoExpand(m_config.autoExpand);
    if (m_config.initialHardwareTab > 0) {
        m_hardwarePage->setInitialTabIndex(m_config.initialHardwareTab);
    }
}

MainWindow::~MainWindow()
{
    delete m_content;
    delete m_history;
}

void MainWindow::changeLanguage(bool english)
{
    qApp->removeTranslator(&m_translator);
    if (english && m_translator.load(":/i18n/cloudclean_en.qm"))
        qApp->installTranslator(&m_translator);
    setWindowTitle(QCoreApplication::translate("CloudClean", "云净清理"));
    QApplication::setApplicationDisplayName(windowTitle());
}

void MainWindow::switchLanguage()
{
    if (m_updates->busy() || m_cleanPage->isBusy() || m_registryPage->isBusy() || m_large->busy()
        || m_uninstall->busy() || m_hardwarePage->isDetecting()) {
        MessageDialog::info(this, QCoreApplication::translate("CloudClean", "任务进行中"), QCoreApplication::translate("CloudClean", "请在当前任务结束后切换语言"));
        return;
    }
    // 整体重建页面以同步后台生成的规则名及硬件信息。历史记录和当前导航保持不变。
    QSettings prefs(m_config.appDataDir + "/settings.ini", QSettings::IniFormat);
    const bool english = prefs.value("language") != "en";
    prefs.setValue("language", english ? "en" : "zh");
    delete m_content;
    m_registryScanStarted = false;
    m_search.clear();
    changeLanguage(english);
    buildUi();
    navigateTo(m_currentPage, false);
    refreshDiskUsage();
}

void MainWindow::buildUi()
{
    m_content = new WindowScene(this);
    layout()->addWidget(m_content);
    auto *root = new QVBoxLayout(m_content);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_titleBar = new TitleBar(this);
    root->addWidget(m_titleBar);

    auto *body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    m_sidebar = new Sidebar(this);
    body->addWidget(m_sidebar);

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName("mainPages");
    m_cleanPage = new CleanPage(m_config, m_pages);
    m_registryPage = new RegistryPage(m_config, m_pages);
    m_hardwarePage = new HardwarePage(m_pages);
    m_historyPage = new HistoryPage(m_history, m_pages);
    auto *about = new AboutPage(m_pages);
    auto *settings = new QWidget(m_pages);
    settings->setObjectName("pageRoot");
    auto *form = new QVBoxLayout(settings);
    form->setContentsMargins(32,28,32,28);
    form->setSpacing(18);
    auto *heading = new QHBoxLayout;
    auto *title = new QLabel(QCoreApplication::translate("CloudClean","设置"),settings);
    Theme::set(title,"color:#1F1F1F;font-size:26px;font-weight:700;");
    heading->addWidget(title,1);
    auto *appearance = new QPushButton(QCoreApplication::translate("CloudClean","外观设置"),settings);
    appearance->setObjectName("pillGhost");
    connect(appearance,&QPushButton::clicked,m_sidebar,&Sidebar::appearanceRequested);
    heading->addWidget(appearance);
    form->addLayout(heading);
    m_updates = new UpdatePanel(settings);
    form->addWidget(m_updates);
    form->addStretch();
    connect(about,&AboutPage::checkRequested,this,[this] {
        navigateTo(PageSettings);
        m_updates->check();
    });
    m_updates->configure(m_config.appDataDir+"/settings.ini",m_config.sandbox,[this] {
        return m_cleanPage->isBusy() || m_registryPage->isBusy() || m_large->busy()
            || m_uninstall->busy() || m_hardwarePage->isDetecting();
    });
    m_pages->addWidget(m_cleanPage);     // PageClean
    m_pages->addWidget(m_registryPage);  // PageRegistry
    m_pages->addWidget(m_hardwarePage);  // PageHardware
    m_pages->addWidget(m_historyPage);   // PageHistory
    m_pages->addWidget(about);     // PageAbout
    m_large = new LargeFilesPage(m_config, m_pages);
    m_uninstall = new UninstallPage(m_config, m_pages);
    m_pages->addWidget(m_large);
    m_pages->addWidget(m_uninstall);
    m_pages->addWidget(settings);       // PageSettings
    Theme::attach(m_titleBar);
    Theme::attach(m_sidebar);
    for (int i=0;i<m_pages->count();++i) Theme::attach(m_pages->widget(i));
    body->addWidget(m_pages, 1);
    connect(m_sidebar,&Sidebar::appearanceRequested,this,[this] {
        AppearanceDialog dialog(m_config.appDataDir+"/settings.ini",this);
        dialog.exec();
    });
    connect(m_sidebar, &Sidebar::languageRequested, this, &MainWindow::switchLanguage, Qt::QueuedConnection);
    root->addLayout(body, 1);

    // ---------------- 信号编排 ----------------
    connect(m_sidebar, &Sidebar::pageRequested, this, [this](int page) {
        navigateTo(page, true);
    });
    connect(m_titleBar, &TitleBar::backClicked, this, &MainWindow::goBack);
    connect(m_titleBar, &TitleBar::forwardClicked, this, &MainWindow::goForward);
    connect(m_titleBar, &TitleBar::searchChanged, this, &MainWindow::onSearchChanged);
    connect(m_cleanPage, &CleanPage::cleanCompleted, this, &MainWindow::onCleanCompleted);
    connect(m_registryPage, &RegistryPage::registryCompleted, this, &MainWindow::onRegistryCompleted);

    const QString userName = qEnvironmentVariable("USERNAME");
    m_titleBar->setUserName(userName.isEmpty() ? QCoreApplication::translate("CloudClean", "本地用户") : userName);
}

void MainWindow::navigateTo(int page, bool recordHistory)
{
    if (page < 0 || page >= m_pages->count()) {
        page = PageClean;
    }
    if (recordHistory) {
        // 丢弃前进分支后追加新页面；同一页面连续点击不重复入栈。
        if (m_navIndex >= 0 && m_navIndex + 1 < m_navHistory.size()) {
            m_navHistory.resize(m_navIndex + 1);
        }
        if (m_navHistory.isEmpty() || m_navHistory.last() != page) {
            m_navHistory.append(page);
            m_navIndex = m_navHistory.size() - 1;
        }
    }
    m_currentPage = page;
    m_pages->setCurrentIndex(page);
    m_sidebar->setCurrentPage(page);
    updateNavButtons();

    applySearch();
    // 页面首次展示时的惰性初始化（避免启动时同时扫描注册表与检测硬件）。
    if (page == PageRegistry && !m_registryScanStarted) {
        m_registryScanStarted = true;
        m_registryPage->startScan();
    } else if (page == PageUninstall) {
        m_uninstall->ensureLoaded();
    } else if (page == PageHardware) {
        m_hardwarePage->ensureDetected();
    } else if (page == PageHistory) {
        m_historyPage->reload();
    }
}

void MainWindow::goBack()
{
    if (m_navIndex <= 0) {
        return;
    }
    --m_navIndex;
    navigateTo(m_navHistory.at(m_navIndex), false);
}

void MainWindow::goForward()
{
    if (m_navIndex < 0 || m_navIndex + 1 >= m_navHistory.size()) {
        return;
    }
    ++m_navIndex;
    navigateTo(m_navHistory.at(m_navIndex), false);
}

void MainWindow::updateNavButtons()
{
    m_titleBar->setBackEnabled(m_navIndex > 0);
    m_titleBar->setForwardEnabled(m_navIndex >= 0 && m_navIndex + 1 < m_navHistory.size());
}

void MainWindow::onSearchChanged(const QString &text)
{
    m_search=text.trimmed();
    if (!m_search.isEmpty() && m_currentPage!=PageLargeFiles && m_currentPage!=PageUninstall
        && m_currentPage!=PageClean && m_currentPage!=PageRegistry) {
        navigateTo(PageClean, true);
    } else applySearch();
}

void MainWindow::applySearch()
{
    // 隐藏页面下次显示时再同步，当前页的可见选择必须立即与搜索词一致。
    auto *page=m_pages->currentWidget();
    if (page->property("lastSearch").toString()==m_search) return;
    page->setProperty("lastSearch",m_search);
    switch (m_currentPage) {
    case PageClean: m_cleanPage->setFilterText(m_search); break;
    case PageRegistry: m_registryPage->setFilterText(m_search); break;
    case PageLargeFiles: m_large->filter(m_search); break;
    case PageUninstall: m_uninstall->filter(m_search); break;
    default: break;
    }
}

void MainWindow::refreshDiskUsage()
{
    if (m_diskPending) return;
    m_diskPending=true;
    auto *job=new QFutureWatcher<DiskUsage>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job] {
        m_diskPending=false;
        m_sidebar->setDiskUsage(job->result());
        job->deleteLater();
    });
    job->setFuture(QtConcurrent::run(WorkPools::pages(),SystemMetrics::diskUsage,m_config.env.root));
}

void MainWindow::onCleanCompleted(const HistoryRecord &record)
{
    WorkPools::history()->start([store=*m_history,record]() mutable { store.add(record); });
    refreshDiskUsage();
    if (m_currentPage == PageHistory) {
        m_historyPage->reload();
    }
}

void MainWindow::onRegistryCompleted(const HistoryRecord &record)
{
    WorkPools::history()->start([store=*m_history,record]() mutable { store.add(record); });
    if (m_currentPage == PageHistory) {
        m_historyPage->reload();
    }
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    // 无边框窗口的拖拽缩放：在四条边与四个角返回对应的 HT* 命中测试值，由系统处理缩放。
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        auto *msg = static_cast<MSG *>(message);
        if (msg->message == WM_NCHITTEST && !isMaximized() && !isMinimized()) {
            const int sx = static_cast<short>(LOWORD(msg->lParam));
            const int sy = static_cast<short>(HIWORD(msg->lParam));
            RECT wr;
            GetWindowRect(reinterpret_cast<HWND>(winId()), &wr);
            const int x = sx - wr.left;
            const int y = sy - wr.top;
            const int w = wr.right - wr.left;
            const int h = wr.bottom - wr.top;
            const int border = 6;
            const bool left = x >= 0 && x < border;
            const bool right = x <= w && x > w - border;
            const bool top = y >= 0 && y < border;
            const bool bottom = y <= h && y > h - border;
            if (top && left) {
                *result = HTTOPLEFT;
                return true;
            }
            if (top && right) {
                *result = HTTOPRIGHT;
                return true;
            }
            if (bottom && left) {
                *result = HTBOTTOMLEFT;
                return true;
            }
            if (bottom && right) {
                *result = HTBOTTOMRIGHT;
                return true;
            }
            if (left) {
                *result = HTLEFT;
                return true;
            }
            if (right) {
                *result = HTRIGHT;
                return true;
            }
            if (top) {
                *result = HTTOP;
                return true;
            }
            if (bottom) {
                *result = HTBOTTOM;
                return true;
            }
        }
    }
#endif
    return QWidget::nativeEvent(eventType, message, result);
}

void MainWindow::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);
    // 无边框窗口没有系统边框，这里补一圈极浅的描边让窗口边界更清晰。
    QPainter painter(this);
    painter.setPen(Theme::color("#D8D8DC"));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}
