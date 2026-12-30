#include "core/CleanHistory.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {
constexpr int kMaxRecords = 100;
}

CleanHistory::CleanHistory(const QString &filePath)
    : m_filePath(filePath)
{
}

QVector<HistoryRecord> CleanHistory::records() const
{
    QVector<HistoryRecord> list;
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return list;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) {
        return list;
    }
    const QJsonArray array = doc.array();
    list.reserve(array.size());
    for (const QJsonValue &value : array) {
        const QJsonObject obj = value.toObject();
        HistoryRecord r;
        r.time = obj.value(QStringLiteral("time")).toString();
        r.type = obj.value(QStringLiteral("type")).toString();
        r.summary = obj.value(QStringLiteral("summary")).toString();
        r.freedBytes = static_cast<quint64>(obj.value(QStringLiteral("freedBytes")).toDouble());
        r.removedFiles = obj.value(QStringLiteral("removedFiles")).toInt();
        r.registryRemoved = obj.value(QStringLiteral("registryRemoved")).toInt();
        list.append(r);
    }
    return list;
}

void CleanHistory::add(const HistoryRecord &record)
{
    QVector<HistoryRecord> list = records();
    // 新记录排在最前面，界面直接按顺序展示。
    list.prepend(record);
    while (list.size() > kMaxRecords) {
        list.removeLast();
    }

    QJsonArray array;
    for (const HistoryRecord &r : list) {
        QJsonObject obj;
        obj.insert(QStringLiteral("time"), r.time);
        obj.insert(QStringLiteral("type"), r.type);
        obj.insert(QStringLiteral("summary"), r.summary);
        obj.insert(QStringLiteral("freedBytes"), static_cast<double>(r.freedBytes));
        obj.insert(QStringLiteral("removedFiles"), r.removedFiles);
        obj.insert(QStringLiteral("registryRemoved"), r.registryRemoved);
        array.append(obj);
    }

    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    QSaveFile file(m_filePath);
    const auto bytes=QJsonDocument(array).toJson(QJsonDocument::Indented);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        qWarning("Failed to commit cleanup history");
}

void CleanHistory::clear()
{
    QFile::remove(m_filePath);
}
