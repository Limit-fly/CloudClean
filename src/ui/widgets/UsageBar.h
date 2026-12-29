#pragma once

#include <QColor>
#include <QWidget>

/**
 * @brief 圆角进度条（侧边栏 C 盘容量卡片与硬件概览实时指标使用）。
 */
class UsageBar : public QWidget {
    Q_OBJECT
public:
    explicit UsageBar(QWidget *parent = nullptr);

    void setValue(double percent); ///< 0~100
    double value() const { return m_value; }
    void setBarColor(const QColor &color);
    void setTrackColor(const QColor &color);
    void setBarHeight(int height);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    double m_value = 0.0;
    QColor m_barColor;
    QColor m_trackColor;
    int m_barHeight = 6;
};
