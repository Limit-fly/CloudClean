#pragma once

#include "core/HardwareModels.h"

#include <QElapsedTimer>
#include <QVector>
#include <QWidget>
#include <QSet>

class BusyIndicator;
class HardwareDetailWidget;
class HardwareOverviewWidget;
class HardwareWorker;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTabBar;

/**
 * @brief 硬件信息页面：顶部子标签栏（概览 / 处理器 / 内存条 / 显卡 / 声卡 / 网卡 / 主板 / 显示器 / 硬盘 / Systeminfo）
 *        + 加载中占位页 + 各子标签内容页。
 *
 * 页面只负责编排：检测在 HardwareWorker 后台线程执行，字段口径由 HardwareContent 统一生成。
 */
class HardwarePage : public QWidget {
    Q_OBJECT
public:
    explicit HardwarePage(QWidget *parent = nullptr);
    ~HardwarePage() override;

    /// 首次进入页面时调用：若尚未检测过则启动后台检测。
    void ensureDetected();
    bool isDetecting() const { return m_started && !m_loaded; }

    /// 设置启动后要选中的子标签（0 概览 ... 9 Systeminfo），可在检测完成前调用。
    void setInitialTabIndex(int tab);

private:
    void buildUi();
    void startDetection();
    void onTabChanged(int index);
    void onHardwareFinished(const HardwareInfo &info);

    HardwareWorker *m_worker = nullptr;
    HardwareInfo m_info;
    bool m_started = false;
    bool m_loaded = false;
    int m_pendingTab = 0;
    quint64 m_detailRequest=0;
    qint64 m_elapsedMs = 0;
    QElapsedTimer m_elapsedTimer;

    QLabel *m_statusLabel = nullptr;
    QPushButton *m_rescanButton = nullptr;
    QTabBar *m_tabs = nullptr;
    QStackedWidget *m_stack = nullptr;        ///< 0 加载中 / 1 内容
    QStackedWidget *m_contentStack = nullptr; ///< 0 概览 / 1..9 详情
    BusyIndicator *m_loadingBusy = nullptr;
    HardwareOverviewWidget *m_overview = nullptr;
    QSet<int> m_builtTabs;
    QVector<HardwareDetailWidget *> m_details; ///< 下标 0 对应 TabCpu
};
