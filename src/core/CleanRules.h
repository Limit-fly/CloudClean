#pragma once
#include "core/CleanModels.h"

#include <QString>
#include <QStringList>
#include <QVector>

/**
 * @brief 清理规则所依赖的目录环境。
 *
 * 默认使用真实的 C 盘目录（由环境变量解析）；自动化测试时可以构造一个"沙盒根目录"，
 * 所有规则都映射到 <root>/Windows、<root>/Users/Test/AppData/Local 等位置。
 * 这样扫描与清理逻辑可以在不触碰真实系统的前提下被完整验证。
 */
struct CleanEnvironment {
    QString root;          ///< 盘符根目录，统一以 '/' 结尾
    QString windowsDir;    ///< Windows 目录
    QString localAppData;  ///< 当前用户 LOCALAPPDATA
    QString programData;   ///< ProgramData 目录
    QString roaming, home; ///< 漫游目录和用户根目录，不从沙盒回退到真实账户
    QString recycleBin;    ///< 回收站目录
    bool sandbox = false;  ///< 是否为测试沙盒

    /// 从当前进程环境变量解析真实系统目录。
    static CleanEnvironment system();

    /// 构造指向指定目录的测试沙盒环境。
    static CleanEnvironment sandboxAt(const QString &rootDir);
};

/// 清理分类的静态元信息（与具体目录无关）。
struct CleanCategoryMeta {
    QString id;
    QString name;
    QString description;
    QString icon;
};

/**
 * @brief 单个"文件夹级"清理规则。
 *
 * 路径模板中的占位符：{WINDIR}、{LOCALAPPDATA}、{PROGRAMDATA}、{ROOT}、{RECYCLEBIN}；
 * 模板支持在目录层级使用 '*' 通配符（例如 Chrome 的多个 Profile）。
 */
struct TargetRule {
    QString id;
    QString categoryId;
    QString name;
    QString description;
    QStringList pathPatterns; ///< 目录模板（可多个，结果合并为同一个清理目标）
    QStringList nameFilters;  ///< 文件名通配符，例如 {"*.log"}；为空表示全部文件
    QString exactFile;        ///< 非空时表示只清理这一个文件（此时忽略 pathPatterns）
    int minimumHours = 0;     ///< 最近写入的文件跳过
    CleanRisk risk = CleanRisk::Review;
    QString impact;
    bool recursive = true;    ///< 是否递归子目录
};

/**
 * @brief C 盘垃圾清理规则表。
 *
 * 规则只删除"文件"，不删除目标根目录本身；所有规则均为保守范围，
 * 不触碰用户文档、程序安装目录、Windows Installer 缓存等敏感位置。
 */
class CleanRules {
public:
    /// 分类元信息（按界面展示顺序）。
    static QVector<CleanCategoryMeta> categories();

    /// 生成已替换占位符、绑定到具体环境的规则列表。
    static QVector<TargetRule> targetRules(const CleanEnvironment &env);

    static QString riskName(CleanRisk risk);
    // 扫描、执行共用同一白名单，不能依赖 UI 中的标签或被修改的快照。
    static bool allows(const TargetRule &rule,const QString &name);

    /// 把路径模板中的环境占位符替换为真实目录。
    static QString resolvePlaceholders(const QString &pattern, const CleanEnvironment &env);
};
