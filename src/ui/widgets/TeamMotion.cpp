// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/TeamMotion.h"
#include <QPainter>
#include <QRegion>
#include <array>
#include <cmath>

namespace TeamMotion {
namespace {
using namespace ArtworkMotion;
constexpr double tau=6.283185307179586;
double fract(double x) { return x-std::floor(x); }
double smooth(double a,double b,double x)
{
    const double f=qBound(0.,(x-a)/(b-a),1.);
    return f*f*(3-2*f);
}
double band(double x,double a,double b,double c,double d)
{
    return smooth(a,b,x)*(1-smooth(c,d,x));
}

// 以 1920 × 1080 原画为基准。先固定发根、额饰和领口，再沿发束方向放开末端。
Bend outline(double x,double y)
{
    if (x<449) {
        if (y<668) {
            const double side=band(x,78,121,156,214)*band(y,401,478,568,606);
            const double bang=band(x,405,416,425,447)*band(y,438,553,609,646);
            return {{-11*side+8*bang,-17*side+3*bang}};
        }
        // 左侧前景拳头及肩甲不动，袖褶在两者之间起伏。
        const double cloth=band(x,-45,43,81,145)*band(y,682,778,827,904);
        return {{-13*cloth,9*cloth},TeamSleeve};
    }
    if (x>1390) {
        if (y<590) {
            const double top=band(x,1442,1518,1605,1681)*band(y,220,279,304,360);
            const double tip=band(x,1658-39*smooth(295,399,y),1665,1742,1790)
                             *band(y,310,389,474,545);
            return {{12*top+10*tip,-8*top-18*tip}};
        }
        const double seam=1688+.34*qMax(0.,y-778);
        const double cloth=band(x,seam,seam+48,seam+139,seam+196)*band(y,678,825,929,1000);
        return {{15*cloth,-10*cloth},TeamSleeve};
    }
    if (y<405 && x>750 && x<1094) {
        const double hair=band(x,751,805,1050,1094)*band(y,113,172,224,303);
        return {{(10+5*std::sin(x*.062))*hair,-9*hair}};
    }
    // 保留两道焰带的根部，向上逐渐增大翻卷幅度。
    if (y<422) {
        const double left=band(x,477,553,681,753)*band(y,105,178,286,409);
        const double right=band(x,1094,1177,1298,1350)*band(y,89,153,302,396);
        return {{26*(left+right),-21*(left+right)},Flame};
    }
    if (x<745 || x>1100) {
        // 悬浮的火苗与下方袖角分开，中央交叠的手臂和腰身不参与位移。
        if (y<590) {
            const double plume=(band(x,550,587,666,718)+band(x,1155,1190,1278,1319))
                                *band(y,423,471,533,589);
            return {{12*plume,-16*plume},Flame};
        }
        const double left=band(x,454,514,631,699)*band(y,598,688,812,889);
        const double right=band(x,1125,1172,1309,1385)*band(y,607,719,827,918);
        return {{-21*left+24*right,-18*left-17*right},TeamSleeve};
    }
    return {};
}

// 平铺噪声沿火焰向上输送。两层不同尺度打散焰尖，每轮恰好走完一个或两个周期。
float noise(float x,float y)
{
    static const auto table=[] {
        std::array<float,64*64> values{};
        quint32 seed=3911;
        for (float &v:values) {
            seed=1664525u*seed+1013904223u;
            v=(seed>>8)*(2.f/16777216)-1;
        }
        return values;
    }();
    const int l=int(std::floor(x)),t=int(std::floor(y));
    const float u=x-l,v=y-t,a=u*u*(3-2*u),b=v*v*(3-2*v);
    auto row=[&](int j) {
        const auto *line=table.data()+(j&63)*64;
        return line[l&63]*(1-a)+line[(l+1)&63]*a;
    };
    return row(t)*(1-b)+row(t+1)*b;
}

struct Jet {
    double x,y,drift,height,radius;
};

// 热度从外圈的透明橘光过渡到金色内焰和白热焰芯。提前预乘，逐帧只查表。
QRgb flameColor(float heat)
{
    static const auto ramp=[] {
        std::array<QRgb,256> colors{};
        for (int i=0;i<256;++i) {
            const double h=i/255.;
            const int a=qRound(45*smooth(0,.32,h)+210*smooth(.26,.50,h));
            colors[i]=qPremultiply(qRgba(255,57+qRound(197*smooth(.23,.83,h)),
                                         12+qRound(192*smooth(.48,1,h)),a));
        }
        return colors;
    }();
    return ramp[qBound(0,int(255*heat),255)];
}

void plume(QPainter &p,const Jet &jet,int index,double cycle,QRegion &dirty)
{
    const double pad=jet.radius*2.15;
    const QRectF area(jet.x+qMin(0.,jet.drift)-pad,jet.y-jet.height,
                      std::abs(jet.drift)+2*pad,jet.height);
    const auto screen=p.transform().mapRect(area).toAlignedRect();
    if (!screen.intersects(p.window())) return;
    dirty+=screen.adjusted(-2,-2,2,2);
    // 火光只占画面中的几小块，独立限制采样密度，避免在 4K 下逐像素生成整张纹理。
    const double scale=qMin(.82,p.transform().m11());
    QImage map(qMax(2,qCeil(area.width()*scale)),qMax(2,qCeil(area.height()*scale)),
               QImage::Format_ARGB32_Premultiplied);
    if (map.isNull()) return;
    map.fill(Qt::transparent);
    const float time=64*cycle,seed=11.37f*index;
    const float pulse=.085f*std::sin(13*tau*cycle+seed)+.055f*std::sin(21*tau*cycle+2*seed);
    for (int y=0;y<map.height();++y) {
        auto *line=reinterpret_cast<QRgb *>(map.scanLine(y));
        const float h=1-(y+.5f)/map.height();
        const float rise=time-h*5.6f;
        const float curl=noise(seed,time-h*3.1f)*.56f+noise(seed+3,rise)*.24f;
        const float center=jet.x-area.x()+jet.drift*h+jet.radius*h*curl;
        const float strength=1.15f-1.09f*h+.26f*noise(seed+21,rise)+pulse;
        const float edge=1-smooth(.85,1,h);
        // 根部按透明度融入原有的白热区，避免焰底出现一条平直的橙色边线。
        const int opacity=qRound(256*smooth(0,.34,h));
        const float dx=area.width()/(map.width()*jet.radius);
        const float start=(.5f*area.width()/map.width()-center)/jet.radius;
        const int left=qMax(0,int((-1.65f-start)/dx)),right=qMin(map.width(),int((1.65f-start)/dx)+1);
        for (int x=left;x<right;++x) {
            const float u=start+x*dx;
            const float eddies=.39f*noise(2.25f*u+seed,rise)+.16f*noise(4.2f*u-seed,2*rise);
            const float heat=(strength-.82f*std::abs(u)+eddies)*edge;
            if (heat<=0) continue;
            const auto color=flameColor(heat);
            line[x]=opacity==256 ? color :
                ((((color&0xff00ffu)*opacity)>>8)&0xff00ffu)
                | ((((color>>8)&0xff00ffu)*opacity)&0xff00ff00u);
        }
    }
    p.drawImage(area,map);
}

void sparks(QPainter &p,double cycle,QRegion &dirty)
{
    const double angle=tau*cycle;
    const auto transform=p.transform();
    for (int i=0;i<94;++i) {
        // 大部分火星来自两侧袖口和主焰，另有一小部分越过头顶。先亮后暗，循环接缝透明。
        const double z=fract(i*.618034+.14),seed=fract(i*.42231+.33);
        const double age=fract(cycle*(3+i%5)+i*.7417);
        const bool left=i%2==0;
        const int source=i%7;
        const double origin=source==0 ? 766+324*seed : (left ? 535 : 1162)+156*seed;
        const double base=source==0 ? 206 : source<4 ? 703+83*z : 278+88*z;
        const double distance=source==0 ? 249 : source<4 ? 480+290*seed : 321+99*z;
        const double phase=i*2.31+age*tau*(1+i%3);
        const double x=origin+(left ? -1 : 1)*age*(13+45*z)+14*std::sin(phase)+7*std::sin(phase*2.1);
        const double y=base-distance*age;
        const double f=.5+.5*std::sin(angle*(19+i%13)+4.7*i+1.2*std::sin(phase));
        const double alpha=smooth(0,.09,age)*(1-smooth(.69,1,age))*(.15+.85*f);
        const double r=(.91+2.67*z)*(.7+.55*f);
        const double pad=4.1*r;
        const auto rect=transform.mapRect(QRectF(x-pad,y-pad,2*pad,2*pad)).toAlignedRect();
        if (alpha<.012 || !rect.intersects(p.window())) continue;
        dirty+=rect.adjusted(-2,-2,2,2);
        p.save();
        p.translate(x,y);
        p.scale(r,r);
        p.rotate(24*std::cos(phase)+11*std::sin(phase*2.1));
        p.setOpacity(alpha);
        QRadialGradient glow(0,0,4);
        glow.setColorAt(0,QColor(255,145,24,181));
        glow.setColorAt(1,QColor(255,73,4,0));
        p.setBrush(glow);
        p.drawEllipse(QPointF(),4,4);
        p.setBrush(QColor("#ff902c"));
        p.drawEllipse(QPointF(0,.44),.73,1.65);
        p.setBrush(QColor("#fff4aa"));
        p.drawEllipse(QPointF(),.5,1.09);
        p.restore();
    }
}
}

Bend at(float x,float y,const QRectF &visible)
{
    auto b=outline(x*1920./550,y*1080./309);
    if (b.span.isNull()) return b;
    b.span.rx()*=550./1920*smooth(0,18,qMin(x-visible.left(),visible.right()-x));
    b.span.ry()*=309./1080*smooth(0,18,qMin(y-visible.top(),visible.bottom()-y));
    return b;
}

QPointF wave(float x,float y,ArtworkMotion::Material type,float angle)
{
    if (type==ArtworkMotion::Flame) {
        const float lift=18*angle+.14f*y-.05f*x;
        return {.53f*std::sin(lift)+.19f*std::sin(32*angle+.22f*y+.08f*x),
                .55f*std::sin(13*angle+.09f*y+.044f*x)+.17f*std::cos(lift)};
    }
    // 共用风向，布料惯性比头发大，发尖叠加较轻的二次摆动。
    const bool cloth=type==ArtworkMotion::TeamSleeve;
    const float delay=.009f*x+.018f*y+(cloth ? .92f : 0.f);
    const float wind=4*angle-delay;
    const float flutter=(cloth ? .07f : .18f)*std::sin(7*angle-1.53f*delay+.051f*x);
    return {.7f*std::sin(wind)+.21f*std::sin(2*angle-.66f*delay)+flutter,
            .74f*std::sin(wind+.6f)+.22f*std::cos(2*angle-.71f*delay)+flutter};
}

void fire(QPainter &p,double cycle,QRegion &dirty)
{
    p.save();
    p.scale(550./1920,309./1080);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    // 火焰沿原画焰带的切线伸出，细小支流与主焰独立分叉、熄灭。
    static constexpr Jet jets[]={{659,311,-131,218,47},{604,280,-29,163,27},
        {1179,325,133,270,48},{1211,249,12,185,30},{1142,209,-9,146,22},
        {664,660,-36,231,35},{604,546,-26,151,19},{1236,693,48,263,39},
        {1206,506,-19,134,21},{652,900,-44,185,30},{1250,810,36,145,24},
        {992,1042,-30,189,24},{1024,1097,59,142,24}};
    for (int i=0;i<int(std::size(jets));++i) plume(p,jets[i],i,cycle,dirty);
    sparks(p,cycle,dirty);
    p.restore();
}
}
