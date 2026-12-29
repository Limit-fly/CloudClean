#pragma once

#include "core/CleanModels.h"
#include "core/CleanRules.h"

#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

/**
 * @brief 按 CleanRules 扫描 C 盘（或沙盒）中的垃圾文件。
 *
 * 特性：
 *  - 不跟随符号链接 / 目录联接（junction / reparse point），避免越界扫描；
 *  - 跳过 0 字节文件与正在变化的非普通文件；
 *  - 同一文件被多条规则命中时自动去重；
 *  - 线程安全：不访问任何界面对象，可在工作线程中直接调用。
 */
class FileScanner {
public:
    /// 扫描进度回调：当前正在扫描的分类名与目标名。
    using ProgressFn = std::function<void(const QString &categoryName, const QString &targetName)>;

    explicit FileScanner(const CleanEnvironment &env);

    /// 执行扫描；cancel 非空时可通过原子标志提前中止（返回的部分结果 canceled=true）。
    CleanScanResult scan(const ProgressFn &progress = {}, const std::atomic_bool *cancel = nullptr) const;

    /// 展开路径模板中的 '*' 通配目录（只展开目录层级，不跟随符号链接）。
    static QStringList expandPattern(const QString &pattern);

private:
    CleanEnvironment m_env;
};
