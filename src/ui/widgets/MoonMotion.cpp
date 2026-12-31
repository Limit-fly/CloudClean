// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/MoonMotion.h"
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <cmath>

namespace MoonMotion {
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

// 以原图像素描出发束和布料的摆动范围。肩甲、发髻、脸、手和护腕均留出静止边界。
Bend outline(double x,double y)
{
    if (x<600 && y>680) {
        // 深色宽袖在肘部和手腕处固定，袖缘比上臂更随风。
        const double free=smooth(696,992,y)*band(x,178,254,478,548+12*smooth(800,900,y));
        const double fold=band(y,678,746,820,975)*band(x,222,285,425,530);
        return {{23*free+5*fold,-9*free-11*fold},true};
    }
    if (x>942 && x<1210 && y>810) {
        // 浅色袖口沿斜向护腕垂下，右边界随袖褶向内收，避开腰背。
        const double hem=smooth(842,1058,y);
        const double left=987+62*hem;
        const double right=1184-27*hem;
        const double width=band(x,left-13,left+22,right-29,right+22);
        return {{19*hem*width,-10*smooth(842,952,y)*width},true};
    }
    if (x>551 && x<763 && y>382 && y<505) {
        const double lock=band(y,380,412,428,454)*band(x,561,615,681,750);
        return {{6*lock,8*lock}};
    }
    if (x>752 && x<956 && y>562 && y<775) {
        // 脸旁的长束只在下颌以下摆动，末端收在交叠的手臂之后。
        const double strand=820+.41*(y-584);
        const double movement=band(y,578,657,697,745)*band(x,qMax(strand-28,790.+38*smooth(604,650,y)),
                                                           strand-5,strand+15,qMin(strand+48,920.));
        return {{11*movement,-4*movement}};
    }
    if (x>1228 && x<1560 && y>474) {
        const double length=smooth(480,800,y);
        const double loose=smooth(1235+48*smooth(773,1050,y),1320+38*length,x);
        const double low=smooth(854,985,y);
        const double tips=1-smooth(1440+43*length-62*low,1547-57*low,x);
        const double amount=loose*tips*(.5*smooth(478,567,y)+.5*length);
        // 逆光发丝横穿月缘，沿月盘切线摆动，避免月亮边缘随头发伸缩。
        const double depth=smooth(670,868,y);
        const double tangent=std::atan2(x-981.,y-347.)*(1-.79*depth);
        const double radius=amount*(20+17*length);
        return {{radius*std::cos(tangent),-radius*std::sin(tangent)}};
    }
    return {};
}

QPainterPath goldenLeaf(bool lobed)
{
    QPainterPath leaf;
    leaf.moveTo(-1,0);
    if (lobed) {
        leaf.cubicTo(-.47,-.08,-.35,-.65,.28,-.82);
        leaf.lineTo(.5,-.67); leaf.lineTo(.66,-.73);
        leaf.quadTo(1,-.52,.97,-.21); leaf.lineTo(.57,-.04);
        leaf.lineTo(.99,.09); leaf.quadTo(.99,.59,.59,.72);
        leaf.lineTo(.39,.63); leaf.lineTo(.26,.76);
        leaf.cubicTo(-.32,.65,-.56,.1,-1,0);
    } else {
        leaf.cubicTo(-.46,-.34,-.15,-.81,1,-.18);
        leaf.cubicTo(.14,.62,-.5,.53,-1,0);
    }
    leaf.closeSubpath();
    return leaf;
}
}

Bend at(float x,float y,const QRectF &visible)
{
    auto b=outline(x*1920./550,y*1080./309);
    if (b.span.isNull()) return b;
    b.span.rx()*=550./1920*smooth(0,25,qMin(x-visible.left(),visible.right()-x));
    b.span.ry()*=309./1080*smooth(0,19,qMin(y-visible.top(),visible.bottom()-y));
    return b;
}

float breeze(float x,float y,bool sleeve,float angle)
{
    // 共用一阵风，越到发梢相位越迟；宽袖惯性更大，压低高频分量。
    const float delay=.023f*y+.007f*x+(sleeve?.7f:0.f);
    return .68f*std::sin(4*angle-delay)+.22f*std::sin(2*angle-.58f*delay)
           +(sleeve?.09f:.19f)*std::sin(7*angle-1.37f*delay+.012f*x);
}

void leaves(QPainter &p,double cycle,QRegion &dirty)
{
    static const auto narrow=goldenLeaf(false),fan=goldenLeaf(true);
    const auto transform=p.transform();
    // 近大远小，落速随深度变化。纵向周期在画面外闭合，不再横穿整幅画。
    for (int i=0;i<90;++i) {
        const double z=fract(.618034*i+.37);
        const double u=fract(cycle+fract(i*.434179));
        const double phase=tau*(u*(2+i%3)+fract(i*.317));
        const double y=-15+339*u+(2.4+z)*std::sin(phase);
        // 两侧额外的落叶穿过下半幅，避免大部分被人物遮挡。
        const double origin=i<72 ? 550*fract(i*.754878+.123) : (i%2 ? 438 : 8)+86*fract(i*.383);
        const double x=origin+(.5+z)*(54*(u-.5)+12*std::sin(phase)+5*std::sin(phase*2));
        const double r=1.65+4.25*z*z;
        if (x<-10 || x>560 || y<-10 || y>319) continue;
        // 叶子在人物身后淡出，脸部和相接的手不被前景粒子遮挡。
        const double mask=band(x,151,169,387,421)*smooth(27,57,y);
        const double body=band(x,62,101,401,437)*smooth(99,128,y);
        const double alpha=(1-qMax(mask,body))*(.48+.49*z);
        if (alpha<=.005) continue;
        const double tilt=.23+.77*std::abs(std::cos(phase*1.5+i));
        const QPointF pos(x,y);
        const double pad=1.6*r;
        dirty+=transform.mapRect(QRectF(x-pad,y-pad,2*pad,2*pad)).toAlignedRect().adjusted(-2,-2,2,2);
        p.save();
        p.translate(pos);
        p.rotate(19+42*std::sin(phase)+360*u*(1+i%2)+i*137);
        p.scale(r,r*tilt);
        p.setOpacity(alpha);
        QLinearGradient gold(0,-.72,.24,.62);
        gold.setColorAt(0,QColor("#FFF0A5"));
        gold.setColorAt(.43,QColor(i%3 ? "#FFBD40" : "#FFDA60"));
        gold.setColorAt(1,QColor("#C26518"));
        p.setBrush(gold);
        p.setPen(Qt::NoPen);
        p.drawPath(i%3==0 ? fan : narrow);
        if (z>.45) {
            p.setPen(QPen(QColor(255,237,157,194),.075,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(QPointF(-1.22,.05),QPointF(.52,-.08));
        }
        p.restore();
    }
}
}
