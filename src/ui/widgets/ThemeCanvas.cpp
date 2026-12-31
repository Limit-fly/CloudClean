// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/ThemeCanvas.h"
#include "app/Theme.h"
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include "app/WorkPools.h"
#include "ui/widgets/SceneRaster.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QEvent>
#include <QApplication>
#include <cmath>

namespace {
constexpr double tau=6.283185307179586;
double wrap(double x) {return x-std::floor(x);}

void star(QPainter &p,double x,double y,double r,QColor color)
{
    p.setBrush(color);
    p.setPen(Qt::NoPen);
    QPainterPath path;
    path.moveTo(x,y-r);
    path.quadTo(x+r*.14,y-r*.12,x+r*.80,y);
    path.quadTo(x+r*.14,y+r*.12,x,y+r);
    path.quadTo(x-r*.14,y+r*.12,x-r*.80,y);
    path.quadTo(x-r*.14,y-r*.12,x,y-r);
    p.drawPath(path);
}

void cloud(QPainter &p,double x,double y,double r,QColor color,bool face=false)
{
    p.save();
    p.translate(x,y);
    p.scale(r,r);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    QPainterPath path;
    path.moveTo(-1,.5);
    path.cubicTo(-1.73,.5,-1.88,-.57,-.83,-.48);
    path.cubicTo(-.7,-1.42,.72,-1.48,.86,-.43);
    path.cubicTo(1.68,-.65,1.94,.48,1.05,.5);
    p.drawPath(path);
    if (face) {
        p.setBrush(QColor("#203A69"));
        for(int d:{-1,1}) {
            p.drawEllipse(QPointF(d*.44,-.2),.063,.11);
            p.setBrush(QColor("#FFACAD"));
            p.drawEllipse(QPointF(d*.61,.015),.135,.06);
            p.setBrush(QColor("#203A69"));
        }
        p.setPen(QPen(QColor("#203A69"),.05,Qt::SolidLine,Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(-.14,-.18,.28,.23),180*16,180*16);
    }
    p.restore();
}

// 小云朵与纸飞机单独绘制，保留列表和按钮的点击区域。
void sky(QPainter &p,int w,int h,double t,bool mini)
{
    const auto blue=Theme::primary();
    const bool dark=Theme::current().dark;
    const int s=qMin(h,135);
    p.save();
    p.translate(w*.5,h*.5);
    if(!mini) {
        QLinearGradient g(0,-s*.5,0,s*.5);
        g.setColorAt(0,dark ? QColor("#29375E") : QColor("#BDE8FF"));
        g.setColorAt(1,dark ? QColor("#22546C") : QColor("#E2F7FF"));
        p.fillRect(QRectF(-w*.5,-h*.5,w,h),g);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FFDC80"));
        p.drawEllipse(QPointF(w*.22,-s*.20),s*.14,s*.14);
        cloud(p,-w*.44+4*std::sin(t),s*.36,s*.24,QColor(255,255,255,118));
        cloud(p,w*.4+6*std::cos(t*.72),s*.42,s*.25,QColor(255,255,255,145));
    }
    const double r=qMin(w*.15,s*.235);
    cloud(p,-.075*w,3*std::sin(t*2)+s*.08,r,Qt::white,true);
    p.setPen(QPen(blue,1.25,Qt::DashLine,Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    QPainterPath trail;
    trail.moveTo(-w*.43,s*.02);
    trail.cubicTo(-w*.42,-s*.54,w*.015,-s*.21,w*.23,-s*.16);
    p.drawPath(trail);
    p.save();
    p.translate(w*.25+std::sin(t*1.7)*3,-s*.16+std::cos(t*2)*3);
    p.rotate(-14+6*std::sin(t));
    p.setPen(Qt::NoPen);
    p.setBrush(blue);
    p.drawPolygon(QPolygonF{{-14,-7},{16,-5},{-7,10},{-5,1}});
    p.setBrush(QColor("#71E6EF"));
    p.drawPolygon(QPolygonF{{-5,1},{16,-5},{-7,10}});
    p.restore();
    star(p,-w*.32,s*.24,6+2*std::sin(t*2),QColor("#FFAD37"));
    star(p,w*.22,s*.26,5,QColor("#FF8E91"));
    p.restore();
}

void birds(QPainter &p,double w,double h,double t,QColor c)
{
    for(int i=0;i<5;++i) {
        const double phase=t*tau+i*1.7;
        const double x=wrap(t+(.06*i)+.07)*1.35*w-.18*w;
        const double y=(.21+std::sin(phase)*.065+std::abs(i-2)*.055)*h;
        const double wing=std::sin(phase*6)*4;
        QPainterPath bird;
        bird.moveTo(x-7,y+wing); bird.quadTo(x-2,y-3,x,y);
        bird.quadTo(x+3,y-4,x+7,y+wing);
        p.setPen(QPen(c,1.4,Qt::SolidLine,Qt::RoundCap));
        p.setBrush(Qt::NoBrush); p.drawPath(bird);
    }
}

// 背景插画保持原比例。粒子、翼展、扫描线和水波是独立图层，不扭曲原画。
void atmosphere(QPainter &p,int id,double w,double h,double seconds)
{
    const double t=wrap(seconds/6.);
    const double a=t*tau;
    if (id==4 || id==5 || id==10)
        birds(p,w,h,t,id==4 ? QColor(15,62,105,200) : QColor(255,249,210,231));
    if (id==4 || id==5 || id==11) {
        for(int i=0;i<35;++i) {
            const double size=(1+std::sin(a*3+i*17))*.5;
            const double x=w*wrap(.61803*i+.025*std::sin(a+i));
            const double y=h*(.72+.27*wrap(.4357*i)) + 2*std::cos(a*2+i);
            auto c=id==5?QColor("#FFE9AC"):QColor("#E3FBFF");
            c.setAlphaF(.2+.75*size);
            p.setPen(QPen(c,1.25));
            p.drawLine(QPointF(x-size*7,y),QPointF(x+size*7,y));
            if (i%4==1) star(p,x,y,5*size,c);
        }
    }
    if (id==6 || id==7) {
        for (int i=0;i<29;++i) {
            p.save();
            p.translate(w*wrap(i*.357+t*(i%2+1)+.045*std::cos(a*2+i)),
                        h*wrap(i*.736+t*(1+i%3)+.04*std::sin(a*3+i)));
            p.rotate(360*t*2+i*61);
            p.scale(1.,.3+.7*std::abs(std::sin(a*2+i)));
            p.setPen(Qt::NoPen);
            p.setBrush(id==6 ? QColor(255,200+(i%3)*20,230,231):QColor(255,79+i%5*17,43,226));
            const double r=3+i%4;
            QPainterPath petal;
            petal.moveTo(-r,0); petal.quadTo(-r*.25,-r,r,0); petal.quadTo(.2*r,r*1.3,-r,0);
            p.drawPath(petal);
            p.restore();
        }
    }
    if (id==8) {
        double x=w*t;
        QLinearGradient radar(x-w*.13,0,x,0);
        radar.setColorAt(0,Qt::transparent);
        radar.setColorAt(1,QColor(75,255,245,65));
        p.fillRect(QRectF(x-w*.13,0,w*.13,h),radar);
        p.fillRect(QRectF(x,0,1,h),QColor(124,255,255,155));
        for(int i=0;i<3;++i){
            double q=wrap(2*t+i/3.);
            p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(134,255,255,int((1-q)*200)),1.2));
            p.drawEllipse(QPointF(.5*w,.52*h),h*q*.45,h*q*.12);
        }
    }
    if (id==9) {
        // 沙丘下方的尘尾随横风向左扩散，避免盖住上方天际线。
        for (int i=0;i<10;i++) {
            const double u=wrap(t*2+i*.137);
            const double x=w*(.44-u*.46), y=h*(.72-.12*u+.045*std::sin(i*5.));
            const double r=(.045+.19*u)*h;
            QRadialGradient dust(x,y,r);
            dust.setColorAt(0,QColor(255,196,128,int(120*(1-u))));
            dust.setColorAt(1,QColor(255,152,73,0));
            p.fillRect(QRectF(x-r,y-r,2*r,2*r),dust);
        }
    }
    if (id==9 || id==8) {
        for(int i=0;i<65;i++) {
            const QPointF pos(w*wrap(i*.382-t*(i%3+1)),h*wrap(i*.575+t+.03*std::sin(a*3+i)));
            p.setPen(QPen(id==9 ? QColor(255,225,142,182) : QColor(148,248,255,111),1+i%2));
            p.drawLine(pos,pos+QPointF(id==9?6:1,-2));
        }
    }
    if (id==10 || id==11) {
        for(int i=0;i<23;++i) {
            double f=wrap(i*.471-t);
            double x=w*wrap(i*.731+.06*std::sin(a+i)),y=h*f;
            QColor glow=id==10 ? QColor("#FFF18B"):QColor("#9DFFF5");
            glow.setAlphaF(std::sin(f*3.14159));
            QRadialGradient gradient(x,y,10);
            gradient.setColorAt(0,glow); gradient.setColorAt(1,Qt::transparent);
            p.fillRect(QRectF(x-10,y-10,20,20),gradient);
            star(p,x,y,3,Qt::white);
        }
    }
}
}

void ThemeCanvas::requestPreview()
{
    if (m_role!=Preview) return;
    const auto o=Theme::current();
    const auto key=Theme::dynamic() ? QStringLiteral("preview/%1/%2").arg(o.preset).arg(o.scene.picture.cacheKey()) : QString();
    if (key==m_requested) return;
    m_requested=key;
    m_player.reset();
    m_ready=false;
    if (key.isEmpty()) { m_preview={}; return; }
    if (QPixmapCache::find(key,&m_preview)) {
        m_ready=true;
        if (Artwork::layered(o.preset) && o.scene.picture.isNull()) m_player.reset(o.preset,m_preview.toImage());
        return;
    }
    // 快速连续切换时只解码最后一个选择。QPixmap 与缓存只在 GUI 线程操作。
    QTimer::singleShot(12,this,[this,key,o] {
        if (key!=m_requested || m_ready) return;
        auto *job=new QFutureWatcher<QImage>(this);
        connect(job,&QFutureWatcherBase::finished,this,[this,job,key,o] {
            job->deleteLater();
            if (key!=m_requested) return;
            const auto image=job->result();
            m_preview=QPixmap::fromImage(image);
            if (Artwork::layered(o.preset) && o.scene.picture.isNull()) m_player.reset(o.preset,image);
            m_ready=!m_preview.isNull();
            if (m_ready) QPixmapCache::insert(key,m_preview);
            update();
        });
        job->setFuture(QtConcurrent::run(WorkPools::themes(),SceneRaster::preview,o.preset,o.scene.picture,QSize(896,560)));
    });
}

void ThemeCanvas::motion(QPainter &p,int id,double w,double h,double seconds)
{
    // 更换为自定义图片后不沿用旧图的人物和水面坐标。
    atmosphere(p,Artwork::layered(id) ? 10 : id,w,h,seconds);
}

void ThemeCanvas::panorama(QPainter &p,const QRectF &area,int id,double seconds)
{
    p.save();
    p.setClipRect(area,Qt::IntersectClip);
    p.translate(area.topLeft());
    const auto &image=m_preview;
    const double w=area.width(), h=area.height();
    if (!image.isNull()) {
        const double k=qMax(w/image.width(),h/image.height());
        const QSizeF size(image.width()*k,image.height()*k);
        const auto o=Theme::current();
        p.fillRect(QRectF(0,0,w,h),o.dark ? QColor("#081224") : QColor("#F7FBFF"));
        p.setOpacity(1.-o.scene.background/100.);
        const QRectF dest((w-size.width())/2,(h-size.height())*Artwork::verticalFocus(m_player.enabled()?id:-1),
                          size.width(),size.height());
        if (o.motion && !m_player.frame().isNull()) p.drawImage(dest,m_player.frame());
        else p.drawPixmap(dest,image,image.rect());
        if (o.motion && !m_player.enabled() && m_ready) motion(p,id,w,h,seconds);
    }
    p.restore();
}

ThemeCanvas::ThemeCanvas(Role role,QWidget *parent) : QWidget(parent),m_role(role),m_player(this)
{
    m_clock.start();
    if(role==Mascot) {
        setFixedSize(84,76);
        m_buddy=QIcon(":/brand/cloudclean.ico").pixmap(96,96);
        setAccessibleName(QCoreApplication::translate("CloudClean","云净小伙伴"));
    } else {
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    m_timer.setInterval(50);
    connect(qApp,&QApplication::applicationStateChanged,this,[this] {
        if (m_role==Preview) sync();
    });
    connect(&m_timer,&QTimer::timeout,this,[this] {
        if (window()->isMinimized() || !isVisible()) { m_timer.stop(); return; }
        // 累计相位，调速时画面连续，不因倍速提高刷新率。
        const auto dt=qMin<qint64>(m_clock.restart(),150);
        m_seconds+=dt*.001*(Theme::dynamic()?Theme::current().scene.rate():1.);
        if (m_player.enabled()) {
            if (Theme::current().scene.background<100) m_player.advance(m_seconds);
        } else update();
    });
    setProperty("themeCanvas",true);
    sync();
}

void ThemeCanvas::sync()
{
    requestPreview();
    const auto o=Theme::current();
    const bool available=m_role==Preview || o.preset==0;
    if (m_role!=Preview) setVisible(available);
    if (m_role==Mascot) setCursor(o.motion ? Qt::PointingHandCursor : Qt::ArrowCursor);
    m_timer.setInterval(Theme::dynamic()?84:50);
    if (available && o.motion && isVisible() && !window()->isMinimized() &&
        (m_role!=Preview || QApplication::applicationState()==Qt::ApplicationActive)) m_timer.start();
    else m_timer.stop();
    update();
}

void ThemeCanvas::celebrate()
{
    if (Theme::current().motion && m_role==Mascot) m_jump.restart();
}

bool ThemeCanvas::event(QEvent *e)
{
    if (e->type()==QEvent::DynamicPropertyChange) {
        const auto name=static_cast<QDynamicPropertyChangeEvent *>(e)->propertyName();
        if (name=="sceneState" || name=="sceneMotion" || name=="scenePicture") sync();
    }
    if(e->type()==QEvent::Show) {
        if (Theme::current().motion) m_timer.start();
    }
    if(e->type()==QEvent::Hide) m_timer.stop();
    if(e->type()==QEvent::MouseButtonPress || e->type()==QEvent::Enter) celebrate();
    return QWidget::event(e);
}

void ThemeCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    const auto opts=Theme::current();
    const double time=opts.motion ? m_seconds : 0.;
    const int w=width(), h=height();
    if (m_role==Mascot) {
        const double phase=m_jump.isValid() && opts.motion ? qMin(1.,m_jump.elapsed()/690.) : 1.;
        double lift=std::sin(phase*3.14159);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(32,71,146,31));
        p.drawEllipse(QPointF(w*.5,h-5),22.-lift*8.,3.);
        p.drawPixmap(QRectF(w*.5-30,h-68+2*std::sin(time*2)-lift*7,60,60),m_buddy,m_buddy.rect());
        for(int i=0;i<6;++i) {
            double phi=tau*i/6+.25;
            double r=27+phase*13;
            star(p,w*.5+r*std::cos(phi),h*.5+r*.78*std::sin(phi),
                 (i%3==0?3:0)+lift*6,QColor(i%2?"#FF9864":"#FFD145"));
        }
        return;
    }
    const double radius=Theme::corners();
    QRectF area(rect());
    if(m_role==Sidebar && h>152) area=QRectF(0,(h-152)/2,w,152);
    QPainterPath clip;
    clip.addRoundedRect(area,radius,radius);
    p.setClipPath(clip);
    if (!Theme::dynamic()) {
        if(opts.preset==0) sky(p,w,h,time,m_role==Summary);
        if (m_role==Preview && opts.preset!=0) {
            QLinearGradient gradient(0,0,w,h);
            gradient.setColorAt(0,Theme::header());
            gradient.setColorAt(1,Theme::header(true));
            p.fillRect(rect(),gradient);
            for(int i=0;i<30;++i) {
                const int x=27+i*153%qMax(1,w-54);
                if (std::abs(x-w/2)>130)
                    star(p,x,15+(i*33)%qMax(1,h-30),3+i%8,QColor(255,241,190,130));
            }
            p.drawPixmap(w/2-36,h/2-56,72,72,QIcon(":/brand/cloudclean.ico").pixmap(96,96));
            p.setPen(Qt::white);
            QFont font=p.font(); font.setPixelSize(19); font.setBold(true); p.setFont(font);
            p.drawText(QRect(0,h/2+25,w,32),Qt::AlignCenter,Theme::presetName(opts.preset));
        }
        return;
    }
    panorama(p,area,opts.preset,time);
    // 示例卡片与功能页采用相同的透明度和文字颜色，可直接对照前后层次。
    if (m_role==Preview) {
        auto card=opts.dark ? QColor("#0D182A") : QColor(Qt::white);
        card.setAlpha(opts.scene.alpha());
        p.setPen(Qt::NoPen);
        p.setBrush(card);
        const QRectF tile(12,h-58,qMin(w-24,222),46);
        p.drawRoundedRect(tile,Theme::corners(),Theme::corners());
        p.setPen(Theme::color(Theme::kText));
        auto font=p.font(); font.setBold(true); p.setFont(font);
        p.drawText(tile.adjusted(14,0,-10,0),Qt::AlignLeft|Qt::AlignVCenter,Theme::presetName(opts.preset));
    }
}
