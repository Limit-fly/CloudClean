#include <QCoreApplication>
#include "core/RegistryScanner.h"
#include "core/RegistryCleaner.h"
#include "core/CleanEngine.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QPair>

#include <vector>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

constexpr REGSAM kRegView = KEY_WOW64_64KEY;

/// HKEY 句柄的 RAII 封装。
struct KeyHandle {
    HKEY handle = nullptr;
    KeyHandle() = default;
    explicit KeyHandle(HKEY h) : handle(h) {}
    ~KeyHandle()
    {
        if (handle) {
            RegCloseKey(handle);
        }
    }
    KeyHandle(const KeyHandle &) = delete;
    KeyHandle &operator=(const KeyHandle &) = delete;
    HKEY *out()
    {
        reset();
        return &handle;
    }
    void reset()
    {
        if (handle) {
            RegCloseKey(handle);
            handle = nullptr;
        }
    }
};

HKEY hiveHandle(RegHive hive)
{
    return hive == RegHive::LocalMachine ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
}

bool openKey(RegHive hive, const QString &subKey, REGSAM sam, HKEY *out)
{
    HKEY root = hiveHandle(hive);
    const std::wstring path = subKey.toStdWString();
    // 优先以 64 位视图打开（WOW6432Node 已显式写在路径里），老系统不支持时回退默认视图。
    LONG rc = RegOpenKeyExW(root, path.c_str(), 0, sam | kRegView, out);
    if (rc != ERROR_SUCCESS) {
        rc = RegOpenKeyExW(root, path.c_str(), 0, sam, out);
    }
    return rc == ERROR_SUCCESS;
}

struct KeyInfo {
    DWORD subKeyCount = 0;
    DWORD valueCount = 0;
    DWORD maxSubKeyLen = 0;
    DWORD maxValueNameLen = 0;
    DWORD maxValueLen = 0;
};

bool queryKeyInfo(HKEY key, KeyInfo &info)
{
    return RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                            &info.valueCount, &info.maxValueNameLen, &info.maxValueLen,
                            nullptr, nullptr) == ERROR_SUCCESS;
}

/// 枚举直接子键名。
QStringList enumSubKeys(HKEY key)
{
    QStringList names;
    DWORD subKeyCount = 0;
    DWORD maxLen = 0;
    if (RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &subKeyCount, &maxLen, nullptr,
                         nullptr, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
        return names;
    }
    if (subKeyCount == 0) {
        return names;
    }
    std::vector<wchar_t> buffer(maxLen + 2, L'\0');
    for (DWORD index = 0; index < subKeyCount; ++index) {
        DWORD len = static_cast<DWORD>(buffer.size());
        const LONG rc = RegEnumKeyExW(key, index, buffer.data(), &len, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (rc == ERROR_SUCCESS) {
            names.append(QString::fromWCharArray(buffer.data(), static_cast<int>(len)));
        }
    }
    return names;
}

struct RegValue {
    QString name;      ///< 值名（默认值为空字符串）
    DWORD type = 0;
    QString text;      ///< REG_SZ / REG_EXPAND_SZ / REG_MULTI_SZ 的文本内容，其余类型为空
};

/// 把注册表原始字节解码成文本（遇到 NUL 截断；REG_MULTI_SZ 用 "; " 连接）。
QString decodeRegText(const BYTE *data, DWORD byteLen, DWORD type)
{
    if (type != REG_SZ && type != REG_EXPAND_SZ && type != REG_MULTI_SZ) {
        return QString();
    }
    if (byteLen < sizeof(wchar_t)) {
        return QString();
    }
    const int charCount = static_cast<int>(byteLen / sizeof(wchar_t));
    const auto *wide = reinterpret_cast<const wchar_t *>(data);
    QString text;
    for (int i = 0; i < charCount; ++i) {
        const wchar_t ch = wide[i];
        if (ch == L'\0') {
            if (type != REG_MULTI_SZ) {
                break;
            }
            if (i + 1 < charCount && wide[i + 1] == L'\0') {
                break; // MULTI_SZ 的双 NUL 结束
            }
            if (!text.isEmpty()) {
                text += QStringLiteral("; ");
            }
            continue;
        }
        text += QChar(static_cast<ushort>(ch));
    }
    return text;
}

/// 枚举一个键下的全部值（含默认值）。缓冲区不足时自动扩容重试。
QVector<RegValue> enumValues(HKEY key)
{
    QVector<RegValue> values;
    KeyInfo info;
    if (!queryKeyInfo(key, info) || info.valueCount == 0) {
        return values;
    }

    DWORD nameCap = info.maxValueNameLen + 4;
    DWORD dataCap = info.maxValueLen + 8;
    std::vector<wchar_t> nameBuf(nameCap, L'\0');
    std::vector<BYTE> dataBuf(dataCap, 0);

    DWORD index = 0;
    while (index < info.valueCount) {
        DWORD nameLen = nameCap;
        DWORD dataLen = dataCap;
        DWORD type = 0;
        const LONG rc = RegEnumValueW(key, index, nameBuf.data(), &nameLen, nullptr, &type,
                                      dataBuf.data(), &dataLen);
        if (rc == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (rc == ERROR_MORE_DATA) {
            nameCap = nameLen + 4;
            dataCap = dataLen + 8;
            nameBuf.assign(nameCap, L'\0');
            dataBuf.assign(dataCap, 0);
            continue; // 使用同一个 index 重试
        }
        ++index;
        if (rc != ERROR_SUCCESS) {
            continue;
        }
        RegValue value;
        value.name = nameLen == 0 ? QString() : QString::fromWCharArray(nameBuf.data(), static_cast<int>(nameLen));
        value.type = type;
        value.text = decodeRegText(dataBuf.data(), dataLen, type);
        if (type == REG_DWORD && dataLen == 4) {
            DWORD number;
            memcpy(&number, dataBuf.data(), 4);
            value.text = QString::number(number);
        }
        values.append(value);
    }
    return values;
}

bool isAbsoluteWindowsPath(const QString &path)
{
    if (path.size() < 4) {
        return false;
    }
    // "C:/..." 或 UNC "//server/share/..."
    const bool drive = path.at(0).isLetter() && path.at(1) == QLatin1Char(':')
                       && (path.at(2) == QLatin1Char('/') || path.at(2) == QLatin1Char('\\'));
    return drive || path.startsWith(QStringLiteral("//")) || path.startsWith(QStringLiteral("\\\\"));
}

QString normalizedPath(const QString &path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}

/// 命令行求值结果：是否可判定、是否有效、提取出的可执行文件路径。
struct CommandEval {
    bool judgeable = false;
    bool valid = false;
    QString exePath;
};

CommandEval evaluateCommand(const QString &commandLine)
{
    CommandEval eval;
    const QString cmd = commandLine.trimmed();
    if (cmd.isEmpty()) {
        return eval;
    }
    // Windows Installer 管理的卸载项交给系统维护，绝不判定为无效。
    if (cmd.contains(QStringLiteral("msiexec"), Qt::CaseInsensitive)) {
        return eval;
    }
    const QString exe = RegistryScanner::extractExecutablePath(cmd);
    if (!isAbsoluteWindowsPath(exe)) {
        return eval; // 相对路径（notepad.exe、rundll32.exe 等）无法可靠判断，直接跳过
    }
    if (!QStringList{"exe","com","bat","cmd","scr","msi","cpl"}.contains(QFileInfo(exe).suffix().toLower()))
        return eval;
    eval.judgeable = true;
    eval.exePath = exe;
    eval.valid = !RegistryScanner::confirmedMissing(exe);
    return eval;
}

QString makeId(RegHive hive, const QString &subKey, const QString &valueName, bool wholeKey)
{
    return hiveShortName(hive) + QLatin1Char('|') + subKey + QLatin1Char('|') + valueName
           + (wholeKey ? QStringLiteral("|K") : QStringLiteral("|V"));
}

struct Location {
    RegHive hive;
    QString subKey;
};

struct Locations {
    QString installDir;
    QVector<Location> uninstall;
    QVector<Location> run;
    QVector<Location> sharedDlls;
    QVector<Location> appPaths;
    QVector<Location> muiCache;
};

Locations buildLocations(const RegistryScope &scope)
{
    Locations loc;
    if (scope.testMode) {
        QString root = QString(scope.testRoot).replace(QLatin1Char('/'), QLatin1Char('\\'));
        while (root.endsWith(QLatin1Char('\\'))) {
            root.chop(1);
        }
        loc.uninstall = {{RegHive::CurrentUser, root + QStringLiteral("\\Uninstall")}};
        loc.run = {{RegHive::CurrentUser, root + QStringLiteral("\\Run")},
                   {RegHive::CurrentUser, root + QStringLiteral("\\RunOnce")}};
        loc.sharedDlls = {{RegHive::CurrentUser, root + QStringLiteral("\\SharedDLLs")}};
        loc.appPaths = {{RegHive::CurrentUser, root + QStringLiteral("\\AppPaths")}};
        loc.muiCache = {{RegHive::CurrentUser, root + QStringLiteral("\\MuiCache")}};
        return loc;
    }

    const QString curVer = QStringLiteral("Microsoft\\Windows\\CurrentVersion");
    const QString wow = QStringLiteral("SOFTWARE\\WOW6432Node\\") + curVer;
    const QString native = QStringLiteral("SOFTWARE\\") + curVer;

    loc.uninstall = {{RegHive::LocalMachine, native + QStringLiteral("\\Uninstall")},
                     {RegHive::LocalMachine, wow + QStringLiteral("\\Uninstall")},
                     {RegHive::CurrentUser, QStringLiteral("Software\\") + curVer + QStringLiteral("\\Uninstall")}};
    loc.run = {{RegHive::LocalMachine, native + QStringLiteral("\\Run")},
               {RegHive::LocalMachine, native + QStringLiteral("\\RunOnce")},
               {RegHive::LocalMachine, wow + QStringLiteral("\\Run")},
               {RegHive::LocalMachine, wow + QStringLiteral("\\RunOnce")},
               {RegHive::CurrentUser, QStringLiteral("Software\\") + curVer + QStringLiteral("\\Run")},
               {RegHive::CurrentUser, QStringLiteral("Software\\") + curVer + QStringLiteral("\\RunOnce")}};
    loc.sharedDlls = {{RegHive::LocalMachine, native + QStringLiteral("\\SharedDLLs")},
                      {RegHive::LocalMachine, wow + QStringLiteral("\\SharedDLLs")}};
    loc.appPaths = {{RegHive::LocalMachine, native + QStringLiteral("\\App Paths")},
                    {RegHive::LocalMachine, wow + QStringLiteral("\\App Paths")},
                    {RegHive::CurrentUser, QStringLiteral("Software\\") + curVer + QStringLiteral("\\App Paths")}};
    loc.muiCache = {{RegHive::CurrentUser,
                     QStringLiteral("Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\MuiCache")}};
    // 有些用户安装器在显式 WOW6432Node 下写入记录。
    for (const auto &path : {QStringLiteral("\\Run"), QStringLiteral("\\RunOnce")})
        loc.run.append({RegHive::CurrentUser, wow + path});
    loc.uninstall.append({RegHive::CurrentUser, wow + "\\Uninstall"});
    loc.appPaths.append({RegHive::CurrentUser, wow + "\\App Paths"});
    return loc;
}

QString valueOf(const QVector<RegValue> &values, const QString &name)
{
    for (const RegValue &v : values) {
        if (v.name.compare(name, Qt::CaseInsensitive) == 0) {
            return v.text.trimmed();
        }
    }
    return QString();
}

// ---------------- 各类扫描规则 ----------------

void scanUninstall(const Locations &loc, RegistryScanResult &result)
{
    for (const Location &where : loc.uninstall) {
        KeyHandle parent;
        if (!openKey(where.hive, where.subKey, KEY_READ, parent.out())) {
            continue;
        }
        const QStringList subKeys = enumSubKeys(parent.handle);
        for (const QString &subName : subKeys) {
            const QString fullKey = where.subKey + QLatin1Char('\\') + subName;
            KeyHandle child;
            if (!openKey(where.hive, fullKey, KEY_READ, child.out())) {
                continue;
            }
            const QVector<RegValue> values = enumValues(child.handle);
            ++result.scannedValues;

            const QString displayName = valueOf(values, QStringLiteral("DisplayName"));
            if (valueOf(values, "WindowsInstaller").toInt() || valueOf(values, "SystemComponent").toInt()
                || valueOf(values, "NoRemove").toInt() || !valueOf(values, "ParentKeyName").isEmpty()
                || valueOf(values, "ReleaseType").contains("Update", Qt::CaseInsensitive)) continue;
            if (displayName.isEmpty()) {
                continue; // 没有显示名称的条目无法确认用途，不判定
            }
            const QString uninstall = valueOf(values, QStringLiteral("UninstallString"));
            const QString quiet = valueOf(values, QStringLiteral("QuietUninstallString"));
            if (uninstall.isEmpty() && quiet.isEmpty()) {
                continue;
            }

            // 任一卸载命令"不可判定（如 MSI）"或"指向的文件存在"→ 认为条目有效。
            bool hasJudgeable = false;
            bool valid = false;
            QString missingExe;
            for (const QString &command : {uninstall, quiet}) {
                if (command.isEmpty()) {
                    continue;
                }
                const CommandEval eval = evaluateCommand(command);
                if (!eval.judgeable) {
                    valid = true;
                    break;
                }
                hasJudgeable = true;
                if (eval.valid || eval.exePath.contains("/Package Cache/", Qt::CaseInsensitive)) {
                    valid = true;
                    break;
                }
                if (missingExe.isEmpty()) {
                    missingExe = eval.exePath;
                }
            }
            if (valid || !hasJudgeable) {
                continue;
            }

            // 安装目录仍然存在时，即便卸载程序缺失也保守地不判定（可能由其他方式卸载）。
            const QString installLoc = RegistryScanner::expandEnvironment(valueOf(values, QStringLiteral("InstallLocation")));
            if (!installLoc.isEmpty() && !RegistryScanner::confirmedMissing(normalizedPath(installLoc))) {
                continue;
            }
            // DisplayIcon 指向的文件存在时同样跳过。
            const QString iconRaw = valueOf(values, QStringLiteral("DisplayIcon"));
            if (!iconRaw.isEmpty()) {
                const QString iconPath = RegistryScanner::extractExecutablePath(iconRaw);
                if (!RegistryScanner::confirmedMissing(iconPath)) {
                    continue;
                }
            }

            RegistryEntry entry;
            entry.id = makeId(where.hive, fullKey, QString(), true);
            entry.categoryId = QStringLiteral("uninstall");
            entry.hive = where.hive;
            entry.subKey = fullKey;
            entry.deleteWholeKey = true;
            entry.name = displayName;
            entry.missingPath = missingExe;
            entry.reason = QCoreApplication::translate("CloudClean", "卸载程序不存在：%1").arg(missingExe);
            result.entries.append(entry);
        }
    }
}

bool candidate(const Locations &loc, const QString &path)
{
    return loc.installDir.isEmpty() ? RegistryScanner::confirmedMissing(path)
         : CleanEngine::isPathInside(path, loc.installDir);
}

void scanRunEntries(const Locations &loc, RegistryScanResult &result)
{
    for (const Location &where : loc.run) {
        KeyHandle key;
        if (!openKey(where.hive, where.subKey, KEY_READ, key.out())) {
            continue;
        }
        const QVector<RegValue> values = enumValues(key.handle);
        for (const RegValue &value : values) {
            ++result.scannedValues;
            if (value.name.isEmpty() || value.text.trimmed().isEmpty()) {
                continue;
            }
            const CommandEval eval = evaluateCommand(value.text);
            if (!eval.judgeable || (loc.installDir.isEmpty() ? eval.valid : !candidate(loc, eval.exePath))) {
                continue; // 无法判定或目标存在
            }
            RegistryEntry entry;
            entry.id = makeId(where.hive, where.subKey, value.name, false);
            entry.categoryId = QStringLiteral("startup");
            entry.hive = where.hive;
            entry.subKey = where.subKey;
            entry.valueName = value.name;
            entry.deleteWholeKey = false;
            entry.name = value.name;
            entry.missingPath = eval.exePath;
            entry.reason = QCoreApplication::translate("CloudClean", "启动程序不存在：%1").arg(eval.exePath);
            result.entries.append(entry);
        }
    }
}

void scanSharedDlls(const Locations &loc, RegistryScanResult &result)
{
    for (const Location &where : loc.sharedDlls) {
        KeyHandle key;
        if (!openKey(where.hive, where.subKey, KEY_READ, key.out())) {
            continue;
        }
        const QVector<RegValue> values = enumValues(key.handle);
        for (const RegValue &value : values) {
            ++result.scannedValues;
            QString raw = value.name.trimmed();
            if (raw.size() >= 2 && raw.startsWith(QLatin1Char('"')) && raw.endsWith(QLatin1Char('"'))) {
                raw = raw.mid(1, raw.size() - 2);
            }
            const QString path = normalizedPath(RegistryScanner::expandEnvironment(raw));
            if (!isAbsoluteWindowsPath(path)) {
                continue;
            }
            if (!candidate(loc, path)) {
                continue;
            }
            RegistryEntry entry;
            entry.id = makeId(where.hive, where.subKey, value.name, false);
            entry.categoryId = QStringLiteral("shared_dll");
            entry.hive = where.hive;
            entry.subKey = where.subKey;
            entry.valueName = value.name;
            entry.deleteWholeKey = false;
            entry.name = QFileInfo(path).fileName();
            entry.missingPath = path;
            entry.reason = QCoreApplication::translate("CloudClean", "DLL 文件不存在：%1").arg(path);
            result.entries.append(entry);
        }
    }
}

void scanAppPaths(const Locations &loc, RegistryScanResult &result)
{
    for (const Location &where : loc.appPaths) {
        KeyHandle parent;
        if (!openKey(where.hive, where.subKey, KEY_READ, parent.out())) {
            continue;
        }
        const QStringList subKeys = enumSubKeys(parent.handle);
        for (const QString &subName : subKeys) {
            const QString fullKey = where.subKey + QLatin1Char('\\') + subName;
            KeyHandle child;
            if (!openKey(where.hive, fullKey, KEY_READ, child.out())) {
                continue;
            }
            const QVector<RegValue> values = enumValues(child.handle);
            ++result.scannedValues;
            const QString exeRaw = valueOf(values, QString()); // 默认值保存可执行文件路径
            if (exeRaw.isEmpty()) {
                continue;
            }
            const QString exePath = RegistryScanner::extractExecutablePath(exeRaw);
            if (!exePath.endsWith(".exe", Qt::CaseInsensitive) || !candidate(loc, exePath)) {
                continue;
            }
            RegistryEntry entry;
            entry.id = makeId(where.hive, fullKey, QString(), true);
            entry.categoryId = QStringLiteral("app_paths");
            entry.hive = where.hive;
            entry.subKey = fullKey;
            entry.deleteWholeKey = true;
            entry.name = subName;
            entry.missingPath = exePath;
            entry.reason = QCoreApplication::translate("CloudClean", "程序不存在：%1").arg(exePath);
            result.entries.append(entry);
        }
    }
}

void scanMuiCache(const Locations &loc, RegistryScanResult &result)
{

    for (const Location &where : loc.muiCache) {
        KeyHandle key;
        if (!openKey(where.hive, where.subKey, KEY_READ, key.out())) {
            continue;
        }
        const QVector<RegValue> values = enumValues(key.handle);
        for (const RegValue &value : values) {
            ++result.scannedValues;
            const QString suffix = value.name.endsWith(".ApplicationCompany", Qt::CaseInsensitive)
                                       ? ".ApplicationCompany" : ".FriendlyAppName";
            if (!value.name.endsWith(suffix, Qt::CaseInsensitive)) {
                continue;
            }
            QString exeRaw = value.name.left(value.name.size() - suffix.size());
            const QString exePath = normalizedPath(RegistryScanner::expandEnvironment(exeRaw));
            if (!exePath.endsWith(".exe", Qt::CaseInsensitive) || !candidate(loc, exePath)) {
                continue;
            }
            RegistryEntry entry;
            entry.id = makeId(where.hive, where.subKey, value.name, false);
            entry.categoryId = QStringLiteral("mui_cache");
            entry.hive = where.hive;
            entry.subKey = where.subKey;
            entry.valueName = value.name;
            entry.deleteWholeKey = false;
            entry.checked = true;
            entry.missingPath = exePath;
            entry.name = value.text.trimmed().isEmpty() ? QFileInfo(exePath).fileName() : value.text.trimmed();
            entry.reason = QCoreApplication::translate("CloudClean", "程序不存在：%1").arg(exePath);
            result.entries.append(entry);
        }
    }
}

} // namespace

RegistryScope RegistryScope::system()
{
    RegistryScope scope;
    scope.testMode = false;
    return scope;
}

RegistryScope RegistryScope::test(const QString &root)
{
    RegistryScope scope;
    scope.testMode = true;
    scope.testRoot = root;
    return scope;
}

QVector<RegistryCategoryMeta> RegistryScanner::categories()
{
    return {
        {QStringLiteral("uninstall"), QCoreApplication::translate("CloudClean", "无效的卸载项"),
         QCoreApplication::translate("CloudClean", "卸载信息指向的程序已经不存在，常见于直接删除软件文件夹后留下的残留记录")},
        {QStringLiteral("startup"), QCoreApplication::translate("CloudClean", "失效的启动项"),
         QCoreApplication::translate("CloudClean", "开机启动命令指向的可执行文件已不存在，删除对应的启动项值即可")},
        {QStringLiteral("shared_dll"), QCoreApplication::translate("CloudClean", "丢失的共享 DLL 注册"),
         QCoreApplication::translate("CloudClean", "SharedDLLs 中登记共享使用的 DLL 文件已不存在，清理对应的注册表值")},
        {QStringLiteral("app_paths"), QCoreApplication::translate("CloudClean", "失效的应用程序路径"),
         QCoreApplication::translate("CloudClean", "App Paths 中登记的程序路径已失效，会影响“运行”对话框启动该程序")},
        {QStringLiteral("mui_cache"), QCoreApplication::translate("CloudClean", "失效的应用缓存记录"),
         QCoreApplication::translate("CloudClean", "MuiCache 中缓存的程序名称记录，对应程序已经不存在（仅删除该缓存值）")},
    };
}

QString RegistryScanner::categoryName(const QString &categoryId)
{
    for (const RegistryCategoryMeta &meta : categories()) {
        if (meta.id == categoryId) {
            return meta.name;
        }
    }
    return categoryId;
}

QString RegistryScanner::expandEnvironment(const QString &text)
{
#ifdef Q_OS_WIN
    if (text.isEmpty()) {
        return text;
    }
    const std::wstring in = text.toStdWString();
    const DWORD needed = ExpandEnvironmentStringsW(in.c_str(), nullptr, 0);
    if (needed == 0) {
        return text;
    }
    std::wstring out(needed, L'\0');
    const DWORD written = ExpandEnvironmentStringsW(in.c_str(), out.data(), needed);
    if (written == 0 || written > needed) {
        return text;
    }
    out.resize(written - 1); // 去掉结尾 NUL
    return QString::fromStdWString(out);
#else
    return text;
#endif
}

QString RegistryScanner::extractExecutablePath(const QString &commandLine)
{
    QString cmd = commandLine.trimmed();
    if (cmd.isEmpty()) {
        return QString();
    }

    QString path;
    if (cmd.startsWith(QLatin1Char('"'))) {
        const int end = cmd.indexOf(QLatin1Char('"'), 1);
        if (end < 0) {
            return QString();
        }
        path = cmd.mid(1, end - 1);
    } else {
        // 未加引号：截取到第一个常见可执行扩展名（且其后为空白或字符串结尾）为止，
        // 例如 C:\Program Files\App\app.exe --minimized → C:\Program Files\App\app.exe
        static const QStringList exts = {QStringLiteral(".exe"), QStringLiteral(".dll"),
                                         QStringLiteral(".bat"), QStringLiteral(".cmd"),
                                         QStringLiteral(".com"), QStringLiteral(".scr"),
                                         QStringLiteral(".msi"), QStringLiteral(".cpl")};
        const QString lower = cmd.toLower();
        int bestEnd = -1;
        for (const QString &ext : exts) {
            int from = 0;
            while (true) {
                const int pos = lower.indexOf(ext, from);
                if (pos < 0) {
                    break;
                }
                const int end = pos + ext.size();
                if (end == cmd.size() || cmd.at(end).isSpace() || cmd.at(end) == QLatin1Char(',')) {
                    if (bestEnd < 0 || end < bestEnd) {
                        bestEnd = end;
                    }
                    break;
                }
                from = pos + 1;
            }
        }
        path = bestEnd > 0 ? cmd.left(bestEnd) : cmd.section(QLatin1Char(' '), 0, 0);
    }

    path = path.trimmed();
    path = expandEnvironment(path);
    if (path.size() >= 2 && path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"'))) {
        path = path.mid(1, path.size() - 2);
    }
    if (path.isEmpty()) {
        return QString();
    }
    return normalizedPath(path);
}

// 离线盘、网络路径、拒绝访问、未展开变量均不能证明程序已不存在。
bool RegistryScanner::confirmedMissing(const QString &path)
{
    if (!isAbsoluteWindowsPath(path) || path.at(1) != ':' || path.contains('%') || path.contains('"')
        || path.contains('*') || path.contains('?') || path.indexOf(':', 2) >= 0) return false;
    const auto disk = QDir::toNativeSeparators(path.left(3)).toStdWString();
    if (GetDriveTypeW(disk.c_str()) != DRIVE_FIXED) return false;
    const auto file = QDir::toNativeSeparators(path).toStdWString();
    if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    const DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

RegistryScanResult RegistryScanner::scan(const RegistryScope &scope, const std::atomic_bool *cancel)
{
    RegistryScanResult result;
    const Locations locations = buildLocations(scope);

    // 顺序与 categories() 一致，界面按此顺序分组展示。
    struct Step {
        void (*fn)(const Locations &, RegistryScanResult &);
    };
    const Step steps[] = {{&scanUninstall}, {&scanRunEntries}, {&scanSharedDlls},
                          {&scanAppPaths}, {&scanMuiCache}};
    for (const Step &step : steps) {
        if (cancel && cancel->load()) {
            result.canceled = true;
            break;
        }
        step.fn(locations, result);
    }
    for (auto &entry : result.entries) {
        if (cancel && cancel->load()) { result.canceled = true; break; }
        entry.snapshot = RegistryCleaner::capture(entry);
    }
    result.entries.removeIf([](const auto &entry) { return entry.snapshot.isEmpty(); });
    return result;
}

RegistryScanResult RegistryScanner::references(const QString &installDir)
{
    RegistryScanResult result;
    if (!QDir::isAbsolutePath(installDir) || QDir(installDir).isRoot()) return result;
    auto loc = buildLocations(RegistryScope::system());
    loc.installDir = installDir;
    scanRunEntries(loc, result);
    // 兼容层与兼容性助手以可执行文件完整路径为值名，复用按路径逐值匹配。
    // 这些键不进入通用失效项扫描，只有确认独立安装目录后才会列出。
    for (const auto hive : {RegHive::CurrentUser,RegHive::LocalMachine})
        for (const auto sub : {"Layers","Compatibility Assistant\\Store","Compatibility Assistant\\Persisted"})
            loc.sharedDlls.append({hive,QStringLiteral("Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\") + sub});
    scanSharedDlls(loc, result);
    scanAppPaths(loc, result);
    scanMuiCache(loc, result);
    for (auto &entry : result.entries) {
        entry.reason = entry.missingPath;
        entry.missingPath.clear(); // 此处依据明确的目录归属，文件可以尚未删除。
        entry.checked = false;
        entry.snapshot = RegistryCleaner::capture(entry);
    }
    result.entries.removeIf([](const auto &e) { return e.snapshot.isEmpty(); });
    return result;
}
