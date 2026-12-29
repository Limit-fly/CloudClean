#include "workers/HardwareWorker.h"

#include "core/HardwareCollector.h"

HardwareWorker::HardwareWorker(QObject *parent)
    : QThread(parent)
{
}

void HardwareWorker::run()
{
    const HardwareInfo info = HardwareCollector::collect(&m_cancel);
    emit hardwareFinished(info);
}
