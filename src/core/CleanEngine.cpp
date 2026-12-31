#include "core/FileSafety.h"
#include "core/FileScanner.h"
#include <QDateTime>
#include "core/CleanEngine.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QVector>

#include <algorithm>


namespace {

constexpr int kMaxFailureDetails = 30;

QString normalized(const QString &path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

struct FileToDelete {
    JunkFile file;
    QString root;
};

} // namespace

CleanEngine::CleanEngine(const CleanEnvironment &env)
    : m_env(env)
{
}

bool CleanEngine::isPathInside(const QString &filePath, const QString &dirPath)
{
    const QString file = normalized(filePath);
    QString dir = normalized(dirPath);
    if (dir.isEmpty()) {
        return false;
    }
    if (!dir.endsWith(QLatin1Char('/'))) {
        dir += QLatin1Char('/');
    }
    // 去掉末尾 '/' 后比较长度，必须比目录多出至少一个字符，避免 "C:/Temp2" 命中 "C:/Temp"。
    if (file.size() <= dir.size()) {
        return false;
    }
    return file.startsWith(dir, Qt::CaseInsensitive);
}

bool CleanEngine::samePath(const QString &a, const QString &b)
{
    return normalized(a).compare(normalized(b), Qt::CaseInsensitive) == 0;
}

CleanReport CleanEngine::cleanSelected(const CleanScanResult &result,
                                       const QSet<QString> &selectedPaths,
                                       const ProgressFn &progress,
                                       const std::atomic_bool *cancel) const
{
    CleanReport report;

    // 重新展开内置规则，不能把界面回传的 dirs/exactPath 当作删除授权。
    QVector<FileToDelete> queue;
    QSet<QString> seen;
    QHash<QString, TargetRule> rules;
    for (const auto &rule : CleanRules::targetRules(m_env))
        rules.insert(rule.id, rule);
    for (const auto &category : result.categories) {
        for (const auto &target : category.targets) {
            const auto rule = rules.value(target.id);
            if (rule.id.isEmpty() || rule.categoryId != category.id || rule.risk!=target.risk
                || rule.risk==CleanRisk::System)
                continue;
            QStringList roots;
            for (const auto &pattern : rule.pathPatterns)
                if (isPathInside(pattern,m_env.root)) roots += FileScanner::expandPattern(pattern);
            for (const auto &file : target.files) {
                if (cancel && cancel->load()) {
                    report.canceled = true;
                    return report;
                }
                if (!file.matches || !file.checked || !selectedPaths.contains(file.path) || seen.contains(file.path.toLower()))
                    continue;
                seen.insert(file.path.toLower());
                const QFileInfo info(file.path);
                QString root;
                for (const auto &dir : roots) {
                    if (rule.recursive ? isPathInside(file.path, dir) : samePath(info.absolutePath(), dir)) {
                        root = dir;
                        break;
                    }
                }
                if (!isPathInside(file.path, m_env.root)
                    || (root.isEmpty() && (rule.exactFile.isEmpty() || !samePath(file.path, rule.exactFile)))
                    || !CleanRules::allows(rule,info.fileName())
                    || (rule.minimumHours && file.modifiedMs > QDateTime::currentMSecsSinceEpoch()
                                                           - rule.minimumHours * 3600000LL)) {
                    ++report.failedFiles;
                    if (report.failures.size() < kMaxFailureDetails)
                        report.failures << file.path;
                    continue;
                }
                queue.append({file, root});
            }
        }
    }
    std::sort(queue.begin(), queue.end(), [](const auto &a, const auto &b) {
        return a.file.size > b.file.size;
    });

    QSet<QString> parents;
    int done = 0;
    for (const auto &item : queue) {
        if (cancel && cancel->load()) {
            report.canceled = true;
            break;
        }
        const QString &path = item.file.path;
        if (progress) progress(done, queue.size(), path);
        ++done;
        if (cancel && cancel->load()) {
            report.canceled = true;
            break;
        }
        if (!path.endsWith(".lnk",Qt::CaseInsensitive) && !QFileInfo::exists(path)) {
            ++report.skippedMissing;
        } else if (FileSafety::removeUnchanged(item.file)) {
            ++report.removedFiles;
            report.bytesFreed += item.file.size;
            // 仅尝试删除本次实际删除文件的祖先目录，保留 Temp/Low 及所有规则根。
            QString dir = QFileInfo(path).absolutePath();
            while (!item.root.isEmpty() && isPathInside(dir, item.root)
                   && !samePath(dir, item.root + "/Low")) {
                parents.insert(dir);
                dir = QFileInfo(dir).absolutePath();
            }
        } else {
            ++report.failedFiles;
            if (report.failures.size() < kMaxFailureDetails)
                report.failures << path;
        }
    }
    QStringList dirs = parents.values();
    std::sort(dirs.begin(), dirs.end(), [](const auto &a, const auto &b) { return a.size() > b.size(); });
    for (const auto &dir : dirs) {
        if (cancel && cancel->load()) {
            report.canceled = true;
            break;
        }
        if (FileSafety::removeEmpty(dir))
            ++report.removedEmptyDirs;
    }
    return report;
}
