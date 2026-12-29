// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/WindowScene.h"
#include "ui/widgets/ThemeCanvas.h"
#include "app/Theme.h"
#include <QApplication>
#include <QDynamicPropertyChangeEvent>
#include <QPainter>
#include <cstring>
#include "ui/widgets/SceneRaster.h"
#include <QtConcurrent/QtConcurrentRun>

WindowScene::WindowScene(QWidget *parent) : QWidget(parent)
{
    setProperty("themeCanvas",true);
    parent->installEventFilter(this);
    // 拖动窗口时先复用缓存，尺寸稳定后再异步计算。最多一个任务，旧结果不可覆盖新选择。
    m_settle.setSingleShot(true);
    m_settle.setInterval(100);
    connect(&m_settle,&QTimer::timeout,this,&WindowScene::rebuild);
    connect(&m_render,&QFutureWatcher<QImage>::finished,this,[this] {
        if (m_pending!=m_request) {
            if (!m_settle.isActive()) rebuild();
            return;
        }
        const auto result=m_render.result();
        if (!result.isNull()) {
            m_backdrop=QPixmap::fromImage(result);
            update();
        }
    });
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
    const auto property=e->type()==QEvent::DynamicPropertyChange ?
        static_cast<QDynamicPropertyChangeEvent *>(e)->propertyName() : QByteArray();
    const bool changed=property=="sceneState" || property=="scenePicture";
    if (changed || property=="sceneLimit" || e->type()==QEvent::Resize ||
        e->type()==QEvent::DevicePixelRatioChange || e->type()==QEvent::Show) {
        ++m_request;
        if (changed) {
            m_backdrop={};
            m_time=0;
        }
        if (changed || e->type()==QEvent::Resize) {
            m_effects={};
            m_next={};
        }
        if (Theme::dynamic()) m_settle.start();
        else m_settle.stop();
        update();
    }
    if (changed || e->type()==QEvent::Show) sync();
    if (e->type()==QEvent::Hide) m_timer.stop();
    return QWidget::event(e);
}

void WindowScene::rebuild()
{
    if (m_render.isRunning() || !Theme::dynamic() || !isVisible() || size().isEmpty()) return;
    const auto opts=Theme::current();
    const auto image=opts.scene.picture.isNull() ? ThemeCanvas::background(opts.preset).toImage()
                                                  : opts.scene.picture;
    const auto pixels=SceneRaster::target(size(),devicePixelRatioF(),opts.scene.limit);
    m_pending=m_request;
    // 只向工作线程传值，不访问 QWidget、QPixmap 或可变的主题全局状态。
    m_render.setFuture(QtConcurrent::run(SceneRaster::render,image,pixels,size(),opts.dark));
}

void WindowScene::tick()
{
    sync();
    if (!running() || size().isEmpty()) return;
    m_time+=qMin<qint64>(200,m_elapsed.restart())*Theme::current().scene.rate();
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
        // 首次显示或更换插画时先画小缓存，后台完成后无缝切换到物理分辨率。
        const auto opts=Theme::current();
        const auto image=opts.scene.picture.isNull() ? ThemeCanvas::background(opts.preset).toImage()
                                                      : opts.scene.picture;
        if (image.isNull()) return;
        m_backdrop=QPixmap::fromImage(SceneRaster::render(image,size().scaled(800,540,Qt::KeepAspectRatio),
                                                          size(),opts.dark));
    }
    QPainter p(this);
    // 只合成图层透明度，不为每个滑块刻度重新缩放原图。
    const auto opts=Theme::current();
    if (opts.scene.background) {
        p.fillRect(rect(),opts.dark ? QColor("#081224") : QColor("#F7FBFF"));
        p.setOpacity(1.-opts.scene.background/100.);
    }
    p.drawPixmap(rect(),m_backdrop);
    p.setOpacity(1.);
    if (!m_effects.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(rect(),m_effects);
    }
}
