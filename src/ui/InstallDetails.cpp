// SPDX-License-Identifier: GPL-3.0-only
#include "ui/InstallDetails.h"
#include "core/FileSafety.h"
#include <QDir>
#include <QDirIterator>
#include <QRegularExpression>
#include <QUuid>
#include <windows.h>
#include <msi.h>

namespace {
// 只读本地固定磁盘，禁止远程、相对、设备路径和重解析点。
bool local(const QString &path)
{
    if (path.size()<=3 || path.mid(1,2)!=":/" || path.contains(QChar::Null)
        || path.contains('%') || path.contains('"') || path.contains('?') || path.contains('*')) return false;
    const auto drive=QDir::toNativeSeparators(path.left(3));
    return GetDriveTypeW(reinterpret_cast<LPCWSTR>(drive.utf16()))==DRIVE_FIXED && FileSafety::plainPath(path);
}

QString identity(QString name)
{
    static const QRegularExpression suffix(
        R"((?:\s+[\[(]?(?:v?\d+(?:\.\d+)+|x86|x64|amd64|(?:32|64)[- ]?(?:bit|位))[\])]?)+$)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression spaces(R"([\s_.-]+)");
    return name.trimmed().remove(suffix).remove(spaces).toCaseFolded();
}

bool launcher(const QString &path)
{
    static const QRegularExpression reject(
        R"(^(?:unins|uninst|setup|install|update|maintenancetool|repair|remove|crash|helper|msiexec|cmd\.|rundll32|powershell|explorer\.))",
        QRegularExpression::CaseInsensitiveOption);
    return path.endsWith(".exe",Qt::CaseInsensitive) && !reject.match(QFileInfo(path).fileName()).hasMatch();
}

bool under(const QString &path,const QString &folder)
{
    return !folder.isEmpty() && path.startsWith(folder+"/",Qt::CaseInsensitive);
}

// 不从共享系统目录或卸载缓存推断安装位置。
bool dedicated(const QString &folder)
{
    const QString windows=QDir::fromNativeSeparators(qEnvironmentVariable("SystemRoot"));
    if (under(folder,windows) || folder.compare(windows,Qt::CaseInsensitive)==0
        || folder.contains("/Package Cache",Qt::CaseInsensitive)
        || folder.contains("/Installer/",Qt::CaseInsensitive)) return false;
    for (const auto *var:{"ProgramFiles","ProgramFiles(x86)","ProgramData","LOCALAPPDATA","APPDATA","USERPROFILE","TEMP"})
        if (folder.compare(QDir::fromNativeSeparators(qEnvironmentVariable(var)),Qt::CaseInsensitive)==0) return false;
    return folder.count('/')>=2;
}

QString mainProgram(const QString &folder,const QString &id)
{
    if (folder.isEmpty() || !dedicated(folder)) return {};
    QString candidate;
    int count=0;
    // 仅检查产品目录及常用 bin 子目录，避免递归遍历整个安装树。
    for (const auto &dir:{folder,folder+"/bin"}) {
        if (!InstallDetails::canOpen(dir)) continue;
        QDirIterator files(dir,{"*.exe"},QDir::Files|QDir::NoSymLinks);
        int budget=128;
        while (files.hasNext() && --budget>=0) {
            const auto file=files.next();
            if (!launcher(file)) continue;
            const auto stem=identity(files.fileInfo().completeBaseName());
            if (stem==id || (stem.size()>=4 && id.startsWith(stem))) return file;
            candidate=file;
            ++count;
        }
        if (budget<0) return {};
    }
    return count==1 && identity(QFileInfo(folder).fileName())==id ? candidate : QString();
}
}

bool InstallDetails::canOpen(const QString &path)
{
    return local(path) && QFileInfo(path).isDir();
}

QDate InstallDetails::date(const QString &raw)
{
    // 不猜测地区相关的月/日顺序，也不用文件修改时间冒充安装时间。
    auto value=raw.trimmed();
    if (value.size()==8) return QDate::fromString(value,"yyyyMMdd");
    return QDate::fromString(value.replace('/','-'),"yyyy-MM-dd");
}

InstallDetails InstallDetails::resolve(const InstalledApp &app,const QVector<ShortcutResidue::Link> &links)
{
    InstallDetails info;
    info.installed=date(app.installDate);
    if (!app.displayIcon.isEmpty()) info.icons << app.displayIcon;
    const QUuid product(app.key);
    if (app.windowsInstaller && !product.isNull() && product.toString().compare(app.key,Qt::CaseInsensitive)==0) {
        info.icons << "msi:"+app.key;
        // MSI 产品还可能只在安装器元数据中提供安装目录。
        if (!canOpen(app.location)) {
            wchar_t path[1024];
            DWORD size=1024;
            if (MsiGetProductInfoW(reinterpret_cast<LPCWSTR>(app.key.utf16()),INSTALLPROPERTY_INSTALLLOCATION,
                                   path,&size)==ERROR_SUCCESS && size) {
                const auto dir=QDir::cleanPath(QString::fromWCharArray(path,size));
                if (canOpen(dir)) info.folder=dir;
            }
        }
        if (!info.installed.isValid()) {
            wchar_t buf[32];
            DWORD size=32;
            if (MsiGetProductInfoW(reinterpret_cast<LPCWSTR>(app.key.utf16()),INSTALLPROPERTY_INSTALLDATE,
                                   buf,&size)==ERROR_SUCCESS)
                info.installed=date(QString::fromWCharArray(buf,size));
        }
    }
    const auto id=identity(app.name);
    const auto exe=QDir::fromNativeSeparators(Uninstaller::commandFor(app,false).program);
    if (canOpen(app.location)) info.folder=app.location;
    const auto registered=info.folder;
    // 精确匹配快捷方式名称或目标文件名。已知目录时要求目标位于其中，避免同名误配。
    QString matched, linkIcon;
    for (const auto &link:links) {
        if ((!registered.isEmpty() && !under(link.target,registered)) || !launcher(link.target)) continue;
        if (identity(link.name)!=id && identity(QFileInfo(link.target).completeBaseName())!=id) continue;
        if (!local(link.target) || !QFileInfo(link.target).isFile()) continue;
        if (!matched.isEmpty() && matched.compare(link.target,Qt::CaseInsensitive)!=0) {
            matched.clear();
            linkIcon.clear();
            break;
        }
        matched=link.target;
        linkIcon=link.icon;
    }
    if (info.folder.isEmpty()) {
        for (const auto &candidate:{matched,app.windowsInstaller ? QString() : exe}) {
            if (candidate.isEmpty() || !local(candidate) || !QFileInfo(candidate).isFile()) continue;
            const auto parent=QFileInfo(candidate).absolutePath();
            if (dedicated(parent) && canOpen(parent)) {
                info.folder=parent;
                info.inferred=true;
                break;
            }
        }
    }
    if (!linkIcon.isEmpty()) info.icons << linkIcon;
    if (!matched.isEmpty()) info.icons << matched;
    const auto program=mainProgram(info.folder,id);
    if (!program.isEmpty()) info.icons << program;
    if (!app.windowsInstaller) {
        const auto fallback=exe.isEmpty() ? Uninstaller::commandFor(app,true).program : exe;
        if (!fallback.isEmpty()) info.icons << fallback;
    }
    info.icons.removeDuplicates();
    return info;
}

QVector<InstallDetails> InstallDetails::collect(const QVector<InstalledApp> &apps)
{
    const auto links=ShortcutResidue::startMenu();
    QVector<InstallDetails> result;
    result.reserve(apps.size());
    for (const auto &app:apps) result.append(resolve(app,links));
    return result;
}
