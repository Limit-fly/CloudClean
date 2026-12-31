#pragma once

#include "core/AppConfig.h"
#include "core/CleanHistory.h"
#include "core/CleanModels.h"

#include <QWidget>

class BusyIndicator;
class CheckDelegate;
class StoragePanel;
class CleanScanWorker;
class CleanWorker;
class QLabel;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * @brief 垃圾清理页面（网易云风格）。
 *
 * 页面只做编排与展示：扫描 / 清理在后台线程执行，清理规则与删除逻辑全部位于 core 层。
 * 树结构：分类 → 清理目标（文件夹）→ 具体文件；每个节点都可勾选，
 * 文件夹与分类的勾选状态由 CleanScanResult 中各文件的 checked 字段实时推导。
 *
 * 性能设计：
 *  - 文件夹默认收起，展开时才创建文件行（懒加载），大目录不会拖慢首次展示；
 *  - 单个文件夹最多单独列出最大的 300 个文件，其余较小文件合并为一行“其余 N 个较小文件”，
 *    该行同样可勾选，统计与清理仍精确覆盖全部文件。
 */
class CleanPage : public QWidget {
    Q_OBJECT
public:
    /// 单个文件夹单独列出的最大文件数，超出部分合并为一行。
    static constexpr int kDisplayFileLimit = 300;

    explicit CleanPage(const AppConfig &config, QWidget *parent = nullptr);
    ~CleanPage() override;

    /// 开始（或重新开始）扫描。
    void startScan();

    /// 顶部搜索框实时过滤：按文件 / 文件夹 / 分类名称与路径筛选。
    void setFilterText(const QString &text);

    /// 扫描完成后是否自动展开所有文件夹（截图 / 验收辅助）。
    void setAutoExpand(bool enabled) { m_autoExpand = enabled; }

    bool isBusy() const;

signals:
    /// 垃圾清理完成，通知主窗口写入历史并刷新侧边栏容量。
    void cleanCompleted(const HistoryRecord &record);
    void busyChanged(bool busy);

private:
    enum class Mode { Idle, Scanning, Ready, Cleaning };
    enum TreeRole {
        CatIndexRole = Qt::UserRole + 10, ///< int：分类下标
        TargetIndexRole,                  ///< int：清理目标下标（分类行为 -1）
        FileStartRole,                    ///< int：该行覆盖的起始文件下标
        FileCountRole,                    ///< int：该行覆盖的文件数量（1 = 单个文件，>1 = 合并行）
        LoadedRole                        ///< bool：文件夹的文件行是否已创建
    };

    void buildUi();
    QWidget *buildScanView();
    QWidget *buildTreeView();
    QWidget *buildEmptyView(bool idle = false);
    QWidget *buildCleaningView();

    void setMode(Mode mode);
    void rebuildTree();
    void ensureFolderChildren(QTreeWidgetItem *folderItem);
    void applyFilter();
    void updateSummary();
    void updateExpandButton();

    QTreeWidgetItem *makeCategoryItem(int c);
    QTreeWidgetItem *makeFolderItem(int c, int t);
    QTreeWidgetItem *makeFileItem(int c, int t, int start, int count);
    QTreeWidgetItem *makeRemainderItem(int c, int t, int start, int count);

    int computeItemState(QTreeWidgetItem *item) const;
    void applyItemState(QTreeWidgetItem *item, int state);
    void refreshSubtreeStates(QTreeWidgetItem *item);
    void refreshAncestors(QTreeWidgetItem *item);
    void setSubtreeChecked(QTreeWidgetItem *item, bool checked);

    void onScanProgress(const QString &category, const QString &target);
    void onScanFinished(const CleanScanResult &result);
    void onCleanProgress(int done, int total, const QString &path);
    void onCleanFinished(const CleanReport &report);
    void onCheckClicked(const QModelIndex &index);
    void onExpandClicked(const QModelIndex &index);
    void onItemExpanded(QTreeWidgetItem *item);
    void onItemCollapsed(QTreeWidgetItem *item);
    void onRescanClicked();
    void onCleanClicked();
    void onSelectAll();
    void onSelectNone();
    void onCleanCancelClicked();
    void onScanCancelClicked();

    AppConfig m_config;
    StoragePanel *m_storage = nullptr;
    QPushButton *m_openStorage = nullptr;
    bool m_maintenance = false;
    CleanScanResult m_result;
    Mode m_mode = Mode::Idle;
    CleanScanWorker *m_scanWorker = nullptr;
    CleanWorker *m_cleanWorker = nullptr;
    bool m_autoExpand = false;
    QString m_filterText;

    // 顶部区域
    QLabel *m_selectedSizeLabel = nullptr;
    QLabel *m_captionLabel = nullptr;
    QPushButton *m_rescanButton = nullptr;
    QPushButton *m_cleanButton = nullptr;
    QPushButton *m_selectAllButton = nullptr;
    QPushButton *m_selectNoneButton = nullptr;
    QPushButton *m_expandButton = nullptr;

    // 卡片堆叠：扫描中 / 清理树 / 空状态 / 清理中 / 待扫描
    QStackedWidget *m_stack = nullptr;
    BusyIndicator *m_scanBusy = nullptr;
    QLabel *m_scanStatusLabel = nullptr;
    QPushButton *m_scanCancelButton = nullptr;
    BusyIndicator *m_cleanBusy = nullptr;
    QLabel *m_cleanStatusLabel = nullptr;
    QLabel *m_cleanPathLabel = nullptr;
    QProgressBar *m_cleanProgress = nullptr;
    QPushButton *m_cleanCancelButton = nullptr;

    QTreeWidget *m_tree = nullptr;
    CheckDelegate *m_delegate = nullptr;
};
