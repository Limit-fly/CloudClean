// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/WindowScene.h"
#include "ui/widgets/ThemeCanvas.h"
#include "app/Theme.h"
#include "app/WorkPools.h"
#include <QApplication>
#include <QDynamicPropertyChangeEvent>
#include <QPainter>
#include <cstring>
#include "ui/widgets/SceneRaster.h"
#include <QtConcurrent/QtConcurrentRun>

WindowScene::WindowScene(QWidget *parent) : QWidget(parent),m_player(this,true)
{
    setProperty("themeCanvas",true);
    parent->installEventFilter(this);
    // 拖动窗口时先复用缓存，尺寸稳定后再异步计算。最多一个任务，旧结果不可覆盖新选择。
    m_settle.setSingleShot(true);
    m_settle.setInterval(100);
    connect(&m_settle,&QTimer::timeout,this,&WindowScene::rebuild);
    connect(&m_render,&QFutureWatcherBase::finished,this,[this] {
        if (m_pending!=m_request) {
            if (!m_settle.isActive()) rebuild();
            return;
        }
        const auto result=m_render.result();
        if (!result.first.isNull()) {
            m_backdrop=result.first;
            const auto o=Theme::current();
            if (Artwork::layered(o.preset) && o.scene.picture.isNull() && !result.second.isEmpty())
                m_player.reset(o.preset,m_backdrop,result.second);
            else m_player.reset();
            m_ready=m_pending;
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
            m_player.reset();
            if (!Theme::dynamic()) m_backdrop={};
            m_time=0;
        }
        if (changed || e->type()==QEvent::Resize) {
            m_effects={};
            m_next={};
        }
        if (Theme::dynamic()) m_settle.start(changed ? 16 : 100);
        else m_settle.stop();
        update();
    }
    if (property=="sceneMotion") {
        m_effects={};
        m_next={};
        update();
    }
    if (changed || property=="sceneMotion" || e->type()==QEvent::Show) sync();
    if (e->type()==QEvent::Hide) m_timer.stop();
    return QWidget::event(e);
}

void WindowScene::rebuild()
{
    if (m_render.isRunning() || !Theme::dynamic() || !isVisible() || size().isEmpty()) return;
    const auto opts=Theme::current();
    const auto pixels=SceneRaster::target(size(),devicePixelRatioF(),opts.scene.limit);
    m_pending=m_request;
    // 只向工作线程传值，不访问 QWidget、QPixmap 或可变的主题全局状态。
    m_render.setFuture(QtConcurrent::run(WorkPools::themes(),[opts,pixels,logical=size()] {
        const auto image=SceneRaster::source(opts.preset,opts.scene.picture);
        const int id=opts.scene.picture.isNull() ? opts.preset : -1;
        auto rendered=SceneRaster::render(image,pixels,logical,opts.dark,id);
        // 资源解码失败时显示已有插画，不能沿用上一主题的轨迹。
        if (rendered.isNull())
            return qMakePair(SceneRaster::render(SceneRaster::source(4),pixels,logical,opts.dark),QRectF());
        const auto region=SceneRaster::crop(image.size(),pixels,id);
        return qMakePair(rendered,QRectF(double(region.x())/image.width(),double(region.y())/image.height(),
                                         double(region.width())/image.width(),double(region.height())/image.height()));
    }));
}

void WindowScene::tick()
{
    sync();
    if (!running() || size().isEmpty()) return;
    m_time+=qMin<qint64>(200,m_elapsed.restart())*Theme::current().scene.rate();
    if (m_player.enabled()) {
        if (m_ready==m_request && Theme::current().scene.background<100)
            m_player.advance(m_time*.001);
        return;
    }
    if (Artwork::layered(Theme::current().preset) && Theme::current().scene.picture.isNull()) return;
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
    if (size().isEmpty()) return;
    if (!Theme::dynamic()) {
        // 根窗口的系统调色板可能仍缓存上一个主题，底色与文字必须同时切换。
        QPainter(this).fillRect(rect(),Theme::background());
        return;
    }
    // 只合成已准备好的缓存。切换期间沿用上一帧，首次加载以主题底色过渡。
    QPainter p(this);
    if (m_backdrop.isNull()) {
        p.fillRect(rect(),Theme::current().dark ? QColor("#081224") : QColor("#F7FBFF"));
        return;
    }
    // 只合成图层透明度，不为每个滑块刻度重新缩放原图。
    const auto opts=Theme::current();
    if (opts.scene.background) {
        p.fillRect(rect(),opts.dark ? QColor("#081224") : QColor("#F7FBFF"));
        p.setOpacity(1.-opts.scene.background/100.);
    }
    const auto &frame=m_player.frame();
    p.drawImage(rect(),opts.motion && !frame.isNull() ? frame : m_backdrop);
    if (m_player.enabled()) SceneRaster::shade(p,size(),opts.dark);
    p.setOpacity(1.);
    if (!m_effects.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(rect(),m_effects);
    }
}
