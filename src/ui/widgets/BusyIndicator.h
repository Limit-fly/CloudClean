#pragma once

#include <QColor>
#include <QTimer>
#include <QWidget>

/**
 * @brief 旋转弧线加载指示器（扫描 / 清理 / 硬件检测时显示）。
 */
class BusyIndicator : public QWidget {
    Q_OBJECT
public:
    explicit BusyIndicator(QWidget *parent = nullptr);

    void setColor(const QColor &color);
    void setDiameter(int diameter);
    void start();
    void stop();
    bool isSpinning() const { return m_timer.isActive(); }

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void advance();

    QTimer m_timer;
    int m_angle = 0;
    int m_diameter = 22;
    QColor m_color;
};
