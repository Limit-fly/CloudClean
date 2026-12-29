#pragma once
#include "core/AppResidue.h"
namespace ShortcutResidue {
QVector<AppFolder> find(const QString &install);
bool unchanged(const AppFolder &item, const QString &install);
}
