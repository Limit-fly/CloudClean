#pragma once

#include "core/HardwareModels.h"
#include "core/SystemMetrics.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QTimer;
class QVBoxLayout;
class UsageBar;

/**
 * @brief 硬件信息 · 概览页。
 *
 * 上半部分为品牌红渐变主卡片：整机型号、系统版本、实时 CPU / 内存占用；
 * 下半部分为硬件摘要列表（中央处理器 / 内存 / 显卡 / 主板 / 显示器 / 硬盘 / 网卡 / 声卡 / 电池），
 * 点击任意一行可跳转到对应的硬件详情子标签。
 */
class HardwareOverviewWidget : public QWidget {
    Q_OBJECT
public:
    explicit HardwareOverviewWidget(QWidget *parent = nullptr);

    /// 填充硬件信息；elapsedMs 为本次检测耗时（用于页脚说明）。
    void setInfo(const HardwareInfo &info, qint64 elapsedMs);

signals:
    /// 请求切换到指定硬件子标签（HardwareTab）。
    void jumpRequested(int tab);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void rebuildRows();
    void refreshLive();
    void copyToClipboard();
    void updateFooter();

    HardwareInfo m_info;
    bool m_hasInfo = false;
    qint64 m_elapsedMs = 0;
    bool m_cpuBaseline = false, m_sampling = false;
    quint64 m_generation=0;

    QLabel *m_titleLabel = nullptr;
    QLabel *m_chipLabel = nullptr;
    QLabel *m_osLabel = nullptr;
    QPushButton *m_copyButton = nullptr;
    QLabel *m_cpuValue = nullptr;
    QLabel *m_cpuSub = nullptr;
    UsageBar *m_cpuBar = nullptr;
    QLabel *m_memValue = nullptr;
    QLabel *m_memSub = nullptr;
    UsageBar *m_memBar = nullptr;
    QVBoxLayout *m_rowsLayout = nullptr;
    QLabel *m_footerLabel = nullptr;

    QTimer *m_liveTimer = nullptr;
    QTimer *m_copyResetTimer = nullptr;
    SystemMetrics m_cpuMeter;
};
