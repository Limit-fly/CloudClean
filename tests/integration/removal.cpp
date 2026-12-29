// SPDX-License-Identifier: GPL-3.0-only
// This test runs only in a disposable hosted VM. Never accept arbitrary app names or paths.
#include "core/AppResidue.h"
#include "core/RegistryCleaner.h"
#include <QCoreApplication>
#include <QDebug>
#include <QMap>
#include <QFileInfo>
#include <cstdio>
#include <QTemporaryDir>
#include <QThread>
#include <QElapsedTimer>

static void require(bool ok, const char *message) {
    if (!ok) { qCritical() << message; std::exit(1); }
    qInfo() << "PASS" << message;
}

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &message) {
        std::fprintf(stdout,"%s\n",message.toUtf8().constData());
        std::fflush(stdout);
    });
    const auto id = application.arguments().value(1);
    const QMap<QString,QString> products{{"normal","Flow Launcher"},{"quiet","ScreenToGif"},
                                          {"force","Greenshot"},{"inno","ShareX"}};
    require(qgetenv("GITHUB_ACTIONS") == "true" && qgetenv("LAB_ENVIRONMENT") == "github-hosted"
            && products.contains(id), "Disposable GitHub VM only");
    const auto product = products[id];
    const auto find = [&] {
        QVector<InstalledApp> matches;
        for (const auto &app : Uninstaller::inventory(false))
            if (QString(app.name).remove(' ').startsWith(QString(product).remove(' '),Qt::CaseInsensitive))
                matches << app;
        return matches;
    };
    const auto before = find();
    if (application.arguments().contains("--preflight")) {
        require(before.isEmpty(), "No pre-existing product");
        return 0;
    }
    require(before.size() == 1, "Unique installed application");
    const auto app = before.first();
    qInfo() << app.name << app.version << app.location << app.command << app.quietCommand;
    QTemporaryDir backup;
    require(backup.isValid(), "Private registry backup directory");
    if (application.arguments().contains("--running")) {
        require(AppResidue::running(app) && AppResidue::inspect(app,true).blocked, "Running application protected");
        return 0;
    }
    if (id != "force") {
        Uninstaller::Session session(false);
        require(session.start(app,id != "normal"), "Launched original uninstaller");
        quint32 code = 1;
        QElapsedTimer clock;
        clock.start();
        while (!session.finished(code) && clock.elapsed() < 90000) QThread::msleep(150);
        qInfo() << "Exit code" << code;
        require(code == 0, "Uninstaller completed");
        while (!find().isEmpty() && clock.elapsed() < 100000) QThread::msleep(350);
        require(find().isEmpty(), "Product deregistered");
    }
    const auto plan = AppResidue::inspect(app,id == "force");
    require(!plan.blocked,"Residue scan available");
    QSet<QString> files, keys;
    for (const auto &folder : plan.folders) {
        qInfo() << "Directory" << folder.path << folder.files.size();
        files.insert(folder.path);
    }
    for (const auto &entry : plan.registry.entries) {
        qInfo() << "Key" << entry.fullPath();
        keys.insert(entry.id);
    }
    if (id == "force") require(!files.isEmpty() && !keys.isEmpty(), "Force found files and registration");
    const auto report = AppResidue::remove(plan,files,keys,backup.path());
    qInfo() << "Removed" << report.files.removedFiles << "files and" << report.registry.removed
            << "registry items, skipped" << report.files.failedFiles << report.registry.failures;
    require(!report.blocked && !report.registry.failed && report.registry.backupFiles.size() == keys.size(),
            "Every selected registry item backed up");
    require(find().isEmpty(), "Registration absent after cleanup");
    for (const auto &entry : plan.registry.entries)
        require(RegistryCleaner::capture(entry).isEmpty(),"Selected registry item gone");
    require(report.files.failedFiles == 0,"No skipped file snapshots");
    for (const auto &folder : plan.folders) {
        for (const auto &file : folder.files)
            if (QFileInfo::exists(file.path) || QFileInfo(file.path).isShortcut())
                require(false,"Selected file still exists");
    }
    if (id == "force") require(report.files.removedFiles > 0,"Actual installed files removed");
    qInfo() << "Completed" << product;
}
