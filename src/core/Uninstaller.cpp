#include "core/Uninstaller.h"
#include "core/FileSafety.h"
#include "core/RegistryScanner.h"
#include <QDir>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <QSettings>
#include <algorithm>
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

QVector<InstalledApp> Uninstaller::inventory(bool sandbox, bool includeProtected)
{
    QVector<InstalledApp> apps;
    if (sandbox) return apps;
#ifdef Q_OS_WIN
    QSet<QString> seen;
    for (bool user : {false, true}) {
        for (int view : {64, 32}) {
            const QString root = (user ? QStringLiteral("HKEY_CURRENT_USER") : QStringLiteral("HKEY_LOCAL_MACHINE"))
                               + "\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
            QSettings registry(root, view == 64 ? QSettings::Registry64Format : QSettings::Registry32Format);
            registry.setFallbacksEnabled(false);
            for (const auto &key : registry.childGroups()) {
                registry.beginGroup(key);
                InstalledApp app;
                app.key = key;
                app.user = user;
                app.view = view;
                app.name = registry.value("DisplayName").toString().trimmed();
                app.publisher = registry.value("Publisher").toString();
                app.version = registry.value("DisplayVersion").toString();
                app.bytes = registry.value("EstimatedSize").toULongLong() * 1024;
                app.command = RegistryScanner::expandEnvironment(registry.value("UninstallString").toString()).trimmed();
                app.quietCommand = RegistryScanner::expandEnvironment(registry.value("QuietUninstallString").toString()).trimmed();
                app.location = RegistryScanner::expandEnvironment(registry.value("InstallLocation").toString()).trimmed();
                if (app.location.size() > 1 && app.location.startsWith('"') && app.location.endsWith('"'))
                    app.location = app.location.mid(1, app.location.size()-2);
                if (!app.location.isEmpty()) app.location = QDir::cleanPath(app.location);
                app.windowsInstaller = registry.value("WindowsInstaller").toInt()
                    || app.command.contains("msiexec", Qt::CaseInsensitive)
                    || app.quietCommand.contains("msiexec", Qt::CaseInsensitive);
                if (app.command.isEmpty() && app.windowsInstaller && QUuid(key).toString().compare(key, Qt::CaseInsensitive) == 0)
                    app.command = "msiexec.exe /x " + key;
                const bool hidden = registry.value("SystemComponent").toInt() || registry.value("NoRemove").toInt()
                                 || !registry.value("ParentKeyName").toString().isEmpty()
                                 || registry.value("ReleaseType").toString().contains("Update", Qt::CaseInsensitive);
                registry.endGroup();
                const auto id = QString::number(user) + '\n' + key.toLower() + '\n' + app.command + '\n' + app.location;
                // 隐藏组件不能显示为卸载目标，但必须参与共享路径判定。
                if ((includeProtected || (!hidden && !app.name.isEmpty()))
                    && (!app.command.isEmpty() || !app.quietCommand.isEmpty() || !app.location.isEmpty())
                    && (includeProtected || !seen.contains(id))) {
                    seen.insert(id);
                    apps.append(app);
                }
            }
        }
    }
    std::sort(apps.begin(), apps.end(), [](const auto &a, const auto &b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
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
    if (m_handle || m_sandbox) return false;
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
    if (!ShellExecuteExW(&info) || !info.hProcess) return false;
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
