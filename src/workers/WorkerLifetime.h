// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QThread>
#include <utility>

namespace WorkerLifetime {
// 仅在已收到最终结果后调用。线程可能仍在销毁临时数据，无需让 GUI 等待。
// 先连接再检查，覆盖 finished 在排队回调到达前或处理期间发出的两种情况。
template<typename T>
void releaseCompleted(T *&slot)
{
    auto *worker=std::exchange(slot,nullptr);
    if (!worker) return;
    worker->setParent(nullptr);
    QObject::connect(worker,&QThread::finished,worker,&QObject::deleteLater,Qt::QueuedConnection);
    if (worker->isFinished()) worker->deleteLater();
}
}
