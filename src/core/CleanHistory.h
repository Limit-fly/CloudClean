#pragma once

#include <QString>
#include <QVector>

/// 一条清理历史记录。
struct HistoryRecord {
    QString time;          ///< 完成时间（本地时间字符串）
    QString type;          ///< "垃圾清理" / "注册表清理"
    QString summary;       ///< 结果摘要
    quint64 freedBytes = 0;
    int removedFiles = 0;
    int registryRemoved = 0;
};

/**
 * @brief 清理历史的持久化（JSON 文件）。
 * 只保存最近 100 条记录；文件损坏时按空历史处理，不影响主流程。
 */
class CleanHistory {
public:
    explicit CleanHistory(const QString &filePath);

    QVector<HistoryRecord> records() const;
    void add(const HistoryRecord &record);
    void clear();

private:
    QString m_filePath;
};
