// SPDX-License-Identifier: GPL-3.0-only
#include "ui/UpdatePanel.h"
#include "core/ReleaseClient.h"
#include "ui/widgets/MessageDialog.h"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStandardPaths>

UpdatePanel::UpdatePanel(QWidget *parent) : QFrame(parent)
{
    auto *client = new ReleaseClient(this);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4,2,4,2);
    auto *status = new QLabel("CloudClean · GPL-3.0 · GitHub Releases", this);
    status->setWordWrap(true);
    auto *page = new QPushButton(QCoreApplication::translate("CloudClean", "发布页"),this);
    auto *button = new QPushButton(this);
    page->setObjectName("pillGhost");
    button->setObjectName("pillPrimary");
    layout->addWidget(status,1);
    layout->addWidget(page);
    layout->addWidget(button);
    const auto check = QCoreApplication::translate("CloudClean", "检查更新");
    const auto cancel = QCoreApplication::translate("CloudClean", "取消");
    button->setText(check);
    connect(page,&QPushButton::clicked,this,[]{
        QDesktopServices::openUrl(QUrl("https://github.com/Limit-fly/CloudClean/releases"));
    });
    connect(button,&QPushButton::clicked,this,[=] {
        if (button->text() == cancel) { client->cancel(); return; }
        status->setText(QCoreApplication::translate("CloudClean", "正在检查正式版…"));
        button->setText(cancel);
        client->check();
    });
    connect(client,&ReleaseClient::failed,this,[=](const QString &message) {
        status->setText(message);
        button->setText(check);
    });
    connect(client,&ReleaseClient::checked,this,[=](bool newer) {
        button->setText(check);
        if (!newer) {
            status->setText(QCoreApplication::translate("CloudClean", "已是最新正式版"));
            return;
        }
        const auto asset = client->release();
        status->setText(QCoreApplication::translate("CloudClean", "发现新版本 v%1").arg(asset.version));
        const auto path = QFileDialog::getSaveFileName(this,
            QCoreApplication::translate("CloudClean", "保存新版完整包"),
            QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + "/" + asset.name, "ZIP (*.zip)");
        if (path.isEmpty() || !path.endsWith(".zip",Qt::CaseInsensitive)) return;
        button->setText(cancel);
        client->download(path);
    });
    connect(client,&ReleaseClient::progress,this,[=](int p) {
        status->setText(QCoreApplication::translate("CloudClean", "正在下载更新包 %1%").arg(p));
    });
    connect(client,&ReleaseClient::saved,this,[=](const QString &path) {
        status->setText(QCoreApplication::translate("CloudClean", "下载完成，SHA-256 校验通过"));
        button->setText(check);
        if (MessageDialog::confirm(this,status->text(),
            QCoreApplication::translate("CloudClean", "请退出当前程序，把完整压缩包解压到新目录并运行新版。旧版可保留用于回退。\n%1").arg(path),
            QCoreApplication::translate("CloudClean", "打开所在目录"),QCoreApplication::translate("CloudClean", "关闭")))
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
    });
}
