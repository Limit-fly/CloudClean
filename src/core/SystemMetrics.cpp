#include "core/SystemMetrics.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
/// 返回 (idle, kernel, user) 三个累计时间（单位 100ns）。
bool readSystemTimes(quint64 *idle, quint64 *kernel, quint64 *user)
{
    FILETIME idleFt, kernelFt, userFt;
    if (!GetSystemTimes(&idleFt, &kernelFt, &userFt)) {
        return false;
    }
    auto toU64 = [](const FILETIME &ft) -> quint64 {
        ULARGE_INTEGER v;
        v.LowPart = ft.dwLowDateTime;
        v.HighPart = ft.dwHighDateTime;
        return v.QuadPart;
    };
    *idle = toU64(idleFt);
    *kernel = toU64(kernelFt);
    *user = toU64(userFt);
    return true;
}
#endif

} // namespace

SystemMetrics::SystemMetrics()
{
}

double SystemMetrics::cpuPercent()
{
#ifdef Q_OS_WIN
    quint64 idle = 0, kernel = 0, user = 0;
    if (!readSystemTimes(&idle, &kernel, &user)) {
        return 0.0;
    }
    double percent = 0.0;
    if (m_hasPrev && kernel >= m_prevKernel && user >= m_prevUser && idle >= m_prevIdle) {
        const quint64 deltaKernel = kernel - m_prevKernel; // kernel 时间包含 idle 时间
        const quint64 deltaUser = user - m_prevUser;
        const quint64 deltaIdle = idle - m_prevIdle;
        const quint64 deltaTotal = deltaKernel + deltaUser;
        if (deltaTotal > 0) {
            const double busy = static_cast<double>(deltaTotal - qMin(deltaIdle, deltaTotal));
            percent = busy * 100.0 / static_cast<double>(deltaTotal);
        }
    }
    m_prevIdle = idle;
    m_prevKernel = kernel;
    m_prevUser = user;
    m_hasPrev = true;
    return qBound(0.0, percent, 100.0);
#else
    return 0.0;
#endif
}

double SystemMetrics::sampleCpuPercent(int windowMs)
{
#ifdef Q_OS_WIN
    SystemMetrics meter;
    meter.cpuPercent(); // 记录基线
    const int ms = qBound(50, windowMs, 2000);
    Sleep(static_cast<DWORD>(ms));
    return meter.cpuPercent();
#else
    Q_UNUSED(windowMs)
    return 0.0;
#endif
}

double SystemMetrics::memoryPercent()
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        return static_cast<double>(status.dwMemoryLoad);
    }
#endif
    return 0.0;
}

void SystemMetrics::memoryBytes(quint64 *total, quint64 *available)
{
    quint64 totalBytes = 0;
    quint64 availableBytes = 0;
#ifdef Q_OS_WIN
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        totalBytes = status.ullTotalPhys;
        availableBytes = status.ullAvailPhys;
    }
#endif
    if (total) {
        *total = totalBytes;
    }
    if (available) {
        *available = availableBytes;
    }
}

QString SystemMetrics::systemDriveRoot()
{
#ifdef Q_OS_WIN
    wchar_t buffer[MAX_PATH] = {0};
    if (GetEnvironmentVariableW(L"SystemDrive", buffer, MAX_PATH) > 0) {
        return QString::fromWCharArray(buffer) + QStringLiteral("/");
    }
#endif
    return QStringLiteral("C:/");
}

DiskUsage SystemMetrics::diskUsage(const QString &path)
{
    DiskUsage usage;
#ifdef Q_OS_WIN
    const QString target = path.isEmpty() ? systemDriveRoot() : path;
    ULARGE_INTEGER freeForUser, total, freeTotal;
    if (GetDiskFreeSpaceExW(reinterpret_cast<LPCWSTR>(target.utf16()), &freeForUser, &total, &freeTotal)) {
        usage.totalBytes = total.QuadPart;
        usage.freeBytes = freeForUser.QuadPart;
        usage.usedBytes = usage.totalBytes >= usage.freeBytes ? usage.totalBytes - usage.freeBytes : 0;
        usage.usedPercent = usage.totalBytes > 0
                                ? static_cast<double>(usage.usedBytes) * 100.0 / static_cast<double>(usage.totalBytes)
                                : 0.0;
    }
#else
    Q_UNUSED(path)
#endif
    return usage;
}
