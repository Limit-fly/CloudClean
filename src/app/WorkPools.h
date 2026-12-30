// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QThreadPool>

// 专用队列避免耗时的扫描抢占预览任务。仅传不可变数据，不向工作线程传递控件。
namespace WorkPools {
class Pool final : public QThreadPool {
public:
    explicit Pool(int count) { setMaxThreadCount(count); setExpiryTimeout(10000); }
};
inline QThreadPool *themes() { static Pool pool(2); return &pool; }
inline QThreadPool *pages() { static Pool pool(2); return &pool; }
// 保证追加、读取和清空 history.json 按提交顺序执行。
inline QThreadPool *history() { static Pool pool(1); return &pool; }
}
