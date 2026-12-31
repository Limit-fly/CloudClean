// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/VillageMotion.h"
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <cmath>

namespace VillageMotion {
namespace {
constexpr double tau=6.283185307179586;
double fract(double x) { return x-std::floor(x); }
double smooth(double a,double b,double x)
{
    const double f=qBound(0.,(x-a)/(b-a),1.);
    return f*f*(3-2*f);
}

}

Fire burn(int i,double age)
{
    // 飞行进度从画面外开始。三类叶子分别烧至消失、带火飞出和后半程才点燃。
    const double seed=fract(.3719*i+.13);
    const int kind=i%3;
    const double start=kind==0 ? .04+.21*seed : kind==1 ? .12*seed : .43+.39*seed;
    const double duration=kind==0 ? .41+.18*fract(i*.719) : kind==1 ? 1.76+.7*seed : 2.6;
    const double u=qBound(0.,(age-start)/duration,1.);
    const double lit=smooth(start,start+.065,age);
    const double heat=lit*(.29+.71*smooth(0,.40,u))*(1-smooth(.82,1,u));
    return {u,heat,lit*(1-smooth(start+duration-.02,start+duration+.08,age))};
}

namespace {
double visibility(double x,double y,double size)
{
    // 让叶片、火舌和尾部余烬在人物轮廓前渐隐，而非直接裁断。
    auto clear=[&](double l,double t,double r,double b) {
        const double d=qMax(qMax(l-x,x-r),qMax(t-y,y-b));
        return smooth(3.8*size,3.8*size+12,d);
    };
    const double heads=clear(50,143,135,221)*clear(425,184,493,253)*clear(418,270,471,310);
    // 其余人物保留原来的发丝动效，前景火叶尽量绕开五官。
    auto face=[&](double cx,double cy,double rx,double ry) {
        const double u=(x-cx)/rx,v=(y-cy)/ry;
        return smooth(.65,1.65,u*u+v*v);
    };
    return heads*face(213,63,35,41)*face(312,78,34,33)*face(110,98,19,22)
                *face(403,141,17,18)*face(486,150,17,19)*face(504,134,15,16);
}

QPainterPath maple()
{
    // 叶柄朝左，叶尖朝风的去向。内凹的叶缘在翻转时仍能辨认。
    QPainterPath path;
    path.addPolygon(QPolygonF{{-.7,0},{-.84,-.38},{-.54,-.32},{-.59,-.55},{-.25,-.38},
        {-.2,-.91},{.02,-.66},{.15,-.73},{.19,-.36},{.53,-.52},{.49,-.28},
        {1,0},{.47,.25},{.54,.44},{.15,.34},{.11,.76},{-.02,.63},{-.24,.89},
        {-.25,.35},{-.64,.56},{-.56,.31},{-.87,.4}});
    path.closeSubpath();
    return path;
}

void blade(QPainter &p,double cut,double tilt,double roll)
{
    static const QPainterPath leaf=maple();
    p.save();
    p.rotate(roll);
    p.scale(1,tilt);
    // 火线从叶柄推进至尖端。烧过的叶肉和叶脉同时消失，不缩放整片叶子。
    // 平移渐变起点，复用 Qt 的固定色标缓存。
    QLinearGradient red(cut,0,cut+2.48,0);
    red.setColorAt(0,QColor(255,94,0,0));
    red.setColorAt(.024,QColor("#ffdb45"));
    red.setColorAt(.065,QColor("#ff5414"));
    red.setColorAt(.10,QColor("#f8240b"));
    red.setColorAt(.62,QColor("#e01809"));
    red.setColorAt(1,QColor("#a50811"));
    p.fillPath(leaf,red);
    if (cut<-.65) {
        p.setPen(QPen(QColor("#8b2516"),.06,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(QPointF(cut,0),QPointF(-.63,0));
    }
    p.setPen(QPen(QColor(255,174,65,195),.047,Qt::SolidLine,Qt::RoundCap));
    if (cut<.71) p.drawLine(QPointF(qMax(-.67,cut+.06),0),QPointF(.77,0));
    if (cut<-.43) {
        p.drawLine(QPointF(-.36,0),QPointF(-.11,-.59));
        p.drawLine(QPointF(-.36,0),QPointF(-.13,.56));
    }
    p.restore();
}

void flame(QPainter &p,double heat,double phase)
{
    // 火舌受横风牵引，叶片翻面时热气仍朝上升。用两层曲线区分外焰和明亮焰芯。
    p.save();
    p.scale(heat,heat);
    const double flicker=std::sin(phase),curl=std::cos(.57*phase);
    const double tip=-1.5-.34*flicker;
    p.rotate(10+13*curl);
    QPainterPath fire;
    fire.moveTo(.23,.19);
    fire.cubicTo(-.27,.76,-.7,.02,-1.42,.04+.25*curl);
    fire.quadTo(-1.01,-.32,-.74,-.22);
    fire.cubicTo(-.85,-.62,-1.42,-.44,tip,-1.19+.35*curl);
    fire.cubicTo(-1.08,-.78,-.74,-1.12,-.37,-.53);
    fire.quadTo(-.22,-.85,-.46,-1.14-.18*flicker);
    fire.cubicTo(.02,-.85,.5,-.17,.23,.19);
    QLinearGradient color(0,.18,-.84,-1.04);
    color.setColorAt(0,QColor("#ffcd27"));
    color.setColorAt(.38,QColor("#ff7306"));
    color.setColorAt(1,QColor(255,44,0,209));
    p.fillPath(fire,color);
    QPainterPath core;
    core.moveTo(.14,.14);
    core.cubicTo(-.24,.32,-.5,-.19,-.86,-.46+.21*flicker);
    core.quadTo(-.49,-.47,-.22,-.23);
    core.quadTo(-.06,-.37,-.14,-.62);
    core.quadTo(.23,-.19,.14,.14);
    p.fillPath(core,QColor("#fff29a"));
    p.restore();
}
}

void leaves(QPainter &p,double cycle,QRegion &dirty)
{
    const auto matrix=p.transform();
    // 远景先画；每片叶子的速度、入场位置、翻转和燃点彼此错开。
    constexpr int count=96;
    for (int i=0;i<count;++i) {
        const double depth=(i+.5)/count;
        const double age=fract(cycle*(1+(i%5<2))+.619137*i+.21);
        const auto fire=burn(i,age);
        if (fire.consumed>=1 && fire.sparks<=0) continue;
        const double wind=tau*(age*(2+i%3)+.219*i);
        const double x=-38+626*age+6*std::sin(wind);
        const double y=5+295*fract(.41837*i+.07)+16*(age-.5)
                        +(6+9*depth)*std::cos(wind)+3*std::sin(2*wind);
        const double size=2.35+4.55*depth*depth;
        const double pad=(fire.sparks>0 ? 3.5 : 1.3)*size;
        const auto area=matrix.mapRect(QRectF(x-pad,y-pad,2*pad,2*pad)).toAlignedRect().adjusted(-2,-2,2,2);
        if (!area.intersects(p.window())) continue;
        const double alpha=visibility(x,y,size)*(.76+.24*depth);
        if (alpha<.004) continue;
        dirty+=area;
        p.save();
        p.setOpacity(alpha);
        p.translate(x,y);
        p.scale(size,size);
        const double phase=tau*(age*(19+i%8)+i*.137);
        const double roll=30*std::sin(wind)+14*std::sin(wind*2+.7);
        const double cut=-1.12+2.13*fire.consumed;
        const double tilt=.29+.71*std::abs(std::sin(wind*1.5+.31*i));
        if (fire.consumed<1) blade(p,cut,tilt,roll);
        if (fire.sparks>0) {
            const double offset=qBound(-.67,cut+.08,.9);
            p.translate(offset*std::cos(roll*tau/360),offset*std::sin(roll*tau/360));
            if (fire.heat>0) {
                QRadialGradient glow(0,0,1.68);
                glow.setColorAt(0,QColor(255,166,20,169));
                glow.setColorAt(1,QColor(255,72,0,0));
                p.setBrush(glow);
                p.setOpacity(alpha*fire.heat);
                p.drawEllipse(QPointF(),1.68,1.68);
                p.setOpacity(alpha);
                flame(p,fire.heat,phase);
            }
            // 叶片烧尽后，最后一撮碎火继续随风散开。
            for (int j=0;j<3;++j) {
                const double u=fract(phase/tau*.62+j*.3333);
                p.setOpacity(alpha*fire.sparks*(1-u*u));
                p.setBrush(j==1 ? QColor("#fff5a4") : QColor("#ff8318"));
                const double r=(.115-.062*u)*(1+.56*smooth(.7,1,fire.consumed));
                p.drawEllipse(QPointF(-.31-u*(1.36+.37*j),-u*(.36+.5*j)+.19*std::sin(phase+j)),r*1.45,r);
            }
        }
        p.restore();
    }
}
}
