#pragma once

#include "core/CleanModels.h"
#include "core/CleanRules.h"

#include <QThread>

#include <atomic>

/**
 * @brief 后台垃圾扫描线程：避免扫描大量临时文件时阻塞界面。
 */
class CleanScanWorker : public QThread {
    Q_OBJECT
public:
    explicit CleanScanWorker(const CleanEnvironment &env, QObject *parent = nullptr);
    void cancel() { m_cancel.store(true); }

signals:
    void progress(const QString &categoryName, const QString &targetName);
    void scanFinished(const CleanScanResult &result);

protected:
    void run() override;

private:
    CleanEnvironment m_env;
    std::atomic_bool m_cancel{false};
};
