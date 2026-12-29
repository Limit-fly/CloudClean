#pragma once

#include <QPoint>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;

/**
 * @brief 网易云音乐风格的红色顶栏：Logo、前进/后退、搜索框、用户信息与窗口控制按钮。
 *
 * 由于主窗口为无边框窗口（FramelessWindowHint），顶栏同时承担拖动窗口与双击最大化的职责。
 */
class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(QWidget *parent = nullptr);

    void setBackEnabled(bool enabled);
    void setForwardEnabled(bool enabled);
    void setUserName(const QString &name);
    void clearSearch();

signals:
    void backClicked();
    void forwardClicked();
    void searchChanged(const QString &text);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    void toggleMaximize();

    QPushButton *m_backButton = nullptr;
    QPushButton *m_forwardButton = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QPushButton *m_minButton = nullptr;
    QPushButton *m_maxButton = nullptr;
    QPushButton *m_closeButton = nullptr;
    QLabel *m_avatarLabel = nullptr;
    QLabel *m_userLabel = nullptr;

    bool m_manualDrag = false;
    QPoint m_dragOffset;
};
