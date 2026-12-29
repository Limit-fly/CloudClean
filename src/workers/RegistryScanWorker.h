#pragma once

#include "core/RegistryModels.h"
#include "core/RegistryScanner.h"

#include <QThread>

#include <atomic>

/**
 * @brief 后台注册表扫描线程。
 */
class RegistryScanWorker : public QThread {
    Q_OBJECT
public:
    explicit RegistryScanWorker(QObject *parent = nullptr);
    void cancel() { m_cancel.store(true); }

signals:
    void scanFinished(const RegistryScanResult &result);

protected:
    void run() override;

private:
    std::atomic_bool m_cancel{false};
};
