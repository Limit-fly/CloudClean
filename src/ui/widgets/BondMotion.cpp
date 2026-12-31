// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/BondMotion.h"
#include <QRegion>
#include <array>
#include <cmath>

namespace BondMotion {
namespace {
constexpr double tau=6.283185307179586;
constexpr double sx=550./800,sy=412./600;
double smooth(double a,double b,double x)
{
    const double f=qBound(0.,(x-a)/(b-a),1.);
    return f*f*(3-2*f);
}
double band(double x,double a,double b,double c,double d)
{
    return smooth(a,b,x)*(1-smooth(c,d,x));
}

// 在 800 × 600 原画坐标下取样。背景两张侧脸与中央人物比例不同，
// 分别限定活动发束，发根、眉眼和贴脸的细线不随风场整体平移。
Bend outline(double x,double y)
{
    if (x<256) {
        const double side=band(x,-20,28,61,85)*band(y,92,185,260,301);
        const double bangs=band(x,85,126,193,231)*band(y,74,135,156,176);
        const double curl=band(x,128,150,175,196)*band(y,405,454,477,497);
        return {{6*side+4*bangs+7*curl,-7*side-3*bangs-3*curl}};
    }
    if (x>545) {
        const double tips=band(x,739,761,795,823)*band(y,38,130,236,284);
        const double brow=176+10*smooth(673,730,x);
        const double bangs=band(x,555,611,690,735)*band(y,97,156,brow-20,brow);
        const double side=band(x,559,568,575,579)*band(y,256,362,412,448);
        const double curl=band(x,550,574,606,643)*band(y,424,454,471,489);
        return {{6*tips+5*bangs+5*side+7*curl,-6*tips-3*bangs-2*side-5*curl}};
    }
    if (y<224) {
        // 银发两束沿肩头下垂，颈部与胸前珠串之间留出静止边界。
        const double loose=band(y,136,183,207,223);
        const double left=band(x,322+15*smooth(175,196,y),342,346,355)*loose;
        const double right=band(x,416,426,433,441)*loose;
        const double fringe=band(x,320,342,416,435)*band(y,67,86,94,100);
        const double back=band(x,449,464,490,516)*band(x-.55*y,357,370,384,398)
                          *band(y,111,159,176,197);
        return {{4*left+5*right+2.8*fringe+3*back,-2*left-3*right-1.6*fringe-2*back}};
    }
    if (y<502) {
        // 两只宽袖的肘部和手腕固定，布褶越靠近尖角越轻快，避免带动刀柄和腰结。
        const double left=band(x,271+43*smooth(360,459,y),293+34*smooth(338,461,y),336,349)
                          *band(y,249,350,437,486);
        const double edge=511-48*smooth(320,474,y);
        const double wrist=461-30*smooth(306,357,y);
        const double right=band(x,wrist,wrist+18,edge-17,edge)
                           *band(y,250,360,436,492);
        const double tip=band(x,423,436,442,461)*band(y,386,431,460,483);
        return {{7*left+7*qMax(right,tip),-5*left-5*qMax(right,tip)},ArtworkMotion::BondSleeve};
    }
    return {};
}

struct Star {
    double x,y,r,travelX,travelY;
    double offsetX=0,offsetY=0;
};
// 对应原画中的蓝白色圆形星光。靠近发梢和画框的光斑只做短距离漂移。
constexpr Star stars[]={
    {51,415,11,15,22},{102,460,12.5,18,20},{6,468,16,14,26},
    {98,528,7,13,21},{16,566,14,18,21},{749,375,16,17,23},
    {660,436,9,16,23},{768,500,16.5,13,17,0,-16},{795,10,14,11,9},
    {788,106,10,8,14},{756,278,11.5,9,13,6},{75,290,11,7,12,-13}
};

struct View {
    double ox,oy,dx,dy;
    explicit View(const QImage &image,const QRectF &v)
        :ox(v.x()/sx),oy(v.y()/sy),dx(v.width()/(sx*image.width())),dy(v.height()/(sy*image.height())) {}
    QRect bounds(const QImage &image,double x,double y,double r) const
    {
        return QRectF((x-r-ox)/dx,(y-r-oy)/dy,2*r/dx,2*r/dy).toAlignedRect().intersected(image.rect());
    }
};

QRgb blend(QRgb a,QRgb b,int weight)
{
    const auto mix=[weight](int lo,int hi){return (lo*(256-weight)+hi*weight+128)>>8;};
    return qRgb(mix(qRed(a),qRed(b)),mix(qGreen(a),qGreen(b)),mix(qBlue(a),qBlue(b)));
}

// 夜空的蓝、红通道差明显大于发丝。限制在两侧的天空，不触碰衣领、题字及标志。
int sky(QRgb color,double x,double y)
{
    if ((x>600 && y>514) || (x<160 && y<22)) return 0;
    if (y<300 && x>89 && x<720) return 0;
    const int blue=qBlue(color)-qRed(color);
    return qBound(0,(blue-28)*32,256);
}
}

Bend at(float x,float y,const QRectF &visible)
{
    auto b=outline(x/sx,y/sy);
    if (b.span.isNull()) return b;
    b.span.rx()*=sx*smooth(0,14,qMin(x-visible.left(),visible.right()-x));
    b.span.ry()*=sy*smooth(0,15,qMin(y-visible.top(),visible.bottom()-y));
    return b;
}

QPointF wave(float x,float y,bool sleeve,float angle)
{
    // 同一阵风从左到右掠过，厚袖滞后，发尾带少量更快的二次摆动。
    const float delay=.012f*x+.017f*y+(sleeve?.84f:0.f);
    const float gust=4*angle-delay;
    const float flutter=(sleeve?.065f:.15f)*std::sin(7*angle-1.51f*delay-.026f*x);
    return {.69f*std::sin(gust)+.23f*std::sin(2*angle-.71f*delay)+flutter,
            .72f*std::sin(gust+.68f)+.19f*std::cos(2*angle-.51f*delay)+flutter};
}

void clearStars(QImage &base,const QRectF &visible)
{
    const View v(base,visible);
    for (const auto &s:stars) {
        // 旧光晕比小光点自身宽得多，清除范围按绝对宽度向外扩展，
        // 让边缘平滑接回原画的天空，避免光点移走后留下暗圈。
        const double outer=s.r+33;
        const auto rect=v.bounds(base,s.x,s.y,outer);
        if (rect.isEmpty()) continue;
        const QRgb night=s.y<322 ? qRgb(32,57,101) : s.x<150 ? qRgb(28,48,88) : qRgb(37,53,88);
        for (int j=rect.top();j<=rect.bottom();++j) {
            auto *row=reinterpret_cast<QRgb *>(base.scanLine(j));
            const double y=v.oy+(j+.5)*v.dy,b=(y-s.y)/s.r;
            for (int i=rect.left();i<=rect.right();++i) {
                const double x=v.ox+(i+.5)*v.dx,a=(x-s.x)/s.r;
                const auto color=row[i];
                const double d=a*a+b*b;
                if (d*s.r*s.r>outer*outer || (x>600 && y>514)) continue;
                const bool core=d<1.55 && qBlue(color)>180 && qBlue(color)+8>=qRed(color);
                const int alpha=core ? 256 : sky(color,x,y);
                if (alpha) row[i]=blend(color,night,qRound(alpha*(1-smooth(s.r+6,outer,s.r*std::sqrt(d)))));
            }
        }
    }
}

void starlight(QImage &frame,const QRectF &visible,double cycle,QRegion &dirty)
{
    // 使用距离平方索引光晕，避免对大分辨率的每个发光像素重复求根。
    struct Glow { int opacity; QRgb color; };
    static const auto lut=[] {
        std::array<Glow,512> values{};
        for (int i=0;i<512;++i) {
            const double r=std::sqrt(i/512.)*2.8;
            values[i].opacity=qRound(256*(.56*(1-smooth(.84,1.12,r))+.44*(1-smooth(.61,2.8,r))));
            values[i].color=blend(qRgb(241,251,255),qRgb(89,170,255),qRound(256*smooth(40,114,i)));
        }
        return values;
    }();
    const View v(frame,visible);
    const double t=cycle*tau;
    constexpr int count=int(std::size(stars));
    for (int i=0;i<count+52;++i) {
        const bool main=i<count;
        const double seed=i*2.39996;
        const double a=t+seed;
        const double z=i*.618034-std::floor(i*.618034);
        const Star s=main ? stars[i] : Star{i%2 ? 642+150*z : 6+125*z,
            280+226*std::abs(std::cos(i*2.716)),.8+1.4*std::abs(std::sin(i*1.126)),12,19};
        const double x=s.x+s.offsetX+s.travelX*std::sin(a);
        const double y=s.y+s.offsetY+s.travelY*std::cos(a);
        const double pulse=.5+.5*std::sin((3+i%4)*t+seed+.4*std::cos(a));
        const double opacity=main ? .48+.52*pulse : .08+.9*pulse*pulse;
        const auto rect=v.bounds(frame,x,y,s.r*2.8);
        if (rect.isEmpty()) continue;
        dirty+=rect;
        const double step=512./(s.r*s.r*2.8*2.8);
        for (int j=rect.top();j<=rect.bottom();++j) {
            auto *row=reinterpret_cast<QRgb *>(frame.scanLine(j));
            const double py=v.oy+(j+.5)*v.dy,b=py-y;
            for (int k=rect.left();k<=rect.right();++k) {
                const double px=v.ox+(k+.5)*v.dx,u=px-x;
                const int index=int((u*u+b*b)*step);
                if (index>=512) continue;
                const int alpha=sky(row[k],px,py);
                if (!alpha) continue;
                // 小星在亮度高峰露出十字星芒，光心仍沿同一条轨迹连续移动。
                double intensity=lut[index].opacity;
                if (!main && i%3==0) {
                    const double ray=1-smooth(0,.34,qMin(std::abs(u),std::abs(b))/s.r);
                    intensity=qMax(intensity,256*ray*pulse*(1-smooth(26,512,index)));
                }
                const int weight=qRound(intensity*opacity*alpha/256.);
                const auto color=main ? lut[index].color : qRgb(203,231,255);
                row[k]=blend(row[k],color,weight);
            }
        }
    }
}
}
