// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/WindowScene.h"
#include "ui/widgets/ThemeCanvas.h"
#include "app/Theme.h"
#include <QApplication>
#include <QDynamicPropertyChangeEvent>
#include <QPainter>
#include <cstring>

WindowScene::WindowScene(QWidget *parent) : QWidget(parent)
{
    setProperty("themeCanvas",true);
    parent->installEventFilter(this);
    m_timer.setInterval(84);
    connect(&m_timer,&QTimer::timeout,this,&WindowScene::tick);
    connect(qApp,&QApplication::applicationStateChanged,this,&WindowScene::sync);
}

void WindowScene::sync()
{
    const bool play = Theme::dynamic() && Theme::current().motion && isVisible()
        && !window()->isMinimized() && QApplication::activeWindow()==window()
        && QApplication::applicationState()==Qt::ApplicationActive;
    if (!play) m_timer.stop();
    else if (!running()) {
        m_elapsed.start();
        m_timer.start();
    }
}

bool WindowScene::eventFilter(QObject *object,QEvent *e)
{
    switch (e->type()) {
    case QEvent::WindowActivate:
    case QEvent::WindowDeactivate:
    case QEvent::WindowStateChange:
        QTimer::singleShot(0,this,&WindowScene::sync);
        break;
    default: break;
    }
    return QWidget::eventFilter(object,e);
}

bool WindowScene::event(QEvent *e)
{
    const bool changed=e->type()==QEvent::DynamicPropertyChange &&
        static_cast<QDynamicPropertyChangeEvent *>(e)->propertyName()=="sceneState";
    if (changed || e->type()==QEvent::Resize) {
        m_backdrop={};
        m_effects={};
        m_next={};
        if (changed) m_time=0;
        update();
    }
    if (changed || e->type()==QEvent::Show) sync();
    if (e->type()==QEvent::Hide) m_timer.stop();
    return QWidget::event(e);
}

void WindowScene::tick()
{
    sync();
    if (!running() || size().isEmpty()) return;
    m_time+=qMin<qint64>(200,m_elapsed.restart());
    // 特效缓冲区与显示器分辨率无关。对比前后两帧，避免整页重绘表格和文字。
    const QSize pixels=size().scaled(720,480,Qt::KeepAspectRatio);
    if (pixels!=m_next.size()) m_next=QImage(pixels,QImage::Format_ARGB32_Premultiplied);
    m_next.fill(Qt::transparent);
    QPainter p(&m_next);
    p.setRenderHint(QPainter::Antialiasing);
    ThemeCanvas::motion(p,Theme::current().preset,pixels.width(),pixels.height(),m_time*.001);
    p.end();
    QRegion dirty;
    if (m_effects.size()!=pixels) dirty=rect();
    else {
        constexpr int step=24;
        const double sx=double(width())/pixels.width(), sy=double(height())/pixels.height();
        for (int y=0;y<pixels.height();y+=step) {
            for (int x=0;x<pixels.width();x+=step) {
                const int n=qMin(step,pixels.width()-x);
                for (int r=y;r<qMin(y+step,pixels.height());++r) {
                    if (std::memcmp(m_next.constScanLine(r)+4*x,m_effects.constScanLine(r)+4*x,4*n)) {
                        // 放大插值也会影响相邻像素，四边多留一个采样点。
                        dirty+=QRectF((x-1)*sx,(y-1)*sy,(n+2)*sx,(step+2)*sy).toAlignedRect();
                        break;
                    }
                }
            }
        }
    }
    m_effects.swap(m_next);
    if (!dirty.isEmpty()) update(dirty);
}

void WindowScene::paintEvent(QPaintEvent *)
{
    if (!Theme::dynamic() || size().isEmpty()) return;
    if (m_backdrop.isNull()) {
        // 等比例居中裁切，只在切换主题或尺寸变化时重建底图和文字衬底。
        const auto image=ThemeCanvas::background(Theme::current().preset);
        if (image.isNull()) return;
        const auto target=size().boundedTo(size().scaled(1920,1200,Qt::KeepAspectRatio));
        m_backdrop=QPixmap(target);
        QPainter bg(&m_backdrop);
        bg.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto cover=image.size().scaled(target,Qt::KeepAspectRatioByExpanding);
        bg.drawPixmap(QRect(QPoint((target.width()-cover.width())/2,(target.height()-cover.height())/2),cover),image);
        // 页标题和底部提示独立保护，中段留给半透明内容卡片。
        QLinearGradient fade(0,0,0,height());
        auto tint=Theme::current().dark ? QColor("#081224") : QColor("#F7FBFF");
        auto stop=[&](double at,int alpha){ tint.setAlpha(alpha); fade.setColorAt(at, tint); };
        stop(0,0); stop(63./height(),0); stop(64./height(),215); stop(156./height(),205);
        stop(202./height(),15); stop(1.-65./height(),12); stop(1.-35./height(),208); stop(1,212);
        bg.scale(double(target.width())/width(),double(target.height())/height());
        bg.fillRect(rect(),fade);
    }
    QPainter p(this);
    p.drawPixmap(rect(),m_backdrop);
    if (!m_effects.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(rect(),m_effects);
    }
}
