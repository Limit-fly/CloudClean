#pragma once
#include "core/Uninstaller.h"
#include "core/RegistryModels.h"
#include "core/CleanModels.h"
#include <QSet>

struct AppFolder {
    QString path;
    QString shortcutTarget; // 非空时只清理 .lnk 文件本身，禁止递归删除其父目录。
    QVector<JunkFile> files;
    QStringList directories;
    int skipped = 0;
};

struct RemovalPlan {
    InstalledApp app;
    bool force = false;
    QVector<AppFolder> folders;
    RegistryScanResult registry;
    bool blocked = false;
    bool active = false;
    QString ownedInstall;
};
struct RemovalResult {
    CleanReport files;
    RegistryCleanReport registry;
    bool blocked = false;
};

// 强制模式使用扫描时的安装记录。正常卸载后必须先确认原记录已消失。
namespace AppResidue {
bool running(const InstalledApp &app);
RemovalPlan inspect(const InstalledApp &app, bool force);
RemovalResult remove(const RemovalPlan &plan, const QSet<QString> &folders,
                     const QSet<QString> &keys, const QString &backupRoot);
// 纯路径策略和快照操作可用临时目录单独测试。
bool dedicated(const QString &candidate, const QStringList &parents, const InstalledApp &app,
               const QVector<InstalledApp> &installed);
AppFolder collect(const QString &root);
CleanReport removeFiles(const AppFolder &folder);
}
