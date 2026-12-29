#include "core/AppResidue.h"
#include "core/ShortcutResidue.h"
#include "core/CleanEngine.h"
#include "core/FileSafety.h"
#include "core/RegistryCleaner.h"
#include "core/RegistryScanner.h"
#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace {
QString normalizedName(QString s)
{
    return s.toCaseFolded().remove(QRegularExpression("[^\\p{L}\\p{N}]"));
}

bool safeName(const QString &name)
{
    static const QSet<QString> common{"microsoft","commonfiles","windows","system","programs","shared",
        "packages","temp","users","public","desktop","documents","downloads","programdata","data","appdata",
        "software","classes","google","mozilla","intel","adobe","nvidia","amd","apple","cloudclean"};
    const auto id = normalizedName(name);
    return id.size() >= 3 && !common.contains(id) && name.size() < 180 && !name.endsWith('.')
           && !name.endsWith(' ') && !name.contains(QRegularExpression(R"([\\/:*?"<>|\x00-\x1f])"));
}

// 只剥离可辨识的版本号和架构标记，保留产品名里的数字与标点。
QString productName(QString name)
{
    static const QRegularExpression suffix(
        R"((?:\s+(?:v?\d+(?:\.\d+)+|\(?(?:x86|x64|32[- ]?bit|64[- ]?bit)\)?))+$)",
        QRegularExpression::CaseInsensitiveOption);
    const auto base = name.remove(suffix).trimmed();
    return safeName(base) ? base : QString();
}

QStringList dataParents()
{
    QStringList paths;
    for (const auto key : {"LOCALAPPDATA", "APPDATA", "ProgramData"}) {
        const auto root = qEnvironmentVariable(key);
        if (QDir::isAbsolutePath(root) && !QDir(root).isRoot()) paths << QDir::cleanPath(root);
    }
    paths << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    paths.removeDuplicates();
    return paths;
}

bool sameProduct(const InstalledApp &app, const InstalledApp &other)
{
    return normalizedName(productName(app.name)) == normalizedName(productName(other.name));
}

bool overlaps(const QString &a, const QString &b)
{
    return !b.isEmpty() && (CleanEngine::samePath(a,b) || CleanEngine::isPathInside(a,b)
                             || CleanEngine::isPathInside(b,a));
}

bool validRegistration(const InstalledApp &app, bool force, const QVector<InstalledApp> &apps)
{
    if (app.key.isEmpty() || app.key.contains('\\') || app.key.contains('/') || app.key.contains(QChar::Null)
        || (force && app.windowsInstaller)) return false;
    for (const auto &other : apps) {
        if (other.key == app.key && other.user == app.user && other.view == app.view)
            return force && Uninstaller::sameRegistration(app, other);
    }
    // 枚举会过滤隐藏或受保护的条目。只有原始视图中确实查无此键，才允许卸载后清理。
    if (force) return false;
#ifdef Q_OS_WIN
    const auto path = (QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\")
                       + app.key).toStdWString();
    HKEY key = nullptr;
    const auto rc = RegOpenKeyExW(app.user ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE,
                                  path.c_str(), 0, KEY_READ | (app.view == 32 ? KEY_WOW64_32KEY : KEY_WOW64_64KEY), &key);
    if (rc == ERROR_SUCCESS) RegCloseKey(key);
    return rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND;
#else
    return false;
#endif
}

QStringList installParents()
{
    QStringList parents;
    for (const auto key : {"ProgramFiles","ProgramFiles(x86)","ProgramW6432"}) {
        const auto dir = qEnvironmentVariable(key);
        if (!dir.isEmpty()) parents << QDir::cleanPath(dir);
    }
    parents << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Programs";
    return parents;
}

QString installPath(const InstalledApp &app)
{
    if (!app.location.isEmpty()) return app.location;
    // 未登记路径时只从标准 EXE 卸载器所在的独立程序目录推断。
    const auto exe = Uninstaller::parse(app.command).program;
    return exe.isEmpty() ? QString() : QFileInfo(exe).absolutePath();
}

// Squirrel 把更新器直接放到 LocalAppData 下的产品子目录。不得因此将整个
// LocalAppData 放宽为安装根，必须同时匹配 Update.exe、参数及独立产品目录。
QStringList allowedParents(const InstalledApp &app)
{
    auto parents = installParents();
    const auto cmd = Uninstaller::parse(app.command);
    if (QFileInfo(cmd.program).fileName().compare("Update.exe",Qt::CaseInsensitive)==0
        && cmd.arguments.split(' ',Qt::SkipEmptyParts).contains("--uninstall",Qt::CaseInsensitive)
        && CleanEngine::samePath(QFileInfo(cmd.program).absolutePath(),installPath(app)))
        parents << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return parents;
}

void addKey(RemovalPlan &plan, RegHive hive, const QString &path)
{
    RegistryEntry entry;
    entry.hive = hive;
    entry.subKey = path;
    entry.deleteWholeKey = true;
    entry.id = entry.fullPath();
    entry.categoryId = "uninstall";
    entry.name = plan.app.name;
    entry.snapshot = RegistryCleaner::capture(entry);
    if (!entry.snapshot.isEmpty()) plan.registry.entries.append(entry);
}
}

bool AppResidue::dedicated(const QString &candidate, const QStringList &parents, const InstalledApp &app,
                           const QVector<InstalledApp> &installed)
{
    if (candidate.isEmpty() || QDir::cleanPath(candidate) != candidate || !QDir::isAbsolutePath(candidate)
        || overlaps(candidate, QCoreApplication::applicationDirPath()) || CleanEngine::samePath(candidate, QDir::homePath())
        || CleanEngine::isPathInside(QDir::homePath(), candidate)) return false;
    const QFileInfo info(candidate);
    const auto leaf = normalizedName(info.fileName());
    if (!safeName(info.fileName()) || !safeName(app.name)) return false;
    const auto name = normalizedName(app.name);
    if (name != leaf && normalizedName(productName(app.name)) != leaf) return false;
    bool allowed = false;
    for (const auto &parent : parents) {
        if (parent.isEmpty()) continue;
        if (CleanEngine::samePath(info.absolutePath(), parent)) allowed = true;
        const QFileInfo vendor(info.absolutePath());
        if (safeName(app.publisher) && vendor.fileName().compare(app.publisher, Qt::CaseInsensitive) == 0
            && CleanEngine::samePath(vendor.absolutePath(), parent)) allowed = true;
    }
    if (!allowed) return false;
    for (const auto &other : installed) {
        // HKCU 的两个视图通常映射到同一个键，不能把同一条记录当作另一个产品。
        auto copy = other;
        if (copy.user && app.user) copy.view = app.view;
        if (Uninstaller::sameRegistration(app, copy)) continue;
        if (overlaps(candidate, other.location) || sameProduct(app,other)) return false;
        for (const auto &cmd : {other.command, other.quietCommand}) {
            const auto exe = RegistryScanner::extractExecutablePath(cmd);
            if (!exe.isEmpty() && CleanEngine::isPathInside(exe, candidate)) return false;
        }
    }
    return true;
}

// 只检查进程映像的真实位置，不按进程名猜测，不结束任何进程。
bool AppResidue::running(const InstalledApp &app)
{
    const auto dir = installPath(app);
    if (!dedicated(dir,allowedParents(app),app,{})) return false;
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if (list == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W item{};
    item.dwSize = sizeof(item);
    bool active = false;
    if (Process32FirstW(list,&item)) do {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,item.th32ProcessID);
        if (!process) continue;
        wchar_t path[32768];
        DWORD size = 32768;
        if (QueryFullProcessImageNameW(process,0,path,&size))
            active = CleanEngine::isPathInside(QDir::fromNativeSeparators(QString::fromWCharArray(path,size)),dir);
        CloseHandle(process);
        if (active) break;
    } while (Process32NextW(list,&item));
    CloseHandle(list);
    return active;
}

AppFolder AppResidue::collect(const QString &root)
{
    AppFolder folder;
    folder.path = root;
    QStringList pending{root};
    while (!pending.isEmpty()) {
        const auto dir = pending.takeLast();
        if (!FileSafety::plainPath(dir)) { ++folder.skipped; continue; }
        folder.directories << dir;
        const auto items = QDir(dir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System
                                                   | QDir::NoDotAndDotDot, QDir::Unsorted);
        for (const auto &item : items) {
            if (item.isSymLink() || item.isJunction() || item.isShortcut()) {
                ++folder.skipped;
                continue;
            }
            if (item.isDir()) pending << item.absoluteFilePath();
            else {
                JunkFile file;
                if (item.isFile() && FileSafety::snapshot(item, 0, file, true)) folder.files.append(file);
                else ++folder.skipped;
            }
        }
    }
    return folder;
}

CleanReport AppResidue::removeFiles(const AppFolder &folder)
{
    CleanReport result;
    for (const auto &file : folder.files) {
        if (CleanEngine::isPathInside(file.path, folder.path) && FileSafety::removeUnchanged(file)) {
            ++result.removedFiles;
            result.bytesFreed += file.size;
        } else ++result.failedFiles;
    }
    // 仅回收预览清单中的空目录，后来创建的文件不会被递归删除。
    for (auto it = folder.directories.crbegin(); it != folder.directories.crend(); ++it)
        if ((*it == folder.path || CleanEngine::isPathInside(*it, folder.path)) && FileSafety::removeEmpty(*it))
            ++result.removedEmptyDirs;
    return result;
}

RemovalPlan AppResidue::inspect(const InstalledApp &app, bool force)
{
    RemovalPlan plan;
    plan.app = app;
    plan.force = force;
    // 原卸载器可能把收尾工作交给短暂存活的子进程。在后台给它最多五秒退出，
    // 强制卸载则立即报告占用，不自动关闭程序。
    if (!force) {
        for (int i = 0; i < 25 && running(app); ++i) QThread::msleep(200);
    }
    if (running(app)) { plan.blocked = plan.active = true; return plan; }
    const auto apps = Uninstaller::inventory(false, true);
    if (!validRegistration(app, force, Uninstaller::inventory(false))) { plan.blocked = true; return plan; }
    const auto install = installPath(app);
    const auto parents = allowedParents(app);
    const bool owned = dedicated(install, parents, app, apps);
    QStringList candidates;
    if (owned) candidates << install;
    const auto dataRoots = dataParents();
    QStringList names{app.name, productName(app.name)};
    names.removeDuplicates();
    bool unique = safeName(app.name);
    for (const auto &other : apps) {
        auto copy = other;
        if (app.user && copy.user) copy.view = app.view;
        if (!Uninstaller::sameRegistration(app,copy) && sameProduct(app,copy)) unique = false;
    }
    if (unique) for (const auto &root : dataRoots) {
        if (root.isEmpty()) continue;
        for (const auto &name : names) {
            if (!safeName(name)) continue;
            for (const auto &rel : {name, app.publisher + "/" + name}) {
                if (rel != name && !safeName(app.publisher)) continue;
                const auto path = root + "/" + rel;
                if (dedicated(path,{root},app,apps)) candidates << path;
            }
        }
    }
    candidates.removeDuplicates();
    for (const auto &dir : candidates)
        if (QFileInfo(dir).isDir() && FileSafety::plainPath(dir)) plan.folders.append(collect(dir));

    if (force) {
        const auto branch = !app.user && app.view == 32 ? "Software\\WOW6432Node\\" : "Software\\";
        addKey(plan, app.user ? RegHive::CurrentUser : RegHive::LocalMachine,
               branch + QStringLiteral("Microsoft\\Windows\\CurrentVersion\\Uninstall\\") + app.key);
        if (plan.registry.entries.isEmpty()) { plan.blocked = true; return plan; }
    }
    // 禁止按关键字模糊删除整个厂商分支。仅列出“厂商\产品”精确键和指向独占安装路径的引用。
    if (unique && safeName(app.publisher)) for (const auto &name : names) {
        if (!safeName(name)) continue;
        const auto product = app.publisher + "\\" + name;
        addKey(plan, RegHive::CurrentUser, "Software\\" + product);
        addKey(plan, RegHive::LocalMachine, "Software\\" + product);
        addKey(plan, RegHive::LocalMachine, "Software\\WOW6432Node\\" + product);
    }
    if (owned) {
        plan.ownedInstall = install;
        plan.registry.entries += RegistryScanner::references(install).entries;
        plan.folders += ShortcutResidue::find(install);
    }
    return plan;
}

RemovalResult AppResidue::remove(const RemovalPlan &plan, const QSet<QString> &folders,
                                 const QSet<QString> &keys, const QString &backupRoot)
{
    RemovalResult result;
    const auto apps = Uninstaller::inventory(false);
    if (plan.blocked || running(plan.app) || !validRegistration(plan.app, plan.force, apps)) {
        result.blocked = true;
        return result;
    }
    // 预览之后新装的同名程序或共享组件会改变归属。先复核，再允许写注册表。
    const auto all = Uninstaller::inventory(false, true);
    auto parents = installParents() + dataParents();
    if (!plan.ownedInstall.isEmpty() && !dedicated(plan.ownedInstall,allowedParents(plan.app),plan.app,all)) {
        result.blocked = true;
        return result;
    }
    for (const auto &folder : plan.folders) {
        if (!folders.contains(folder.path)) continue;
        const bool valid = folder.shortcutTarget.isEmpty()
            ? dedicated(folder.path,parents,plan.app,all)
            : ShortcutResidue::unchanged(folder,plan.ownedInstall);
        if (!valid) { result.blocked = true; return result; }
    }
    result.registry = RegistryCleaner::clean(plan.registry, keys, backupRoot);
    if (result.registry.failed) return result;
    for (const auto &folder : plan.folders) {
        if (!folders.contains(folder.path)) continue;
        if (!folder.shortcutTarget.isEmpty()) {
            if (ShortcutResidue::unchanged(folder,plan.ownedInstall) && FileSafety::removeUnchanged(folder.files.first()))
                ++result.files.removedFiles;
            else ++result.files.failedFiles;
            continue;
        }
        const auto report = removeFiles(folder);
        result.files.removedFiles += report.removedFiles;
        result.files.failedFiles += report.failedFiles + folder.skipped;
        result.files.bytesFreed += report.bytesFreed;
        result.files.removedEmptyDirs += report.removedEmptyDirs;
    }
    return result;
}
