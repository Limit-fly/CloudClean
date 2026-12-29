#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>

/// 注册表根键（本项目只涉及当前用户与本地机器）。
enum class RegHive {
    CurrentUser = 0,
    LocalMachine = 1
};

/// "HKEY_CURRENT_USER" / "HKEY_LOCAL_MACHINE"
QString hiveFullName(RegHive hive);
/// "HKCU" / "HKLM"
QString hiveShortName(RegHive hive);

/// 无效注册表项分类的静态元信息。
struct RegistryCategoryMeta {
    QString id;
    QString name;
    QString description;
};

/**
 * @brief 一条被判定为"无效"的注册表项。
 *
 * 两种删除粒度：
 *  - deleteWholeKey == false：只删除 subKey 下的 valueName 值（如启动项、SharedDLLs 值）；
 *  - deleteWholeKey == true ：删除整个 subKey 键及其子键（如已失效的卸载项、App Paths 项）。
 */
struct RegistryEntry {
    QString id;                ///< 唯一标识：hive|subKey|valueName|K/V
    QString categoryId;        ///< 所属分类
    RegHive hive = RegHive::CurrentUser;
    QString subKey;            ///< HKEY 下的完整子键路径（反斜杠分隔）
    QString valueName;         ///< 待删除的值名（deleteWholeKey=true 时忽略）
    bool deleteWholeKey = false;
    QString name;              ///< 展示名称（软件名 / 启动项名 / 文件名）
    QString reason;            ///< 判定依据（例如 "卸载程序不存在：C:\...\uninstall.exe"）
    bool checked = false;    ///< 默认仅选中低风险缓存
    bool matches = true;
    QString missingPath;     ///< 普通扫描规则在执行前复核所引用的文件
    QByteArray snapshot;     ///< 精确到值或子树的扫描快照，用于备份及变更检测

    /// 完整的注册表位置（带根键），用于展示与备份索引。
    QString fullPath() const;
};

struct RegistryScanResult {
    QVector<RegistryEntry> entries;
    int scannedValues = 0;     ///< 实际检查过的注册表记录数
    bool canceled = false;

    bool isEmpty() const { return entries.isEmpty(); }
    int checkedCount() const;
    QVector<QString> checkedIds() const;
};

struct RegistryCleanReport {
    int removed = 0;
    int failed = 0;
    QString backupDir;         ///< 备份目录（自动创建，内含 .reg 文件与 index.txt）
    QStringList backupFiles;   ///< 生成的 .reg 备份文件
    QStringList failures;      ///< 失败/跳过说明
    bool canceled = false;
};

Q_DECLARE_METATYPE(RegistryScanResult)
Q_DECLARE_METATYPE(RegistryCleanReport)
