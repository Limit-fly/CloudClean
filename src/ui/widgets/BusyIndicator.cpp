#include "ui/widgets/BusyIndicator.h"

#include <QPainter>

BusyIndicator::BusyIndicator(QWidget *parent)
    : QWidget(parent)
    , m_color(QStringLiteral("#EC4141"))
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_timer.setInterval(16);
    connect(&m_timer, &QTimer::timeout, this, &BusyIndicator::advance);
}

void BusyIndicator::setColor(const QColor &color)
{
    m_color = color;
    update();
}

void BusyIndicator::setDiameter(int diameter)
{
    m_diameter = qMax(12, diameter);
    updateGeometry();
    update();
}

void BusyIndicator::start()
{
    if (!m_timer.isActive()) {
        m_timer.start();
    }
    update();
}

void BusyIndicator::stop()
{
    m_timer.stop();
    update();
}

QSize BusyIndicator::sizeHint() const
{
    return QSize(m_diameter, m_diameter);
}

void BusyIndicator::advance()
{
    m_angle = (m_angle + 9) % 360;
    update();
}

void BusyIndicator::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const qreal penWidth = qMax(2.0, m_diameter / 11.0);
    const QRectF rect(penWidth / 2.0 + 1, penWidth / 2.0 + 1,
                      m_diameter - penWidth - 2, m_diameter - penWidth - 2);
    QColor track = m_color;
    track.setAlpha(45);
    painter.setPen(QPen(track, penWidth, Qt::SolidLine, Qt::RoundCap));
    painter.drawEllipse(rect);

    painter.translate(width() / 2.0, height() / 2.0);
    painter.rotate(m_angle);
    painter.translate(-width() / 2.0, -height() / 2.0);
    painter.setPen(QPen(m_color, penWidth, Qt::SolidLine, Qt::RoundCap));
    painter.drawArc(rect, 0, 100 * 16);
}

void BusyIndicator::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_timer.isActive()) {
        m_timer.start();
    }
}

void BusyIndicator::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    m_timer.stop();
}
