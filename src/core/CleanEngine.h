#pragma once

#include "core/CleanModels.h"
#include "core/CleanRules.h"

#include <QSet>
#include <QString>

#include <atomic>
#include <functional>

/**
 * @brief 垃圾清理执行引擎：只删除"扫描结果中、且被用户勾选"的文件。
 *
 * 安全约束：
 *  1. 待删路径必须同时出现在扫描结果中，并位于该清理目标的目录范围内（或等于单文件目标的路径）；
 *  2. 拒绝删除符号链接、目录以及非普通文件；
 *  3. 删除失败（多为文件被占用或权限不足）只记录、不重试破坏性操作；保留只读属性；
 *  4. 删除完成后仅回收本次清理涉及的目录下的空子目录，不删除清理目标根目录本身。
 */
class CleanEngine {
public:
    using ProgressFn = std::function<void(int done, int total, const QString &path)>;

    explicit CleanEngine(const CleanEnvironment &env);

    /**
     * @param result        最近一次扫描结果（提供文件清单与大小）
     * @param selectedPaths 用户勾选的文件路径集合
     */
    CleanReport cleanSelected(const CleanScanResult &result,
                              const QSet<QString> &selectedPaths,
                              const ProgressFn &progress = {},
                              const std::atomic_bool *cancel = nullptr) const;

    /// 判断 filePath 是否位于 dirPath 之内（按路径边界比较，不区分大小写）。
    static bool isPathInside(const QString &filePath, const QString &dirPath);

    /// 两个路径是否指向同一文件（规范化后不区分大小写比较）。
    static bool samePath(const QString &a, const QString &b);

private:
    CleanEnvironment m_env;
};
