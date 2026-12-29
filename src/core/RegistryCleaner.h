#pragma once

#include "core/RegistryModels.h"

#include <QSet>
#include <QString>

#include <atomic>

/**
 * @brief 无效注册表项清理器（带自动备份）。
 *
 * 安全流程：
 * 仅备份选中的值或整棵目标子树。快照不完整、数据已变化或备份无法写入时拒绝删除。
 * 备份为标准 UTF-16LE .reg 文件，由 Windows 注册表编辑器导入。
 */
class RegistryCleaner {
public:
    /**
     * @param scan         扫描结果
     * @param selectedIds  用户勾选的条目 id 集合
     * @param backupRoot   备份根目录（实际备份写入其下的 reg_<时间戳> 子目录）
     */
    static RegistryCleanReport clean(const RegistryScanResult &scan,
                                     const QSet<QString> &selectedIds,
                                     const QString &backupRoot,
                                     const std::atomic_bool *cancel = nullptr);

    static QByteArray capture(const RegistryEntry &entry);
private:
    static bool deleteEntry(const RegistryEntry &entry, QString *error);
};
