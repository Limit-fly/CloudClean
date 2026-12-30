// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QCache>
#include <QFutureWatcher>
#include <QImage>
#include <QPixmap>

class QTreeWidget;

// 每个列表独立缓存。工作线程只解码 QImage，所有 QPixmap 操作都在界面线程完成。
class UninstallIcons final : public QObject {
public:
    enum { SourceRole = Qt::UserRole + 1 };
    explicit UninstallIcons(QTreeWidget *view);
    QPixmap request(const QStringList &sources);
    static QImage extract(QString source);

private:
    void dispatch();
    QCache<QString, QPixmap> m_icons{256};
    QStringList m_pending, m_active;
    QFutureWatcher<QList<QImage>> m_worker;
    bool m_scheduled = false;
};
