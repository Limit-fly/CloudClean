#pragma once

#include <QString>

/// 磁盘分区使用情况（侧边栏容量卡片与概览页使用）。
struct DiskUsage {
    quint64 totalBytes = 0;
    quint64 freeBytes = 0;
    quint64 usedBytes = 0;
    double usedPercent = 0.0;
};

/**
 * @brief 实时系统指标：CPU 占用率、内存使用、系统盘容量。
 * 全部通过 Win32 API 获取，开销极低，可在界面定时器中每秒调用。
 */
class SystemMetrics {
public:
    SystemMetrics();

    /// 距上次调用以来的 CPU 平均占用率（0~100）。首次调用只记录基线，返回 0。
    double cpuPercent();

    /// 在当前线程内采样一小段时间（默认 250ms）得到 CPU 占用率，供后台检测线程获取初始值。
    static double sampleCpuPercent(int windowMs = 250);

    /// 当前物理内存占用率（0~100）。
    static double memoryPercent();

    /// 物理内存总量与可用量（字节）。
    static void memoryBytes(quint64 *total, quint64 *available);

    /// 系统盘根目录，例如 "C:/"。
    static QString systemDriveRoot();

    /// 查询指定路径所在分区的容量信息。
    static DiskUsage diskUsage(const QString &path = QString());

private:
    quint64 m_prevIdle = 0;
    quint64 m_prevKernel = 0;
    quint64 m_prevUser = 0;
    bool m_hasPrev = false;
};
