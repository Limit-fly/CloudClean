// SPDX-License-Identifier: GPL-3.0-only
// 独立编译的旧版测试窗口。只在临时托管虚拟机点击确认，正式程序没有自动同意开关。
#include "core/UpdateJob.h"
#include "ui/UpdatePanel.h"
#include "ui/widgets/MessageDialog.h"
#include <QApplication>
#include <QPushButton>
#include <QDir>
#include <QDebug>
#include <QCheckBox>
#include <QLabel>

int main(int argc, char **argv)
{
    if (qgetenv("GITHUB_ACTIONS")!="true" || qgetenv("LAB_ENVIRONMENT")!="github-hosted") return 2;
    QApplication app(argc,argv);
    const auto dir = QCoreApplication::applicationDirPath();
    if (dir != QDir::fromNativeSeparators(qEnvironmentVariable("GITHUB_WORKSPACE"))+"/build/upgrade-client") return 3;
    app.setApplicationVersion("1.3.99");
    if (UpdateJob::afterUpdate()) return 4;
    // 先验证首次启动不联网且不预建弹窗，再模拟用户在设置中主动勾选并重启。
    {
        UpdatePanel defaults(nullptr);
        defaults.configure(dir+"/lab.ini",false,[]{return false;});
        defaults.startup();
        auto *box = defaults.findChild<QCheckBox *>("startupUpdates");
        if (!box || box->isChecked() || defaults.busy() || defaults.findChild<QDialog *>()) return 8;
        box->click();
    }
    UpdatePanel panel(nullptr);
    panel.configure(dir+"/lab.ini",false,[]{return false;});
    auto *job = panel.findChild<UpdateJob *>();
    bool consent = false, handedOff = false, failed = false;
    qWarning() << "Startup setting" << panel.findChild<QCheckBox *>("startupUpdates")->isChecked();
    bool progressShown = false;
    QObject::connect(job,&UpdateJob::preparing,&app,[&] {
        auto *dialog=panel.findChild<QDialog *>("downloadDialog");
        auto *label=dialog ? dialog->findChild<QLabel *>("downloadStatus") : nullptr;
        progressShown=consent && label && label->isVisible() && !label->text().isEmpty();
        qWarning()<<"Download verified, preparing" << progressShown;
    });
    QObject::connect(job,&UpdateJob::progress,&app,[](int p){if (p==100) qWarning()<<"Download complete";});
    QTimer input;
    QObject::connect(&input,&QTimer::timeout,&app,[&] {
        static int ticks=0;
        if (++ticks % 50 == 0)
            qWarning()<<"Panel state" << job->version() << job->busy() << app.activeModalWidget()
                      << panel.findChild<QLabel *>()->text();
        // Use the two button roles, not a localized caption or OS foreground focus.
        auto *popup = panel.findChild<MessageDialog *>();
        if (!popup || !popup->isVisible() || consent || job->version().isEmpty()) return;
        auto *button = popup->findChild<QPushButton *>("dialogPrimary");
        if (button && popup->findChild<QPushButton *>("dialogGhost")) {
            qWarning() << "Prompt active" << (popup==app.activeModalWidget()) << "caption matches"
                       << (button->text()==QStringLiteral("更新并重启"));
            qInfo() << "Verified startup prompt; consenting to" << job->version();
            consent = true;
            button->click();
        }
    });
    QObject::connect(job,&UpdateJob::failed,&app,[&](const QString &why) { failed = true; qCritical()<<why; app.exit(5); });
    QObject::connect(job,&UpdateJob::ready,&app,[&] { handedOff = true; qWarning()<<"Handed off"; });
    QTimer::singleShot(185000,&app,[&]{app.exit(6);});
    input.start(100);
    panel.show();
    QTimer::singleShot(500,&panel,&UpdatePanel::startup);
    const int code = app.exec();
    return code ? code : (consent && progressShown && handedOff && !failed ? 0 : 7);
}
