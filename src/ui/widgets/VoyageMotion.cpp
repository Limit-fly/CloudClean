// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/VoyageMotion.h"
#include <cmath>

namespace VoyageMotion {
namespace {
constexpr double sx=550./1920,sy=344./1200;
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

// 在 1920 × 1200 原画中限定云的流向。用两层错开半周期的平流采样让
// 云团始终向右移动。靠近画框和前景时逐渐降速，网格插值也留在天空内。
Bend clouds(double x,double y)
{
    if (x<299 && y<424) {
        // 左上方的刀柄、右侧的挂绳和下方的头盔围出一片不规则的天空。
        const double edge=181+108*smooth(202,297,y)+21*(1-smooth(108,157,y));
        const double w=band(x,99,151,edge-52,edge)*band(y,86,116,375,418);
        const double lower=smooth(250,319,y);
        return {{(15+7*lower)*w,(3-6*lower)*w},ArtworkMotion::VoyageCloud};
    }
    if (x>1580 && y<415) {
        // 右上云冠在海鸥上方，长云丝向右上方延伸。避开鸟喙、手臂和前景翼尖。
        const double edge=1592+55*smooth(91,117,y)+50*smooth(137,155,y)
                          -18*smooth(217,258,y)+88*smooth(279,344,y);
        const double bottom=405-29*smooth(1786,1858,x);
        const double w=band(x,edge,edge+50,1801,1851)*band(y,81,110,bottom-35,bottom);
        const double streak=band(y+.38*(x-1785),119,155,177,209);
        return {{(17+4*streak)*w,-(2+5*streak)*w},ArtworkMotion::VoyageCloud};
    }
    return {};
}

Bend outline(double x,double y)
{
    if (x<300 || x>1580) return clouds(x,y);
    if (x<=1295 || x>=1483 || y<=166 || y>=439) return {};

    // 发根、肩膀和紫色外套固定。沿外套上缘提前收窄，防止发梢牵动袖子。
    const double left=1303+21*smooth(220,269,y)+64*smooth(286,337,y);
    const double right=1477-13*smooth(310,392,y);
    const double top=174+28*smooth(1345,1415,x)+30*smooth(1415,1472,x);
    const double w=band(x,left,left+44,right-37,right)*band(y,top,top+40,416,438);
    const double tip=smooth(1310,1410,x);
    const double curl=smooth(320,401,y);
    return {{(4+4*tip+6*curl)*w,-(6+12*tip-6*curl)*w}};
}
}

Bend at(float x,float y,const QRectF &visible)
{
    auto bend=outline(x/sx,y/sy);
    if (bend.span.isNull()) return bend;
    // 窄窗口可能截到云层中间，按可见范围收住采样，避免边缘出现色带。
    const double margin=bend.type==ArtworkMotion::VoyageCloud ? 18. : 14.;
    bend.span.rx()*=sx*smooth(0,margin,qMin(x-visible.left(),visible.right()-x));
    bend.span.ry()*=sy*smooth(0,14,qMin(y-visible.top(),visible.bottom()-y));
    return bend;
}

QPointF wave(float x,float y,float angle)
{
    const float delay=.032f*(x-375)+.014f*(y-65);
    const float breeze=4*angle-delay;
    const float flutter=.16f*std::sin(7*angle-1.55f*delay-.021f*y);
    return {.73f*std::sin(breeze+.64f)+.19f*std::cos(2*angle-.7f*delay)+flutter,
            .73f*std::sin(breeze)+.22f*std::sin(2*angle-.6f*delay)+flutter};
}

QPointF billow(float x,float y,float angle)
{
    // 两个采样层共用同一股缓慢起伏的气流。相位从左向右传递，
    // 云缘的变化略快于云心，无需加大两层间距或复制整朵云。
    const float phase=angle-.080f*x-.037f*y;
    return {.19f*std::sin(phase)+.046f*std::sin(2*phase+.092f*y),
            .58f*std::cos(phase+.096f*y)};
}

QVector<Light> lights(double cycle)
{
    // 每条轨迹连同光晕都限制在天空或海面的留白内。行程两端先淡出再循环。
    struct Lane { int left,top,width,height,count; };
    static constexpr Lane lanes[]={
        {111,284,160,129,7},{640,91,283,59,8},{724,147,49,59,2},
        {1310,90,105,93,4},{1701,103,143,187,8},{1768,280,76,107,3},
        {1764,526,78,81,3},{1759,745,79,343,7},{1383,446,37,53,1}
    };
    QVector<Light> points;
    points.reserve(48);
    int i=0;
    for (const auto &lane:lanes) {
        for (int n=0;n<lane.count;++n,++i) {
            const double u=std::fmod(cycle+.618034*i+.23,1.);
            const double z=std::fmod(.381966*i+.79,1.);
            const double travel=qMin(100.,lane.width*.81);
            const double x=lane.left+(lane.width-travel)*std::fmod(.419*i+.12,1.)+travel*u;
            const double rise=qMin(52.,lane.height*.52);
            const double y=lane.top+(lane.height-rise)*(n+.5)/lane.count+rise*(1-u)
                           +5*std::sin(tau*(u*2+.37*i));
            const double pulse=.5+.5*std::sin(tau*((3+i%4)*u+.263*i));
            const double fade=smooth(0,.14,qMin(u,1-u));
            points.push_back({{x*sx,y*sy},(6+9*z)*sx,fade*(.1+.89*pulse*pulse),i%4==0});
        }
    }
    return points;
}
}
