#pragma once

#include "core/HardwareModels.h"

#include <QThread>

#include <atomic>

/**
 * @brief 后台硬件检测线程：WMI + Win32 + CPUID + EDID 采集约需 1~2 秒。
 */
class HardwareWorker : public QThread {
    Q_OBJECT
public:
    explicit HardwareWorker(QObject *parent = nullptr);
    void cancel() { m_cancel.store(true); }

signals:
    void hardwareFinished(const HardwareInfo &info);

protected:
    void run() override;

private:
    std::atomic_bool m_cancel{false};
};
