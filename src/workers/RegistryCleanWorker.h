#pragma once

#include "core/RegistryModels.h"

#include <QSet>
#include <QString>
#include <QThread>

#include <atomic>

/**
 * @brief 后台注册表清理线程：先导出备份，再执行删除。
 */
class RegistryCleanWorker : public QThread {
    Q_OBJECT
public:
    RegistryCleanWorker(const RegistryScanResult &result, const QSet<QString> &selectedIds,
                        const QString &backupRoot, QObject *parent = nullptr);

signals:
    void cleanFinished(const RegistryCleanReport &report);

protected:
    void run() override;

private:
    RegistryScanResult m_result;
    QSet<QString> m_selectedIds;
    QString m_backupRoot;
    std::atomic_bool m_cancel{false};
};
