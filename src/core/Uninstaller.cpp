#include "core/Uninstaller.h"
#include "core/FileSafety.h"
#include "core/RegistryScanner.h"
#include <QDir>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <cstring>
#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

UninstallCommand Uninstaller::parse(const QString &command)
{
    const QString text = command.trimmed();
    if (text.contains(QChar::Null) || text.contains('\n') || text.contains('\r')) return {};
    // 仅接受带产品代码的 MSI，丢弃维护模式、静默或重启参数。
    static const QRegularExpression msi(
        R"rx(^"?(?:[a-z]:[\\/]Windows[\\/]System32[\\/])?msiexec(?:\.exe)?"?\s+/[ix]\s*(\{[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}\})(?:\s+.*)?$)rx",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = msi.match(text);
#ifdef Q_OS_WIN
    if (match.hasMatch()) {
        wchar_t path[MAX_PATH];
        const auto size = GetSystemDirectoryW(path, MAX_PATH);
        if (size && size < MAX_PATH)
            return {QString::fromWCharArray(path) + "\\msiexec.exe", "/x " + match.captured(1) + " /norestart"};
        return {};
    }
#endif
    // 不能把注册表字符串交给命令解释器。带空格的 EXE 需明确引号，拒绝相对路径和网络路径。
    static const QRegularExpression exe(
        R"rx(^(?:"([a-z]:[\\/][^"]+\.exe)"|([a-z]:[\\/][^"\s]+\.exe))(?:\s+(.*))?$)rx",
        QRegularExpression::CaseInsensitiveOption);
    const auto m = exe.match(text);
    if (!m.hasMatch()) return {};
    const QString program = QDir::fromNativeSeparators(m.captured(1) + m.captured(2));
    static const QSet<QString> hosts = {"cmd.exe","powershell.exe","pwsh.exe","wscript.exe","cscript.exe",
                                        "mshta.exe","rundll32.exe","regsvr32.exe","msiexec.exe","explorer.exe"};
    if (hosts.contains(QFileInfo(program).fileName().toLower()) || program.mid(2).contains(':')
        || QDir::cleanPath(program) != program)
        return {};
    return {QDir::toNativeSeparators(program), m.captured(3)};
}

UninstallCommand Uninstaller::commandFor(const InstalledApp &app, bool quiet)
{
    auto command = parse(app.command);
    if (!quiet) return command;
    // MSI 只使用已校验的产品代码。其他安装器仅采用发布者登记的静默命令，不猜测开关。
    if (!command.program.endsWith("\\msiexec.exe", Qt::CaseInsensitive))
        command = parse(app.quietCommand);
    if (command.program.endsWith("\\msiexec.exe", Qt::CaseInsensitive))
        command.arguments += " /qn";
    return command;
}

bool Uninstaller::sameRegistration(const InstalledApp &a, const InstalledApp &b)
{
    return a.key == b.key && a.user == b.user && a.view == b.view && a.command == b.command
        && a.quietCommand == b.quietCommand && a.location == b.location && a.name == b.name
        && a.version == b.version && a.publisher == b.publisher && a.windowsInstaller == b.windowsInstaller;
}

#ifdef Q_OS_WIN
namespace {
// 每个子键只打开一次。只请求读取权限，不创建键，也不让 QSettings 反复定位同一子键。
struct ReadKey {
    HKEY handle = nullptr;
    ReadKey() = default;
    ReadKey(const ReadKey &) = delete;
    ReadKey &operator=(const ReadKey &) = delete;
    ~ReadKey() { if (handle) RegCloseKey(handle); }

    QString value(const wchar_t *name) const
    {
        wchar_t buffer[512];
        DWORD type = 0, bytes = sizeof buffer;
        auto data = reinterpret_cast<BYTE *>(buffer);
        auto result = RegQueryValueExW(handle, name, nullptr, &type, data, &bytes);
        QByteArray extra;
        if (result == ERROR_MORE_DATA && bytes <= 65536) {
            extra.resize(bytes);
            data = reinterpret_cast<BYTE *>(extra.data());
            result = RegQueryValueExW(handle, name, nullptr, &type, data, &bytes);
        }
        if (result != ERROR_SUCCESS) return {};
        if (type == REG_DWORD && bytes == sizeof(DWORD)) {
            DWORD number;
            std::memcpy(&number, data, sizeof number);
            return QString::number(number);
        }
        if ((type != REG_SZ && type != REG_EXPAND_SZ) || bytes % sizeof(wchar_t)) return {};
        const auto text = reinterpret_cast<const wchar_t *>(data);
        int length = int(bytes / sizeof(wchar_t));
        while (length && !text[length-1]) --length;
        return QString::fromWCharArray(text, length);
    }

    QString expanded(const wchar_t *name) const
    {
        const auto raw = value(name).trimmed();
        return raw.contains('%') ? RegistryScanner::expandEnvironment(raw).trimmed() : raw;
    }
};
}
#endif

QVector<InstalledApp> Uninstaller::inventory(bool sandbox, bool includeProtected)
{
    QVector<InstalledApp> apps;
    if (sandbox) return apps;
#ifdef Q_OS_WIN
    QSet<QString> seen;
    for (bool user : {false, true}) {
        for (int view : {64, 32}) {
            const REGSAM flags = view == 64 ? KEY_WOW64_64KEY : KEY_WOW64_32KEY;
            ReadKey root;
            if (RegOpenKeyExW(user ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE,
                              L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0,
                              KEY_ENUMERATE_SUB_KEYS | flags, &root.handle) != ERROR_SUCCESS) continue;
            for (DWORD index = 0; ; ++index) {
                wchar_t name[256];
                DWORD length = 256;
                if (RegEnumKeyExW(root.handle, index, name, &length, nullptr, nullptr, nullptr, nullptr)
                    != ERROR_SUCCESS) break;
                ReadKey key;
                if (RegOpenKeyExW(root.handle, name, 0, KEY_QUERY_VALUE | flags, &key.handle)
                    != ERROR_SUCCESS) continue;
                InstalledApp app;
                app.name = key.value(L"DisplayName").trimmed();
                // 仅列表可提前跳过隐藏项。残留分析仍需读取这些项以保护共享目录。
                if (!includeProtected && (app.name.isEmpty() || key.value(L"SystemComponent").toInt()
                    || key.value(L"NoRemove").toInt() || !key.value(L"ParentKeyName").isEmpty()
                    || key.value(L"ReleaseType").contains("Update", Qt::CaseInsensitive))) continue;
                app.key = QString::fromWCharArray(name, length);
                app.user = user;
                app.view = view;
                app.command = key.expanded(L"UninstallString");
                app.quietCommand = key.expanded(L"QuietUninstallString");
                app.location = key.expanded(L"InstallLocation");
                if (app.location.size() > 1 && app.location.startsWith('"') && app.location.endsWith('"'))
                    app.location = app.location.mid(1, app.location.size()-2);
                if (!app.location.isEmpty()) app.location = QDir::cleanPath(app.location);
                app.windowsInstaller = key.value(L"WindowsInstaller").toInt()
                    || app.command.contains("msiexec", Qt::CaseInsensitive)
                    || app.quietCommand.contains("msiexec", Qt::CaseInsensitive);
                if (app.command.isEmpty() && app.windowsInstaller
                    && QUuid(app.key).toString().compare(app.key, Qt::CaseInsensitive) == 0)
                    app.command = "msiexec.exe /x " + app.key;
                if (app.command.isEmpty() && app.quietCommand.isEmpty() && app.location.isEmpty()) continue;
                if (!includeProtected) {
                    const auto id = QString::number(user) + '\n' + app.key.toLower() + '\n' + app.command + '\n' + app.location;
                    if (seen.contains(id)) continue;
                    seen.insert(id);
                    app.displayIcon = key.expanded(L"DisplayIcon");
                    app.installDate = key.value(L"InstallDate");
                }
                app.publisher = key.value(L"Publisher");
                app.version = key.value(L"DisplayVersion");
                app.bytes = key.value(L"EstimatedSize").toULongLong() * 1024;
                apps.append(app);
            }
        }
    }
    // 调用方只按注册信息匹配；列表由视图按用户选择的列排序一次。
#endif
    return apps;
}

Uninstaller::Session::~Session()
{
#ifdef Q_OS_WIN
    if (m_handle) CloseHandle(m_handle);
#endif
}

bool Uninstaller::Session::start(const InstalledApp &app, bool quiet)
{
#ifdef Q_OS_WIN
    if (m_handle || m_sandbox || m_cancelled) return false;
    const auto command = commandFor(app, quiet);
    if (!command.valid() || !FileSafety::plainPath(QDir::fromNativeSeparators(command.program))
        || !QFileInfo(command.program).isFile()) return false;
    // 逐项核对注册信息，防止把过期的扫描结果用于新版本。
    const auto current = inventory(false);
    if (std::none_of(current.begin(), current.end(), [&](const auto &x) {
        return sameRegistration(x, app);
    })) return false;
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    info.lpVerb = L"open";
    info.lpFile = reinterpret_cast<LPCWSTR>(command.program.utf16());
    info.lpParameters = reinterpret_cast<LPCWSTR>(command.arguments.utf16());
    info.nShow = SW_SHOWNORMAL;
    // 后台线程重新验证后才允许启动。页面关闭时丢弃尚未执行的请求。
    if (m_cancelled || !ShellExecuteExW(&info) || !info.hProcess) return false;
    m_handle = info.hProcess;
    return true;
#else
    return false;
#endif
}

bool Uninstaller::Session::finished(quint32 &exitCode)
{
#ifdef Q_OS_WIN
    if (!m_handle || WaitForSingleObject(m_handle, 0) == WAIT_TIMEOUT) return false;
    DWORD code = 1;
    GetExitCodeProcess(m_handle, &code);
    CloseHandle(m_handle);
    m_handle = nullptr;
    exitCode = code;
    return true;
#else
    return false;
#endif
}
