#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>

// 系统管理只接受独立操作，不会作为文件目标进入删除队列。
enum class CleanRisk { Recommended, Review, Deep, System };

/**
 * @brief 单个待清理文件。
 * checked 字段是"用户是否勾选"的唯一数据源：界面树只负责展示与转发勾选操作，
 * 统计与清理都以这里为准，避免界面状态与清理范围不一致。
 */
struct JunkFile {
    QString path;     ///< 绝对路径（使用 '/' 分隔）
    QString name;     ///< 文件名（展示用）
    quint64 size = 0; ///< 文件大小（字节）
    bool checked = true;
    bool matches = true; ///< 搜索未命中的文件保留原勾选状态，但不参与本次清理
    qint64 modifiedMs = 0; ///< 扫描快照，删除前按同一个句柄复核
    quint64 fileId = 0;
    quint64 created = 0;
};

/**
 * @brief 一个可展开的"文件夹"级清理目标，例如 "Windows 临时文件夹"。
 * 一个目标可能由多个物理目录组成（如 Chrome 多个 Profile 的 Cache），
 * 因此用 dirs 记录所有物理目录，UI 展开后看到的是这些目录下的文件合集。
 */
struct CleanTarget {
    CleanRisk risk = CleanRisk::Review;
    QString impact;      ///< 经翻译的后果说明，供提示和复核清单共用
    QString id;          ///< 规则唯一标识
    QString name;        ///< 展示名称，例如 "Windows 临时文件夹"
    QString description; ///< 规则说明
    QStringList dirs;    ///< 实际扫描的物理目录列表
    QString exactPath;   ///< 非空表示 "单文件" 目标：只允许清理该文件，此时 dirs[0] 为其父目录
    QVector<JunkFile> files; ///< 扫描到的非空文件（按大小降序）

    quint64 totalBytes() const;
    int checkedFileCount() const;
    quint64 checkedBytes() const;
    bool allChecked() const;
    bool noneChecked() const;

    /// 界面折叠行上显示的路径摘要："C:\Windows\Temp" 或 "C:\...\Default\Cache 等 3 个目录"。
    QString locationText() const;
};

/**
 * @brief 垃圾清理分类，例如 "系统临时文件"。
 */
struct CleanCategory {
    QString id;
    QString name;
    QString description;
    QString icon; ///< IconProvider 图标名
    QVector<CleanTarget> targets;

    quint64 totalBytes() const;
    int totalFiles() const;
    int checkedFileCount() const;
    quint64 checkedBytes() const;
    bool allChecked() const;
    bool noneChecked() const;
};

/**
 * @brief 一次完整扫描的结果。
 */
struct CleanScanResult {
    QVector<CleanCategory> categories;
    quint64 totalBytes = 0;
    int totalFiles = 0;
    int totalTargets = 0;
    bool canceled = false;

    bool isEmpty() const { return totalFiles == 0; }
    quint64 checkedBytes() const;
    int checkedFileCount() const;
    /// 收集所有已勾选文件的路径集合（供清理引擎使用）。
    QVector<QString> checkedPaths() const;
};

/**
 * @brief 清理执行报告。
 */
struct CleanReport {
    int removedFiles = 0;
    int failedFiles = 0;
    int skippedMissing = 0;   ///< 清理前已消失的文件（如临时文件被程序自行删除）
    int removedEmptyDirs = 0;
    quint64 bytesFreed = 0;
    bool canceled = false;
    QStringList failures;     ///< 失败明细（最多保留 30 条，供结果弹窗展示）
};

Q_DECLARE_METATYPE(CleanScanResult)
Q_DECLARE_METATYPE(CleanReport)
