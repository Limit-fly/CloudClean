#include "workers/CleanScanWorker.h"

#include "core/FileScanner.h"

CleanScanWorker::CleanScanWorker(const CleanEnvironment &env, QObject *parent)
    : QThread(parent)
    , m_env(env)
{
}

void CleanScanWorker::run()
{
    FileScanner scanner(m_env);
    const CleanScanResult result = scanner.scan(
        [this](const QString &category, const QString &target) {
            emit progress(category, target);
        },
        &m_cancel);
    emit scanFinished(result);
}
