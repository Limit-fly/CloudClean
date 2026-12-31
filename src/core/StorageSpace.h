// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/StorageActions.h"

namespace StorageSpace {
using StorageActions::Action;

// -1 表示系统没有提供可信数据。不能将未知显示为 0，也不能相加重叠的估算。
struct Reading {
    qint64 used=-1;
    qint64 estimate=-1;
    qint64 count=-1;
    bool upperBound=false;
    bool available=false;
    QString detail;
    quint32 oldest=0;
    QList<quint32> pointIds;  // 仅序号，用于复核其余还原点未变化
    QString identity;
};
struct Outcome {
    bool ok=false;
    bool noMeasuredChange=false;
    QString message;
    Reading after;
};
bool elevated();
bool privileged(Action action);
Reading parseComponents(const QString &output);
Outcome compareComponents(const Reading &before,const Reading &after);
Reading inspect(Action action,const AppConfig &config);
Outcome perform(Action action,const AppConfig &config,const Reading &expected);
}
