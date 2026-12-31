// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/FrostMotion.h"
#include <QPainter>
#include <QRegion>
#include <cmath>

namespace FrostMotion {
namespace {
using namespace ArtworkMotion;
constexpr double tau=6.283185307179586;
double smooth(double a,double b,double x)
{
    const double f=qBound(0.,(x-a)/(b-a),1.);
    return f*f*(3-2*f);
}
double band(double x,double a,double b,double c,double d)
{
    return smooth(a,b,x)*(1-smooth(c,d,x));
}

// 在 1920 × 1080 原画上沿发丝和流苏的边缘取点。逐行内插左右边界，
// 不让矩形或椭圆形的位移区域越过肩线、领口和护腕。
struct Slice { double y,left,right; };
template<int N> double ribbon(double x,double y,const Slice (&rows)[N],double feather)
{
    if (y<=rows[0].y || y>=rows[N-1].y) return 0;
    for (int i=1;i<N;++i) {
        const auto &a=rows[i-1],&b=rows[i];
        if (y>b.y) continue;
        const double f=(y-a.y)/(b.y-a.y);
        const double l=a.left+f*(b.left-a.left),r=a.right+f*(b.right-a.right);
        return smooth(0,feather,qMin(x-l,r-x));
    }
    return 0;
}

Bend outline(double x,double y)
{
    // 左侧水带从灯下向画面中央卷起，右侧水花沿袖外上扬。
    if (x<840 && y>770) {
        const double crest=band(x,58,105,137,184+154*smooth(844,906,y))*band(y,779,832,926,976);
        const double surface=smooth(810+125*smooth(0,225,x),879+148*smooth(0,225,x),y)
                              *(1-smooth(698,815,x+66*(1-smooth(973,1060,y))));
        const double strength=qMax(crest,surface);
        if (strength>0) return {{12*strength,9*strength},FrostWater};
    }
    if (x>1715 && y>592) {
        const double edge=1795-64*smooth(726,830,y)+96*smooth(925,1070,y);
        const double strength=smooth(edge,edge+72,x)*smooth(597,694,y);
        if (strength>0) return {{13*strength,11*strength},FrostWater};
    }
    if (x<1060 && y>183) {
        // 发根留在耳饰后方；发梢分三束延伸至前景水带，再逐渐收住。
        static constexpr Slice locks[]={{291,1011,1011},{383,896,1042},{457,792,1040},
            {504,604,1011},{528,462,1006},{558,410,906},{606,401,848},
            {664,342,807},{733,201,797},{830,141,771},{888,202,760},
            {947,288,726}};
        // 与水带相交前先把位移平滑降到零，避免发丝在水面附近折断。
        const double end=smooth(270,390,x);
        const double rear=ribbon(x,y,locks,55)*smooth(291,481,y)*(1-smooth(768+39*end,843+90*end,y));
        const double stray=band(x,900,953,983,1025)*band(y,185,221,259,289);
        const double hair=qMax(stray,rear);
        if (hair>0) {
            // 经过立柱的发束主要沿竖直方向起伏，拐向下方的长发末端以横摆为主。
            const double tail=smooth(682,908,y);
            const double free=.28+.72*smooth(0,452,1018-x);
            const double trailing=smooth(725,900,y)*smooth(165,340,x);
            return {{-(3+16*trailing)*hair*free,(24-15*tail)*hair*free},FrostHair};
        }
    }
    if (x>1188 && x<1734 && y>538) {
        // 上束向右挑出，下束顺着斜襟悬垂。只让穗端起伏，镶边保持原位。
        static constexpr Slice silk[]={{540,1494,1494},{598,1498,1574},{681,1484,1650},
            {766,1476,1734},{807,1466,1704},{856,1442,1634},{912,1400,1567},
            {970,1342,1551},{1010,1307,1541},{1049,1266,1457},{1090,1210,1427}};
        const double fringe=ribbon(x,y,silk,38)*smooth(549,692,y);
        if (fringe>0) {
            const double down=smooth(767,970,y);
            const double tip=smooth(0,135,x-1497+down*196);
            return {{-fringe*(6+10*down+4*tip),fringe*(7+14*tip-12*down)},FrostFringe};
        }
    }
    // 两侧袖管的褶皱跟随同一阵风，肩部和环形袖饰处留出缓冲。
    if (x>715 && x<1000 && y>638) {
        const double cuff=901+.40*(x-770);
        const double sleeve=band(x,775-.21*(y-784),848-.21*(y-784),915,998)
                            *band(y,666,827,cuff-42,cuff+20);
        return {{-15*sleeve,8*sleeve},FrostSleeve};
    }
    if (x>1525 && y>921) {
        const double sleeve=band(x,1530,1611,1695,1730+74*smooth(925,1070,y))
                            *smooth(975-.26*(x-1600),1094-.26*(x-1600),y);
        return {{-14*sleeve,6*sleeve},FrostSleeve};
    }
    return {};
}
}

Bend at(float x,float y,const QRectF &visible)
{
    auto b=outline(x*1920./550,y*1080./309);
    if (b.span.isNull()) return b;
    // 只收紧裁切边缘的法向分量，避免放大最后一行或一列。
    b.span.rx()*=550./1920*smooth(0,16,qMin(x-visible.left(),visible.right()-x));
    b.span.ry()*=309./1080*smooth(0,18,qMin(y-visible.top(),visible.bottom()-y));
    return b;
}

QPointF wave(float x,float y,ArtworkMotion::Material type,float angle)
{
    if (type==ArtworkMotion::FrostWater) {
        // 右侧水带近乎竖直，沿水带分别传播长波、短波和小幅回波。
        const bool right=x>360;
        const float u=right ? y : x,v=right ? x : y;
        const float crest=6*angle+.086f*u-.033f*v;
        const float ripple=11*angle+.17f*u+.07f*v;
        const float back=4*angle-.047f*u+.094f*v;
        const float along=.67f*std::cos(crest)+.25f*std::cos(back);
        const float lift=.66f*std::sin(crest)+.26f*std::sin(ripple)+.18f*std::sin(back);
        return right ? QPointF(lift,along) : QPointF(along,lift);
    }
    const bool cloth=type==ArtworkMotion::FrostSleeve,fringe=type==ArtworkMotion::FrostFringe;
    const float lag=cloth ? 1.2f : fringe ? .38f : 0.f;
    const float delay=.024f*(295-x)+.016f*(y-83)+lag;
    const float gust=4*angle-delay;
    const float flutter=(cloth ? .06f : .19f)*std::sin(7*angle-1.6f*delay+(fringe ? .11f*x : .036f*y));
    const float breeze=.66f*std::sin(gust)+.24f*std::sin(2*angle-.6f*delay);
    return {breeze+flutter,.73f*std::sin(gust+.49f)+.18f*std::cos(2*angle-.6f*delay)+flutter};
}

QVector<Mote> lift(QImage &base,const QRectF &visible)
{
    // 光斑跨过竖直窗框和立柱。沿同一列上下取色还原背景，只提取高于背景的亮度。
    // 坐标覆盖截图中的蓝色光团、细小亮点和半透明冰片。
    struct Spot { int x,y,rx,ry; };
    static constexpr Spot spots[]={
        {425,317,34,33},{421,360,15,13},{395,579,38,31},{402,216,15,12},
        {70,14,13,17},{276,4,9,10},{166,139,10,12},{788,125,9,11},
        {860,159,19,18},{893,240,21,23},{945,318,9,8},{64,402,9,9},
        {330,406,7,5},{698,404,8,11},{743,382,6,8},{66,485,10,11},
        {77,534,7,7},{485,496,12,10},{518,520,21,10},{732,480,14,6},
        {276,569,7,9},{438,604,7,7},{239,679,22,12},{217,733,20,19},
        {346,714,11,8},{315,792,15,11},{206,868,9,8},{1864,132,12,10},
        {1906,437,9,9},{1885,594,13,14},{1736,674,9,8},{1755,680,14,9}
    };
    const double sx=base.width()/visible.width(),sy=base.height()/visible.height();
    QVector<Mote> result;
    for (int i=0;i<int(std::size(spots));++i) {
        const auto &s=spots[i];
        const double cx=(s.x*550./1920-visible.x())*sx,cy=(s.y*309./1080-visible.y())*sy;
        const double rx=s.rx*550./1920*sx,ry=s.ry*309./1080*sy;
        const auto rect=QRectF(cx-rx,cy-ry,2*rx,2*ry).toAlignedRect().intersected(base.rect());
        if (rect.isEmpty() || rect.height()>=base.height()-1) continue;
        QImage light(rect.size(),QImage::Format_ARGB32_Premultiplied);
        if (light.isNull()) continue;
        const int top=rect.top()-1,bottom=rect.bottom()+1;
        for (int y=rect.top();y<=rect.bottom();++y) {
            auto *row=reinterpret_cast<QRgb *>(base.scanLine(y));
            auto *out=reinterpret_cast<QRgb *>(light.scanLine(y-rect.top()));
            const double f=double(y-top)/(bottom-top);
            for (int x=rect.left();x<=rect.right();++x) {
                const QRgb a=base.pixel(x,top<0 ? bottom : top);
                const QRgb b=base.pixel(x,bottom>=base.height() ? top : bottom);
                const QRgb original=row[x];
                const double u=(x+.5-cx)/rx,v=(y+.5-cy)/ry;
                const double edge=1-smooth(.78,1.,qMax(std::abs(u),std::abs(v)));
                auto liftChannel=[&](int c,int lo,int hi){
                    return qRound(edge*qMax(0.,c-lo-(hi-lo)*f-2));
                };
                const int r=liftChannel(qRed(original),qRed(a),qRed(b));
                const int g=liftChannel(qGreen(original),qGreen(a),qGreen(b));
                const int blue=liftChannel(qBlue(original),qBlue(a),qBlue(b));
                out[x-rect.left()]=qRgba(r,g,blue,qMax(r,qMax(g,blue)));
                row[x]=qRgb(qRed(original)-r,qGreen(original)-g,qBlue(original)-blue);
            }
        }
        result.append({{visible.x()+rect.x()/sx,visible.y()+rect.y()/sy,
                        rect.width()/sx,rect.height()/sy},light,i});
    }
    return result;
}

void drift(QPainter &p,const QVector<Mote> &motes,double cycle,QRegion &dirty)
{
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    for (const auto &m:motes) {
        const int i=m.index;
        const double phase=cycle*(1+i%2)+.5+std::fmod(i*.381966,1.);
        const double u=phase-std::floor(phase);
        const double angle=tau*cycle*(2+i%3)+i*1.31;
        const auto center=m.area.center();
        // 在灯座和人物附近缩短行程，避免冰片横穿暖光或面部。
        const double travel=center.x()>250 || (center.x()<90 && center.y()>178) ? 29 : 63+i%5*5;
        const auto rect=m.area.translated((.5-u)*travel+2*std::sin(angle),
                                          (u-.5)*13+4*std::sin(angle+.6));
        const double fade=smooth(0,.14,qMin(u,1-u));
        p.setOpacity(fade*(.83+.17*std::cos(angle)));
        p.drawImage(rect,m.texture);
        dirty+=p.transform().mapRect(rect).toAlignedRect().adjusted(-2,-2,2,2);
    }
    p.restore();
}
}
