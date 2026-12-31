// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/AppConfig.h"
class QWidget;
namespace CleanupDialogs {
bool confirmFiles(QWidget *parent,const QString &settings,const CleanScanResult &result,const QString &summary);
bool confirmAction(QWidget *parent,const QString &settings,const QString &action,const QString &impact);
void showScope(QWidget *parent,const QString &settings);
}
