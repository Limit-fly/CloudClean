#include "core/AppConfig.h"

#include <QDir>
#include <QStandardPaths>

AppConfig AppConfig::fromCommandLine(const QStringList &args)
{
    AppConfig cfg;

    QString sandboxRoot;
    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (arg == QStringLiteral("--sandbox-root") && i + 1 < args.size()) {
            sandboxRoot = args.at(++i);
        } else if (arg == QStringLiteral("--open-page") && i + 1 < args.size()) {
            cfg.initialPage = args.at(++i).toInt();
        } else if (arg == QStringLiteral("--hw-tab") && i + 1 < args.size()) {
            cfg.initialHardwareTab = args.at(++i).toInt();
        } else if (arg == QStringLiteral("--auto-expand")) {
            cfg.autoExpand = true;
        }
    }

    if (!sandboxRoot.isEmpty()) {
        // 沙盒模式：规则目录与数据目录都放在沙盒根下，自动化测试不会触碰真实系统。
        cfg.sandbox = true;
        cfg.env = CleanEnvironment::sandboxAt(sandboxRoot);
        cfg.appDataDir = cfg.env.root + QStringLiteral("AppData");
    } else {
        cfg.sandbox = false;
        cfg.env = CleanEnvironment::system();
        cfg.appDataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (cfg.appDataDir.isEmpty()) {
            cfg.appDataDir = QDir::homePath() + QStringLiteral("/.cloudclean");
        }
    }
    cfg.appDataDir = QDir::cleanPath(cfg.appDataDir);
    cfg.historyFile = cfg.appDataDir + QStringLiteral("/history.json");
    cfg.backupRoot = cfg.appDataDir + QStringLiteral("/backups");
    return cfg;
}
