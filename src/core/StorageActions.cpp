// SPDX-License-Identifier: GPL-3.0-only
#include "core/StorageActions.h"
#include "core/RegistryCleaner.h"
#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#ifdef Q_OS_WIN
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#endif

namespace {
using StorageActions::Action;
#ifdef Q_OS_WIN
QString failed(DWORD code)
{
    if (code==ERROR_CANCELLED) return QCoreApplication::translate("CloudClean","已取消授权，未执行操作。");
    return QCoreApplication::translate("CloudClean","Windows 未能完成操作，错误码 %1。").arg(code);
}

// 只处理当前用户的两类记录值，不删除键、不操作文件或固定项目。备份沿用现有还原流程。
QString clearHistory(bool run,const QString &backup)
{
#ifdef CLOUDCLEAN_TESTS
    // 测试二进制不编译真实的历史记录路径，测试键在用例结束时删除。
    const QString sub=QStringLiteral("Software\\CloudCleanHistoryTest_%1\\").arg(QCoreApplication::applicationPid())
#else
    const QString sub=QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\")
#endif
        +(run ? "RunMRU" : "WordWheelQuery");
    HKEY key=nullptr;
    auto rc=RegOpenKeyExW(HKEY_CURRENT_USER,reinterpret_cast<LPCWSTR>(sub.utf16()),0,KEY_QUERY_VALUE|KEY_WOW64_64KEY,&key);
    const auto empty=QCoreApplication::translate("CloudClean","没有找到可清理的记录。");
    if (rc==ERROR_FILE_NOT_FOUND) return empty;
    if (rc!=ERROR_SUCCESS) return failed(rc);
    const QRegularExpression allowed(run ? "^(?:[a-z]|MRUList)$" : "^(?:[0-9]+|MRUListEx)$");
    RegistryScanResult scan;
    QSet<QString> ids;
    for (DWORD i=0;;++i) {
        wchar_t value[256];
        DWORD length=256,type=0;
        rc=RegEnumValueW(key,i,value,&length,nullptr,&type,nullptr,nullptr);
        if (rc!=ERROR_SUCCESS) break;
        const auto name=QString::fromWCharArray(value,int(length));
        if (!allowed.match(name).hasMatch() || type!=(run ? REG_SZ : REG_BINARY)) continue;
        RegistryEntry entry;
        entry.categoryId=QCoreApplication::translate("CloudClean","隐私痕迹");
        entry.subKey=sub;
        entry.name=entry.valueName=entry.id=name;
        entry.snapshot=RegistryCleaner::capture(entry);
        scan.entries.append(entry);
        ids.insert(name);
    }
    RegCloseKey(key);
    if (rc!=ERROR_NO_MORE_ITEMS) return failed(rc);
    if (scan.entries.isEmpty()) return empty;
    const auto report=RegistryCleaner::clean(scan,ids,backup);
    return QCoreApplication::translate("CloudClean","已移除 %1 个值，跳过或失败 %2 个。备份目录：%3")
        .arg(report.removed).arg(report.failed).arg(QDir::toNativeSeparators(report.backupDir));
}
#endif
}

QString StorageActions::execute(Action action,const AppConfig &config)
{
    if (config.sandbox || config.env.sandbox)
        return QCoreApplication::translate("CloudClean","沙盒已阻止真实系统操作。");
#ifdef Q_OS_WIN
    if (action==Action::RunHistory || action==Action::SearchHistory)
        return clearHistory(action==Action::RunHistory,config.backupRoot);
    wchar_t system[MAX_PATH];
    const auto length=GetSystemDirectoryW(system,MAX_PATH);
    if (!length || length>=MAX_PATH) return failed(GetLastError());
    const QString working=QString::fromWCharArray(system);
    QString program,arguments;
    bool elevate=false;
    switch (action) {
    case Action::Disk: program=working+"\\cleanmgr.exe"; break;
    case Action::Storage: program="ms-settings:storagesense"; break;
    case Action::Components:
        program=working+"\\Dism.exe";
        arguments="/Online /Cleanup-Image /StartComponentCleanup /NoRestart";
        elevate=true;
        break;
    case Action::SleepOff:
    case Action::SleepOn:
        program=working+"\\powercfg.exe";
        arguments=action==Action::SleepOff ? "/hibernate off" : "/hibernate on";
        elevate=true;
        break;
    case Action::Protection: program=working+"\\SystemPropertiesProtection.exe"; break;
    case Action::Recycle: program="shell:RecycleBinFolder"; break;
    default: return failed(ERROR_INVALID_PARAMETER);
    }
    const auto init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    SHELLEXECUTEINFOW info{};
    info.cbSize=sizeof(info);
    info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI;
    info.lpFile=reinterpret_cast<LPCWSTR>(program.utf16());
    info.lpDirectory=reinterpret_cast<LPCWSTR>(working.utf16());
    info.lpVerb=elevate ? L"runas" : L"open";
    info.lpParameters=arguments.isEmpty() ? nullptr : reinterpret_cast<LPCWSTR>(arguments.utf16());
    info.nShow=elevate ? SW_HIDE : SW_SHOWNORMAL;
    const bool launched=ShellExecuteExW(&info);
    DWORD code=launched ? ERROR_SUCCESS : GetLastError();
    // 系统交互窗口由用户自行决定，不能把启动成功当成清理成功。
    if (launched && elevate) {
        if (!info.hProcess) code=ERROR_INVALID_HANDLE;
        else if (WaitForSingleObject(info.hProcess,INFINITE)!=WAIT_OBJECT_0
                 || !GetExitCodeProcess(info.hProcess,&code)) code=GetLastError();
    }
    if (info.hProcess) CloseHandle(info.hProcess);
    if (SUCCEEDED(init)) CoUninitialize();
    if (code==ERROR_SUCCESS_REBOOT_REQUIRED) return QCoreApplication::translate("CloudClean","操作完成，请自行安排重启。");
    if (code) return failed(code);
    return elevate ? QCoreApplication::translate("CloudClean","系统操作已完成。") : QString();
#else
    Q_UNUSED(action)
    return QStringLiteral("Windows");
#endif
}
