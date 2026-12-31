// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/CleanRules.h"

namespace AppCacheRules {
// 只向扫描器提供确定的缓存叶目录，不读取用户配置指定的外部路径。
void append(QVector<TargetRule> &rules,const CleanEnvironment &env);
bool allows(const TargetRule &rule,const QString &name);
}
