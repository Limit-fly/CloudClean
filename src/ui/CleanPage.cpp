#include "workers/WorkerLifetime.h"
#include "ui/widgets/ThemeCanvas.h"
#include <QCoreApplication>
#include "ui/CleanPage.h"
#include "ui/CleanupDialogs.h"
#include "ui/StoragePanel.h"

#include "app/IconProvider.h"
#include "app/Theme.h"
#include "core/Format.h"
#include "ui/widgets/BusyIndicator.h"
#include "ui/widgets/CheckDelegate.h"
#include "ui/widgets/MessageDialog.h"
#include "workers/CleanScanWorker.h"
#include "workers/CleanWorker.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTime>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace {

int targetState(const CleanTarget &target)
{
    return target.allChecked() ? 1 : (target.noneChecked() ? 0 : 2);
}

int categoryState(const CleanCategory &category)
{
    return category.allChecked() ? 1 : (category.noneChecked() ? 0 : 2);
}

bool matchesFilter(const QString &text, const QString &filter)
{
    return filter.isEmpty() || text.contains(filter, Qt::CaseInsensitive);
}

} // namespace

CleanPage::CleanPage(const AppConfig &config, QWidget *parent)
    : QWidget(parent)
    , m_config(config)
    , m_autoExpand(config.autoExpand)
{
    setObjectName(QStringLiteral("pageRoot"));
    buildUi();
    setMode(Mode::Idle);
}

CleanPage::~CleanPage()
{
    if (m_scanWorker) {
        m_scanWorker->cancel();
        m_scanWorker->wait(5000);
    }
    if (m_cleanWorker) {
        m_cleanWorker->cancel();
        m_cleanWorker->wait(5000);
    }
}

bool CleanPage::isBusy() const
{
    return m_maintenance || m_mode == Mode::Scanning || m_mode == Mode::Cleaning;
}

void CleanPage::buildUi()
{
    auto *pages=new QStackedWidget(this);
    auto *wrapper=new QVBoxLayout(this);
    wrapper->setContentsMargins(0,0,0,0);
    wrapper->addWidget(pages);
    auto *files=new QWidget;
    pages->addWidget(files);
    auto *root = new QVBoxLayout(files);
    root->setContentsMargins(32, 24, 32, 14);
    root->setSpacing(14);

    // ---------------- 标题与操作按钮 ----------------
    auto *header = new QHBoxLayout();
    header->setSpacing(10);
    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(4);
    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "垃圾清理"), this);
    Theme::set(title,QStringLiteral("color: #1F1F1F; font-size: 26px; font-weight: 700; background: transparent;"));
    auto *subtitle = new QLabel(QCoreApplication::translate("CloudClean", "扫描 C 盘中的临时文件、浏览器缓存与系统残留，勾选后一键清理"), this);
    Theme::set(subtitle,QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    titleBox->addWidget(title);
    titleBox->addWidget(subtitle);
    header->addLayout(titleBox);
    header->addStretch(1);

    m_rescanButton = new QPushButton(QCoreApplication::translate("CloudClean", "  重新扫描"), this);
    m_rescanButton->setObjectName(QStringLiteral("pillGhost"));
    m_rescanButton->setIcon(Theme::icon(QStringLiteral("refresh"), 15, "#55555A"));
    m_rescanButton->setIconSize(QSize(15, 15));
    m_rescanButton->setCursor(Qt::PointingHandCursor);
    connect(m_rescanButton, &QPushButton::clicked, this, &CleanPage::onRescanClicked);

    m_cleanButton = new QPushButton(QCoreApplication::translate("CloudClean", "  一键清理"), this);
    m_cleanButton->setObjectName(QStringLiteral("pillPrimary"));
    m_cleanButton->setIcon(IconProvider::icon(QStringLiteral("clean"), 16, Qt::white));
    m_cleanButton->setIconSize(QSize(16, 16));
    m_cleanButton->setCursor(Qt::PointingHandCursor);
    connect(m_cleanButton, &QPushButton::clicked, this, &CleanPage::onCleanClicked);

    header->addWidget(m_rescanButton, 0, Qt::AlignVCenter);
    header->addSpacing(2);
    header->addWidget(m_cleanButton, 0, Qt::AlignVCenter);
    root->addLayout(header);

    // ---------------- 汇总卡片 ----------------
    auto *summaryCard = new QFrame(this);
    summaryCard->setObjectName(QStringLiteral("summaryCard"));
    summaryCard->setProperty("illustrated",true);
    summaryCard->setFixedHeight(Theme::dynamic()?100:(Theme::current().preset==0?102:86));
    Theme::set(summaryCard,QStringLiteral(
        "QFrame#summaryCard { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #FFF3F3, stop:0.55 #FFF8F8, stop:1 #FFFFFF);"
        " border: 1px solid #FFE0E0; border-radius: 14px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *summaryLayout = new QHBoxLayout(summaryCard);
    summaryLayout->setContentsMargins(24, 12, 16, 12);
    summaryLayout->setSpacing(8);

    auto *buddy = new ThemeCanvas(ThemeCanvas::Mascot,summaryCard);
    buddy->setObjectName("buddy");
    summaryLayout->addWidget(buddy);
    connect(this,&CleanPage::cleanCompleted,buddy,&ThemeCanvas::celebrate);
    auto *summaryLeft = new QVBoxLayout();
    summaryLeft->setSpacing(0);
    m_selectedSizeLabel = new QLabel(QStringLiteral("—"), summaryCard);
    Theme::set(m_selectedSizeLabel,QStringLiteral("color: #EC4141; font-size: 28px; font-weight: 700;"));
    m_captionLabel = new QLabel(QCoreApplication::translate("CloudClean", "正在准备扫描…"), summaryCard);
    Theme::set(m_captionLabel,QStringLiteral("color: #8A8A8E; font-size: 12px;"));
    summaryLeft->addStretch(1);
    summaryLeft->addWidget(m_selectedSizeLabel);
    summaryLeft->addSpacing(4);
    summaryLeft->addWidget(m_captionLabel);
    summaryLeft->addStretch(1);
    summaryLayout->addLayout(summaryLeft);
    auto *art = new ThemeCanvas(ThemeCanvas::Summary,summaryCard);
    art->setObjectName("summaryView");
    summaryLayout->addWidget(art,10);
    auto *gap = new QWidget(summaryCard);
    gap->setProperty("themeGap",true);
    gap->setVisible(Theme::current().preset!=0);
    summaryLayout->addWidget(gap,1);

    auto makeLink = [summaryCard](const QString &text) {
        auto *button = new QPushButton(text, summaryCard);
        button->setObjectName(QStringLiteral("linkButton"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        return button;
    };
    m_selectAllButton = makeLink(QCoreApplication::translate("CloudClean","选择推荐项"));
    m_selectNoneButton = makeLink(QCoreApplication::translate("CloudClean", "全不选"));
    m_expandButton = makeLink(QCoreApplication::translate("CloudClean", "展开全部"));
    connect(m_selectAllButton, &QPushButton::clicked, this, &CleanPage::onSelectAll);
    connect(m_selectNoneButton, &QPushButton::clicked, this, &CleanPage::onSelectNone);
    connect(m_expandButton, &QPushButton::clicked, this, [this]() {
        // 只要还有未展开的层级就全部展开，否则全部收起。
        bool anyCollapsed = false;
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *top = m_tree->topLevelItem(i);
            if (!top->isExpanded()) {
                anyCollapsed = true;
            }
            for (int j = 0; j < top->childCount(); ++j) {
                QTreeWidgetItem *folder = top->child(j);
                if (folder->childCount() > 0 && !folder->isExpanded()) {
                    anyCollapsed = true;
                }
            }
        }
        if (anyCollapsed) {
            for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
                QTreeWidgetItem *top = m_tree->topLevelItem(i);
                top->setExpanded(true);
                for (int j = 0; j < top->childCount(); ++j) {
                    top->child(j)->setExpanded(true); // 展开时按需创建文件行（懒加载）
                }
            }
        } else {
            m_tree->collapseAll();
        }
        updateExpandButton();
    });
    summaryLayout->addWidget(m_selectAllButton);
    summaryLayout->addWidget(m_selectNoneButton);
    summaryLayout->addSpacing(4);
    auto *divider = new QLabel(QStringLiteral("|"), summaryCard);
    Theme::set(divider,QStringLiteral("color: #E4E4E7; font-size: 12px;"));
    summaryLayout->addWidget(divider);
    summaryLayout->addSpacing(4);
    summaryLayout->addWidget(m_expandButton);

    root->addWidget(summaryCard);

    // ---------------- 清理树卡片（内含扫描中 / 清理树 / 空状态 / 清理中 / 待扫描） ----------------
    auto *treeCard = new QFrame(this);
    treeCard->setObjectName(QStringLiteral("treeCard"));
    Theme::set(treeCard,QStringLiteral(
        "QFrame#treeCard { background: #FFFFFF; border: 1px solid #ECECEF; border-radius: 12px; }"));
    auto *cardLayout = new QVBoxLayout(treeCard);
    cardLayout->setContentsMargins(1, 1, 1, 1);
    cardLayout->setSpacing(0);

    m_stack = new QStackedWidget(treeCard);
    Theme::set(m_stack,QStringLiteral("QStackedWidget { background: transparent; border: none; }"));
    m_stack->addWidget(buildScanView());    // 0 扫描中
    m_stack->addWidget(buildTreeView());    // 1 清理树
    m_stack->addWidget(buildEmptyView());   // 2 空状态
    m_stack->addWidget(buildCleaningView());// 3 清理中
    m_stack->addWidget(buildEmptyView(true)); // 4 未扫描，不能显示“很干净”
    cardLayout->addWidget(m_stack);
    root->addWidget(treeCard, 1);

    auto *storageCard=new QFrame;
    storageCard->setObjectName("storageCard");
    Theme::set(storageCard,"QFrame#storageCard { background:#FFFFFF; border:1px solid #ECECEF; border-radius:14px; }");
    auto *bar=new QHBoxLayout(storageCard);
    bar->setContentsMargins(16,10,16,10);
    auto *drive=new QLabel;
    Theme::labelIcon(drive,"disk",22,Theme::kPrimary);
    bar->addWidget(drive);
    auto *section=new QLabel(QCoreApplication::translate("CloudClean","系统空间管理"));
    Theme::set(section,"font-weight:700; color:#1F1F1F; font-size:15px;");
    bar->addWidget(section);
    auto *intro=new QLabel(QCoreApplication::translate("CloudClean","更新、组件、休眠、还原点、回收站和隐私记录"));
    intro->setWordWrap(true);
    Theme::set(intro,"color:#66666A; font-size:12px;");
    bar->addWidget(intro,1);
    m_openStorage=new QPushButton(QCoreApplication::translate("CloudClean","分析与管理"));
    m_openStorage->setObjectName("themeToggle");
    m_openStorage->setCursor(Qt::PointingHandCursor);
    bar->addWidget(m_openStorage);
    root->addWidget(storageCard);
    m_storage = new StoragePanel(m_config,pages);
    pages->addWidget(m_storage);
    connect(m_openStorage,&QPushButton::clicked,this,[this,pages]{
        pages->setCurrentWidget(m_storage);
        m_storage->refresh();
    });
    connect(m_storage,&StoragePanel::back,this,[pages,files]{pages->setCurrentWidget(files);});
    connect(m_storage,&StoragePanel::activityChanged,this,[this](bool busy) {
        if (m_maintenance==busy) return;
        m_maintenance=busy;
        m_rescanButton->setEnabled(!busy);
        if (auto *start=m_stack->widget(4)->findChild<QPushButton *>()) start->setEnabled(!busy);
        updateSummary();
        m_openStorage->setText(busy ? QCoreApplication::translate("CloudClean","查看分析进度") : QCoreApplication::translate("CloudClean","分析与管理"));
        emit busyChanged(isBusy());
    });
    // ---------------- 底部安全提示 ----------------
    auto *footer = new QHBoxLayout();
    footer->setSpacing(6);
    auto *shieldIcon = new QLabel(this);
    Theme::labelIcon(shieldIcon, QStringLiteral("shield"), 14, "#9A9A9E");
    auto *hint = new QLabel(QCoreApplication::translate("CloudClean","仅默认勾选推荐项。谨慎和深度项请先核对，删除不可撤销。"), this);
    hint->setWordWrap(true);
    Theme::set(hint,QStringLiteral("color: #9A9A9E; font-size: 12px; background: transparent;"));
    footer->addWidget(shieldIcon);
    footer->addWidget(hint,1);
    auto *scope=makeLink(QCoreApplication::translate("CloudClean","清理范围"));
    connect(scope,&QPushButton::clicked,this,[this]{
        CleanupDialogs::showScope(this,m_config.appDataDir+"/settings.ini");
    });
    footer->addWidget(scope);
    root->addLayout(footer);
}

QWidget *CleanPage::buildScanView()
{
    auto *view = new QWidget(this);
    auto *layout = new QVBoxLayout(view);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);
    layout->addStretch(1);

    m_scanBusy = new BusyIndicator(view);
    m_scanBusy->setDiameter(30);
    layout->addWidget(m_scanBusy, 0, Qt::AlignHCenter);

    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "正在扫描 C 盘垃圾…"), view);
    title->setAlignment(Qt::AlignCenter);
    Theme::set(title,QStringLiteral("color: #1F1F1F; font-size: 16px; font-weight: 700; background: transparent;"));
    layout->addWidget(title);

    m_scanStatusLabel = new QLabel(QCoreApplication::translate("CloudClean", "准备扫描…"), view);
    m_scanStatusLabel->setAlignment(Qt::AlignCenter);
    Theme::set(m_scanStatusLabel,QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    m_scanStatusLabel->setMinimumWidth(420);
    layout->addWidget(m_scanStatusLabel, 0, Qt::AlignHCenter);

    layout->addSpacing(6);
    m_scanCancelButton = new QPushButton(QCoreApplication::translate("CloudClean", "停止扫描"), view);
    m_scanCancelButton->setObjectName(QStringLiteral("pillGhost"));
    m_scanCancelButton->setCursor(Qt::PointingHandCursor);
    connect(m_scanCancelButton, &QPushButton::clicked, this, &CleanPage::onScanCancelClicked);
    layout->addWidget(m_scanCancelButton, 0, Qt::AlignHCenter);

    layout->addStretch(1);
    return view;
}

QWidget *CleanPage::buildTreeView()
{
    auto *view = new QWidget(this);
    auto *layout = new QVBoxLayout(view);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_tree = new QTreeWidget(view);
    m_tree->setObjectName(QStringLiteral("cleanTree"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({QCoreApplication::translate("CloudClean", "清理项目"), QCoreApplication::translate("CloudClean", "大小"), QCoreApplication::translate("CloudClean", "文件数")});
    m_tree->setRootIsDecorated(false); // 展开箭头由 CheckDelegate 自行绘制
    m_tree->setIndentation(0);
    m_tree->setUniformRowHeights(true);
    m_tree->setAnimated(false);
    m_tree->setMouseTracking(true);
    m_tree->setSelectionMode(QAbstractItemView::NoSelection);
    m_tree->setFocusPolicy(Qt::NoFocus);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_tree->setExpandsOnDoubleClick(true);
    m_tree->setFrameShape(QFrame::NoFrame);

    QHeaderView *header = m_tree->header();
    header->setFixedHeight(38);
    header->setStretchLastSection(false);
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::Fixed);
    header->setSectionResizeMode(2, QHeaderView::Fixed);
    m_tree->setColumnWidth(1, 112);
    m_tree->setColumnWidth(2, 92);
    m_tree->headerItem()->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    m_tree->headerItem()->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);

    m_delegate = new CheckDelegate(m_tree);
    m_tree->setItemDelegate(m_delegate);
    connect(m_delegate, &CheckDelegate::checkClicked, this, &CleanPage::onCheckClicked);
    connect(m_delegate, &CheckDelegate::expandClicked, this, &CleanPage::onExpandClicked);
    connect(m_tree, &QTreeWidget::itemExpanded, this, &CleanPage::onItemExpanded);
    connect(m_tree, &QTreeWidget::itemCollapsed, this, &CleanPage::onItemCollapsed);

    layout->addWidget(m_tree);
    return view;
}

QWidget *CleanPage::buildEmptyView(bool idle)
{
    auto *view = new QWidget(this);
    auto *layout = new QVBoxLayout(view);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);
    layout->addStretch(1);

    auto *iconLabel = new QLabel(view);
    iconLabel->setFixedSize(76, 76);
    iconLabel->setAlignment(Qt::AlignCenter);
    Theme::labelIcon(iconLabel, idle ? QStringLiteral("search") : QStringLiteral("check"), 34, Theme::kPrimary);
    Theme::set(iconLabel,QStringLiteral("background: #FFF1F1; border-radius: 38px;"));
    layout->addWidget(iconLabel, 0, Qt::AlignHCenter);

    auto *title = new QLabel(idle ? QCoreApplication::translate("CloudClean", "按需扫描系统盘")
                                  : QCoreApplication::translate("CloudClean", "C 盘很干净，没有发现可清理的垃圾"), view);
    title->setAlignment(Qt::AlignCenter);
    Theme::set(title,QStringLiteral("color: #1F1F1F; font-size: 17px; font-weight: 700; background: transparent;"));
    layout->addWidget(title);

    auto *sub = new QLabel(idle ? QCoreApplication::translate("CloudClean", "点击开始扫描，检查完成后可自行选择要清理的文件。")
                                : QCoreApplication::translate("CloudClean", "临时文件、缓存与日志都在正常范围内，可点击右上角「重新扫描」再检查一次"), view);
    sub->setAlignment(Qt::AlignCenter);
    Theme::set(sub,QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    layout->addWidget(sub);
    if (idle) {
        auto *start = new QPushButton(QCoreApplication::translate("CloudClean", "开始扫描"), view);
        start->setObjectName("pillPrimary");
        start->setCursor(Qt::PointingHandCursor);
        connect(start, &QPushButton::clicked, this, &CleanPage::startScan);
        layout->addSpacing(6);
        layout->addWidget(start, 0, Qt::AlignHCenter);
    }

    layout->addStretch(1);
    return view;
}

QWidget *CleanPage::buildCleaningView()
{
    auto *view = new QWidget(this);
    auto *layout = new QVBoxLayout(view);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);
    layout->addStretch(1);

    m_cleanBusy = new BusyIndicator(view);
    m_cleanBusy->setDiameter(30);
    layout->addWidget(m_cleanBusy, 0, Qt::AlignHCenter);

    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "正在清理垃圾文件…"), view);
    title->setAlignment(Qt::AlignCenter);
    Theme::set(title,QStringLiteral("color: #1F1F1F; font-size: 16px; font-weight: 700; background: transparent;"));
    layout->addWidget(title);

    m_cleanProgress = new QProgressBar(view);
    m_cleanProgress->setFixedSize(420, 8);
    m_cleanProgress->setTextVisible(false);
    m_cleanProgress->setRange(0, 100);
    m_cleanProgress->setValue(0);
    Theme::set(m_cleanProgress,QStringLiteral(
        "QProgressBar { background: #F1F1F3; border: none; border-radius: 4px; }"
        "QProgressBar::chunk { background: #EC4141; border-radius: 4px; }"));
    layout->addWidget(m_cleanProgress, 0, Qt::AlignHCenter);

    m_cleanStatusLabel = new QLabel(QCoreApplication::translate("CloudClean", "准备清理…"), view);
    m_cleanStatusLabel->setAlignment(Qt::AlignCenter);
    Theme::set(m_cleanStatusLabel,QStringLiteral("color: #55555A; font-size: 13px; background: transparent;"));
    layout->addWidget(m_cleanStatusLabel);

    m_cleanPathLabel = new QLabel(view);
    m_cleanPathLabel->setAlignment(Qt::AlignCenter);
    m_cleanPathLabel->setFixedWidth(520);
    Theme::set(m_cleanPathLabel,QStringLiteral("color: #9A9A9E; font-size: 12px; background: transparent;"));
    layout->addWidget(m_cleanPathLabel, 0, Qt::AlignHCenter);

    layout->addSpacing(6);
    m_cleanCancelButton = new QPushButton(QCoreApplication::translate("CloudClean", "停止清理"), view);
    m_cleanCancelButton->setObjectName(QStringLiteral("pillGhost"));
    m_cleanCancelButton->setCursor(Qt::PointingHandCursor);
    connect(m_cleanCancelButton, &QPushButton::clicked, this, &CleanPage::onCleanCancelClicked);
    layout->addWidget(m_cleanCancelButton, 0, Qt::AlignHCenter);

    layout->addStretch(1);
    return view;
}

void CleanPage::setMode(Mode mode)
{
    m_mode = mode;

    if (mode == Mode::Scanning) {
        m_scanBusy->start();
        m_scanCancelButton->setEnabled(true);
        m_scanCancelButton->setText(QCoreApplication::translate("CloudClean", "停止扫描"));
        m_scanStatusLabel->setText(QCoreApplication::translate("CloudClean", "准备扫描…"));
        m_stack->setCurrentIndex(0);
    } else if (mode == Mode::Cleaning) {
        m_cleanBusy->start();
        m_cleanCancelButton->setEnabled(true);
        m_cleanProgress->setValue(0);
        m_cleanStatusLabel->setText(QCoreApplication::translate("CloudClean", "准备清理…"));
        m_cleanPathLabel->clear();
        m_stack->setCurrentIndex(3);
    } else if (mode == Mode::Ready) {
        m_scanBusy->stop();
        m_cleanBusy->stop();
        m_stack->setCurrentIndex(m_result.isEmpty() ? 2 : 1);
    } else {
        m_scanBusy->stop();
        m_cleanBusy->stop();
        m_stack->setCurrentIndex(4);
    }

    m_rescanButton->setVisible(mode != Mode::Idle);
    const bool scanning = (mode == Mode::Scanning);
    m_rescanButton->setEnabled(!scanning && mode != Mode::Cleaning);
    m_openStorage->setEnabled(!scanning && mode != Mode::Cleaning);
    m_rescanButton->setText(scanning ? QCoreApplication::translate("CloudClean", "  扫描中…") : QCoreApplication::translate("CloudClean", "  重新扫描"));
    updateSummary();
    updateExpandButton();
    emit busyChanged(scanning || mode == Mode::Cleaning);
}

void CleanPage::startScan()
{
    if (isBusy()) {
        return;
    }
    // 清空上一次结果，避免扫描期间对过期文件清单执行清理。
    m_result = CleanScanResult();
    {
        QSignalBlocker blocker(m_tree);
        m_tree->clear();
    }

    m_scanWorker = new CleanScanWorker(m_config.env, this);
    connect(m_scanWorker, &CleanScanWorker::progress, this, &CleanPage::onScanProgress, Qt::QueuedConnection);
    connect(m_scanWorker, &CleanScanWorker::scanFinished, this, &CleanPage::onScanFinished, Qt::QueuedConnection);
    setMode(Mode::Scanning);
    m_scanWorker->start();
}

void CleanPage::onScanProgress(const QString &category, const QString &target)
{
    if (m_mode != Mode::Scanning) {
        return;
    }
    m_scanStatusLabel->setText(QCoreApplication::translate("CloudClean", "正在扫描：%1 · %2").arg(category, target));
}

void CleanPage::onScanFinished(const CleanScanResult &result)
{
    WorkerLifetime::releaseCompleted(m_scanWorker);
    m_result = result;
    rebuildTree();
    setMode(Mode::Ready);
    if (!m_filterText.trimmed().isEmpty()) {
        applyFilter();
    } else if (m_autoExpand) {
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *top = m_tree->topLevelItem(i);
            top->setExpanded(true);
            for (int j = 0; j < top->childCount(); ++j) {
                top->child(j)->setExpanded(true);
            }
        }
    }
    updateExpandButton();
}

void CleanPage::rebuildTree()
{
    QSignalBlocker blocker(m_tree);
    m_tree->clear();

    for (int c = 0; c < m_result.categories.size(); ++c) {
        QTreeWidgetItem *top = makeCategoryItem(c);
        m_tree->addTopLevelItem(top);
        const CleanCategory &category = m_result.categories.at(c);
        for (int t = 0; t < category.targets.size(); ++t) {
            QTreeWidgetItem *folder = makeFolderItem(c, t);
            top->addChild(folder);
            // 占位子项：让文件夹在尚未加载文件行时也显示展开箭头；展开时由 ensureFolderChildren 替换。
            folder->addChild(new QTreeWidgetItem());
            folder->setData(0, LoadedRole, false);
            folder->setExpanded(false);
            folder->setData(0, CheckDelegate::ExpandedRole, false);
        }
        // 分类默认展开，文件夹默认收起：用户点开文件夹即可看到其中将被清理的文件。
        top->setExpanded(true);
        top->setData(0, CheckDelegate::ExpandedRole, true);
    }
}

QTreeWidgetItem *CleanPage::makeCategoryItem(int c)
{
    const CleanCategory &category = m_result.categories.at(c);
    auto *item = new QTreeWidgetItem();
    item->setText(0, category.name);
    item->setIcon(0, Theme::icon(category.icon, 18, Theme::kPrimary));
    item->setData(0, CheckDelegate::CheckRole, categoryState(category));
    item->setData(0, CheckDelegate::KindRole, static_cast<int>(CheckDelegate::CategoryKind));
    item->setData(0, CheckDelegate::LevelRole, 0);
    item->setData(0, CheckDelegate::SecondaryRole, category.description);
    item->setData(0, CheckDelegate::ExpandedRole, true);
    item->setData(0, CatIndexRole, c);
    item->setData(0, TargetIndexRole, -1);
    item->setData(0, FileStartRole, -1);
    item->setData(0, FileCountRole, 0);
    item->setData(0, LoadedRole, true);
    item->setText(1, Format::bytes(category.totalBytes()));
    item->setText(2, Format::count(static_cast<quint64>(category.totalFiles())));
    item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
    item->setToolTip(0, QCoreApplication::translate("CloudClean", "%1\n共 %2 个文件夹，%3 个文件").arg(category.description, QString::number(category.targets.size()),
                                                                              Format::count(static_cast<quint64>(category.totalFiles()))));
    item->setToolTip(1, QCoreApplication::translate("CloudClean", "%1 字节").arg(Format::count(category.totalBytes())));
    return item;
}

QTreeWidgetItem *CleanPage::makeFolderItem(int c, int t)
{
    const CleanTarget &target = m_result.categories.at(c).targets.at(t);
    auto *item = new QTreeWidgetItem();
    item->setText(0, target.name);
    item->setIcon(0, IconProvider::icon(QStringLiteral("folder"), 18, QColor(0xF0, 0xA4, 0x3A)));
    item->setData(0, CheckDelegate::CheckRole, targetState(target));
    item->setData(0, CheckDelegate::KindRole, static_cast<int>(CheckDelegate::FolderKind));
    item->setData(0, CheckDelegate::LevelRole, 1);
    item->setData(0, CheckDelegate::SecondaryRole, CleanRules::riskName(target.risk)+"  ·  "+target.locationText());
    item->setData(0, CheckDelegate::ExpandedRole, false);
    item->setData(0, CatIndexRole, c);
    item->setData(0, TargetIndexRole, t);
    item->setData(0, FileStartRole, -1);
    item->setData(0, FileCountRole, 0);
    item->setData(0, LoadedRole, false);
    item->setText(1, Format::bytes(target.totalBytes()));
    item->setText(2, Format::count(static_cast<quint64>(target.files.size())));
    item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);

    QStringList tooltipLines;
    tooltipLines << target.description;
    tooltipLines << CleanRules::riskName(target.risk);
    if (!target.impact.isEmpty() && target.impact!=target.description) tooltipLines<<target.impact;
    tooltipLines << QCoreApplication::translate("CloudClean", "清理目录：");
    // 多个账号的缓存目录可能有几十条。限制悬浮窗高度，文件行仍可查看完整路径。
    constexpr int maxTipDirs=7;
    for (int i=0;i<target.dirs.size() && i<maxTipDirs;++i)
        tooltipLines << (QStringLiteral("  ") + target.dirs.at(i));
    if (target.dirs.size()>maxTipDirs)
        tooltipLines << QCoreApplication::translate("CloudClean","另有 %1 个目录，展开后悬停在文件上可查看完整路径。")
                            .arg(target.dirs.size()-maxTipDirs);
    if (target.files.size() > kDisplayFileLimit) {
        tooltipLines << QCoreApplication::translate("CloudClean", "点击左侧箭头展开，列出最大的 %1 个文件，其余 %2 个较小文件合并为一行（可一并勾选清理）。")
                            .arg(kDisplayFileLimit)
                            .arg(target.files.size() - kDisplayFileLimit);
    } else {
        tooltipLines << QCoreApplication::translate("CloudClean", "点击左侧箭头展开，可查看其中将被清理的 %1 个文件。")
                            .arg(Format::count(static_cast<quint64>(target.files.size())));
    }
    item->setToolTip(0, tooltipLines.join(QLatin1Char('\n')));
    item->setToolTip(1, QCoreApplication::translate("CloudClean", "%1 字节").arg(Format::count(target.totalBytes())));
    return item;
}

QTreeWidgetItem *CleanPage::makeFileItem(int c, int t, int start, int count)
{
    const CleanTarget &target = m_result.categories.at(c).targets.at(t);
    const JunkFile &file = target.files.at(start);
    auto *item = new QTreeWidgetItem();
    item->setText(0, file.name);
    item->setIcon(0, Theme::icon(QStringLiteral("file"), 18, "#B0B0B6"));
    item->setData(0, CheckDelegate::CheckRole, file.checked ? 1 : 0);
    item->setData(0, CheckDelegate::KindRole, static_cast<int>(CheckDelegate::FileKind));
    item->setData(0, CheckDelegate::LevelRole, 2);

    // 直接位于清理根目录下的文件不再重复显示目录；位于子目录时只显示相对子目录（如 "…/Cache_Data"）。
    const QString parentDir = QDir::cleanPath(QFileInfo(file.path).absolutePath());
    QString secondary;
    int bestMatchLen = -1;
    bool exactRootMatch = false;
    for (const QString &dir : target.dirs) {
        const QString rootDir = QDir::cleanPath(dir);
        if (parentDir.compare(rootDir, Qt::CaseInsensitive) == 0) {
            exactRootMatch = true;
            break;
        }
        if (parentDir.startsWith(rootDir + QLatin1Char('/'), Qt::CaseInsensitive) && rootDir.size() > bestMatchLen) {
            bestMatchLen = rootDir.size();
            secondary = QStringLiteral("…/") + parentDir.mid(rootDir.size() + 1);
        }
    }
    if (!exactRootMatch && bestMatchLen < 0) {
        secondary = parentDir; // 不在任何根目录内（理论上不会发生），保留完整父路径便于排查
    }
    item->setData(0, CheckDelegate::SecondaryRole, exactRootMatch ? QString() : secondary);
    item->setData(0, CheckDelegate::ExpandedRole, false);
    item->setData(0, CatIndexRole, c);
    item->setData(0, TargetIndexRole, t);
    item->setData(0, FileStartRole, start);
    item->setData(0, FileCountRole, count);
    item->setText(1, Format::bytes(file.size));
    item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    item->setToolTip(0, QCoreApplication::translate("CloudClean", "%1\n大小：%2（%3 字节）").arg(file.path, Format::bytes(file.size), Format::count(file.size)));
    item->setToolTip(1, QCoreApplication::translate("CloudClean", "%1 字节").arg(Format::count(file.size)));
    return item;
}

QTreeWidgetItem *CleanPage::makeRemainderItem(int c, int t, int start, int count)
{
    const CleanTarget &target = m_result.categories.at(c).targets.at(t);
    quint64 sum = 0;
    int checkedCount = 0;
    for (int f = start; f < start + count && f < target.files.size(); ++f) {
        sum += target.files.at(f).size;
        if (target.files.at(f).checked) {
            ++checkedCount;
        }
    }
    const int state = (checkedCount == 0) ? 0 : ((checkedCount == count) ? 1 : 2);

    auto *item = new QTreeWidgetItem();
    item->setText(0, QCoreApplication::translate("CloudClean", "其余 %1 个较小文件").arg(Format::count(static_cast<quint64>(count))));
    item->setIcon(0, Theme::icon(QStringLiteral("file"), 18, "#B0B0B6"));
    item->setData(0, CheckDelegate::CheckRole, state);
    item->setData(0, CheckDelegate::KindRole, static_cast<int>(CheckDelegate::FileKind));
    item->setData(0, CheckDelegate::LevelRole, 2);
    item->setData(0, CheckDelegate::SecondaryRole, QCoreApplication::translate("CloudClean", "未单独列出 · 勾选后将与上方文件一并清理"));
    item->setData(0, CheckDelegate::ExpandedRole, false);
    item->setData(0, CatIndexRole, c);
    item->setData(0, TargetIndexRole, t);
    item->setData(0, FileStartRole, start);
    item->setData(0, FileCountRole, count);
    item->setText(1, Format::bytes(sum));
    item->setText(2, Format::count(static_cast<quint64>(count)));
    item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
    item->setToolTip(0, QCoreApplication::translate("CloudClean", "该文件夹内其余 %1 个较小的文件（每个都不大于上方已列出的文件），合计 %2。\n勾选或取消这一行会同时作用于这 %1 个文件，清理时同样生效。")
                            .arg(Format::count(static_cast<quint64>(count)), Format::bytes(sum)));
    item->setToolTip(1, QCoreApplication::translate("CloudClean", "%1 字节").arg(Format::count(sum)));
    return item;
}

void CleanPage::ensureFolderChildren(QTreeWidgetItem *folderItem)
{
    if (!folderItem || folderItem->data(0, LoadedRole).toBool()) {
        return;
    }
    const int c = folderItem->data(0, CatIndexRole).toInt();
    const int t = folderItem->data(0, TargetIndexRole).toInt();
    if (c < 0 || c >= m_result.categories.size()) {
        return;
    }
    const CleanCategory &category = m_result.categories.at(c);
    if (t < 0 || t >= category.targets.size()) {
        return;
    }
    const CleanTarget &target = category.targets.at(t);

    // 移除占位子项后按需创建文件行：最多单独列出最大的 kDisplayFileLimit 个，其余合并为一行。
    while (folderItem->childCount() > 0) {
        delete folderItem->takeChild(0);
    }
    const int total = target.files.size();
    const int shown = qMin(total, kDisplayFileLimit);
    for (int f = 0; f < shown; ++f) {
        folderItem->addChild(makeFileItem(c, t, f, 1));
    }
    if (total > shown) {
        folderItem->addChild(makeRemainderItem(c, t, shown, total - shown));
    }
    folderItem->setData(0, LoadedRole, true);
}

int CleanPage::computeItemState(QTreeWidgetItem *item) const
{
    const int kind = item->data(0, CheckDelegate::KindRole).toInt();
    const int c = item->data(0, CatIndexRole).toInt();
    const int t = item->data(0, TargetIndexRole).toInt();
    if (c < 0 || c >= m_result.categories.size()) {
        return 0;
    }
    const CleanCategory &category = m_result.categories.at(c);
    if (kind == CheckDelegate::CategoryKind) {
        return categoryState(category);
    }
    if (t < 0 || t >= category.targets.size()) {
        return 0;
    }
    const CleanTarget &target = category.targets.at(t);
    if (kind == CheckDelegate::FolderKind) {
        return targetState(target);
    }
    // 文件行或“其余 N 个较小文件”合并行：按覆盖的文件区间 [start, start+count) 计算全选 / 半选 / 未选。
    const int start = item->data(0, FileStartRole).toInt();
    const int count = item->data(0, FileCountRole).toInt();
    if (start < 0 || count <= 0) {
        return 0;
    }
    int checked = 0;
    int valid = 0;
    for (int f = start; f < start + count && f < target.files.size(); ++f) {
        if (!target.files.at(f).matches) continue;
        ++valid;
        if (target.files.at(f).checked) {
            ++checked;
        }
    }
    if (valid == 0 || checked == 0) {
        return 0;
    }
    return checked == valid ? 1 : 2;
}

void CleanPage::applyItemState(QTreeWidgetItem *item, int state)
{
    item->setData(0, CheckDelegate::CheckRole, state);
}

void CleanPage::refreshSubtreeStates(QTreeWidgetItem *item)
{
    applyItemState(item, computeItemState(item));
    for (int i = 0; i < item->childCount(); ++i) {
        refreshSubtreeStates(item->child(i));
    }
}

void CleanPage::refreshAncestors(QTreeWidgetItem *item)
{
    for (QTreeWidgetItem *parent = item->parent(); parent; parent = parent->parent()) {
        applyItemState(parent, computeItemState(parent));
    }
}

void CleanPage::setSubtreeChecked(QTreeWidgetItem *item, bool checked)
{
    const int kind = item->data(0, CheckDelegate::KindRole).toInt();
    const int c = item->data(0, CatIndexRole).toInt();
    const int t = item->data(0, TargetIndexRole).toInt();
    if (c < 0 || c >= m_result.categories.size()) {
        return;
    }
    CleanCategory &category = m_result.categories[c];
    if (kind == CheckDelegate::CategoryKind) {
        for (CleanTarget &target : category.targets) {
            for (JunkFile &file : target.files) {
                if (file.matches) file.checked = checked;
            }
        }
    } else if (kind == CheckDelegate::FolderKind) {
        if (t >= 0 && t < category.targets.size()) {
            for (JunkFile &file : category.targets[t].files) {
                if (file.matches) file.checked = checked;
            }
        }
    } else if (kind == CheckDelegate::FileKind) {
        if (t >= 0 && t < category.targets.size()) {
            CleanTarget &target = category.targets[t];
            const int start = item->data(0, FileStartRole).toInt();
            const int count = item->data(0, FileCountRole).toInt();
            for (int f = start; f < start + count && f < target.files.size(); ++f) {
                if (f >= 0 && target.files.at(f).matches) {
                    target.files[f].checked = checked;
                }
            }
        }
    }
    refreshSubtreeStates(item);
}

void CleanPage::onCheckClicked(const QModelIndex &index)
{
    if (m_mode != Mode::Ready) {
        return;
    }
    QTreeWidgetItem *item = m_tree->itemFromIndex(index);
    if (!item) {
        return;
    }
    // 全选 → 取消；未选或半选 → 全选。
    const int state = item->data(0, CheckDelegate::CheckRole).toInt();
    setSubtreeChecked(item, state != 1);
    refreshAncestors(item);
    updateSummary();
    m_tree->viewport()->update();
}

void CleanPage::onExpandClicked(const QModelIndex &index)
{
    QTreeWidgetItem *item = m_tree->itemFromIndex(index);
    if (!item || item->childCount() == 0) {
        return;
    }
    m_tree->setExpanded(index, !m_tree->isExpanded(index));
}

void CleanPage::onItemExpanded(QTreeWidgetItem *item)
{
    if (!item) {
        return;
    }
    item->setData(0, CheckDelegate::ExpandedRole, true);
    // 文件夹首次展开时创建文件行（懒加载）；未展开的文件夹始终保持 1 个占位子项。
    if (item->data(0, CheckDelegate::KindRole).toInt() == CheckDelegate::FolderKind) {
        ensureFolderChildren(item);
    }
    m_tree->viewport()->update();
    updateExpandButton();
}

void CleanPage::onItemCollapsed(QTreeWidgetItem *item)
{
    if (item) {
        item->setData(0, CheckDelegate::ExpandedRole, false);
    }
    m_tree->viewport()->update();
    updateExpandButton();
}

void CleanPage::onRescanClicked()
{
    startScan();
}

void CleanPage::onScanCancelClicked()
{
    if (m_scanWorker && m_mode == Mode::Scanning) {
        m_scanCancelButton->setEnabled(false);
        m_scanCancelButton->setText(QCoreApplication::translate("CloudClean", "正在停止…"));
        m_scanStatusLabel->setText(QCoreApplication::translate("CloudClean", "正在停止扫描，保留已扫描到的结果…"));
        m_scanWorker->cancel();
    }
}

void CleanPage::onSelectAll()
{
    if (m_mode != Mode::Ready) {
        return;
    }
    // 与搜索的清理范围一致，隐藏项的选择保持不变。
    for (auto &category:m_result.categories)
        for (auto &target:category.targets)
            for (auto &file:target.files)
                if (file.matches) file.checked=target.risk==CleanRisk::Recommended;
    for (int i=0;i<m_tree->topLevelItemCount();++i)
        refreshSubtreeStates(m_tree->topLevelItem(i));
    updateSummary();
    m_tree->viewport()->update();
}

void CleanPage::onSelectNone()
{
    if (m_mode != Mode::Ready) {
        return;
    }
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        setSubtreeChecked(m_tree->topLevelItem(i), false);
    }
    updateSummary();
    m_tree->viewport()->update();
}

void CleanPage::onCleanClicked()
{
    if (m_mode != Mode::Ready) {
        return;
    }
    const int selectedFiles = m_result.checkedFileCount();
    const quint64 selectedBytes = m_result.checkedBytes();
    if (selectedFiles <= 0) {
        return;
    }

    const QString text = QCoreApplication::translate("CloudClean", "将删除已勾选的 %1 个文件，预计释放 %2。\n\n"
                                        "· 正在被占用的文件会自动跳过，不影响程序运行\n"
                                        "· 搜索时仅清理匹配且已勾选的文件\n"
                                        "· 文件删除后不可恢复，请确认勾选内容无误")
                             .arg(Format::count(static_cast<quint64>(selectedFiles)), Format::bytes(selectedBytes));
    if (!CleanupDialogs::confirmFiles(this,m_config.appDataDir+"/settings.ini",m_result,text)) {
        return;
    }

    const QVector<QString> checkedPaths = m_result.checkedPaths();
    const QSet<QString> selectedSet(checkedPaths.begin(), checkedPaths.end());

    m_cleanWorker = new CleanWorker(m_config.env, m_result, selectedSet, this);
    connect(m_cleanWorker, &CleanWorker::progress, this, &CleanPage::onCleanProgress, Qt::QueuedConnection);
    connect(m_cleanWorker, &CleanWorker::cleanFinished, this, &CleanPage::onCleanFinished, Qt::QueuedConnection);
    m_cleanProgress->setRange(0, qMax(1, selectedFiles));
    m_cleanProgress->setValue(0);
    setMode(Mode::Cleaning);
    m_cleanWorker->start();
}

void CleanPage::onCleanCancelClicked()
{
    if (m_cleanWorker && m_mode == Mode::Cleaning) {
        m_cleanCancelButton->setEnabled(false);
        m_cleanCancelButton->setText(QCoreApplication::translate("CloudClean", "正在停止…"));
        m_cleanWorker->cancel();
    }
}

void CleanPage::onCleanProgress(int done, int total, const QString &path)
{
    if (m_mode != Mode::Cleaning) {
        return;
    }
    m_cleanProgress->setRange(0, qMax(1, total));
    m_cleanProgress->setValue(done);
    m_cleanStatusLabel->setText(QCoreApplication::translate("CloudClean", "已处理 %1 / %2 个文件")
                                    .arg(Format::count(static_cast<quint64>(done)), Format::count(static_cast<quint64>(total))));
    m_cleanPathLabel->setText(m_cleanPathLabel->fontMetrics().elidedText(path, Qt::ElideMiddle, m_cleanPathLabel->width()));
}

void CleanPage::onCleanFinished(const CleanReport &report)
{
    WorkerLifetime::releaseCompleted(m_cleanWorker);
    m_cleanBusy->stop();

    // ---------------- 生成结果摘要 ----------------
    QString headline;
    if (report.removedFiles > 0) {
        headline = QCoreApplication::translate("CloudClean", "%1已清理 %2 个文件，释放 %3")
                       .arg(report.canceled ? QCoreApplication::translate("CloudClean", "已停止：") : QString(),
                            Format::count(static_cast<quint64>(report.removedFiles)),
                            Format::bytes(report.bytesFreed));
    } else {
        headline = report.canceled ? QCoreApplication::translate("CloudClean", "清理已停止，未删除任何文件") : QCoreApplication::translate("CloudClean", "未能清理所选文件");
    }

    QStringList lines;
    if (report.canceled) {
        lines << QCoreApplication::translate("CloudClean", "清理被手动停止，仅处理了已勾选文件中的一部分。");
    }
    if (report.failedFiles > 0) {
        lines << QCoreApplication::translate("CloudClean", "已跳过 %1 个文件，可能已变化、被占用或没有删除权限。").arg(report.failedFiles);
    }
    if (report.skippedMissing > 0) {
        lines << QCoreApplication::translate("CloudClean", "另有 %1 个文件在清理前已被程序自行删除。").arg(report.skippedMissing);
    }
    if (report.removedEmptyDirs > 0) {
        lines << QCoreApplication::translate("CloudClean", "同时回收了 %1 个空文件夹。").arg(report.removedEmptyDirs);
    }
    if (!report.failures.isEmpty()) {
        lines << QString() << QCoreApplication::translate("CloudClean", "部分未删除的文件：");
        const int shown = qMin(5, report.failures.size());
        for (int i = 0; i < shown; ++i) {
            lines << (QStringLiteral("· ") + report.failures.at(i));
        }
        if (report.failures.size() > shown) {
            lines << QCoreApplication::translate("CloudClean", "· …… 其余 %1 个文件已跳过").arg(report.failures.size() - shown);
        }
    }
    if (lines.isEmpty()) {
        lines << QCoreApplication::translate("CloudClean", "所选垃圾文件已全部删除，C 盘空间已释放。");
    }

    // 写入清理历史（主窗口负责刷新侧边栏容量与历史页）。
    HistoryRecord record;
    record.time = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    record.type = QCoreApplication::translate("CloudClean", "垃圾清理");
    record.summary = headline;
    record.freedBytes = report.bytesFreed;
    record.removedFiles = report.removedFiles;
    emit cleanCompleted(record);

    MessageDialog::detailed(this, QCoreApplication::translate("CloudClean", "清理完成"), headline, lines.join(QLatin1Char('\n')));

    // 清理后原快照已失效，等待用户主动启动下一次扫描。
    m_result = CleanScanResult();
    {
        QSignalBlocker blocker(m_tree);
        m_tree->clear();
    }
    setMode(Mode::Idle);
}

void CleanPage::updateSummary()
{
    const bool ready = (m_mode == Mode::Ready);
    const bool scanning = (m_mode == Mode::Scanning);
    const bool cleaning = (m_mode == Mode::Cleaning);
    const int checkedFiles = m_result.checkedFileCount();
    const quint64 checkedBytes = m_result.checkedBytes();

    if (scanning) {
        m_selectedSizeLabel->setText(QCoreApplication::translate("CloudClean", "扫描中…"));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "正在查找临时文件、缓存与诊断日志"));
    } else if (m_mode == Mode::Idle) {
        m_selectedSizeLabel->setText(QStringLiteral("—"));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "尚未扫描"));
    } else if (cleaning) {
        m_selectedSizeLabel->setText(Format::bytes(checkedBytes));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "正在清理已选的 %1 个文件，请稍候…").arg(Format::count(static_cast<quint64>(checkedFiles))));
    } else if (m_result.isEmpty()) {
        m_selectedSizeLabel->setText(QStringLiteral("0 B"));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "未发现可清理的垃圾文件"));
    } else {
        m_selectedSizeLabel->setText(Format::bytes(checkedBytes));
        QString caption = QCoreApplication::translate("CloudClean", "已选 %1 个文件 · 共扫描到 %2 · %3 个文件夹")
                              .arg(Format::count(static_cast<quint64>(checkedFiles)),
                                   Format::bytes(m_result.totalBytes),
                                   QString::number(m_result.totalTargets));
        caption += m_result.canceled ? QCoreApplication::translate("CloudClean", " · 扫描已手动停止")
                                     : QCoreApplication::translate("CloudClean", " · 扫描于 ") + QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
        m_captionLabel->setText(caption);
    }

    m_cleanButton->setText(ready && checkedFiles > 0
                               ? QCoreApplication::translate("CloudClean", "  一键清理 (%1)").arg(Format::bytes(checkedBytes))
                               : QCoreApplication::translate("CloudClean", "  一键清理"));
    m_cleanButton->setEnabled(!m_maintenance && ready && checkedFiles > 0);
    m_selectAllButton->setEnabled(ready && !m_result.isEmpty());
    m_selectNoneButton->setEnabled(ready && checkedFiles > 0);
}

void CleanPage::updateExpandButton()
{
    const bool ready = (m_mode == Mode::Ready);
    const bool filterActive = !m_filterText.trimmed().isEmpty();
    m_expandButton->setEnabled(ready && !m_result.isEmpty() && !filterActive);

    bool hasExpandable = false;
    bool allExpanded = true;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = m_tree->topLevelItem(i);
        if (top->childCount() > 0) {
            hasExpandable = true;
            if (!top->isExpanded()) {
                allExpanded = false;
            }
        }
        for (int j = 0; j < top->childCount(); ++j) {
            QTreeWidgetItem *folder = top->child(j);
            // 收起状态的文件夹带有 1 个占位子项，同样视为可展开。
            if (folder->childCount() > 0 && !folder->isExpanded()) {
                allExpanded = false;
            }
        }
    }
    m_expandButton->setText((hasExpandable && allExpanded && !filterActive) ? QCoreApplication::translate("CloudClean", "收起全部")
                                                                           : QCoreApplication::translate("CloudClean", "展开全部"));
}

void CleanPage::setFilterText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed == m_filterText) {
        return;
    }
    m_filterText = trimmed;
    applyFilter();
}

void CleanPage::applyFilter()
{
    if (m_mode != Mode::Ready || m_tree->topLevelItemCount() == 0) {
        updateExpandButton();
        return;
    }
    const QString filter = m_filterText.trimmed();
    const bool active = !filter.isEmpty();

    QSignalBlocker blocker(m_tree);
    for (int c = 0; c < m_result.categories.size() && c < m_tree->topLevelItemCount(); ++c) {
        QTreeWidgetItem *top = m_tree->topLevelItem(c);
        CleanCategory &category = m_result.categories[c];
        const bool categoryMatch = matchesFilter(category.name + QLatin1Char(' ') + category.description, filter);
        bool anyFolderVisible = false;

        for (int t = 0; t < category.targets.size() && t < top->childCount(); ++t) {
            QTreeWidgetItem *folder = top->child(t);
            CleanTarget &target = category.targets[t];
            ensureFolderChildren(folder); // 过滤需要逐文件匹配，因此按需创建该文件夹的文件行

            const bool folderMatch = categoryMatch
                                     || matchesFilter(target.name + QLatin1Char(' ') + target.locationText(), filter);
            bool anyFileVisible = false;

            for (int k = 0; k < folder->childCount(); ++k) {
                QTreeWidgetItem *child = folder->child(k);
                const int start = child->data(0, FileStartRole).toInt();
                const int count = child->data(0, FileCountRole).toInt();
                // 合并行也要逐文件匹配，避免一个命中导致整组被清理。
                int hits = 0;
                quint64 bytes = 0;
                for (int f = start; f >= 0 && f < start + count && f < target.files.size(); ++f) {
                    JunkFile &file = target.files[f];
                    file.matches = !active || folderMatch || matchesFilter(file.name + ' ' + file.path, filter);
                    if (file.matches) {
                        ++hits;
                        bytes += file.size;
                    }
                }
                if (count > 1 && hits) {
                    child->setText(0, QCoreApplication::translate("CloudClean", "其余 %1 个较小文件").arg(Format::count(hits)));
                    child->setText(1, Format::bytes(bytes));
                    child->setText(2, Format::count(hits));
                    child->setToolTip(0, child->text(0));
                    child->setToolTip(1, QCoreApplication::translate("CloudClean", "%1 字节").arg(Format::count(bytes)));
                }
                child->setHidden(!hits);
                anyFileVisible |= hits > 0;
            }

            const bool folderVisible = !active || categoryMatch || folderMatch || anyFileVisible;
            folder->setHidden(!folderVisible);
            const bool expandFolder = active ? folderVisible : m_autoExpand;
            folder->setExpanded(expandFolder);
            folder->setData(0, CheckDelegate::ExpandedRole, expandFolder);
            if (folderVisible) {
                anyFolderVisible = true;
            }
        }

        const bool topVisible = !active || categoryMatch || anyFolderVisible;
        top->setHidden(!topVisible);
        refreshSubtreeStates(top);
        // 分类始终保持展开，便于在过滤结果中直接看到命中的文件夹与文件。
        top->setExpanded(true);
        top->setData(0, CheckDelegate::ExpandedRole, true);
    }
    blocker.unblock();

    m_tree->viewport()->update();
    updateExpandButton();
    updateSummary();
}
