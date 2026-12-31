// SPDX-License-Identifier: GPL-3.0-only
#include "core/StorageSpace.h"
#include "core/VolumeCleanup.h"
#include "core/WmiClient.h"
#include "core/Format.h"
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>
#include <cstring>
#ifdef Q_OS_WIN
#include <windows.h>
#include <powrprof.h>
#include <shellapi.h>
#include <objbase.h>
#endif

namespace StorageSpace {
namespace {
QString unsupported() {return QCoreApplication::translate("CloudClean","系统不支持或无法读取");}
QString changed() {return QCoreApplication::translate("CloudClean","内容已变化，请刷新后重新确认。");}
QString failure(quint32 code)
{
    return QCoreApplication::translate("CloudClean","系统操作失败，错误码 0x%1。").arg(code,8,16,QLatin1Char('0'));
}
bool sandbox(const AppConfig &config) {return config.sandbox || config.env.sandbox;}

#ifdef Q_OS_WIN
struct ShellApartment {
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ~ShellApartment() {if (SUCCEEDED(init)) CoUninitialize();}
};
// 磁盘范围只能来自系统 API，禁止把配置或用户选择的路径传给系统工具。
QString systemRoot()
{
    const auto path=QDir::toNativeSeparators(CleanEnvironment::system().root);
    return path.size()==3 && path[0].isLetter() && path.mid(1)==":\\" ? path : QString();
}

quint32 systemTool(const QString &exe,const QStringList &args,QString *output=nullptr)
{
    wchar_t path[MAX_PATH];
    const auto n=GetSystemDirectoryW(path,MAX_PATH);
    if (!n || n>=MAX_PATH) return ERROR_PATH_NOT_FOUND;
    const auto base=QString::fromWCharArray(path);
    QProcess process;
    process.setWorkingDirectory(base);
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *p){p->flags|=CREATE_NO_WINDOW;});
    process.start(base+"\\"+exe,args);
    if (!process.waitForStarted()) return ERROR_FILE_NOT_FOUND;
    // 维护过程不得因界面关闭或超时被强杀。
    if (!process.waitForFinished(-1) || process.exitStatus()!=QProcess::NormalExit) return ERROR_GEN_FAILURE;
    if (output) *output=QString::fromLocal8Bit(process.readAllStandardOutput());
    return quint32(process.exitCode());
}

Reading sleepFile(const QString &root)
{
    Reading r;
    SYSTEM_POWER_CAPABILITIES caps{};
    if (!GetPwrCapabilities(&caps)) {r.detail=unsupported();return r;}
    WIN32_FILE_ATTRIBUTE_DATA info{};
    const auto path=(root+"hiberfil.sys").toStdWString();
    if (GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&info)) {
        r.used=r.estimate=qint64((quint64(info.nFileSizeHigh)<<32)|info.nFileSizeLow);
        r.available=r.used>0;
        r.detail=QCoreApplication::translate("CloudClean","休眠文件已分配，可能仅供快速启动使用。");
    } else if (GetLastError()==ERROR_FILE_NOT_FOUND && !caps.HiberFilePresent) {
        r.used=r.estimate=0;
        r.available=caps.SystemS4;
        r.detail=r.available ? QCoreApplication::translate("CloudClean","休眠已关闭") : QCoreApplication::translate("CloudClean","此设备不支持休眠");
    } else r.detail=unsupported();
    return r;
}

Reading recycle(const QString &root)
{
    ShellApartment com;
    Reading r;
    SHQUERYRBINFO info{};
    info.cbSize=sizeof(info);
    const auto hr=SHQueryRecycleBinW(root.toStdWString().c_str(),&info);
    if (FAILED(hr) || info.i64NumItems<0 || info.i64Size<0) {r.detail=failure(hr);return r;}
    r.used=r.estimate=info.i64Size;
    r.count=info.i64NumItems;
    r.available=r.count>0;
    r.detail=QCoreApplication::translate("CloudClean","当前用户 · %1 盘 · %2 项").arg(root.left(2)).arg(r.count);
    return r;
}

Reading restore(const QString &root)
{
    Reading r;
    // VSS 差异区可能与其他备份共享。只显示系统卷对应的已用空间，绝不删除影子副本。
    WmiClient vss;
    QString error;
    wchar_t guid[128]{};
    if (GetVolumeNameForVolumeMountPointW(root.toStdWString().c_str(),guid,128)) {
        const auto id=QString::fromWCharArray(guid).section('{',1).section('}',0,0);
        const auto areas=vss.query("SELECT Volume, UsedSpace FROM Win32_ShadowStorage",&error);
        if (!id.isEmpty() && error.isEmpty()) {
            if (areas.isEmpty()) r.used=0;
            for (const auto &row:areas) {
                if (!row.value("Volume").toString().contains(id,Qt::CaseInsensitive)) continue;
                bool ok=false;
                const auto used=row.value("UsedSpace").toLongLong(&ok);
                if (ok && used>=0) r.used=used;
            }
        }
    }
    error.clear();
    WmiClient sr;
    if (!sr.connect(&error,true)) {r.detail=unsupported();return r;}
    const auto rows=sr.query("SELECT SequenceNumber, CreationTime FROM SystemRestore",&error);
    if (!error.isEmpty()) {r.detail=unsupported();return r;}
    QMap<QString,quint32> points;
    QSet<quint32> ids;
    for (const auto &row:rows) {
        const auto seq=row.value("SequenceNumber").toUInt();
        const auto time=row.value("CreationTime").toString();
        if (!seq || time.size()<14 || ids.contains(seq) || points.contains(time)) {r.detail=unsupported();return r;}
        ids.insert(seq);
        points.insert(time,seq);
    }
    r.count=points.size();
    r.pointIds=points.values();
    if (points.size()<2) {
        r.estimate=0;
        r.detail=QCoreApplication::translate("CloudClean","系统卷共享快照空间 · %1 个还原点，保留最新一个").arg(r.count);
        return r;
    }
    r.oldest=points.first();
    r.identity=points.firstKey();
    r.available=true;
    r.detail=QCoreApplication::translate("CloudClean","共 %1 个，仅删除最早的 #%2。系统卷快照共享空间，无法拆分单点大小。").arg(r.count).arg(r.oldest);
    // 共享区只作为系统卷的理论上限，不能视为这个还原点的大小。
    if (r.used>0) {
        r.estimate=r.used;
        r.upperBound=true;
        r.detail+=" "+QCoreApplication::translate("CloudClean","上限为系统卷共享区总占用，可能不释放空间。");
    }
    return r;
}

DWORD removeOne(quint32 id)
{
    HMODULE mod=LoadLibraryExW(L"srclient.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!mod) return GetLastError();
    using Remove=DWORD (WINAPI *)(DWORD);
    auto address=GetProcAddress(mod,"SRRemoveRestorePoint");
    Remove fn=nullptr;
    static_assert(sizeof(fn)==sizeof(address));
    std::memcpy(&fn,&address,sizeof(fn));
    const DWORD rc=fn ? fn(id) : ERROR_NOT_SUPPORTED;
    FreeLibrary(mod);
    return rc;
}
#endif
}

bool elevated()
{
#ifdef Q_OS_WIN
    HANDLE token=nullptr;
    if (!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)) return false;
    TOKEN_ELEVATION value{};
    DWORD size=0;
    const bool admin=GetTokenInformation(token,TokenElevation,&value,sizeof(value),&size) && value.TokenIsElevated;
    CloseHandle(token);
    return admin;
#else
    return false;
#endif
}

bool privileged(Action action)
{
    return action!=Action::Recycle && action!=Action::RunHistory && action!=Action::SearchHistory;
}

// DISM /English 固定字段名，容忍不同系统小数点格式。硬链接与共享系统文件不能重复统计。
Reading parseComponents(const QString &output)
{
    const auto size=[&](const QString &key)->qint64 {
        auto m=QRegularExpression(QRegularExpression::escape(key)+R"(\s*:\s*(\d+(?:[.,]\d+)?)\s*(bytes|[KMGT]?B)\b)",
            QRegularExpression::CaseInsensitiveOption).match(output);
        if (!m.hasMatch()) return -1;
        const auto unit=m.captured(2).toUpper();
        double bytes=m.captured(1).replace(',','.').toDouble();
        for (int i=QStringList{"B","KB","MB","GB","TB"}.indexOf(unit);i>0;--i) bytes*=1024;
        return bytes<9.e18 ? qRound64(bytes) : -1;
    };
    Reading r;
    r.used=size("Actual Size of Component Store");
    auto count=QRegularExpression(R"(Number of Reclaimable Packages\s*:\s*(\d+))").match(output);
    const auto backup=size("Backups and Disabled Features"),cache=size("Cache and Temporary Data");
    if (count.hasMatch()) r.count=count.captured(1).toLongLong();
    if (r.count==0) r.estimate=0;
    else if (r.used>=0 && backup>=0 && cache>=0 && backup<=r.used && cache<=r.used-backup) {
        r.estimate=backup+cache;
        r.upperBound=true;
    }
    r.available=r.used>=0 && r.count>0;
    r.detail=r.count<0 ? unsupported() :
        QCoreApplication::translate("CloudClean","%1 个可回收包。上限含禁用功能及缓存，可能与更新清理重叠。").arg(r.count);
    return r;
}

// DISM 可能成功返回，但包数和实际大小均未减少。保留原读数，不把维护成功等同于释放空间。
Outcome compareComponents(const Reading &before,const Reading &after)
{
    Outcome out;
    out.after=after;
    if (before.used<0 || after.used<0 || before.count<0 || after.count<0) {
        out.message=QCoreApplication::translate("CloudClean","无法核实组件清理结果，请稍后重新分析。");
        return out;
    }
    if (after.used<before.used) {
        out.ok=true;
        out.message=QCoreApplication::translate("CloudClean","组件存储复测减少约 %1，剩余 %2 个候选包。")
            .arg(Format::bytes(before.used-after.used)).arg(after.count);
    } else if (after.count<before.count) {
        out.ok=true;
        out.message=QCoreApplication::translate("CloudClean","可回收组件包从 %1 个减至 %2 个，未测到占用下降。")
            .arg(before.count).arg(after.count);
    } else {
        out.message=QCoreApplication::translate("CloudClean","DISM 已完成，本次未测到空间释放。仍有 %1 个候选包，建议系统更新或重启后再分析。").arg(after.count);
        out.noMeasuredChange=true;
        out.after.detail=out.message;
        out.after.estimate=-1;
        out.after.upperBound=false;
        out.after.available=false;
    }
    return out;
}

Reading inspect(Action action,const AppConfig &config)
{
    Reading r;
    if (sandbox(config)) {r.detail=QCoreApplication::translate("CloudClean","沙盒中仅供预览");return r;}
    if (action==Action::RunHistory || action==Action::SearchHistory)
        return StorageActions::historyInfo(action,config);
#ifdef Q_OS_WIN
    const auto root=systemRoot();
    if (root.isEmpty()) {r.detail=unsupported();return r;}
    if (action==Action::Recycle) return recycle(root);
    if (action==Action::SleepOff || action==Action::SleepOn) return sleepFile(root);
    if (!elevated()) {r.detail=QCoreApplication::translate("CloudClean","需要管理员分析");return r;}
    if (action==Action::Protection) return restore(root);
    if (action==Action::Components) {
        QString output;
        const auto code=systemTool("Dism.exe",{"/Online","/English","/Cleanup-Image","/AnalyzeComponentStore"},&output);
        if (!code) return parseComponents(output);
        r.detail=failure(code);
        return r;
    }
    const auto item=VolumeCleanup::query(action);
    if (item.error) r.detail=failure(item.error);
    else {
        r.used=r.estimate=item.bytes;
        r.available=item.bytes>0;
        r.detail=QCoreApplication::translate("CloudClean","仅统计 Windows 认定可清理的文件。");
    }
#endif
    return r;
}

Outcome perform(Action action,const AppConfig &config,const Reading &expected)
{
    Outcome out;
    out.message=changed();
    if (sandbox(config) || !expected.available || (privileged(action) && !elevated())) return out;
    if (action==Action::RunHistory || action==Action::SearchHistory) {
        if (expected.identity.isEmpty()) return out;
        out.message=StorageActions::execute(action,config,expected.identity);
        out.after=inspect(action,config);
        out.ok=out.after.count==0 && expected.count>0;
        return out;
    }
#ifdef Q_OS_WIN
    const auto root=systemRoot();
    if (root.isEmpty()) return out;
    DWORD rc=0;
    switch (action) {
    case Action::Disk:
    case Action::Delivery:
    case Action::Storage: {
        const auto result=VolumeCleanup::purge(action,expected.estimate);
        if (result.changed || expected.estimate<=0 || (!result.error && result.bytes!=expected.estimate)) return out;
        rc=result.error;
        break;
    }
    case Action::Components:
        if (expected.count<=0) return out;
        rc=systemTool("Dism.exe",{"/Online","/Cleanup-Image","/StartComponentCleanup","/NoRestart"});
        break;
    case Action::SleepOn:
    case Action::SleepOff: {
        const auto now=sleepFile(root);
        if (!now.available || (now.used>0)!=(action==Action::SleepOff) || now.used!=expected.used) return out;
        rc=systemTool("powercfg.exe",{"/hibernate",action==Action::SleepOn ? "on" : "off"});
        break;
    }
    case Action::Protection: {
        const auto now=restore(root);
        if (!now.available || !now.oldest || now.oldest!=expected.oldest || now.identity!=expected.identity
            || now.pointIds!=expected.pointIds || now.count!=expected.count || now.count<2) return out;
        rc=removeOne(now.oldest);
        break;
    }
    case Action::Recycle: {
        ShellApartment com;
        const auto now=recycle(root);
        if (!now.available || now.count!=expected.count || now.used!=expected.used) return out;
        const auto hr=SHEmptyRecycleBinW(nullptr,root.toStdWString().c_str(),
            SHERB_NOCONFIRMATION|SHERB_NOPROGRESSUI|SHERB_NOSOUND);
        if (hr!=S_OK) rc=quint32(hr);
        break;
    }
    default:return out;
    }
    if (rc==ERROR_SUCCESS_REBOOT_REQUIRED) {
        out.message=QCoreApplication::translate("CloudClean","操作完成，请自行安排重启。");
        return out;
    }
    if (rc) {out.message=failure(rc);out.after=inspect(action,config);return out;}
    out.after=inspect(action,config);
    if (action==Action::Components) return compareComponents(expected,out.after);
    // 系统还原提供程序可能延迟更新，只重读，不重复提交删除命令。
    if (action==Action::Protection) {
        for (int i=0;i<4 && out.after.pointIds==expected.pointIds;++i) {
            QThread::msleep(750*(i+1));
            out.after=inspect(action,config);
        }
    }
    // 命令返回成功并不等于空间已回收。只报告复测到的变化。
    const auto &after=out.after;
    switch (action) {
    case Action::SleepOn:out.ok=after.used>0;break;
    case Action::SleepOff:out.ok=after.used==0;break;
    case Action::Protection:
        out.ok=after.count==expected.count-1 && after.pointIds==expected.pointIds.mid(1);
        break;
    case Action::Recycle:out.ok=after.count==0;break;
    default:out.ok=after.used>=0 && after.used<expected.used;break;
    }
    if (!out.ok) out.message=QCoreApplication::translate("CloudClean","已执行，尚未验证清理效果。请稍后刷新，部分操作需重启。");
    else if (action==Action::SleepOn) out.message=QCoreApplication::translate("CloudClean","已启用休眠，休眠文件占用 %1。").arg(Format::bytes(after.used));
    else if (action==Action::Protection) out.message=QCoreApplication::translate("CloudClean","已移除最早的还原点，剩余 %1 个。").arg(after.count);
    else out.message=QCoreApplication::translate("CloudClean","复测占用减少 %1。").arg(Format::bytes(qMax<qint64>(0,expected.used-after.used)));
#endif
    return out;
}
}
