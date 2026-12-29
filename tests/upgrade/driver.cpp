// SPDX-License-Identifier: GPL-3.0-only
// 独立编译的旧版测试窗口。只在临时托管虚拟机点击确认，正式程序没有自动同意开关。
#include "core/UpdateJob.h"
#include "ui/UpdatePanel.h"
#include "ui/widgets/MessageDialog.h"
#include <QApplication>
#include <QPushButton>
#include <QDir>
#include <QDebug>

int main(int argc, char **argv)
{
    if (qgetenv("GITHUB_ACTIONS")!="true" || qgetenv("LAB_ENVIRONMENT")!="github-hosted") return 2;
    QApplication app(argc,argv);
    const auto dir = QCoreApplication::applicationDirPath();
    if (dir != QDir::fromNativeSeparators(qEnvironmentVariable("GITHUB_WORKSPACE"))+"/build/upgrade-client") return 3;
    app.setApplicationVersion("1.3.99");
    if (UpdateJob::afterUpdate()) return 4;
    UpdatePanel panel(nullptr);
    panel.configure(dir+"/lab.ini",false,[]{return false;});
    auto *job = panel.findChild<UpdateJob *>();
    bool consent = false, handedOff = false;
    QTimer input;
    QObject::connect(&input,&QTimer::timeout,&app,[&] {
        auto *popup = qobject_cast<MessageDialog *>(app.activeModalWidget());
        if (!popup || consent) return;
        auto *button = popup->findChild<QPushButton *>("dialogPrimary");
        if (button && button->text()==QStringLiteral("更新并重启")) {
            qInfo() << "Verified startup prompt; consenting to" << job->version();
            consent = true;
            button->click();
        }
    });
    QObject::connect(job,&UpdateJob::failed,&app,[&](const QString &why) { qCritical()<<why; app.exit(5); });
    QObject::connect(job,&UpdateJob::ready,&app,[&] { handedOff = true; });
    QTimer::singleShot(150000,&app,[&]{app.exit(6);});
    input.start(100);
    panel.show();
    QTimer::singleShot(500,&panel,&UpdatePanel::startup);
    const int code = app.exec();
    return code ? code : (consent && handedOff ? 0 : 7);
}
