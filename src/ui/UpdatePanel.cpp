// SPDX-License-Identifier: GPL-3.0-only
#include "ui/UpdatePanel.h"
#include "core/UpdateJob.h"
#include "ui/widgets/MessageDialog.h"
#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QTimer>

UpdatePanel::UpdatePanel(QWidget *parent) : QFrame(parent)
{
    m_job = new UpdateJob(this);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4,2,4,2);
    m_status = new QLabel("CloudClean · GPL-3.0 · GitHub Releases", this);
    m_status->setWordWrap(true);
    auto *page = new QPushButton(QCoreApplication::translate("CloudClean", "发布页"),this);
    m_check = new QPushButton(QCoreApplication::translate("CloudClean","检查更新"),this);
    page->setObjectName("pillGhost");
    m_check->setObjectName("pillPrimary");
    auto *autoCheck = new QCheckBox(QCoreApplication::translate("CloudClean","启动时检查更新"),this);
    autoCheck->setObjectName("startupUpdates");
    layout->addWidget(m_status,1);
    layout->addWidget(autoCheck);
    layout->addWidget(page);
    layout->addWidget(m_check);
    connect(page,&QPushButton::clicked,this,[]{
        QDesktopServices::openUrl(QUrl("https://github.com/Limit-fly/CloudClean/releases"));
    });
    connect(m_check,&QPushButton::clicked,this,[this]{ check(); });
    m_progress = new QProgressDialog(this);
    m_progress->setWindowTitle(QCoreApplication::translate("CloudClean","软件更新"));
    m_progress->setWindowModality(Qt::ApplicationModal);
    m_progress->setAutoClose(false);
    m_progress->setAutoReset(false);
    m_progress->setMinimumWidth(410);
    m_progress->setMinimumDuration(0);
    connect(m_progress,&QProgressDialog::canceled,m_job,&UpdateJob::cancel);
    connect(m_job,&UpdateJob::failed,this,[this](const QString &message) {
        bool visible = m_progress->isVisible();
        m_progress->hide();
        m_progress->reset();
        status(message);
        if (visible) MessageDialog::info(window(),QCoreApplication::translate("CloudClean","软件更新"),message);
    });
    connect(m_job,&UpdateJob::checked,this,[this](bool newer) {
        if (!newer) { status(QCoreApplication::translate("CloudClean","已是最新正式版")); return; }
        offer();
    });
    connect(m_job,&UpdateJob::progress,this,[this](int p) {
        m_progress->setLabelText(QCoreApplication::translate("CloudClean","正在下载更新包 %1%").arg(p));
        m_progress->setValue(p);
    });
    connect(m_job,&UpdateJob::preparing,this,[this] {
        m_progress->setRange(0,0);
        m_progress->setCancelButton(nullptr);
        m_progress->setLabelText(QCoreApplication::translate("CloudClean","正在校验并解压，稍后将自动重启…"));
    });
    connect(m_job,&UpdateJob::ready,this,[this] {
        if (m_busy()) { m_job->cancel(); return; }
        if (m_job->commit()) {
            m_progress->hide();
            QCoreApplication::quit();
        }
    });
}

void UpdatePanel::configure(const QString &settings, bool sandbox, std::function<bool()> busy)
{
    m_sandbox = sandbox;
    m_busy = busy;
    auto *box = findChild<QCheckBox *>("startupUpdates");
    box->setChecked(QSettings(settings,QSettings::IniFormat).value("updates/startup",true).toBool());
    connect(box,&QCheckBox::toggled,this,[settings](bool enabled) {
        QSettings(settings,QSettings::IniFormat).setValue("updates/startup",enabled);
    });
}

void UpdatePanel::startup()
{
    if (m_sandbox) return;
    if (UpdateJob::afterUpdate()) {
        if (QCoreApplication::arguments().contains("--update-rollback"))
            MessageDialog::info(window(),QCoreApplication::translate("CloudClean","软件更新"),
                                QCoreApplication::translate("CloudClean","新版未能正常启动，已自动恢复旧版。"));
        return;
    }
    if (findChild<QCheckBox *>("startupUpdates")->isChecked()) check();
}

bool UpdatePanel::busy() const { return m_job->busy(); }

void UpdatePanel::status(const QString &text)
{
    m_status->setText(text);
    m_check->setEnabled(true);
}

void UpdatePanel::check()
{
    if (busy()) return;
    m_status->setText(QCoreApplication::translate("CloudClean","正在检查正式版…"));
    m_check->setEnabled(false);
    m_job->check();
}

void UpdatePanel::offer()
{
    // 不打断清理、卸载、扫描或用户正在处理的模态对话框。
    if (m_busy() || QApplication::activeModalWidget()) {
        QTimer::singleShot(1200,this,&UpdatePanel::offer);
        return;
    }
    const auto title = QCoreApplication::translate("CloudClean","发现新版本 v%1").arg(m_job->version());
    status(title);
    if (m_sandbox) return;
    if (!MessageDialog::confirm(window(),title,
        QCoreApplication::translate("CloudClean","当前版本 v%1。确认后自动下载、校验并安装，云净清理将重启。安装失败或新版未正常启动时会尝试恢复旧版。").arg(QCoreApplication::applicationVersion()),
        QCoreApplication::translate("CloudClean","更新并重启"),QCoreApplication::translate("CloudClean","稍后再说"))) return;
    if (m_busy()) return;
    m_check->setEnabled(false);
    m_progress->setRange(0,100);
    m_progress->setCancelButtonText(QCoreApplication::translate("CloudClean","取消"));
    m_progress->setLabelText(QCoreApplication::translate("CloudClean","正在下载更新包 %1%").arg(0));
    m_progress->setValue(0);
    m_progress->show();
    m_job->install();
}
