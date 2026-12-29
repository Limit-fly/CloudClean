#include "workers/CleanWorker.h"

#include "core/CleanEngine.h"

CleanWorker::CleanWorker(const CleanEnvironment &env, const CleanScanResult &result,
                         const QSet<QString> &selectedPaths, QObject *parent)
    : QThread(parent)
    , m_env(env)
    , m_result(result)
    , m_selected(selectedPaths)
{
}

void CleanWorker::run()
{
    CleanEngine engine(m_env);
    const CleanReport report = engine.cleanSelected(
        m_result, m_selected,
        [this](int done, int total, const QString &path) {
            emit progress(done, total, path);
        },
        &m_cancel);
    emit cleanFinished(report);
}
