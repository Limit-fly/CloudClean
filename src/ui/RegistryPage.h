#pragma once

#include "core/AppConfig.h"
#include "core/CleanHistory.h"
#include "core/RegistryModels.h"

#include <QWidget>

class BusyIndicator;
class CheckDelegate;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;
class RegistryCleanWorker;
class RegistryScanWorker;

/**
 * @brief 注册表清理页面。
 *
 * 展示五类无效注册表项（无效卸载项、失效启动项、丢失的共享 DLL 注册、失效的 App Paths、失效的 MuiCache），
 * 支持逐项勾选后一键清理；清理线程会先导出 .reg 备份再删除。
 */
class RegistryPage : public QWidget {
    Q_OBJECT
public:
    explicit RegistryPage(const AppConfig &config, QWidget *parent = nullptr);
    ~RegistryPage() override;

    void startScan();
    void setFilterText(const QString &text);
    bool isBusy() const;

signals:
    void registryCompleted(const HistoryRecord &record);
    void busyChanged(bool busy);

private:
    enum class Mode { Idle, Scanning, Ready, Cleaning };
    enum TreeRole {
        EntryIndexRole = Qt::UserRole + 20,
        CategoryIdRole = Qt::UserRole + 21
    };

    void buildUi();
    QWidget *buildScanView();
    QWidget *buildTreeView();
    QWidget *buildEmptyView();
    QWidget *buildCleaningView();

    void setMode(Mode mode);
    void rebuildTree();
    void applyFilter();
    void updateSummary();

    int categoryState(const QString &categoryId) const;
    void refreshItemStates(QTreeWidgetItem *categoryItem);
    void refreshAncestors(QTreeWidgetItem *item);
    void onCheckClicked(const QModelIndex &index);
    void onExpandClicked(const QModelIndex &index);
    void onItemExpanded(QTreeWidgetItem *item);
    void onItemCollapsed(QTreeWidgetItem *item);
    void onScanFinished(const RegistryScanResult &result);
    void onCleanFinished(const RegistryCleanReport &report);
    void onCleanClicked();
    void onSelectAll();
    void onSelectNone();

    AppConfig m_config;
    RegistryScanResult m_result;
    Mode m_mode = Mode::Idle;
    RegistryScanWorker *m_scanWorker = nullptr;
    RegistryCleanWorker *m_cleanWorker = nullptr;
    QString m_filterText;

    QLabel *m_selectedLabel = nullptr;
    QLabel *m_captionLabel = nullptr;
    QPushButton *m_rescanButton = nullptr;
    QPushButton *m_cleanButton = nullptr;
    QPushButton *m_selectAllButton = nullptr;
    QPushButton *m_selectNoneButton = nullptr;

    QStackedWidget *m_stack = nullptr;
    BusyIndicator *m_scanBusy = nullptr;
    BusyIndicator *m_cleanBusy = nullptr;
    QTreeWidget *m_tree = nullptr;
    CheckDelegate *m_delegate = nullptr;
};
