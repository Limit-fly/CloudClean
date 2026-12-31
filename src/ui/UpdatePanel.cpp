// SPDX-License-Identifier: GPL-3.0-only
#include "ui/UpdatePanel.h"
#include "app/Theme.h"
#include "core/UpdateJob.h"
#include "ui/widgets/MessageDialog.h"
#include "ui/widgets/DialogHeading.h"
#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDialog>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

// 仅在用户确认安装后构造。普通 QDialog 不含延时弹出逻辑，也不使用透明窗口。
class DownloadDialog final : public QDialog {
    QLabel *m_text;
    QProgressBar *m_bar;
    QPushButton *m_cancel;
public:
    explicit DownloadDialog(QWidget *parent) : QDialog(parent)
    {
        Theme::attach(this);
        setObjectName("downloadDialog");
        setWindowTitle(QCoreApplication::translate("CloudClean","软件更新"));
        setWindowModality(Qt::ApplicationModal);
        setMinimumWidth(430);
        auto *layout=new QVBoxLayout(this);
        layout->setContentsMargins(24,22,24,20);
        layout->setSpacing(16);
        layout->addLayout(DialogHeading::create(this,windowTitle(),"download"));
        m_text=new QLabel(this);
        m_text->setObjectName("downloadStatus");
        m_text->setTextFormat(Qt::PlainText);
        m_text->setWordWrap(true);
        m_bar=new QProgressBar(this);
        m_bar->setTextVisible(false);
        m_bar->setFixedHeight(10);
        Theme::set(m_bar,"QProgressBar {background:#E4E4E7;border:none;border-radius:5px;}"
                         "QProgressBar::chunk {background:#EC4141;border-radius:5px;}");
        m_cancel=new QPushButton(QCoreApplication::translate("CloudClean","取消"),this);
        m_cancel->setObjectName("pillGhost");
        layout->addWidget(m_text);
        layout->addWidget(m_bar);
        layout->addWidget(m_cancel,0,Qt::AlignRight);
        connect(m_cancel,&QPushButton::clicked,this,&DownloadDialog::reject);
        progress(0);
    }
    void progress(int percent)
    {
        m_text->setText(QCoreApplication::translate("CloudClean","正在下载更新包 %1%").arg(percent));
        m_bar->setValue(percent);
    }
    void preparing()
    {
        m_cancel->setEnabled(false);
        m_bar->setRange(0,0);
        m_text->setText(QCoreApplication::translate("CloudClean","正在校验并解压，稍后将自动重启…"));
    }
    void reject() override
    {
        if (m_cancel->isEnabled()) QDialog::reject();
    }
};

UpdatePanel::UpdatePanel(QWidget *parent) : QFrame(parent)
{
    m_job = new UpdateJob(this);
    setObjectName("updateCard");
    Theme::set(this,"QFrame#updateCard {background: #FFFFFF; border:1px solid #ECECEF; border-radius:16px;}");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24,22,24,22);
    layout->setSpacing(14);
    auto *heading = new QLabel(QCoreApplication::translate("CloudClean","软件更新"),this);
    Theme::set(heading,"font-size:18px;font-weight:700;");
    layout->addWidget(heading);
    auto *autoCheck = new QCheckBox(QCoreApplication::translate("CloudClean","自动更新（启动时检查）"),this);
    autoCheck->setObjectName("startupUpdates");
    layout->addWidget(autoCheck);
    auto *note=new QLabel(QCoreApplication::translate("CloudClean","默认关闭。开启后启动时检查新版本，下载和安装前仍会征求确认。"),this);
    note->setWordWrap(true);
    Theme::set(note,"color:#55555A;");
    layout->addWidget(note);
    auto *row=new QHBoxLayout;
    m_status = new QLabel("CloudClean v"+ReleaseClient::version()+"  ·  GitHub Releases", this);
    m_status->setObjectName("updateStatus");
    m_status->setWordWrap(true);
    auto *page = new QPushButton(QCoreApplication::translate("CloudClean", "发布页"),this);
    m_check = new QPushButton(QCoreApplication::translate("CloudClean","检查更新"),this);
    m_check->setProperty("actionId","checkUpdates");
    page->setObjectName("pillGhost");
    m_check->setObjectName("pillPrimary");
    row->addWidget(m_status,1);
    row->addWidget(page);
    row->addWidget(m_check);
    layout->addLayout(row);
    connect(page,&QPushButton::clicked,this,[]{
        QDesktopServices::openUrl(QUrl("https://github.com/Limit-fly/CloudClean/releases"));
    });
    connect(m_check,&QPushButton::clicked,this,&UpdatePanel::check);
    connect(m_job,&UpdateJob::failed,this,[this](const QString &message) {
        const bool visible=m_progress && m_progress->isVisible();
        closeProgress();
        status(message);
        if (visible) MessageDialog::info(window(),QCoreApplication::translate("CloudClean","软件更新"),message);
    });
    connect(m_job,&UpdateJob::checked,this,[this](bool newer) {
        if (!newer) { status(QCoreApplication::translate("CloudClean","已是最新正式版")); return; }
        offer();
    });
    connect(m_job,&UpdateJob::progress,this,[this](int p) {
        if (m_progress) m_progress->progress(p);
    });
    connect(m_job,&UpdateJob::preparing,this,[this] {
        if (m_progress) m_progress->preparing();
    });
    connect(m_job,&UpdateJob::ready,this,[this] {
        if (m_busy()) { m_job->cancel(); return; }
        if (m_job->commit()) {
            closeProgress();
            QCoreApplication::quit();
        }
    });
}

void UpdatePanel::closeProgress()
{
    if (!m_progress) return;
    m_progress->hide();
    m_progress->deleteLater();
    m_progress=nullptr;
}

void UpdatePanel::configure(const QString &settings, bool sandbox, std::function<bool()> busy)
{
    m_sandbox = sandbox;
    m_busy = busy;
    auto *box = findChild<QCheckBox *>("startupUpdates");
    // 旧版默认开启，升级后必须重新主动选择，避免旧配置意外启动联网。
    m_optedIn = QSettings(settings,QSettings::IniFormat).value("updates/optIn",false).toBool();
    box->setChecked(m_optedIn);
    connect(box,&QCheckBox::toggled,this,[settings](bool enabled) {
        QSettings(settings,QSettings::IniFormat).setValue("updates/optIn",enabled);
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
    if (m_optedIn && !busy() && m_check->isEnabled() && findChild<QCheckBox *>("startupUpdates")->isChecked()) {
        m_automatic=true;
        check();
    }
}

bool UpdatePanel::busy() const { return m_job->busy(); }

void UpdatePanel::status(const QString &text)
{
    m_automatic=false;
    m_status->setText(text);
    m_check->setEnabled(true);
}

void UpdatePanel::check()
{
    if (busy() || !m_check->isEnabled()) return;
    m_status->setText(QCoreApplication::translate("CloudClean","正在检查正式版…"));
    m_check->setEnabled(false);
    m_job->check();
}

void UpdatePanel::offer()
{
    if (m_automatic && !findChild<QCheckBox *>("startupUpdates")->isChecked()) {
        status("CloudClean v"+ReleaseClient::version());
        return;
    }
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
    m_progress=new DownloadDialog(this);
    connect(m_progress,&QDialog::rejected,m_job,&UpdateJob::cancel);
    m_progress->show();
    m_job->install();
}
