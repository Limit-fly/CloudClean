#pragma once
#include "core/AppResidue.h"
namespace ShortcutResidue {
struct Link { QString name, target, icon; };
QVector<Link> startMenu();
QVector<AppFolder> find(const QString &install);
bool unchanged(const AppFolder &item, const QString &install);
}
