// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QPointer>
#include <QTimer>

struct ReleaseAsset {
    QString version, name;
    QUrl url;
    QByteArray sha256;
    qint64 size = 0;
};

// 不收集本机数据。启动时可选检查更新，只有用户确认才下载本项目的正式包。
class ReleaseClient : public QObject {
    Q_OBJECT
public:
    explicit ReleaseClient(QObject *parent=nullptr);
    // 仅网络瞬态错误重试；返回 0 表示必须立即失败。
    static int retryDelay(int attempt, int status, QNetworkReply::NetworkError error,
                          int retryAfter=0, bool limited=false);
    static QString version() { return QStringLiteral("1.11.0"); }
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
#ifdef CLOUDCLEAN_TESTS
    friend struct ReleaseClientProbe;
#endif
    void request(const QUrl &url, bool package);
    void startAttempt();
    void discardDownload();
    QTimer m_backoff, m_inactivity;
    bool m_timedOut=false;
    QUrl m_url;
    int m_attempt=0;
    bool m_package=false, m_cancelled=false;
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
