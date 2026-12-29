#pragma once
#include <QString>
#include <QVector>
#include <atomic>
#include <functional>

struct LargeFile {
    QString path;
    quint64 bytes;
};
// 所有目录按父节点在前的顺序存储。每个目录只保留少量最大文件用于绘图。
struct DiskFolder {
    QString name;
    int parent = -1;
    quint64 bytes = 0, files = 0, directBytes = 0;
    QVector<int> children;
    QVector<LargeFile> samples;
};
struct DiskScan {
    QString root;
    QVector<DiskFolder> folders;
    qint64 elapsedMs = 0;
    QVector<LargeFile> largest;
    quint64 visited = 0, matched = 0, skipped = 0;
    bool canceled = false;
};

// 只读扫描。逻辑大小按文件路径统计，不代表独占的物理空间。
namespace LargeFiles {
DiskScan scan(const QString &root, quint64 minimum, int limit, const std::atomic_bool &cancel,
              const std::function<void(quint64)> &progress = {});
}
