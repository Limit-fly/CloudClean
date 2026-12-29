#pragma once

#include "core/CleanModels.h"
#include "core/CleanRules.h"

#include <QSet>
#include <QThread>

#include <atomic>

/**
 * @brief 后台垃圾清理线程：按扫描结果与用户勾选集合执行删除，并持续上报进度。
 */
class CleanWorker : public QThread {
    Q_OBJECT
public:
    CleanWorker(const CleanEnvironment &env, const CleanScanResult &result,
                const QSet<QString> &selectedPaths, QObject *parent = nullptr);
    void cancel() { m_cancel.store(true); }

signals:
    void progress(int done, int total, const QString &path);
    void cleanFinished(const CleanReport &report);

protected:
    void run() override;

private:
    CleanEnvironment m_env;
    CleanScanResult m_result;
    QSet<QString> m_selected;
    std::atomic_bool m_cancel{false};
};
