// SPDX-License-Identifier: GPL-3.0-only
#include "core/StorageActions.h"
#include "core/RegistryCleaner.h"
#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#ifdef Q_OS_WIN
#include <windows.h>
#include "core/StorageSpace.h"
#include <QCryptographicHash>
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
QString history(bool run,const QString &backup,StorageSpace::Reading *reading,const QString &expected={})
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
    if (rc==ERROR_FILE_NOT_FOUND) {
        if (reading) reading->used=reading->estimate=reading->count=0;
        return empty;
    }
    if (rc!=ERROR_SUCCESS) return failed(rc);
    const QRegularExpression allowed(run ? "^(?:[a-z]|MRUList)$" : "^(?:[0-9]+|MRUListEx)$");
    RegistryScanResult scan;
    QCryptographicHash digest(QCryptographicHash::Sha256);
    qint64 bytes=0;
    QSet<QString> ids;
    for (DWORD i=0;;++i) {
        wchar_t value[256];
        DWORD length=256,type=0,size=0;
        rc=RegEnumValueW(key,i,value,&length,nullptr,&type,nullptr,&size);
        if (rc!=ERROR_SUCCESS) break;
        const auto name=QString::fromWCharArray(value,int(length));
        if (!allowed.match(name).hasMatch() || type!=(run ? REG_SZ : REG_BINARY)) continue;
        RegistryEntry entry;
        entry.categoryId=QCoreApplication::translate("CloudClean","隐私痕迹");
        entry.subKey=sub;
        entry.name=entry.valueName=entry.id=name;
        entry.snapshot=RegistryCleaner::capture(entry);
        if (entry.snapshot.isEmpty()) {rc=ERROR_INVALID_DATA;break;}
        digest.addData(entry.snapshot);
        bytes+=size;
        scan.entries.append(entry);
        ids.insert(name);
    }
    RegCloseKey(key);
    if (rc!=ERROR_NO_MORE_ITEMS) return failed(rc);
    const auto identity=QString::fromLatin1(digest.result().toHex());
    if (reading) {
        reading->used=bytes;
        reading->estimate=0;
        reading->count=scan.entries.size();
        reading->identity=identity;
        reading->available=!scan.entries.isEmpty();
        return QCoreApplication::translate("CloudClean","仅统计记录数据，注册表文件通常不会缩小。");
    }
    if (!expected.isEmpty() && identity!=expected) return QCoreApplication::translate("CloudClean","内容已变化，请刷新后重新确认。");
    if (scan.entries.isEmpty()) return empty;
    if (backup.isEmpty()) return failed(ERROR_INVALID_PARAMETER);
    const auto report=RegistryCleaner::clean(scan,ids,backup);
    return QCoreApplication::translate("CloudClean","已移除 %1 个值，跳过或失败 %2 个。备份目录：%3")
        .arg(report.removed).arg(report.failed).arg(QDir::toNativeSeparators(report.backupDir));
}
#endif
}

StorageSpace::Reading StorageActions::historyInfo(Action action,const AppConfig &config)
{
    StorageSpace::Reading r;
#ifdef Q_OS_WIN
    if (!config.sandbox && !config.env.sandbox && (action==Action::RunHistory || action==Action::SearchHistory))
        r.detail=history(action==Action::RunHistory,{},&r);
#endif
    return r;
}

QString StorageActions::execute(Action action,const AppConfig &config,const QString &identity)
{
    if (config.sandbox || config.env.sandbox)
        return QCoreApplication::translate("CloudClean","沙盒已阻止真实系统操作。");
#ifdef Q_OS_WIN
    if (action==Action::RunHistory || action==Action::SearchHistory)
        return history(action==Action::RunHistory,config.backupRoot,nullptr,identity);
#endif
    return QCoreApplication::translate("CloudClean","请先在系统空间管理中分析并核对项目。");
}
