#include "workers/RegistryScanWorker.h"

RegistryScanWorker::RegistryScanWorker(QObject *parent)
    : QThread(parent)
{
}

void RegistryScanWorker::run()
{
    // 仅正常模式的桌面页面启动此线程；沙盒测试由 core_tests 直接调用 RegistryScanner。
    const RegistryScanResult result = RegistryScanner::scan(RegistryScope::system(), &m_cancel);
    emit scanFinished(result);
}
