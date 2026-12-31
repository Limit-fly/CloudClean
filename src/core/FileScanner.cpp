#include "core/FileSafety.h"
#include "core/FileScanner.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

/// 判断目录项是否为符号链接 / 联接（reparse point）。
/// 扫描与清理都跳过它们，防止通过临时目录里的链接误删其他位置的文件。
bool isLinkLike(const QFileInfo &fi)
{
    if (fi.isSymLink()) {
        return true;
    }
#ifdef Q_OS_WIN
    const DWORD attrs = GetFileAttributesW(reinterpret_cast<LPCWSTR>(fi.absoluteFilePath().utf16()));
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
        return true;
    }
#endif
    return false;
}

void expandPatternRecursive(const QString &pattern, QStringList &out)
{
    const int star = pattern.indexOf(QLatin1Char('*'));
    if (star < 0) {
        const QFileInfo fi(pattern);
        if (fi.exists() && fi.isDir() && FileSafety::plainPath(pattern)) {
            out.append(QDir::cleanPath(fi.absoluteFilePath()));
        }
        return;
    }

    // 拆分 "前缀目录 / 通配段 / 剩余尾部"，只对当前这一段做目录枚举。
    const int slashBefore = pattern.lastIndexOf(QLatin1Char('/'), star);
    const int slashAfter = pattern.indexOf(QLatin1Char('/'), star);
    const QString dirPart = slashBefore > 0 ? pattern.left(slashBefore) : QStringLiteral("/");
    const QString mask = pattern.mid(slashBefore + 1,
                                     (slashAfter < 0 ? pattern.size() : slashAfter) - slashBefore - 1);
    const QString tail = slashAfter < 0 ? QString() : pattern.mid(slashAfter);

    if (!FileSafety::plainPath(dirPart)) return;
    const QFileInfoList entries = QDir(dirPart).entryInfoList(
        QStringList{mask},
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
        QDir::Name);
    for (const QFileInfo &entry : entries) {
        if (isLinkLike(entry)) {
            continue;
        }
        expandPatternRecursive(dirPart + QLatin1Char('/') + entry.fileName() + tail, out);
    }
}

/**
 * @brief 扫描单个物理目录，把命中的非空普通文件追加到 files。
 * 使用显式栈做深度遍历，遇到链接目录直接跳过（不进入）。
 */
void collectDirectory(const QString &dirPath, const TargetRule &rule, QSet<QString> &seen,
                      QVector<JunkFile> &files, const std::atomic_bool *cancel)
{
    if (!QDir(dirPath).exists()) {
        return;
    }

    QStringList pending;
    pending.append(dirPath);
    while (!pending.isEmpty()) {
        const QString current = pending.takeLast();
        if (cancel && cancel->load()) return;
        if (isLinkLike(QFileInfo(current))) continue;
        const QFileInfoList entries = QDir(current).entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &fi : entries) {
            if (cancel && cancel->load()) return;
#ifdef Q_OS_WIN
            // Qt 将 .lnk 视作链接。只在 Recent 本层用原生句柄检查快捷方式文件本身，
            // 不解析目标，不读取它指向的文档，也不进入指向的目录。
            if (rule.id=="t_recent" && CleanRules::allows(rule,fi.fileName())) {
                JunkFile link;
                const auto key=fi.absoluteFilePath().toLower();
                if (!seen.contains(key) && FileSafety::snapshot(fi,rule.minimumHours,link)) {
                    seen.insert(key);
                    link.checked=false;
                    files.append(link);
                }
                continue;
            }
#endif
            if (isLinkLike(fi)) {
                continue; // 不跟随符号链接 / 目录联接
            }
            if (fi.isDir()) {
                if (rule.recursive) {
                    pending.append(fi.absoluteFilePath());
                }
                continue;
            }
            if (!fi.isFile()) {
                continue;
            }
            if (!CleanRules::allows(rule,fi.fileName())) {
                continue;
            }
            const qint64 size = fi.size();
            if (size <= 0) {
                continue; // 0 字节文件不占空间，不纳入清理清单
            }
            const QString absPath = QDir::cleanPath(fi.absoluteFilePath());
            const QString key = absPath.toLower();
            if (seen.contains(key)) {
                continue; // 多规则命中同一文件时只保留一次
            }
            JunkFile file;
            if (!FileSafety::snapshot(fi, rule.minimumHours, file))
                continue;
            seen.insert(key);
            file.checked = rule.risk==CleanRisk::Recommended;
            files.append(file);
        }
    }
}

} // namespace

FileScanner::FileScanner(const CleanEnvironment &env)
    : m_env(env)
{
}

QStringList FileScanner::expandPattern(const QString &pattern)
{
    QStringList out;
    expandPatternRecursive(QDir::cleanPath(QDir::fromNativeSeparators(pattern)), out);
    // 去重并保持顺序
    QStringList unique;
    QSet<QString> seen;
    for (const QString &p : out) {
        const QString key = p.toLower();
        if (!seen.contains(key)) {
            seen.insert(key);
            unique.append(p);
        }
    }
    return unique;
}

CleanScanResult FileScanner::scan(const ProgressFn &progress, const std::atomic_bool *cancel) const
{
    CleanScanResult result;
    // 漫游或重定向到其他盘的用户目录不属于当前系统盘清理范围。
    const auto inScope = [this](const QString &path) {
        return path.startsWith(m_env.root, Qt::CaseInsensitive);
    };
    QSet<QString> seenFiles;

    const QVector<CleanCategoryMeta> metas = CleanRules::categories();
    const QVector<TargetRule> rules = CleanRules::targetRules(m_env);

    for (const CleanCategoryMeta &meta : metas) {
        if (cancel && cancel->load()) {
            result.canceled = true;
            break;
        }

        CleanCategory category;
        category.id = meta.id;
        category.name = meta.name;
        category.description = meta.description;
        category.icon = meta.icon;

        for (const TargetRule &rule : rules) {
            if (rule.categoryId != meta.id) {
                continue;
            }
            if (cancel && cancel->load()) {
                result.canceled = true;
                break;
            }
            if (progress) {
                progress(category.name, rule.name);
            }

            CleanTarget target;
            target.id = rule.id;
            target.risk=rule.risk;
            target.impact=rule.impact;
            target.name = rule.name;
            target.description = rule.description;

            if (!rule.exactFile.isEmpty()) {
                // 单文件规则：只检查该文件本身。
                if (!inScope(rule.exactFile)) continue;
                const QFileInfo fi(rule.exactFile);
                const QString parentDir = QDir::cleanPath(fi.absolutePath());
                target.exactPath = QDir::cleanPath(fi.absoluteFilePath());
                target.dirs.append(parentDir);
                if (fi.exists() && fi.isFile() && FileSafety::plainPath(target.exactPath) && fi.size() > 0) {
                    const QString key = target.exactPath.toLower();
                    if (!seenFiles.contains(key)) {
                        seenFiles.insert(key);
                        JunkFile file;
                        if (!FileSafety::snapshot(fi, rule.minimumHours, file))
                            continue;
                        file.checked = rule.risk==CleanRisk::Recommended;
                        target.files.append(file);
                    }
                }
            } else {
                // 目录规则：先展开通配符得到物理目录列表，再逐个扫描。
                QStringList resolvedDirs;
                QSet<QString> dirKeys;
                for (const QString &pattern : rule.pathPatterns) {
                    if (!inScope(pattern)) continue;
                    const QStringList dirs = expandPattern(pattern);
                    for (const QString &dir : dirs) {
                        const QString key = dir.toLower();
                        if (!dirKeys.contains(key)) {
                            dirKeys.insert(key);
                            resolvedDirs.append(dir);
                        }
                    }
                }
                for (const QString &dir : resolvedDirs) {
                    if (cancel && cancel->load()) break;
                    const auto count=target.files.size();
                    collectDirectory(dir, rule, seenFiles, target.files, cancel);
                    // 只展示命中的目录，避免多配置缓存把提示窗撑出屏幕。
                    if (target.files.size()>count) target.dirs.append(dir);
                }
            }

            if (target.files.isEmpty()) {
                continue; // 没有可清理文件的目录不展示，保持清单干净
            }

            // 文件夹内按文件大小降序排列，大文件优先被用户看到。
            std::sort(target.files.begin(), target.files.end(),
                      [](const JunkFile &a, const JunkFile &b) {
                          if (a.size != b.size) {
                              return a.size > b.size;
                          }
                          return a.path.compare(b.path, Qt::CaseInsensitive) < 0;
                      });

            result.totalBytes += target.totalBytes();
            result.totalFiles += target.files.size();
            ++result.totalTargets;
            category.targets.append(target);
        }

        if (!category.targets.isEmpty()) {
            result.categories.append(category);
        }
        if (result.canceled) {
            break;
        }
    }

    if (cancel && cancel->load()) result.canceled = true;
    return result;
}
