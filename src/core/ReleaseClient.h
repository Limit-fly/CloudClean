// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QPointer>

struct ReleaseAsset {
    QString version, name;
    QUrl url;
    QByteArray sha256;
    qint64 size = 0;
};

// 不收集本机数据。只在用户主动点击后连接本项目的 GitHub Releases。
class ReleaseClient : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    static QString version() { return QStringLiteral("1.3.0"); }
    enum State { Invalid, Current, Available };
    static State parse(const QByteArray &json, const QString &current, ReleaseAsset &asset);
    void check(const QString &current = version());
    void download(const QString &path);
    void cancel();
    ReleaseAsset release() const { return m_asset; }
signals:
    void checked(bool available);
    void progress(int percent);
    void saved(const QString &path);
    void failed(const QString &message);
private:
    void request(const QUrl &url, bool package);
    void consume();
    QNetworkAccessManager m_http;
    QPointer<QNetworkReply> m_reply;
    ReleaseAsset m_asset;
    QString m_current;
    QByteArray m_metadata;
    QSaveFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0;
    bool m_bad = false;
};
