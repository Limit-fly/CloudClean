// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/AppConfig.h"

// 仅接受编译期定义的操作。禁止从设置、路径或翻译文本拼接管理员命令。
namespace StorageActions {
enum class Action { Disk, Storage, Components, SleepOff, SleepOn, Protection, Recycle, RunHistory, SearchHistory };
QString execute(Action action,const AppConfig &config);
}
