// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/Uninstaller.h"
#include "core/ShortcutResidue.h"
#include <QDate>

// 仅供卸载列表展示。推断的路径绝不写回卸载记录或用于残留清理。
struct InstallDetails {
    QString folder;
    QStringList icons;
    QDate installed;
    bool inferred = false;
    static bool canOpen(const QString &path);
    static QDate date(const QString &raw);
    static InstallDetails resolve(const InstalledApp &app, const QVector<ShortcutResidue::Link> &links);
    static QVector<InstallDetails> collect(const QVector<InstalledApp> &apps);
};
