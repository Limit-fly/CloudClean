// SPDX-License-Identifier: GPL-3.0-only
#include "core/ReleaseClient.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVersionNumber>
#include <QDateTime>
#include <QDebug>

namespace {
const QString project = QStringLiteral("Limit-fly/CloudClean");
const QString releases = "https://github.com/" + project + "/releases/download/";
constexpr qint64 maxMetadata = 1024 * 1024;
constexpr qint64 maxPackage = 256 * 1024 * 1024;
}

ReleaseClient::State ReleaseClient::parse(const QByteArray &json, const QString &current, ReleaseAsset &asset)
{
    asset = {};
    const auto obj = QJsonDocument::fromJson(json).object();
    const auto tag = obj.value("tag_name").toString();
    static const QRegularExpression stable(R"(^v(0|[1-9]\d{0,5})\.(0|[1-9]\d{0,5})\.(0|[1-9]\d{0,5})\z)");
    if (!stable.match(tag).hasMatch() || obj.value("draft").toBool(true)
        || obj.value("prerelease").toBool(true)) return Invalid;
    const auto version = tag.mid(1);
    if (QVersionNumber::fromString(version) <= QVersionNumber::fromString(current)) return Current;
    const auto name = "CloudClean-" + version + "-win64.zip";
    const auto expected = releases + tag + "/" + name;
    for (const auto &item : obj.value("assets").toArray()) {
        const auto file = item.toObject();
        if (file.value("name").toString() != name) continue;
        const auto digest = file.value("digest").toString();
        const qint64 size = file.value("size").toInteger();
        static const QRegularExpression sha(R"(^sha256:[0-9a-fA-F]{64}\z)");
        if (file.value("browser_download_url").toString() != expected || !sha.match(digest).hasMatch()
            || size < 1 || size > maxPackage) return Invalid;
        asset = {version,name,QUrl(expected),QByteArray::fromHex(digest.mid(7).toLatin1()),size};
        return Available;
    }
    return Invalid;
}

ReleaseClient::ReleaseClient(QObject *parent) : QObject(parent)
{
    // 单独跟踪无数据超时，避免 Qt 将超时中断和主动取消都报告为 OperationCanceledError。
    m_inactivity.setSingleShot(true);
    m_inactivity.setInterval(30000);
    connect(&m_inactivity,&QTimer::timeout,this,[this] {
        if (!m_reply) return;
        m_timedOut=true;
        m_reply->abort();
    });
    m_backoff.setSingleShot(true);
    connect(&m_backoff,&QTimer::timeout,this,&ReleaseClient::startAttempt);
}

int ReleaseClient::retryDelay(int attempt,int status,QNetworkReply::NetworkError error,int retryAfter,bool limited)
{
    if (attempt<1 || attempt>=3 || retryAfter>15) return 0;
    const bool transient=status==408 || status==429 || status==500 || status==502 || status==503
        || status==504 || (status==403 && limited);
    const bool transport=(status==0 || status==200) &&
        (error==QNetworkReply::TimeoutError || error==QNetworkReply::RemoteHostClosedError
         || error==QNetworkReply::TemporaryNetworkFailureError || error==QNetworkReply::HostNotFoundError
         || error==QNetworkReply::ConnectionRefusedError || error==QNetworkReply::NetworkSessionFailedError);
    if (!transient && !transport) return 0;
    return qMax(retryAfter, attempt==1 ? 1 : 3)*1000;
}

void ReleaseClient::check(const QString &current)
{
    if (m_reply || m_backoff.isActive()) return;
    m_current = current;
    m_asset = {};
    m_metadata.clear();
    request(QUrl("https://api.github.com/repos/" + project + "/releases/latest"),false);
}

void ReleaseClient::download(const QString &path)
{
    if (m_reply || m_backoff.isActive() || m_asset.size<=0) return;
    m_file.setFileName(path);
    request(m_asset.url,true);
}

void ReleaseClient::cancel()
{
    m_cancelled=true;
    if (m_reply) m_reply->abort();
    else if (m_backoff.isActive()) {
        m_backoff.stop();
        emit failed(QCoreApplication::translate("CloudClean","更新已取消。"));
    }
}

void ReleaseClient::discardDownload()
{
    if (!m_file.isOpen()) return;
    m_file.cancelWriting();
    m_file.commit(); // 关闭并丢弃临时文件，下一次请求必须从头写入。
}

void ReleaseClient::consume()
{
    if (!m_reply || m_bad) return;
    const auto bytes = m_reply->readAll();
    // 错误页不参与 ZIP 的长度和摘要计算，避免把 503 的 HTML 误判为包损坏。
    if (m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200) return;
    if (!bytes.isEmpty()) m_inactivity.start();
    m_received += bytes.size();
    const bool package = m_file.isOpen();
    if (m_received > (package ? m_asset.size : maxMetadata)
        || (package && m_file.write(bytes) != bytes.size())) {
        m_bad = true;
        m_reply->abort();
        return;
    }
    if (package) {
        m_hash.addData(bytes);
        emit progress(int(m_received * 100 / m_asset.size));
    } else {
        m_metadata += bytes;
    }
}

void ReleaseClient::request(const QUrl &url, bool package)
{
    m_cancelled=false;
    m_attempt=0;
    m_url=url;
    m_package=package;
    startAttempt();
}

void ReleaseClient::startAttempt()
{
    ++m_attempt;
    m_bad=false;
    m_received=0;
    m_metadata.clear();
    m_hash.reset();
    const bool package=m_package;
    if (package && !m_file.open(QIODevice::WriteOnly)) {
        qWarning()<<"update stage=download failure=local-open code="<<int(m_file.error());
        emit failed(QCoreApplication::translate("CloudClean","无法写入更新包，请检查保存位置。"));
        return;
    }
    QNetworkRequest req(m_url);
    m_timedOut=false;
    m_inactivity.start();
    req.setMaximumRedirectsAllowed(3);
    req.setRawHeader("User-Agent","CloudClean-Windows");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::UserVerifiedRedirectPolicy);
    auto *reply = m_http.get(req);
    m_reply = reply;
    reply->setReadBufferSize(256*1024);
    connect(reply,&QNetworkReply::redirected,this,[this,reply,package](const QUrl &next){
        // 只允许发布附件跳转至 GitHub 自有下载域名，不接受任意镜像或降级 HTTP。
        if (package && next.scheme() == "https" && next.port(443) == 443 && next.userInfo().isEmpty()
            && (next.host() == "release-assets.githubusercontent.com" || next.host() == "objects.githubusercontent.com"))
            reply->redirectAllowed();
        else { m_bad=true; reply->abort(); }
    });
    connect(reply,&QNetworkReply::readyRead,this,&ReleaseClient::consume);
    connect(reply,&QNetworkReply::finished,this,[this,reply,package] {
        if (reply->isOpen() && reply->bytesAvailable()) consume();
        m_inactivity.stop();
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error=m_timedOut ? QNetworkReply::TimeoutError : reply->error();
        const auto after=reply->rawHeader("Retry-After").trimmed();
        bool numeric=false;
        int hint=after.toInt(&numeric);
        if (!numeric && !after.isEmpty()) {
            const auto date=QDateTime::fromString(QString::fromLatin1(after),Qt::RFC2822Date);
            hint=date.isValid() ? int(qBound(qint64(0),QDateTime::currentDateTimeUtc().secsTo(date)+1,qint64(16))) : 16;
        }
        const bool limited=reply->rawHeader("X-RateLimit-Remaining")=="0";
        const bool ok=!m_cancelled && !m_bad && error==QNetworkReply::NoError && status==200;
        const char *stage=package ? "download" : "metadata";
        m_reply=nullptr;
        reply->deleteLater();
        if (!ok) {
            discardDownload();
            const int delay=(m_bad || m_cancelled) ? 0 : retryDelay(m_attempt,status,error,hint,limited);
            // 日志不含本机路径、请求头、响应正文、凭据或带签名的下载地址。
            qWarning().noquote()<<"update utc="<<QDateTime::currentDateTimeUtc().toString(Qt::ISODate)
                <<"stage="<<stage<<"attempt="<<m_attempt<<"http="<<status<<"qt="<<error
                <<"bytes="<<m_received<<"cancelled="<<m_cancelled<<"rejected="<<m_bad
                <<"retry_ms="<<delay<<"github_request_id="<<reply->rawHeader("X-GitHub-Request-Id").left(60);
            if (delay) { m_backoff.start(delay); return; }
            if (m_cancelled) {
                emit failed(QCoreApplication::translate("CloudClean","更新已取消。"));
                return;
            }
        }
        if (package) {
            // 校验前只写同目录临时文件。取消、断网、内容被替换时均不覆盖目标。
            if (ok && m_received == m_asset.size && m_hash.result() == m_asset.sha256) {
                if (m_file.commit()) { emit saved(m_file.fileName()); return; }
                qWarning()<<"update stage=download failure=commit code="<<int(m_file.error());
            } else if (ok) {
                qWarning()<<"update stage=download failure=integrity expected_bytes="<<m_asset.size
                          <<"received="<<m_received<<"sha256_match="<<(m_hash.result()==m_asset.sha256);
                discardDownload();
            }
            emit failed(QCoreApplication::translate("CloudClean", "下载中断、写入失败或 SHA-256 校验不符，未保存更新包。"));
            return;
        }
        const auto state = ok ? parse(m_metadata,m_current,m_asset) : Invalid;
        if (ok && state==Invalid) qWarning()<<"update stage=metadata failure=invalid-release bytes="<<m_received;
        if (state == Invalid) emit failed(QCoreApplication::translate("CloudClean", "无法获取有效的正式版，请稍后重试或查看发布页。"));
        else emit checked(state == Available);
    });
}
