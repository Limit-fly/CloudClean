#include "app/Theme.h"
#include "ui/widgets/UsageBar.h"

#include <QPainter>
#include <QPainterPath>

UsageBar::UsageBar(QWidget *parent)
    : QWidget(parent)
    , m_barColor(QStringLiteral("#EC4141"))
    , m_trackColor(QStringLiteral("#ECECEF"))
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void UsageBar::setValue(double percent)
{
    percent = qBound(0.0, percent, 100.0);
    if (qFuzzyCompare(percent + 1.0, m_value + 1.0)) {
        return;
    }
    m_value = percent;
    update();
}

void UsageBar::setBarColor(const QColor &color)
{
    m_barColor = color;
    update();
}

void UsageBar::setTrackColor(const QColor &color)
{
    m_trackColor = color;
    update();
}

void UsageBar::setBarHeight(int height)
{
    m_barHeight = qMax(2, height);
    updateGeometry();
    update();
}

QSize UsageBar::sizeHint() const
{
    return QSize(120, m_barHeight);
}

void UsageBar::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);

    const qreal h = m_barHeight;
    const qreal w = width();
    const qreal y = (height() - h) / 2.0;

    // 轨道
    painter.setBrush(m_trackColor.alpha()==255 ? Theme::ink(m_trackColor) : m_trackColor);
    painter.drawRoundedRect(QRectF(0, y, w, h), h / 2.0, h / 2.0);

    // 进度填充（非零时至少保留一个圆点宽度，避免极窄的圆角矩形看起来断裂）
    if (m_value > 0.0 && w > 0.0) {
        const qreal fillWidth = qMax(h, w * m_value / 100.0);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, y, w, h), h / 2.0, h / 2.0);
        painter.setClipPath(clip);
        painter.setBrush(m_barColor == Qt::white ? m_barColor : Theme::ink(m_barColor));
        painter.drawRoundedRect(QRectF(0, y, fillWidth, h), h / 2.0, h / 2.0);
    }
}
