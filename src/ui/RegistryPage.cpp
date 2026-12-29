#include <QCoreApplication>
#include "ui/RegistryPage.h"
#include <QFileDialog>
#include <QDesktopServices>
#include <QUrl>

#include "app/IconProvider.h"
#include "app/Theme.h"
#include "core/Format.h"
#include "core/RegistryScanner.h"
#include "ui/widgets/BusyIndicator.h"
#include "ui/widgets/CheckDelegate.h"
#include "ui/widgets/MessageDialog.h"
#include "workers/RegistryCleanWorker.h"
#include "workers/RegistryScanWorker.h"

#include <QDateTime>
#include <QDir>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace {

template <typename T>
void stopAndReleaseWorker(T *&worker)
{
    if (!worker) {
        return;
    }
    worker->wait(3000);
    worker->disconnect();
    worker->deleteLater();
    worker = nullptr;
}

/// 每个分类对应的图标（与 CleanPage 的图标体系保持一致）。
QString iconForCategory(const QString &categoryId)
{
    if (categoryId == QStringLiteral("uninstall")) return QStringLiteral("clean");
    if (categoryId == QStringLiteral("startup")) return QStringLiteral("refresh");
    if (categoryId == QStringLiteral("shared_dll")) return QStringLiteral("file");
    if (categoryId == QStringLiteral("app_paths")) return QStringLiteral("folder");
    if (categoryId == QStringLiteral("mui_cache")) return QStringLiteral("history");
    return QStringLiteral("registry");
}

} // namespace

RegistryPage::RegistryPage(const AppConfig &config, QWidget *parent)
    : QWidget(parent)
    , m_config(config)
{
    setObjectName(QStringLiteral("pageRoot"));
    buildUi();
    setMode(Mode::Idle);
    // 进入页面或启动后由主窗口在首次显示时触发扫描；这里不自动扫描以节省启动时间。
}

RegistryPage::~RegistryPage()
{
    if (m_scanWorker) {
        m_scanWorker->cancel();
        m_scanWorker->wait(5000);
    }
    if (m_cleanWorker) {
        m_cleanWorker->wait(5000);
    }
}

bool RegistryPage::isBusy() const
{
    return m_mode == Mode::Scanning || m_mode == Mode::Cleaning;
}

void RegistryPage::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(32, 24, 32, 14);
    root->setSpacing(14);

    // ---------------- 标题与按钮 ----------------
    auto *header = new QHBoxLayout();
    header->setSpacing(10);
    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(4);
    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "注册表清理"), this);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 26px; font-weight: 700; background: transparent;"));
    auto *subtitle = new QLabel(QCoreApplication::translate("CloudClean", "检测无效的卸载项、失效启动项与丢失的共享 DLL 注册，删除前自动导出 .reg 备份"), this);
    subtitle->setWordWrap(true);
    subtitle->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    titleBox->addWidget(title);
    titleBox->addWidget(subtitle);
    header->addLayout(titleBox);
    header->addStretch(1);

    m_rescanButton = new QPushButton(QCoreApplication::translate("CloudClean", "  重新扫描"), this);
    m_rescanButton->setObjectName(QStringLiteral("pillGhost"));
    m_rescanButton->setIcon(IconProvider::icon(QStringLiteral("refresh"), 15, QColor(0x55, 0x55, 0x5A)));
    m_rescanButton->setIconSize(QSize(15, 15));
    m_rescanButton->setCursor(Qt::PointingHandCursor);
    connect(m_rescanButton, &QPushButton::clicked, this, &RegistryPage::startScan);

    m_cleanButton = new QPushButton(QCoreApplication::translate("CloudClean", "  一键清理"), this);
    m_cleanButton->setObjectName(QStringLiteral("pillPrimary"));
    m_cleanButton->setIcon(IconProvider::icon(QStringLiteral("registry"), 16, Qt::white));
    m_cleanButton->setIconSize(QSize(16, 16));
    m_cleanButton->setCursor(Qt::PointingHandCursor);
    connect(m_cleanButton, &QPushButton::clicked, this, &RegistryPage::onCleanClicked);

    auto *restore = new QPushButton(QCoreApplication::translate("CloudClean", "还原备份"), this);
    restore->setObjectName("pillGhost");
    restore->setEnabled(!m_config.sandbox);
    connect(this, &RegistryPage::busyChanged, restore, [this, restore](bool busy) {
        restore->setEnabled(!busy && !m_config.sandbox);
    });
    connect(restore, &QPushButton::clicked, this, [this] {
        if (!QDir(m_config.backupRoot).exists()) {
            MessageDialog::info(this, QCoreApplication::translate("CloudClean", "还原备份"), QCoreApplication::translate("CloudClean", "暂时没有注册表备份"));
            return;
        }
        const auto path = QFileDialog::getOpenFileName(this, QCoreApplication::translate("CloudClean", "选择要还原的备份"), m_config.backupRoot, "*.reg");
        if (path.isEmpty()) return;
        const auto base = QDir(m_config.backupRoot).canonicalPath();
        if (base.isEmpty() || !QFileInfo(path).canonicalFilePath().startsWith(base + '/', Qt::CaseInsensitive)
            || !path.endsWith(".reg", Qt::CaseInsensitive)) return;
        if (MessageDialog::confirm(this, QCoreApplication::translate("CloudClean", "还原备份"),
            QCoreApplication::translate("CloudClean", "Windows 将请求确认导入。请核对来源，同名值会被覆盖。导入后请重新扫描。") + "\n\n" + path,
            QCoreApplication::translate("CloudClean", "打开注册表编辑器"), QCoreApplication::translate("CloudClean", "取消"))) {
            if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
                MessageDialog::info(this, QCoreApplication::translate("CloudClean", "还原备份"), QCoreApplication::translate("CloudClean", "无法打开备份文件"));
        }
    });
    header->addWidget(restore);
    header->addWidget(m_rescanButton, 0, Qt::AlignVCenter);
    header->addSpacing(2);
    header->addWidget(m_cleanButton, 0, Qt::AlignVCenter);
    root->addLayout(header);

    // ---------------- 汇总卡片 ----------------
    auto *summaryCard = new QFrame(this);
    summaryCard->setObjectName(QStringLiteral("summaryCard"));
    summaryCard->setFixedHeight(86);
    summaryCard->setStyleSheet(QStringLiteral(
        "QFrame#summaryCard { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #FFF3F3, stop:0.55 #FFF8F8, stop:1 #FFFFFF);"
        " border: 1px solid #FFE0E0; border-radius: 14px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *summaryLayout = new QHBoxLayout(summaryCard);
    summaryLayout->setContentsMargins(24, 12, 16, 12);
    summaryLayout->setSpacing(8);

    auto *summaryLeft = new QVBoxLayout();
    summaryLeft->setSpacing(0);
    m_selectedLabel = new QLabel(QStringLiteral("—"), summaryCard);
    m_selectedLabel->setStyleSheet(QStringLiteral("color: #EC4141; font-size: 28px; font-weight: 700;"));
    m_captionLabel = new QLabel(QCoreApplication::translate("CloudClean", "尚未扫描注册表"), summaryCard);
    m_captionLabel->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 12px;"));
    m_captionLabel->setToolTip(QCoreApplication::translate("CloudClean", "清理前会自动将涉及的注册表键导出为 .reg 文件，保存在：%1").arg(m_config.backupRoot));
    summaryLeft->addWidget(m_selectedLabel);
    summaryLeft->addWidget(m_captionLabel);
    summaryLayout->addLayout(summaryLeft);
    summaryLayout->addStretch(1);

    auto *selectAll = new QPushButton(QCoreApplication::translate("CloudClean", "全选"), summaryCard);
    auto *selectNone = new QPushButton(QCoreApplication::translate("CloudClean", "全不选"), summaryCard);
    m_selectAllButton = selectAll;
    m_selectNoneButton = selectNone;
    for (QPushButton *button : {selectAll, selectNone}) {
        button->setObjectName(QStringLiteral("linkButton"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        summaryLayout->addWidget(button);
    }
    connect(selectAll, &QPushButton::clicked, this, &RegistryPage::onSelectAll);
    connect(selectNone, &QPushButton::clicked, this, &RegistryPage::onSelectNone);
    root->addWidget(summaryCard);

    // ---------------- 卡片堆叠 ----------------
    auto *treeCard = new QFrame(this);
    treeCard->setObjectName(QStringLiteral("treeCard"));
    treeCard->setStyleSheet(QStringLiteral(
        "QFrame#treeCard { background: #FFFFFF; border: 1px solid #ECECEF; border-radius: 12px; }"));
    auto *cardLayout = new QVBoxLayout(treeCard);
    cardLayout->setContentsMargins(1, 1, 1, 1);
    cardLayout->setSpacing(0);

    m_stack = new QStackedWidget(treeCard);
    m_stack->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; border: none; }"));
    m_stack->addWidget(buildScanView());
    m_stack->addWidget(buildTreeView());
    m_stack->addWidget(buildEmptyView());
    m_stack->addWidget(buildCleaningView());
    cardLayout->addWidget(m_stack);
    root->addWidget(treeCard, 1);

    // ---------------- 底部提示 ----------------
    auto *footer = new QHBoxLayout();
    footer->setSpacing(6);
    auto *shieldIcon = new QLabel(this);
    shieldIcon->setPixmap(IconProvider::pixmap(QStringLiteral("shield"), 14, QColor(0x9A, 0x9A, 0x9E)));
    auto *hint = new QLabel(QCoreApplication::translate("CloudClean", "仅检测“指向的文件已不存在”的冗余记录；MSI 安装项、安装目录仍有效的卸载项与相对命令不会被判定为无效。"), this);
    hint->setStyleSheet(QStringLiteral("color: #9A9A9E; font-size: 12px; background: transparent;"));
    footer->addWidget(shieldIcon);
    footer->addWidget(hint);
    footer->addStretch(1);
    root->addLayout(footer);
}

QWidget *RegistryPage::buildScanView()
{
    auto *view = new QWidget(this);
    auto *layout = new QVBoxLayout(view);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);
    layout->addStretch(1);

    m_scanBusy = new BusyIndicator(view);
    m_scanBusy->setDiameter(30);
    layout->addWidget(m_scanBusy, 0, Qt::AlignHCenter);

    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "正在扫描无效注册表项…"), view);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 16px; font-weight: 700; background: transparent;"));
    layout->addWidget(title);

    auto *sub = new QLabel(QCoreApplication::translate("CloudClean", "检查卸载项、启动项、共享 DLL、App Paths 与 MuiCache 是否指向已不存在的文件"), view);
    sub->setAlignment(Qt::AlignCenter);
    sub->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    layout->addWidget(sub);

    layout->addStretch(1);
    return view;
}

QWidget *RegistryPage::buildTreeView()
{
    auto *view = new QWidget(this);
    auto *layout = new QVBoxLayout(view);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_tree = new QTreeWidget(view);
    m_tree->setObjectName(QStringLiteral("registryTree"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({QCoreApplication::translate("CloudClean", "无效项目"), QCoreApplication::translate("CloudClean", "类别"), QCoreApplication::translate("CloudClean", "判定依据")});
    m_tree->setRootIsDecorated(false);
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
    m_tree->setColumnWidth(1, 128);
    m_tree->setColumnWidth(2, 330);
    m_tree->headerItem()->setTextAlignment(1, Qt::AlignLeft | Qt::AlignVCenter);
    m_tree->headerItem()->setTextAlignment(2, Qt::AlignLeft | Qt::AlignVCenter);

    m_delegate = new CheckDelegate(m_tree);
    m_tree->setItemDelegate(m_delegate);
    connect(m_delegate, &CheckDelegate::checkClicked, this, &RegistryPage::onCheckClicked);
    connect(m_delegate, &CheckDelegate::expandClicked, this, &RegistryPage::onExpandClicked);
    connect(m_tree, &QTreeWidget::itemExpanded, this, &RegistryPage::onItemExpanded);
    connect(m_tree, &QTreeWidget::itemCollapsed, this, &RegistryPage::onItemCollapsed);

    layout->addWidget(m_tree);
    return view;
}

QWidget *RegistryPage::buildEmptyView()
{
    auto *view = new QWidget(this);
    auto *layout = new QVBoxLayout(view);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);
    layout->addStretch(1);

    auto *iconLabel = new QLabel(view);
    iconLabel->setFixedSize(76, 76);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setPixmap(IconProvider::pixmap(QStringLiteral("shield"), 34, Theme::color(Theme::kPrimary)));
    iconLabel->setStyleSheet(QStringLiteral("background: #FFF1F1; border-radius: 38px;"));
    layout->addWidget(iconLabel, 0, Qt::AlignHCenter);

    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "没有发现无效的注册表项"), view);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 17px; font-weight: 700; background: transparent;"));
    layout->addWidget(title);

    auto *sub = new QLabel(QCoreApplication::translate("CloudClean", "卸载项、启动项、共享 DLL、App Paths 与 MuiCache 均未发现失效记录"), view);
    sub->setAlignment(Qt::AlignCenter);
    sub->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    layout->addWidget(sub);

    layout->addStretch(1);
    return view;
}

QWidget *RegistryPage::buildCleaningView()
{
    auto *view = new QWidget(this);
    auto *layout = new QVBoxLayout(view);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);
    layout->addStretch(1);

    m_cleanBusy = new BusyIndicator(view);
    m_cleanBusy->setDiameter(30);
    layout->addWidget(m_cleanBusy, 0, Qt::AlignHCenter);

    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "正在备份并清理无效注册表项…"), view);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 16px; font-weight: 700; background: transparent;"));
    layout->addWidget(title);

    auto *sub = new QLabel(QCoreApplication::translate("CloudClean", "先导出 .reg 备份，确认备份成功后再删除所选项目"), view);
    sub->setAlignment(Qt::AlignCenter);
    sub->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    layout->addWidget(sub);

    layout->addStretch(1);
    return view;
}

void RegistryPage::setMode(Mode mode)
{
    m_mode = mode;
    if (mode == Mode::Scanning) {
        m_scanBusy->start();
        m_stack->setCurrentIndex(0);
    } else if (mode == Mode::Cleaning) {
        m_cleanBusy->start();
        m_stack->setCurrentIndex(3);
    } else if (mode == Mode::Ready) {
        m_scanBusy->stop();
        m_cleanBusy->stop();
        m_stack->setCurrentIndex(m_result.isEmpty() ? 2 : 1);
    } else {
        m_scanBusy->stop();
        m_cleanBusy->stop();
    }
    const bool busy = isBusy();
    m_rescanButton->setEnabled(!busy);
    m_rescanButton->setText(mode == Mode::Scanning ? QCoreApplication::translate("CloudClean", "  扫描中…") : QCoreApplication::translate("CloudClean", "  重新扫描"));
    updateSummary();
    emit busyChanged(busy);
}

void RegistryPage::startScan()
{
    if (m_config.sandbox) {
        setMode(Mode::Ready);
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "沙盒模式下禁用真实注册表操作"));
        m_rescanButton->setEnabled(false);
        return;
    }
    if (isBusy()) {
        return;
    }
    m_result = RegistryScanResult();
    {
        QSignalBlocker blocker(m_tree);
        m_tree->clear();
    }
    m_scanWorker = new RegistryScanWorker(this);
    connect(m_scanWorker, &RegistryScanWorker::scanFinished, this, &RegistryPage::onScanFinished, Qt::QueuedConnection);
    setMode(Mode::Scanning);
    m_scanWorker->start();
}

void RegistryPage::onScanFinished(const RegistryScanResult &result)
{
    stopAndReleaseWorker(m_scanWorker);
    m_result = result;
    rebuildTree();
    setMode(Mode::Ready);
    if (!m_filterText.isEmpty()) {
        applyFilter();
    }
}

void RegistryPage::rebuildTree()
{
    QSignalBlocker blocker(m_tree);
    m_tree->clear();

    const QVector<RegistryCategoryMeta> metas = RegistryScanner::categories();
    for (const RegistryCategoryMeta &meta : metas) {
        // 收集该分类下的条目下标
        QVector<int> indices;
        for (int i = 0; i < m_result.entries.size(); ++i) {
            if (m_result.entries.at(i).categoryId == meta.id) {
                indices.append(i);
            }
        }
        if (indices.isEmpty()) {
            continue;
        }

        auto *categoryItem = new QTreeWidgetItem();
        categoryItem->setText(0, meta.name);
        categoryItem->setIcon(0, IconProvider::icon(iconForCategory(meta.id), 18, Theme::color(Theme::kPrimary)));
        categoryItem->setData(0, CheckDelegate::KindRole, static_cast<int>(CheckDelegate::RegistryCategoryKind));
        categoryItem->setData(0, CheckDelegate::LevelRole, 0);
        categoryItem->setData(0, CheckDelegate::SecondaryRole, meta.description);
        categoryItem->setData(0, CheckDelegate::ExpandedRole, true);
        for (int col = 0; col < 3; ++col) {
            categoryItem->setData(col, CheckDelegate::AlignLeftRole, true); // 注册表树右侧两列均左对齐
        }
        categoryItem->setData(0, CategoryIdRole, meta.id);
        categoryItem->setData(0, EntryIndexRole, -1);
        categoryItem->setText(1, meta.name);
        categoryItem->setText(2, QCoreApplication::translate("CloudClean", "%1 项").arg(indices.size()));
        categoryItem->setToolTip(0, meta.description);
        m_tree->addTopLevelItem(categoryItem);

        for (int entryIndex : indices) {
            const RegistryEntry &entry = m_result.entries.at(entryIndex);
            auto *child = new QTreeWidgetItem();
            child->setText(0, entry.name);
            child->setIcon(0, IconProvider::icon(QStringLiteral("file"), 18, QColor(0xB0, 0xB0, 0xB6)));
            child->setData(0, CheckDelegate::CheckRole, entry.checked ? 1 : 0);
            child->setData(0, CheckDelegate::KindRole, static_cast<int>(CheckDelegate::RegistryEntryKind));
            child->setData(0, CheckDelegate::LevelRole, 1);
            child->setData(0, CheckDelegate::SecondaryRole, entry.fullPath());
            child->setData(0, CheckDelegate::ExpandedRole, false);
            for (int col = 0; col < 3; ++col) {
                child->setData(col, CheckDelegate::AlignLeftRole, true);
            }
            child->setData(0, CategoryIdRole, meta.id);
            child->setData(0, EntryIndexRole, entryIndex);
            child->setText(1, meta.name);
            child->setText(2, entry.reason);
            child->setToolTip(0, QCoreApplication::translate("CloudClean", "%1\n位置：%2\n依据：%3\n操作：%4")
                                     .arg(entry.name, entry.fullPath(), entry.reason,
                                          entry.deleteWholeKey ? QCoreApplication::translate("CloudClean", "删除整个无效注册表项")
                                                               : QCoreApplication::translate("CloudClean", "仅删除该注册表值")));
            child->setToolTip(2, entry.reason);
            categoryItem->addChild(child);
        }
        refreshItemStates(categoryItem);
        categoryItem->setExpanded(true);
    }
    blocker.unblock();
}

int RegistryPage::categoryState(const QString &categoryId) const
{
    bool any = false;
    bool all = true;
    for (const RegistryEntry &entry : m_result.entries) {
        if (!entry.matches || entry.categoryId != categoryId) {
            continue;
        }
        any = true;
        if (!entry.checked) {
            all = false;
        }
    }
    if (!any) {
        return 0;
    }
    return all ? 1 : 2;
}

void RegistryPage::refreshItemStates(QTreeWidgetItem *categoryItem)
{
    if (!categoryItem) {
        return;
    }
    const QString categoryId = categoryItem->data(0, CategoryIdRole).toString();
    for (int i = 0; i < categoryItem->childCount(); ++i) {
        QTreeWidgetItem *child = categoryItem->child(i);
        const int entryIndex = child->data(0, EntryIndexRole).toInt();
        if (entryIndex >= 0 && entryIndex < m_result.entries.size()) {
            child->setData(0, CheckDelegate::CheckRole, m_result.entries.at(entryIndex).checked ? 1 : 0);
        }
    }
    categoryItem->setData(0, CheckDelegate::CheckRole, categoryState(categoryId));
}

void RegistryPage::refreshAncestors(QTreeWidgetItem *item)
{
    for (QTreeWidgetItem *parent = item->parent(); parent; parent = parent->parent()) {
        parent->setData(0, CheckDelegate::CheckRole, categoryState(parent->data(0, CategoryIdRole).toString()));
    }
}

void RegistryPage::onCheckClicked(const QModelIndex &index)
{
    if (m_mode != Mode::Ready) {
        return;
    }
    QTreeWidgetItem *item = m_tree->itemFromIndex(index);
    if (!item) {
        return;
    }
    const int kind = item->data(0, CheckDelegate::KindRole).toInt();
    const int state = item->data(0, CheckDelegate::CheckRole).toInt();
    const bool newChecked = (state != 1);

    if (kind == CheckDelegate::RegistryCategoryKind) {
        const QString categoryId = item->data(0, CategoryIdRole).toString();
        for (RegistryEntry &entry : m_result.entries) {
            if (entry.matches && entry.categoryId == categoryId) {
                entry.checked = newChecked;
            }
        }
        refreshItemStates(item);
        refreshAncestors(item);
    } else {
        const int entryIndex = item->data(0, EntryIndexRole).toInt();
        if (entryIndex >= 0 && entryIndex < m_result.entries.size()) {
            m_result.entries[entryIndex].checked = newChecked;
            item->setData(0, CheckDelegate::CheckRole, newChecked ? 1 : 0);
            refreshAncestors(item);
        }
    }
    updateSummary();
    m_tree->viewport()->update();
}

void RegistryPage::onExpandClicked(const QModelIndex &index)
{
    QTreeWidgetItem *item = m_tree->itemFromIndex(index);
    if (!item || item->childCount() == 0) {
        return;
    }
    m_tree->setExpanded(index, !m_tree->isExpanded(index));
}

void RegistryPage::onItemExpanded(QTreeWidgetItem *item)
{
    if (item) {
        item->setData(0, CheckDelegate::ExpandedRole, true);
    }
    m_tree->viewport()->update();
}

void RegistryPage::onItemCollapsed(QTreeWidgetItem *item)
{
    if (item) {
        item->setData(0, CheckDelegate::ExpandedRole, false);
    }
    m_tree->viewport()->update();
}

void RegistryPage::onSelectAll()
{
    if (m_mode != Mode::Ready) {
        return;
    }
    for (RegistryEntry &entry : m_result.entries) {
        if (entry.matches) entry.checked = true;
    }
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        refreshItemStates(m_tree->topLevelItem(i));
    }
    updateSummary();
    m_tree->viewport()->update();
}

void RegistryPage::onSelectNone()
{
    if (m_mode != Mode::Ready) {
        return;
    }
    for (RegistryEntry &entry : m_result.entries) {
        if (entry.matches) entry.checked = false;
    }
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        refreshItemStates(m_tree->topLevelItem(i));
    }
    updateSummary();
    m_tree->viewport()->update();
}

void RegistryPage::onCleanClicked()
{
    if (m_mode != Mode::Ready) {
        return;
    }
    const QVector<QString> checkedIds = m_result.checkedIds();
    if (checkedIds.isEmpty()) {
        return;
    }
    const int count = checkedIds.size();
    const QString text = QCoreApplication::translate("CloudClean", "将删除已勾选的 %1 项无效注册表项。\n\n"
                                        "· 删除前会自动导出 .reg 备份到：\n  %2\n"
                                        "· 如清理后需要恢复，双击备份目录中的 .reg 文件并确认导入即可\n"
                                        "· 仅删除判定为失效的条目，不触碰其他注册表内容")
                             .arg(QString::number(count), m_config.backupRoot);
    if (!MessageDialog::confirm(this, QCoreApplication::translate("CloudClean", "确认清理无效注册表项？"), text,
                                QCoreApplication::translate("CloudClean", "备份并清理"), QCoreApplication::translate("CloudClean", "再想想"))) {
        return;
    }

    const QSet<QString> selectedSet(checkedIds.begin(), checkedIds.end());
    m_cleanWorker = new RegistryCleanWorker(m_result, selectedSet, m_config.backupRoot, this);
    connect(m_cleanWorker, &RegistryCleanWorker::cleanFinished, this, &RegistryPage::onCleanFinished, Qt::QueuedConnection);
    setMode(Mode::Cleaning);
    m_cleanWorker->start();
}

void RegistryPage::onCleanFinished(const RegistryCleanReport &report)
{
    stopAndReleaseWorker(m_cleanWorker);
    m_cleanBusy->stop();

    QString headline;
    if (report.removed > 0) {
        headline = QCoreApplication::translate("CloudClean", "已删除 %1 项无效注册表项").arg(report.removed);
    } else {
        headline = QCoreApplication::translate("CloudClean", "未能删除所选注册表项");
    }

    QStringList lines;
    if (!report.backupDir.isEmpty()) {
        lines << QCoreApplication::translate("CloudClean", "备份目录：%1").arg(QDir::toNativeSeparators(report.backupDir));
        lines << QCoreApplication::translate("CloudClean", "已生成 %1 个 .reg 备份文件与 index.txt 说明；双击 .reg 文件即可恢复对应注册表键。").arg(report.backupFiles.size());
    }
    if (report.failed > 0) {
        lines << QString() << QCoreApplication::translate("CloudClean", "有 %1 项未能删除或已跳过：").arg(report.failed);
        const int shown = qMin(5, report.failures.size());
        for (int i = 0; i < shown; ++i) {
            lines << (QStringLiteral("· ") + report.failures.at(i));
        }
    }
    if (lines.isEmpty()) {
        lines << QCoreApplication::translate("CloudClean", "所选无效注册表项已全部删除。");
    }

    HistoryRecord record;
    record.time = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    record.type = QCoreApplication::translate("CloudClean", "注册表清理");
    record.summary = headline;
    record.registryRemoved = report.removed;
    emit registryCompleted(record);

    MessageDialog::detailed(this, QCoreApplication::translate("CloudClean", "注册表清理完成"), headline, lines.join(QLatin1Char('\n')));

    // 重新扫描，只保留仍存在的无效项。
    m_result = RegistryScanResult();
    {
        QSignalBlocker blocker(m_tree);
        m_tree->clear();
    }
    setMode(Mode::Idle);
    startScan();
}

void RegistryPage::updateSummary()
{
    const bool ready = (m_mode == Mode::Ready);
    const bool scanning = (m_mode == Mode::Scanning);
    const bool cleaning = (m_mode == Mode::Cleaning);
    const int total = m_result.entries.size();
    const int checked = m_result.checkedCount();

    if (scanning) {
        m_selectedLabel->setText(QCoreApplication::translate("CloudClean", "扫描中…"));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "正在检查卸载项、启动项、SharedDLLs、App Paths 与 MuiCache"));
    } else if (cleaning) {
        m_selectedLabel->setText(QCoreApplication::translate("CloudClean", "%1 项").arg(checked));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "正在备份并删除已选的 %1 项无效注册表项…").arg(checked));
    } else if (m_mode == Mode::Idle) {
        m_selectedLabel->setText(QStringLiteral("—"));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "尚未扫描注册表"));
    } else if (total == 0) {
        m_selectedLabel->setText(QCoreApplication::translate("CloudClean", "0 项"));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "未发现无效的注册表项"));
    } else {
        m_selectedLabel->setText(QCoreApplication::translate("CloudClean", "%1 项").arg(checked));
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "已选无效注册表项 · 共扫描到 %1 项 · 删除前自动导出 .reg 备份").arg(total));
    }

    m_cleanButton->setText(ready && checked > 0 ? QCoreApplication::translate("CloudClean", "  一键清理 (%1 项)").arg(checked)
                                                : QCoreApplication::translate("CloudClean", "  一键清理"));
    m_cleanButton->setEnabled(ready && checked > 0);
    m_selectAllButton->setEnabled(ready && total > 0 && checked < total);
    m_selectNoneButton->setEnabled(ready && checked > 0);
}

void RegistryPage::setFilterText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed == m_filterText) {
        return;
    }
    m_filterText = trimmed;
    applyFilter();
}

void RegistryPage::applyFilter()
{
    if (m_mode != Mode::Ready || m_tree->topLevelItemCount() == 0) {
        return;
    }
    const QString filter = m_filterText.trimmed();
    const bool active = !filter.isEmpty();

    QSignalBlocker blocker(m_tree);
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *categoryItem = m_tree->topLevelItem(i);
        const bool categoryMatch = !active
                                   || categoryItem->text(0).contains(filter, Qt::CaseInsensitive)
                                   || categoryItem->text(1).contains(filter, Qt::CaseInsensitive);
        bool anyChildVisible = false;
        for (int j = 0; j < categoryItem->childCount(); ++j) {
            QTreeWidgetItem *child = categoryItem->child(j);
            const bool match = categoryMatch
                               || child->text(0).contains(filter, Qt::CaseInsensitive)
                               || child->data(0, CheckDelegate::SecondaryRole).toString().contains(filter, Qt::CaseInsensitive)
                               || child->text(2).contains(filter, Qt::CaseInsensitive);
            m_result.entries[child->data(0, EntryIndexRole).toInt()].matches = match;
            child->setHidden(!match);
            if (match) {
                anyChildVisible = true;
            }
        }
        const bool visible = categoryMatch || anyChildVisible;
        categoryItem->setHidden(!visible);
        refreshItemStates(categoryItem);
        categoryItem->setExpanded(true);
        categoryItem->setData(0, CheckDelegate::ExpandedRole, true);
    }
    blocker.unblock();
    updateSummary();
    m_tree->viewport()->update();
}
