#pragma once
#include "core/LargeFiles.h"
#include <QWidget>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;
class FolderMap;

// 左侧按需展开目录，右侧按当前节点的大小比例绘制文件和子目录。
class DiskUsageView : public QWidget {
    Q_OBJECT
public:
    explicit DiskUsageView(QWidget *parent = nullptr);
    void setScan(const DiskScan &scan);
private:
    void expand(QTreeWidgetItem *item);
    void select(QTreeWidgetItem *item);
    QTreeWidgetItem *row(int index);
    DiskScan m_data;
    QTreeWidget *m_tree;
    FolderMap *m_map;
    QLabel *m_path;
};
