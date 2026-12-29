#pragma once

#include "core/RegistryModels.h"

#include <QString>
#include <QVector>

#include <atomic>

/**
 * @brief 注册表扫描作用域。
 *  - system()：扫描真实的 HKCU / HKLM 位置；
 *  - test()  ：只扫描 HKCU\<testRoot> 下的模拟结构，供自动化测试使用（不会触碰真实注册表项）。
 */
struct RegistryScope {
    bool testMode = false;
    QString testRoot = QStringLiteral("Software\\CloudCleanSelfTest");

    static RegistryScope system();
    static RegistryScope test(const QString &root = QStringLiteral("Software\\CloudCleanSelfTest"));
};

/**
 * @brief 无效注册表项扫描器（只读）。
 *
 * 检测五类"指向的文件已不存在"的冗余记录：
 *  1. 无效的卸载项（Uninstall 键下，卸载程序、安装目录与图标均不存在）；
 *  2. 失效的启动项（Run / RunOnce 下，启动命令指向的可执行文件不存在）；
 *  3. 丢失的共享 DLL 注册（SharedDLLs 中登记的 DLL 不存在）；
 *  4. 失效的应用程序路径（App Paths 中登记的程序不存在）；
 *  5. 失效的应用缓存记录（MuiCache 中记录的程序不存在，仅删除对应缓存值）。
 *
 * 采用保守判定：命令不是绝对路径、由 MsiExec 管理、或安装目录仍然有效时一律不判定为无效。
 */
class RegistryScanner {
public:
    static QVector<RegistryCategoryMeta> categories();
    static QString categoryName(const QString &categoryId);

    static RegistryScanResult scan(const RegistryScope &scope = RegistryScope::system(),
                                   const std::atomic_bool *cancel = nullptr);

    /// 精确匹配独占安装目录中的引用，用于强制卸载时的单独预览。
    static RegistryScanResult references(const QString &installDir);
    /// 从命令行字符串中提取可执行文件路径（支持引号、空格路径与环境变量），返回 '/' 分隔的路径。
    static QString extractExecutablePath(const QString &commandLine);

    /// 展开 %SystemRoot% 等环境变量。
    static bool confirmedMissing(const QString &path);
    static QString expandEnvironment(const QString &text);
};
