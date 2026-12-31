// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/PortraitMotion.h"
#include "app/Artwork.h"
#include <QPainter>
#include <QRegion>
#include <cmath>

namespace PortraitMotion {
namespace {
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

// 以下轮廓在 1920 × 1080 预览坐标内标注。人物头顶紧贴画面上沿，
// 只动外层短发和刘海，不让整个头部的宽高随风变化。
Bend emberOutline(double x,double y)
{
    if (y<402 && x>633 && x<1290) {
        // 两眉高度不同，只有眉心上方的一小束发尖能垂到更低的位置。
        const double between=band(x,844,877,889,919);
        const double end=253-20*smooth(870,940,x)+24*between;
        const double fringe=band(x,772,825,953,1016)*band(y,77,205,end-26,end);
        // 左侧碎发在肩上的小鸟上方收住。右侧发尾向外翻起，耳坠固定。
        const double wisps=band(x,638,689,725,771)*band(y,55,174,218,252);
        const double side=band(x,743,757,763,780)*band(y,203,294,346,392);
        const double edge=1075+44*smooth(297,391,y);
        const double bob=band(x,edge,edge+73,1202,1265)*band(y,65,218,310,395);
        const double lift=smooth(170,337,y);
        const double flyaway=band(x,1147,1195,1223,1270)*band(y,82,134,170,217);
        return {{8.5*fringe+8*wisps+4*side+(4+6*lift)*bob,
                 -2.5*fringe-4*wisps-2*side-(4+10*lift)*bob-6*flyaway}};
    }
    if (y>690 && x>1125 && x<1462) {
        // 蓬袖从肩线向下逐渐放开，沿弧形袖带收紧。袖带下方的布料独立摆动。
        const double seam=986-92*smooth(1261,1382,x);
        const double inner=1148+55*smooth(867,978,y);
        const double puff=band(x,inner,inner+66,1287,1400)*band(y,707,825,seam-71,seam-6);
        const double lower=band(x,1233,1272,1364,1448)*smooth(seam+46,seam+133,y);
        return {{16*puff+13*lower,-12*puff+5*lower},ArtworkMotion::PortraitCloth};
    }
    return {};
}

Bend dawnOutline(double x,double y)
{
    if (y>110 && y<434 && x>864 && x<1320) {
        // 留出两眉的高低差，越接近眉峰越早收住。发顶和耳朵都不参与形变。
        const double end=280-46*smooth(1025,1108,x);
        const double fringe=band(x,945,989,1072,1160)*band(y,136,208,end-20,end);
        const double swept=band(x,1071,1118,1153,1184)*band(y,136,187,210,236);
        // 左脸旁发束向内弯。沿脸颊分段收窄，避免插值影响眼角和下巴。
        // 下巴边缘额外保留一个网格间距，避免小尺寸预览取整后跨过轮廓。
        const double cheek=967+40*smooth(318,407,y)+10*smooth(381,425,y);
        const double lock=band(x,cheek-88,cheek-48,cheek-22,cheek)*band(y,138,274,353,429);
        const double flyaway=band(x,1243,1259,1275,1311)*band(y,194,264,315,359);
        const double ends=band(x,1202,1220,1238,1266)*band(y,288,311,330,354);
        return {{9*fringe+5*swept+12*lock+11*flyaway+7*ends,
                 -3*fringe-4*swept-5*lock-5*flyaway-3*ends}};
    }
    if (x>963 && x<1111 && y>496 && y<724) {
        // 无袖原画只有肩巾末端能随风。避开手指和领口，保持肩部固定。
        const double inner=977+31*smooth(603,712,y);
        const double outer=1075+32*smooth(618,679,y);
        const double towel=band(x,inner,inner+25,outer-34,outer)*band(y,500,660,683,722);
        const double fold=smooth(1000,1069,x);
        return {{(8+6*fold)*towel,-(4+6*fold)*towel},ArtworkMotion::PortraitCloth};
    }
    return {};
}

// 根据原画中前景物件的位置预留整个光晕，避免发光点扫过脸或手。
double visibility(bool dawn,double x,double y,double radius)
{
    if (dawn) {
        const double left=889-283*smooth(381,576,y)-18*smooth(650,885,y);
        const double right=1290+141*smooth(389,585,y)+130*smooth(599,825,y);
        const double portrait=smooth(radius,radius+56,qMax(left-x,x-right));
        const double bottle=smooth(radius,radius+46,qMax(879-y,304-x));
        return portrait*bottle;
    }
    const double right=1260+164*smooth(535,890,y);
    const double person=smooth(radius,radius+64,qMax(635-x,x-right));
    const double logo=smooth(radius,radius+47,qMax(x-201,y-206));
    return person*logo;
}
}

Bend at(int id,float x,float y,const QRectF &visible)
{
    const auto outline=id==Artwork::Dawn ? dawnOutline : emberOutline;
    auto bend=outline(x*1920./550,y*1080./309);
    if (bend.span.isNull()) return bend;
    // 只抑制裁切边界的法向位移，超宽屏和窄窗口共用同一幅画稿。
    bend.span.rx()*=550./1920*smooth(0,17,qMin(x-visible.left(),visible.right()-x));
    bend.span.ry()*=309./1080*smooth(0,16,qMin(y-visible.top(),visible.bottom()-y));
    return bend;
}

QPointF wave(float x,float y,bool cloth,float angle)
{
    // 风从左侧吹过。发束间有相位差，衣料的高频响应更小。
    const float delay=.012f*(x-200)+.014f*(y-60)+(cloth?.78f:0.f);
    const float gust=4*angle-delay;
    const float flutter=(cloth?.06f:.17f)*std::sin(7*angle-1.62f*delay-.071f*x);
    return {.68f*std::sin(gust)+.21f*std::sin(2*angle-.62f*delay)+flutter,
            .69f*std::sin(gust+.52f)+.23f*std::cos(2*angle-.67f*delay)+flutter};
}

void dust(int id,QPainter &p,double cycle,QRegion &dirty)
{
    const bool dawn=id==Artwork::Dawn;
    p.save();
    p.scale(550./1920,309./1080);
    const auto transform=p.transform();
    // 固定各层浮尘的初始位置，采样顺序不影响画面。近处的虚焦光斑升得更快。
    for (int i=0;i<74;++i) {
        const double z=fract(i*.618034+.27);
        const double u=fract(cycle+i*.392317+.0341*i*i);
        const double phase=tau*(u*(1+i%3)+.343*i);
        const double origin=dawn ? (i%2 ? 1324 : 35) : (i%2 ? 1285 : 18);
        const double x=origin+(dawn && i%2==0 ? 795 : 568)*fract(i*.73139+.017*i*i)
                      +(u-.5)*(105+151*z)+(13+19*z)*std::sin(phase);
        const bool soft=i%5==0;
        const double y=45+995*fract(i*.56381)+(.5-u)*(210+139*z+(soft ? 78 : 0))
                      +13*std::sin(phase*.5+3*i);
        const double radius=soft ? 23+17*z : 7+15*z;
        const double pulse=.5+.5*std::sin(tau*(u*(3+i%4)+.293*i)+.53*std::sin(phase));
        const double fade=smooth(0,.115,qMin(u,1-u))*visibility(dawn,x,y,radius);
        const double alpha=fade*(.14+.85*pulse*pulse)*(soft ? .64 : 1.);
        if (alpha<.004) continue;
        const auto bounds=transform.mapRect(QRectF(x-radius,y-radius,2*radius,2*radius))
                              .toAlignedRect().adjusted(-2,-2,2,2);
        if (!bounds.intersects(p.window())) continue;
        dirty+=bounds;
        p.setOpacity(alpha);
        const QPointF center(x,y);
        QRadialGradient glow(center,radius);
        glow.setColorAt(0,soft ? QColor(255,213,154,197) : QColor(255,250,209));
        glow.setColorAt(soft ? .34 : .11,dawn ? QColor(255,234,159,190) : QColor(255,212,140,175));
        glow.setColorAt(.52,dawn ? QColor(255,205,102,64) : QColor(255,171,82,53));
        glow.setColorAt(1,QColor(255,148,60,0));
        p.setBrush(glow);
        p.drawEllipse(center,radius,radius);
        if (!soft) {
            p.setBrush(QColor(255,245,205,232));
            p.drawEllipse(center,.14*radius,.14*radius);
        }
    }
    p.restore();
}
}
