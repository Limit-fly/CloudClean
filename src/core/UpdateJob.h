// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/ReleaseClient.h"
#include <QTimer>
#include <QTemporaryDir>
#include <memory>

// 控制下载、准备和交接。Windows 更新助手只在收到 go 且原进程已经退出后写入程序目录。
class UpdateJob final : public QObject {
    Q_OBJECT
public:
    explicit UpdateJob(QObject *parent);
    void check();
    void install();
    void cancel();
    bool busy() const { return m_busy; }
    QString version() const { return m_client.release().version; }
    bool commit();
    static bool afterUpdate();
    static void acknowledge();
signals:
    void checked(bool available);
    void progress(int percent);
    void preparing();
    void ready();
    void failed(const QString &message);
private:
    void fail(const QString &message);
    void prepare();
    ReleaseClient m_client;
    QTimer m_poll;
    std::unique_ptr<QTemporaryDir> m_stage;
    bool m_busy = false;
    int m_ticks = 0;
};
