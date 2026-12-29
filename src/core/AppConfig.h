#pragma once

#include "core/CleanRules.h"

#include <QString>
#include <QStringList>

/**
 * @brief 应用运行配置（由命令行参数解析而来）。
 *
 * 正常启动：清理真实 C 盘，历史记录与备份写入 %APPDATA%/CloudClean。
 * 测试参数：
 *   --sandbox-root <dir>   把所有清理规则映射到沙盒目录（不触碰真实系统文件）
 *   --open-page <n>        启动后直接打开指定页面（0 清理 / 1 注册表 / 2 硬件 / 3 记录 / 4 关于 / 5 大文件 / 6 卸载 / 7 设置）
 *   --hw-tab <n>           硬件页启动后选中指定子标签（0 概览 ... 9 Systeminfo）
 *   --auto-expand          扫描完成后自动展开所有文件夹（便于截图与验收）
 */
struct AppConfig {
    CleanEnvironment env;   ///< 清理环境（真实系统或沙盒）
    QString appDataDir;     ///< 可写数据目录（历史记录、注册表备份）
    QString historyFile;    ///< 清理历史 JSON 文件
    QString backupRoot;     ///< 注册表备份根目录
    bool sandbox = false;
    int initialPage = 0;    ///< 启动页
    int initialHardwareTab = 0;
    bool autoExpand = false;

    static AppConfig fromCommandLine(const QStringList &args);
};
