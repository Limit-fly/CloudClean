// SPDX-License-Identifier: GPL-3.0-only
#include "core/ReleaseClient.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVersionNumber>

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

void ReleaseClient::check(const QString &current)
{
    if (m_reply) return;
    m_current = current;
    m_asset = {};
    m_metadata.clear();
    request(QUrl("https://api.github.com/repos/" + project + "/releases/latest"),false);
}

void ReleaseClient::download(const QString &path)
{
    if (m_reply || m_asset.size <= 0) return;
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly)) {
        emit failed(QCoreApplication::translate("CloudClean", "无法写入更新包，请检查保存位置。"));
        return;
    }
    m_hash.reset();
    request(m_asset.url,true);
}

void ReleaseClient::cancel()
{
    if (m_reply) m_reply->abort();
}

void ReleaseClient::consume()
{
    if (!m_reply || m_bad) return;
    const auto bytes = m_reply->readAll();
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
    m_bad = false;
    m_received = 0;
    QNetworkRequest req(url);
    req.setTransferTimeout(30000);
    req.setMaximumRedirectsAllowed(3);
    req.setRawHeader("User-Agent","CloudClean-Windows");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::UserVerifiedRedirectPolicy);
    auto *reply = m_http.get(req);
    m_reply = reply;
    reply->setReadBufferSize(256*1024);
    connect(reply,&QNetworkReply::redirected,this,[reply,package](const QUrl &next){
        // 只允许发布附件跳转至 GitHub 自有下载域名，不接受任意镜像或降级 HTTP。
        if (package && next.scheme() == "https" && next.port(443) == 443 && next.userInfo().isEmpty()
            && (next.host() == "release-assets.githubusercontent.com" || next.host() == "objects.githubusercontent.com"))
            reply->redirectAllowed();
        else reply->abort();
    });
    connect(reply,&QNetworkReply::readyRead,this,&ReleaseClient::consume);
    connect(reply,&QNetworkReply::finished,this,[this,reply,package] {
        if (reply->isOpen() && reply->bytesAvailable()) consume();
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = !m_bad && reply->error() == QNetworkReply::NoError && status == 200;
        m_reply = nullptr;
        reply->deleteLater();
        if (package) {
            // 校验前只写同目录临时文件。取消、断网、内容被替换时均不覆盖目标。
            if (ok && m_received == m_asset.size && m_hash.result() == m_asset.sha256) {
                if (m_file.commit()) { emit saved(m_file.fileName()); return; }
            } else {
                m_file.cancelWriting();
                m_file.commit(); // 丢弃临时文件并关闭设备
            }
            emit failed(QCoreApplication::translate("CloudClean", "下载中断、写入失败或 SHA-256 校验不符，未保存更新包。"));
            return;
        }
        const auto state = ok ? parse(m_metadata,m_current,m_asset) : Invalid;
        if (state == Invalid) emit failed(QCoreApplication::translate("CloudClean", "无法获取有效的正式版，请稍后重试或查看发布页。"));
        else emit checked(state == Available);
    });
}
