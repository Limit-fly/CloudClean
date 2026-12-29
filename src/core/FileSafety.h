#pragma once

#include "core/CleanModels.h"
#include <QFileInfo>

// 只允许本地绝对路径。目录联接可位于规则根的任意祖先层级。
namespace FileSafety {
bool plainPath(const QString &path);
bool snapshot(const QFileInfo &info, int minimumHours, JunkFile &file, bool includeEmpty = false);
bool removeUnchanged(const JunkFile &file);
bool removeEmpty(const QString &path);
}
