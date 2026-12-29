// SPDX-License-Identifier: GPL-3.0-only
#include "core/UpdateJob.h"
#include "core/FileSafety.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QUuid>
#include <windows.h>

namespace {
QString appDir() { return QCoreApplication::applicationDirPath(); }
QString token(const QString &flag)
{
    const auto args = QCoreApplication::arguments();
    const int index = args.indexOf(flag);
    const auto value = index < 0 ? QString() : args.value(index+1);
    return value.contains(QRegularExpression("^[a-f0-9]{32}$")) ? value : QString();
}
}

UpdateJob::UpdateJob(QObject *parent) : QObject(parent)
{
    connect(&m_client,&ReleaseClient::checked,this,[this](bool available){
        m_busy = false;
        emit checked(available);
    });
    connect(&m_client,&ReleaseClient::failed,this,&UpdateJob::fail);
    connect(&m_client,&ReleaseClient::saved,this,&UpdateJob::prepare);
    connect(&m_client,&ReleaseClient::progress,this,&UpdateJob::progress);
    m_poll.setInterval(250);
    connect(&m_poll,&QTimer::timeout,this,[this] {
        if (QFile::exists(m_stage->filePath("error")) || ++m_ticks > 360) {
            fail(QCoreApplication::translate("CloudClean","更新包校验或解压失败，旧版未改动。"));
        } else if (QFile::exists(m_stage->filePath("ready"))) {
            m_poll.stop();
            emit ready();
        }
    });
}

void UpdateJob::check()
{
    if (m_busy) return;
    m_busy = true;
    const auto current = QCoreApplication::applicationVersion();
    m_client.check(current.isEmpty() ? ReleaseClient::version() : current);
}

void UpdateJob::install()
{
    if (m_busy || m_client.release().size == 0) return;
    const auto helper = appDir()+"/CloudClean.Update.exe";
    const auto id = QUuid::createUuid().toString(QUuid::Id128);
    // 同卷暂存，避免跨卷替换。事务编号之外保留 QTemporaryDir 的随机后缀。
    m_stage = std::make_unique<QTemporaryDir>(appDir()+"/.cc-update-"+id+"-XXXXXX");
    if (!m_stage->isValid() || !FileSafety::plainPath(helper)
        || !QFile::copy(helper,m_stage->filePath("CloudClean.Update.exe"))) {
        fail(QCoreApplication::translate("CloudClean","更新助手缺失或安装目录不可写。请从发布页获取完整包。"));
        return;
    }
    m_busy = true;
    m_client.download(m_stage->filePath("package.zip"));
}

void UpdateJob::prepare()
{
    emit preparing();
    const auto a = m_client.release();
    const auto helper = m_stage->filePath("CloudClean.Update.exe");
    if (!QProcess::startDetached(helper, {QString::number(QCoreApplication::applicationPid()),
        QString::fromLatin1(a.sha256.toHex()),a.version},m_stage->path())) {
        fail(QCoreApplication::translate("CloudClean","无法启动更新助手，旧版未改动。"));
        return;
    }
    m_ticks = 0;
    m_poll.start();
}

void UpdateJob::cancel()
{
    if (m_stage && (m_poll.isActive() || QFile::exists(m_stage->filePath("ready")))) {
        fail(QCoreApplication::translate("CloudClean","更新已取消。"));
    } else m_client.cancel();
}

void UpdateJob::fail(const QString &message)
{
    m_poll.stop();
    m_stage.reset();
    m_busy = false;
    emit failed(message);
}

bool UpdateJob::commit()
{
    if (!m_stage || !QFile::exists(m_stage->filePath("ready"))) return false;
    QFile go(m_stage->filePath("go"));
    if (!go.open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
        fail(QCoreApplication::translate("CloudClean","无法交接更新，旧版未改动。"));
        return false;
    }
    go.close();
    // go 已发布，暂存区归助手所有。退出时 QProgressDialog 的 canceled 信号
    // 不能再把已交接的更新报告为失败，也不能清除助手的备份。
    m_stage->setAutoRemove(false);
    m_stage.reset();
    return true;
}

bool UpdateJob::afterUpdate()
{
    return !token("--update-health").isEmpty() || !token("--update-rollback").isEmpty();
}

void UpdateJob::acknowledge()
{
    // 新版主窗口进入事件循环后才通知助手成功。回滚重启时禁止重复提示本次更新。
    auto id = token("--update-health");
    const bool restored = id.isEmpty();
    if (restored) id = token("--update-rollback");
    if (id.isEmpty()) return;
    if (!restored) {
        const auto name = ("Local\\CloudClean-"+id).toStdWString();
        HANDLE event = OpenEventW(EVENT_MODIFY_STATE,FALSE,name.c_str());
        if (!event) return;
        SetEvent(event);
        CloseHandle(event);
    }
    QTimer::singleShot(6000,qApp,[id,restored] {
        const auto matches = QDir(appDir()).entryList({".cc-update-"+id+"-??????"},QDir::Dirs|QDir::Hidden|QDir::NoDotAndDotDot);
        if (matches.size()!=1) return;
        const auto path = appDir()+"/"+matches.first();
        if (!FileSafety::plainPath(path) || !QFile::exists(path+(restored ? "/error" : "/success"))) return;
        for (const auto name : {"CloudClean.Update.exe","go","ready","success","error"})
            QFile::remove(path+"/"+name);
        QDir().rmdir(path);
    });
}
