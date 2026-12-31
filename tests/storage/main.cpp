// SPDX-License-Identifier: GPL-3.0-only
// GitHub 一次性 Windows VM 专用。普通机器只提供非破坏性分析。
#include "core/StorageSpace.h"
#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QTextStream>
#include <QUuid>
#include <QScopeGuard>
#include <QElapsedTimer>
#include <objbase.h>
#include <windows.h>
#include <shellapi.h>

using namespace StorageSpace;
static QTextStream logLine(stdout);
static void print(const char *name,const Reading &r)
{
    logLine<<name<<" used="<<r.used<<" estimate="<<r.estimate<<" count="<<r.count
           <<" available="<<r.available<<" detail="<<r.detail<<Qt::endl;
}

int main(int argc,char **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    QCoreApplication app(argc,argv);
    const HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    auto com=qScopeGuard([init]{if (SUCCEEDED(init)) CoUninitialize();});
    const auto config=AppConfig::fromCommandLine({});
    logLine.setEncoding(QStringConverter::Utf8);
    const QString mode=app.arguments().value(1);
    const bool hosted=qgetenv("GITHUB_ACTIONS")=="true" && qgetenv("LAB_ENVIRONMENT")=="github-hosted"
        && qgetenv("GITHUB_REF")=="refs/heads/test/storage-vm-e2a9c16" && qgetenv("GITHUB_REPOSITORY")=="Limit-fly/CloudClean"
        && elevated() && !config.sandbox && !config.env.sandbox;
    if (mode!="read" && !hosted) return 10;
    int errors=0;
    QElapsedTimer elapsed;
    elapsed.start();
    auto timing=qScopeGuard([&]{logLine<<mode<<" elapsed_ms="<<elapsed.elapsed()<<Qt::endl;});
    logLine<<"starting "<<mode<<Qt::endl;
    const auto act=[&](const char *name,Action a,const Reading &before) {
        const auto result=perform(a,config,before);
        logLine<<name<<" verified="<<result.ok<<" "<<result.message<<Qt::endl;
        // DISM 的复测本身需要几分钟，直接使用生产代码已执行的第二次独立分析。
        const auto after=a==Action::Components ? result.after : inspect(a,config);
        print(name,after);
        if (a==Action::Components && result.noMeasuredChange && !result.ok &&
            after.count>=before.count && after.used>=before.used && after.estimate<0 && !after.available) {
            logLine<<"NO_MEASURED_CHANGE: DISM returned success but did not reduce size or package count; savings unverified."<<Qt::endl;
            QFile summary(qEnvironmentVariable("GITHUB_STEP_SUMMARY"));
            if (summary.open(QIODevice::Append)) summary.write("**WinSxS: no measurable savings.** DISM completed without a reduction in component size or package count. CloudClean withdrew its estimate.\n");
        } else if (!result.ok) ++errors;
        return after;
    };
    const auto test=[&](const char *name,Action a) {
        auto r=inspect(a,config);
        print(name,r);
        if (mode=="read") return;
        if (!r.available) {
            logLine<<name<<(r.used<0 ? " UNAVAILABLE" : " NO_CANDIDATES")<<Qt::endl;
            return;
        }
        act(name,a,r);
    };
    if (mode=="read") {
        test("Hibernate",Action::SleepOff);
        test("Recycle",Action::Recycle);
        test("Restore",Action::Protection);
        test("Update",Action::Disk);
        test("Delivery",Action::Delivery);
        test("Previous",Action::Storage);
        test("WinSxS",Action::Components);
    } else if (mode=="recycle") {
        const auto initial=inspect(Action::Recycle,config);
        print("Recycle initial",initial);
        if (initial.count!=0) return 11;
        QFile file(config.env.root+"CloudCleanVM_"+QUuid::createUuid().toString(QUuid::Id128)+".tmp");
        if (!file.open(QIODevice::NewOnly|QIODevice::WriteOnly) || file.write(QByteArray(1048576,'x'))!=1048576) {
            logLine<<"fixture write failed "<<file.errorString()<<Qt::endl;
            return 12;
        }
        file.close();
        auto path=QDir::toNativeSeparators(file.fileName()).toStdWString();
        path.push_back(L'\0');
        SHFILEOPSTRUCTW move{};
        move.wFunc=FO_DELETE;move.pFrom=path.c_str();
        move.fFlags=FOF_ALLOWUNDO|FOF_SILENT|FOF_NOCONFIRMATION|FOF_NOERRORUI;
        int rc=SHFileOperationW(&move);
        logLine<<"Recycle fixture move code="<<rc<<" aborted="<<move.fAnyOperationsAborted<<" exists="<<file.exists()<<Qt::endl;
        if (rc || move.fAnyOperationsAborted || file.exists()) return 13;
        auto before=inspect(Action::Recycle,config);
        print("Recycle fixture",before);
        if (before.count!=1 || before.used!=1048576) return 14;
        if (act("Recycle",Action::Recycle,before).count!=0) return 15;
    } else if (mode=="sleep") {
        auto initial=inspect(Action::SleepOff,config);
        print("Hibernate initial",initial);
        if (!initial.available) {logLine<<"SKIP unsupported sleep state"<<Qt::endl; return 0;}
        const bool enabled=initial.used>0;
        auto next=act("Hibernate toggle",enabled?Action::SleepOff:Action::SleepOn,initial);
        if (next.available && (next.used>0)!=enabled) {
            auto restored=act("Hibernate restore",enabled?Action::SleepOn:Action::SleepOff,next);
            if ((restored.used>0)!=enabled) return 16;
        } else return 17;
    } else if (mode=="restore") {
        auto r=inspect(Action::Protection,config);
        print("Restore",r);
        if (r.available && r.count==2 && r.oldest==qgetenv("LAB_OLDEST").toUInt())
            act("Restore",Action::Protection,r);
        else logLine<<"SKIP no isolated pair of restore points"<<Qt::endl;
    } else if (mode=="update") test("Update",Action::Disk);
    else if (mode=="delivery") test("Delivery",Action::Delivery);
    else if (mode=="components") test("WinSxS",Action::Components);
    else if (mode=="previous") print("Previous",inspect(Action::Storage,config));
    else return 18;
    return errors;
}
