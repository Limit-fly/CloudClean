#pragma once

#include <QWidget>

class CleanHistory;
class QLabel;
class QPushButton;
class QStackedWidget;
class QListWidget;
struct HistoryRecord;

/**
 * @brief 清理记录页面：按时间倒序展示垃圾清理与注册表清理的历史结果。
 * 数据来自 CleanHistory（JSON 文件），只读展示 + 清空功能。
 */
class HistoryPage : public QWidget {
    Q_OBJECT
public:
    explicit HistoryPage(CleanHistory *history, QWidget *parent = nullptr);

    /// 重新读取历史文件并刷新列表（每次进入页面或完成清理后调用）。
    void reload();

private:
    void load(bool clear);
    void rebuild(const QVector<HistoryRecord> &records);
    void onClearClicked();

    CleanHistory *m_history = nullptr;
    QLabel *m_captionLabel = nullptr;
    QPushButton *m_clearButton = nullptr;
    QStackedWidget *m_stack = nullptr;
    QListWidget *m_list = nullptr;
    bool m_loading=false, m_reload=false;
};
