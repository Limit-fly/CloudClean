#include "workers/RegistryCleanWorker.h"

#include "core/RegistryCleaner.h"

RegistryCleanWorker::RegistryCleanWorker(const RegistryScanResult &result, const QSet<QString> &selectedIds,
                                         const QString &backupRoot, QObject *parent)
    : QThread(parent)
    , m_result(result)
    , m_selectedIds(selectedIds)
    , m_backupRoot(backupRoot)
{
}

void RegistryCleanWorker::run()
{
    const RegistryCleanReport report = RegistryCleaner::clean(m_result, m_selectedIds, m_backupRoot, &m_cancel);
    emit cleanFinished(report);
}
