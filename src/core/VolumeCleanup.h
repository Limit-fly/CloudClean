// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/StorageSpace.h"
namespace VolumeCleanup {
// Windows 内置处理器的清理候选量，不能代表整个 Windows 更新目录大小。
struct Result { qint64 bytes=-1; quint32 error=0; bool changed=false; };
Result query(StorageActions::Action action);
Result purge(StorageActions::Action action,qint64 expected);
}
