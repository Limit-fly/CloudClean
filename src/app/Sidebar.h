#pragma once

#include "core/SystemMetrics.h"

#include <QVector>
#include <QWidget>

class QButtonGroup;
class QLabel;
class QPushButton;
class UsageBar;

/**
 * @brief 左侧导航栏：功能入口 + 底部 C 盘容量卡片。
 *
 * 只负责发出 pageRequested(page) 信号，页面切换与历史栈由 MainWindow 统一编排。
 */
class Sidebar : public QWidget {
    Q_OBJECT
public:
    explicit Sidebar(QWidget *parent = nullptr);

    /// 同步当前高亮项（不发出信号）。
    void setCurrentPage(int page);

    /// 刷新底部 C 盘容量卡片。
    void setDiskUsage(const DiskUsage &usage);

    static QString pageTitle(int page);

signals:
    void languageRequested();
    void appearanceRequested();
    void pageRequested(int page);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QPushButton *addNavItem(const QString &text, const QString &iconName, int page);
    void addSectionLabel(const QString &text);

    QButtonGroup *m_group = nullptr;
    QVector<QPushButton *> m_buttons; ///< 下标即页面索引
    int m_currentPage = -1;

    QLabel *m_diskPercentLabel = nullptr;
    QLabel *m_diskFreeLabel = nullptr;
    QLabel *m_diskDetailLabel = nullptr;
    UsageBar *m_diskBar = nullptr;
};
