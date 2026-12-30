// SPDX-License-Identifier: GPL-3.0-only
#include "core/ShortcutResidue.h"
#include "core/CleanEngine.h"
#include "core/RegistryScanner.h"
#include "core/FileSafety.h"
#include <QDir>
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace {
// 使用系统已知文件夹，兼容桌面重定向。仅递归开始菜单，桌面只看第一层。
QStringList roots(bool desktop)
{
    QStringList paths;
    for (const auto id : {desktop ? FOLDERID_Desktop : FOLDERID_Programs,
                          desktop ? FOLDERID_PublicDesktop : FOLDERID_CommonPrograms}) {
        PWSTR raw = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &raw))) {
            const auto path = QDir::fromNativeSeparators(QString::fromWCharArray(raw));
            if (!path.startsWith("//") && !QDir(path).isRoot() && FileSafety::plainPath(path))
                paths << path;
        }
        CoTaskMemFree(raw);
    }
    return paths;
}

// 不调用 Resolve、不启动程序、不搜索丢失的目标。允许读取已卸载程序的断链。
QString target(const QString &path, QString *icon = nullptr)
{
    if (!path.endsWith(".lnk",Qt::CaseInsensitive) || !FileSafety::plainPath(path)) return {};
    const HRESULT init = CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) return {};
    QString result;
    IShellLinkW *link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)))) {
        IPersistFile *file = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
            const auto native = QDir::toNativeSeparators(path).toStdWString();
            wchar_t buf[32768] = {};
            if (SUCCEEDED(file->Load(native.c_str(),STGM_READ))
                && link->GetPath(buf,32768,nullptr,SLGP_RAWPATH) == S_OK) {
                const auto raw=QString::fromWCharArray(buf);
                const auto exe=QDir::fromNativeSeparators(icon ? RegistryScanner::expandEnvironment(raw) : raw);
                if (exe.mid(1,2) == ":/" && exe.endsWith(".exe",Qt::CaseInsensitive)
                    && QDir::cleanPath(exe) == exe) result = exe;
                int index=0;
                if (icon && !result.isEmpty() && link->GetIconLocation(buf,32768,&index)==S_OK && buf[0])
                    *icon=RegistryScanner::expandEnvironment(QString::fromWCharArray(buf))+","+QString::number(index);
            }
            file->Release();
        }
        link->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return result;
}
}

// 列表补全只在后台读一次开始菜单。与残留扫描分开，既不枚举桌面也不生成删除快照。
QVector<ShortcutResidue::Link> ShortcutResidue::startMenu()
{
    QVector<Link> result;
    auto pending=roots(false);
    int budget=2048;
    const HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    while (!pending.isEmpty() && budget>0) {
        const auto dir=pending.takeLast();
        const auto drive=QDir::toNativeSeparators(dir.left(3));
        if (GetDriveTypeW(reinterpret_cast<LPCWSTR>(drive.utf16()))!=DRIVE_FIXED
            || !FileSafety::plainPath(dir)) continue;
        // Qt 的 NoSymLinks 也会过滤普通 .lnk。直接枚举属性，不跟随快捷方式和目录联接。
        WIN32_FIND_DATAW data{};
        const auto pattern=QDir::toNativeSeparators(dir+"/*").toStdWString();
        HANDLE search=FindFirstFileW(pattern.c_str(),&data);
        if (search==INVALID_HANDLE_VALUE) continue;
        do {
            if (--budget<0) break;
            if (data.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE)) continue;
            const auto name=QString::fromWCharArray(data.cFileName);
            if (name=="." || name=="..") continue;
            const auto path=dir+"/"+name;
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) pending.append(path);
            else if (name.endsWith(".lnk",Qt::CaseInsensitive)) {
                QString icon;
                const auto exe=target(path,&icon);
                if (!exe.isEmpty()) result.append({name.chopped(4),exe,icon});
            }
        } while (FindNextFileW(search,&data));
        FindClose(search);
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return result;
}

QVector<AppFolder> ShortcutResidue::find(const QString &install)
{
    QVector<AppFolder> items;
    if (install.isEmpty()) return items;
    QSet<QString> seen;
    for (bool desktop : {true,false}) {
        auto pending = roots(desktop);
        while (!pending.isEmpty()) {
            const auto dir = pending.takeLast();
            if (!FileSafety::plainPath(dir)) continue;
            for (const auto &info : QDir(dir).entryInfoList(QDir::Dirs|QDir::Files|QDir::System|QDir::NoDotAndDotDot,QDir::Unsorted)) {
                const auto path = info.absoluteFilePath();
                if (path.endsWith(".lnk",Qt::CaseInsensitive)) {
                    const auto exe = target(path);
                    JunkFile snapshot;
                    if (!exe.isEmpty() && CleanEngine::isPathInside(exe,install)
                        && !seen.contains(path) && FileSafety::snapshot(info,0,snapshot,true)) {
                        AppFolder item;
                        item.path = path;
                        item.shortcutTarget = exe;
                        item.files << snapshot;
                        items << item;
                        seen.insert(path);
                    }
                } else if (!desktop && info.isDir() && !info.isSymLink() && !info.isJunction())
                    pending << path;
            }
        }
    }
    return items;
}

bool ShortcutResidue::unchanged(const AppFolder &item, const QString &install)
{
    if (install.isEmpty() || item.files.size() != 1 || item.files.first().path != item.path
        || !CleanEngine::isPathInside(item.shortcutTarget,install)) return false;
    for (bool desktop : {true,false}) for (const auto &root : roots(desktop)) {
        if ((desktop ? CleanEngine::samePath(QFileInfo(item.path).absolutePath(),root)
                     : CleanEngine::isPathInside(item.path,root)) && target(item.path) == item.shortcutTarget)
            return true;
    }
    return false;
}
