#include <QCoreApplication>
#include "ui/HardwarePage.h"
#include "app/WorkPools.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

#include "app/IconProvider.h"
#include "app/Theme.h"
#include "ui/HardwareContent.h"
#include "ui/HardwareDetailWidget.h"
#include "ui/HardwareOverviewWidget.h"
#include "ui/widgets/BusyIndicator.h"
#include "workers/HardwareWorker.h"
#include "workers/WorkerLifetime.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QTime>
#include <QVBoxLayout>

HardwarePage::HardwarePage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("pageRoot"));
    buildUi();
}

HardwarePage::~HardwarePage()
{
    if (m_worker) {
        m_worker->cancel();
        m_worker->wait(6000);
    }
}

void HardwarePage::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---------------- 标题区 ----------------
    auto *headerArea = new QWidget(this);
    auto *headerLayout = new QVBoxLayout(headerArea);
    headerLayout->setContentsMargins(32, 24, 32, 0);
    headerLayout->setSpacing(10);

    auto *titleRow = new QHBoxLayout();
    titleRow->setSpacing(10);
    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(4);
    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "硬件信息"), headerArea);
    Theme::set(title,QStringLiteral("color: #1F1F1F; font-size: 26px; font-weight: 700; background: transparent;"));
    auto *subtitle = new QLabel(QCoreApplication::translate("CloudClean", "自动检测本机硬件配置，查看处理器、内存、显卡、主板、显示器、硬盘与系统详情"), headerArea);
    Theme::set(subtitle,QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    titleBox->addWidget(title);
    titleBox->addWidget(subtitle);
    titleRow->addLayout(titleBox);
    titleRow->addStretch(1);

    m_statusLabel = new QLabel(QCoreApplication::translate("CloudClean", "尚未检测"), headerArea);
    Theme::set(m_statusLabel,QStringLiteral("color: #8A8A8E; font-size: 12px; background: transparent;"));
    titleRow->addWidget(m_statusLabel, 0, Qt::AlignVCenter);

    m_rescanButton = new QPushButton(QCoreApplication::translate("CloudClean", "  重新检测"), headerArea);
    m_rescanButton->setObjectName(QStringLiteral("pillGhost"));
    m_rescanButton->setIcon(Theme::icon(QStringLiteral("refresh"), 15, "#55555A"));
    m_rescanButton->setIconSize(QSize(15, 15));
    m_rescanButton->setCursor(Qt::PointingHandCursor);
    connect(m_rescanButton, &QPushButton::clicked, this, &HardwarePage::startDetection);
    titleRow->addWidget(m_rescanButton, 0, Qt::AlignVCenter);
    headerLayout->addLayout(titleRow);

    // ---------------- 子标签栏 ----------------
    m_tabs = new QTabBar(headerArea);
    m_tabs->setObjectName(QStringLiteral("hwTabs"));
    Theme::set(m_tabs,"QTabBar#hwTabs { background: %SURFACE%; border-radius:10px; }");
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_tabs->setUsesScrollButtons(false);
    m_tabs->setElideMode(Qt::ElideNone);
    m_tabs->setFocusPolicy(Qt::NoFocus);
    m_tabs->setCursor(Qt::PointingHandCursor);
    const QStringList names = HardwareContent::tabNames();
    for (const QString &name : names) {
        m_tabs->addTab(name);
    }
    connect(m_tabs, &QTabBar::currentChanged, this, &HardwarePage::onTabChanged);
    headerLayout->addWidget(m_tabs);
    root->addWidget(headerArea);

    // ---------------- 内容堆叠 ----------------
    m_stack = new QStackedWidget(this);
    m_stack->setObjectName("hardwareStage");
    Theme::set(m_stack,"QStackedWidget#hardwareStage { background: %SURFACE%; border-radius:10px; }");

    // 0：加载中占位页
    auto *loadingPage = new QWidget(m_stack);
    Theme::set(loadingPage,QStringLiteral("background: transparent;"));
    auto *loadingLayout = new QVBoxLayout(loadingPage);
    loadingLayout->setContentsMargins(24, 24, 24, 24);
    loadingLayout->setSpacing(10);
    loadingLayout->addStretch(1);
    m_loadingBusy = new BusyIndicator(loadingPage);
    m_loadingBusy->setDiameter(32);
    loadingLayout->addWidget(m_loadingBusy, 0, Qt::AlignHCenter);
    auto *loadingTitle = new QLabel(QCoreApplication::translate("CloudClean", "正在检测硬件信息…"), loadingPage);
    loadingTitle->setAlignment(Qt::AlignCenter);
    Theme::set(loadingTitle,QStringLiteral("color: #1F1F1F; font-size: 16px; font-weight: 700; background: transparent;"));
    loadingLayout->addWidget(loadingTitle);
    auto *loadingSub = new QLabel(QCoreApplication::translate("CloudClean", "正在通过 WMI / Win32 / CPUID / EDID 读取硬件配置，通常需要 1~2 秒"), loadingPage);
    loadingSub->setAlignment(Qt::AlignCenter);
    Theme::set(loadingSub,QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    loadingLayout->addWidget(loadingSub);
    loadingLayout->addStretch(1);
    m_stack->addWidget(loadingPage);

    // 1：内容页（概览 + 9 个详情模板）
    m_contentStack = new QStackedWidget(m_stack);
    Theme::set(m_contentStack,QStringLiteral("QStackedWidget { background: transparent; border: none; }"));
    m_overview = new HardwareOverviewWidget(m_contentStack);
    connect(m_overview, &HardwareOverviewWidget::jumpRequested, this, [this](int tab) {
        m_tabs->setCurrentIndex(tab);
    });
    m_contentStack->addWidget(m_overview);
    for (int tab = TabCpu; tab < TabCount; ++tab) {
        auto *detailWidget = new HardwareDetailWidget(m_contentStack);
        m_contentStack->addWidget(detailWidget);
        m_details.append(detailWidget);
    }
    m_stack->addWidget(m_contentStack);
    root->addWidget(m_stack, 1);
}

void HardwarePage::ensureDetected()
{
    if (!m_started && !m_loaded) {
        startDetection();
    }
}

void HardwarePage::setInitialTabIndex(int tab)
{
    m_pendingTab = qBound(0, tab, static_cast<int>(TabCount) - 1);
    m_tabs->setCurrentIndex(m_pendingTab); // 触发 onTabChanged：加载中只记录待选标签，加载后切换内容
}

void HardwarePage::startDetection()
{
    if (m_worker) return;
    ++m_detailRequest;
    m_started = true;
    m_loaded = false;
    // 重新检测时停留在当前子标签，完成后回到该标签。
    m_pendingTab = m_tabs->currentIndex();

    m_statusLabel->setText(QCoreApplication::translate("CloudClean", "正在检测…"));
    m_rescanButton->setEnabled(false);
    m_rescanButton->setText(QCoreApplication::translate("CloudClean", "  检测中…"));
    m_stack->setCurrentIndex(0);
    m_loadingBusy->start();
    m_elapsedTimer.restart();

    m_worker = new HardwareWorker(this);
    connect(m_worker, &HardwareWorker::hardwareFinished, this, &HardwarePage::onHardwareFinished, Qt::QueuedConnection);
    m_worker->start();
}

void HardwarePage::onTabChanged(int index)
{
    if (index < 0 || index >= static_cast<int>(TabCount)) {
        return;
    }
    if (!m_loaded) {
        m_pendingTab = index; // 检测尚未完成：只记住选择，加载完成后切换
        return;
    }
    const auto request=++m_detailRequest;
    if (index>=TabCpu && !m_builtTabs.contains(index)) {
        // 工作线程只生成数据模型。用户切换标签或重新检测后，旧模型不再构造控件。
        m_stack->setCurrentIndex(0);
        auto *job=new QFutureWatcher<HardwareDetail>(this);
        connect(job,&QFutureWatcherBase::finished,this,[this,index,request,job] {
            job->deleteLater();
            if (request!=m_detailRequest) return;
            m_details.at(index-TabCpu)->setDetail(job->result());
            m_builtTabs.insert(index);
            m_contentStack->setCurrentIndex(index);
            m_stack->setCurrentIndex(1);
        });
        job->setFuture(QtConcurrent::run(WorkPools::pages(),HardwareContent::buildDetail,
                                        static_cast<HardwareTab>(index),m_info));
        return;
    }
    m_contentStack->setCurrentIndex(index);
    m_stack->setCurrentIndex(1);
}

void HardwarePage::onHardwareFinished(const HardwareInfo &info)
{
    WorkerLifetime::releaseCompleted(m_worker);
    m_elapsedMs = m_elapsedTimer.elapsed();
    m_info = info;
    m_loaded = true;

    // 概览与各详情页共用同一份 HardwareInfo，只是展示模板不同。
    m_overview->setInfo(info, m_elapsedMs);
    m_builtTabs.clear();

    // 回到加载期间选择的子标签（重新检测时保持当前标签）。
    const int target = qBound(0, m_pendingTab, static_cast<int>(TabCount) - 1);
    {
        QSignalBlocker blocker(m_tabs);
        m_tabs->setCurrentIndex(target);
    }
    onTabChanged(target);

    m_statusLabel->setText(QCoreApplication::translate("CloudClean", "检测完成 · 用时 %1 秒 · 检测于 %2")
                               .arg(m_elapsedMs / 1000.0, 0, 'f', 1)
                               .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))));
    m_rescanButton->setEnabled(true);
    m_rescanButton->setText(QCoreApplication::translate("CloudClean", "  重新检测"));
}
