// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/ArtworkMotion.h"
#include "ui/widgets/ArtworkLayers.h"
#include "ui/widgets/MoonMotion.h"
#include "ui/widgets/FrostMotion.h"
#include "ui/widgets/VillageMotion.h"
#include "ui/widgets/TeamMotion.h"
#include "ui/widgets/PortraitMotion.h"
#include "ui/widgets/BondMotion.h"
#include "ui/widgets/VoyageMotion.h"
#include "app/Artwork.h"
#include "app/WorkPools.h"
#include <QPainter>
#include <QPainterPath>
#include <QWidget>
#include <QtConcurrent/QtConcurrentRun>
#include <cmath>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace ArtworkMotion {
namespace {
constexpr double tau=6.283185307179586;
double wrap(double x) { return x-std::floor(x); }

// 四通道定点插值，原图为不透明 RGB32。窗口边缘收紧采样范围，避免出现黑线。
inline QRgb mix(QRgb a,QRgb b,int f)
{
    const auto rb=(((a&0xff00ffu)*(256-f)+(b&0xff00ffu)*f)>>8)&0xff00ffu;
    const auto g=(((a&0xff00u)*(256-f)+(b&0xff00u)*f)>>8)&0xff00u;
    return 0xff000000u|rb|g;
}
struct Sampler {
    const QRgb *src;
    int stride,w,h;
    template<bool alpha=false> QRgb at(int x,int y) const {
        x=qBound(0,x,w); y=qBound(0,y,h);
        const auto *p=src+(y>>8)*stride+(x>>8);
#if defined(__SSE2__)
        // x64 两行各载入相邻两个像素，一次并行插值四个通道。
        const auto zero=_mm_setzero_si128();
        const auto top=_mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i *>(p)),zero);
        const auto low=_mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i *>(p+stride)),zero);
        const auto yMix=_mm_add_epi16(_mm_slli_epi16(top,8),
            _mm_mullo_epi16(_mm_sub_epi16(low,top),_mm_set1_epi16(y&255)));
        const auto x0=_mm_srli_epi16(yMix,8),x1=_mm_srli_si128(x0,8);
        const auto result=_mm_add_epi16(_mm_slli_epi16(x0,8),
            _mm_mullo_epi16(_mm_sub_epi16(x1,x0),_mm_set1_epi16(x&255)));
        return QRgb(_mm_cvtsi128_si32(_mm_packus_epi16(_mm_srli_epi16(result,8),zero)));
#else
        const auto lerp=[](QRgb a,QRgb b,int f) {
            const auto rgb=mix(a,b,f);
            if constexpr (!alpha) return rgb;
            const auto opacity=(qAlpha(a)*(256-f)+qAlpha(b)*f)>>8;
            return (rgb&0xffffffu)|(QRgb(opacity)<<24);
        };
        return lerp(lerp(p[0],p[stride],y&255),lerp(p[1],p[stride+1],y&255),x&255);
#endif
    }
};

struct Offset { float x=0,y=0,u=0,v=0; };
Offset between(const Offset &a,const Offset &b,float f)
{
    return {a.x+(b.x-a.x)*f,a.y+(b.y-a.y)*f,a.u+(b.u-a.u)*f,a.v+(b.v-a.v)*f};
}
struct Node {
    float x,y,weight=0,dx=0,dy=0;
    Material type=Strand;
};
struct Cell { int i,x,y,w,h; bool sky; };

// 运动沿发根到发梢传播，衣料的响应更慢；水面两组相位分别控制起伏与横向回流。
Offset displacement(const Node &n,float t,float sx,float sy,int dir)
{
    if (!n.weight) return {};
    const float x=n.x,y=n.y;
    float a,b;
    switch (n.type) {
    case VoyageHair: {
        const auto motion=VoyageMotion::wave(x,y,t);
        a=motion.x(); b=motion.y();
        break;
    }
    case BondHair: case BondSleeve: {
        const auto motion=BondMotion::wave(x,y,n.type==BondSleeve,t);
        a=motion.x(); b=motion.y();
        break;
    }
    case PortraitHair: case PortraitCloth: {
        const auto motion=PortraitMotion::wave(x,y,n.type==PortraitCloth,t);
        a=motion.x(); b=motion.y();
        break;
    }
    case FrostHair: case FrostFringe: case FrostSleeve: case FrostWater: {
        const auto motion=FrostMotion::wave(x,y,n.type,t);
        a=motion.x(); b=motion.y();
        break;
    }
    case MoonHair:
    case MoonSleeve:
        a=b=MoonMotion::breeze(x,y,n.type==MoonSleeve,t);
        break;
    case VoyageCloud: {
        const auto gust=VoyageMotion::billow(x,y,t);
        const float drift=t*VoyageMotion::cloudCycles/float(tau);
        a=drift-std::floor(drift)-.5f;
        b=a+(a<0 ? .5f : -.5f);
        const float roll=n.dx*sx*gust.x();
        const float lift=std::abs(n.dy)*sy*gust.y();
        return {n.dx*sx*a+roll,n.dy*sy*a+lift,n.dx*sx*b+roll,n.dy*sy*b+lift};
    }
    case Vapor:
        // 两层同向平流相隔半个周期。重设采样位置时该层的权重恰为零。
        a=t/float(tau)-.5f;
        b=a+(a<0 ? .5f : -.5f);
        return {n.dx*sx*a,n.dy*sy*a,n.dx*sx*b,n.dy*sy*b};
    case Wind: {
        // 同一阵风先掠过发根，再到发尾。厚重的披帛比发丝慢半拍，细碎抖动更少。
        const float cloth=qBound(0.f,(y-.20f*(x-430)-195)/50,1.f);
        const float phase=4*t-.035f*(x-350)-.012f*(y-125)-.6f*cloth;
        a=.70f*std::cos(phase)+.22f*std::sin(2*t-.024f*x);
        b=.77f*std::sin(phase)+(.21f-.12f*cloth)*std::sin(7*t-.051f*x+.03f*y)
          +.13f*std::sin(2*t-.028f*x);
        break;
    }
    case Ripple: {
        const float primary=6*t-.11f*x-.083f*y;
        const float cross=10*t+.046f*x-.17f*y;
        a=.64f*std::cos(primary)+.23f*std::sin(cross);
        b=.71f*std::sin(primary)+.22f*std::cos(cross)+.12f*std::sin(2*primary);
        break;
    }
    case TeamHair: case TeamSleeve: case Flame: {
        const auto flow=TeamMotion::wave(x,y,n.type,t);
        a=flow.x(); b=flow.y();
        break;
    }
    default: {
        const float speed=n.type==Strand ? 6.f : 4.f;
        const float phase=speed*t-dir*x*.028f-y*.019f;
        const float gust=std::sin(2*t+y*.021f);
        a=.69f*std::cos(phase)+.24f*gust;
        b=.74f*std::sin(phase)+.21f*std::sin(phase*2+y*.037f)+.15f*gust;
        break;
    }
    }
    return {n.dx*sx*a,n.dy*sy*b,n.dx*sx*a,n.dy*sy*b};
}

// 从左下角的实景云团提取一层薄雾，只在创建网格时做一次。用亮度剔除深色山石，
// 四周渐隐，保留原图中不规则的云峰。窗口裁切时以可见部分为准。
QImage mistTexture(const QImage &base,const QRectF &visible)
{
    const QRectF area=visible.intersected(QRectF(0,226,122,75));
    if (area.width()<36 || area.height()<30) return {};
    const double sx=base.width()/visible.width(),sy=base.height()/visible.height();
    const QRect rect=QRectF((area.x()-visible.x())*sx,(area.y()-visible.y())*sy,
                            area.width()*sx,area.height()*sy).toAlignedRect().intersected(base.rect());
    auto cloud=base.copy(rect).scaledToWidth(qMin(rect.width(),384),Qt::SmoothTransformation)
                   .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y=0;y<cloud.height();++y) {
        auto *line=reinterpret_cast<QRgb *>(cloud.scanLine(y));
        const float v=(y+.5f)/cloud.height();
        for (int x=0;x<cloud.width();++x) {
            const float u=(x+.5f)/cloud.width();
            const float edge=qMin(1.f,qMin(qMin(u,1-u)*5,qMin(v,1-v)*3));
            const float density=qBound(0.f,(qGray(line[x])-95)/110.f,1.f);
            const int alpha=qRound(255*edge*edge*(3-2*edge)*density*density);
            line[x]=qPremultiply(qRgba(234,244,252,alpha));
        }
    }
    return cloud;
}

void driftingMist(QPainter &p,const QImage &cloud,double t,QRegion &dirty)
{
    if (cloud.isNull()) return;
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    // 云冠横穿山谷，近景移动更快。行程两端完全透明，循环接缝不倒流。
    auto drift=[&](double phase,double top,double width,double travel,double strength) {
        const double u=wrap(phase);
        const double edge=qMin(1.,qMin(u,1.-u)*4.);
        const QRectF area(-width*.72+travel*u,top-7*u+2*std::sin(tau*u),width,width*.56);
        dirty+=p.transform().mapRect(area).toAlignedRect().adjusted(-1,-1,1,1);
        p.setOpacity(strength*edge*edge*(3-2*edge));
        p.drawImage(area,cloud);
    };
    drift(t,122,103,210,.73);
    drift(t+.54,131,80,202,.65);
    drift(t+.23,215,109,146,.65);
    drift(t+.77,228,91,149,.74);
    p.restore();
}

// 画笔在原图坐标中工作，星点和飞叶与原图使用相同的裁切变换。
void particles(QPainter &p,const Layers &s,int id,double t,QRegion &dirty)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    if (id==Artwork::Ember || id==Artwork::Dawn) {
        PortraitMotion::dust(id,p,t,dirty);
        return;
    }
    if (id==Artwork::Team) {
        TeamMotion::fire(p,t,dirty);
        return;
    }
    if (id==Artwork::Village) {
        VillageMotion::leaves(p,t,dirty);
        return;
    }
    const double angle=t*tau;
    const auto matrix=p.transform();
    auto mark=[&](QPointF pos,double r){
        dirty+=matrix.mapRect(QRectF(pos.x()-r,pos.y()-r,2*r,2*r)).toAlignedRect().adjusted(-2,-2,2,2);
    };
    auto glow=[&](QPointF pos,double r,double brightness,bool star) {
        mark(pos,r*1.3);
        auto color=s.glow;
        color.setAlphaF(brightness*.58);
        QRadialGradient halo(pos,r);
        halo.setColorAt(0,color);
        color.setAlpha(0);
        halo.setColorAt(1,color);
        p.setBrush(halo);
        p.drawEllipse(pos,r,r);
        color.setAlphaF(brightness);
        p.setBrush(color);
        p.drawEllipse(pos,r*.2,r*.2);
        if (star) {
            p.save();
            p.translate(pos);
            p.scale(r,r);
            p.drawPolygon(QPolygonF{{0,-1.24},{.09,-.1},{.82,0},{.09,.1},
                                    {0,1.24},{-.09,.1},{-.82,0},{-.09,-.1}});
            p.restore();
        }
    };
    if (id==Artwork::Voyage) {
        for (const auto &light:VoyageMotion::lights(t))
            glow(light.pos,light.radius,light.brightness,light.star);
        return;
    }
    if (id==Artwork::Frost) {
        // 星芒与原画碎晶同向漂移，在行程两端完全消隐再循环。
        for (int i=0;i<s.stars.size();++i) {
            const double u=wrap(t*(1+i%2)+.5+i*.382);
            const double phase=angle*(2+i%3)+i*2.1;
            const auto pos=s.stars[i]+QPointF((.5-u)*(50+9*(i%4)),(u-.5)*14+4*std::sin(phase));
            const double fade=qMin(1.,qMin(u,1-u)*6);
            glow(pos,i%4==0 ? 4.6 : 1.5+i%3,fade*(.59+.4*std::cos(phase)),i%4==0 || i==1);
        }
        return;
    }
    if (id==Artwork::Surf || id==Artwork::Moon) {
        // 固定位置和光晕半径，只改变亮度。不同相位和周期避免星点同时闪烁。
        for (int i=0;i<s.stars.size();++i) {
            const bool bright=i%4==0;
            const double pulse=.5+.5*std::sin((3+i%5)*angle+i*2.4);
            const double radius=bright ? 4.2 : 1.35+.45*(i%3);
            glow(s.stars[i],radius,.07+.88*pulse*pulse,bright);
        }
        if (id==Artwork::Moon) MoonMotion::leaves(p,t,dirty);
        return;
    }
    int index=0;
    for (const auto &point:s.stars) {
        const int i=++index;
        const double f=.5+.5*std::sin((3+i%4)*angle+i*29);
        glow(point+QPointF(1.4*std::sin(angle+i),.9*std::cos(angle*2+i)),3+5*f,.16+.83*f,true);
    }
    // 浮尘、余烬、远处的星光分层漂移，分别控制明暗周期与位移。
    for (int i=0;i<26;++i) {
        const double z=wrap(i*.618033);
        const double x=550*wrap(i*.731+s.direction*.035*std::sin(angle+i));
        const double y=s.height*wrap(.4721*i+.053*std::cos(angle*(1+i%2)+i));
        const double f=.5+.5*std::sin((2+i%4)*angle+i*5.);
        const double edge=qBound(0.,qMin(qMin(x,550.-x),qMin(y,s.height-y))/12.,1.);
        glow({x,y},1.5+3*z,edge*(.12+.73*f),i%7==0);
    }
    if (s.foliage==None) return;
    QPainterPath leaf;
    leaf.moveTo(-1,0);
    if (s.foliage==Blossom) {
        leaf.cubicTo(-.4,-.7,.4,-.86,1,-.21);
        leaf.lineTo(.72,0); leaf.lineTo(1,.16);
        leaf.cubicTo(.5,.83,-.4,.68,-1,0);
    } else {
        const double d=s.foliage==Bamboo ? .37 : .76;
        leaf.quadTo(.09,-d,1,0); leaf.quadTo(.1,d,-1,0);
    }
    leaf.closeSubpath();
    for (int i=0;i<32;++i) {
        const double z=wrap(i*.618), v=wrap(i*.73+t*(1+i%2));
        const double phi=angle*(3+i%3)+i*31;
        const double u=wrap(i*.31243+s.direction*t*(1+i%2)+.028*std::sin(phi));
        const QPointF pos(u*580-15,v*(s.height+36)-18+7*std::sin(phi*2));
        const double r=1.8+4*z;
        mark(pos,1.3*r);
        p.save(); p.translate(pos);
        p.rotate(24*std::cos(phi)+360*t*(2+i%4)+i*23);
        p.scale(r,r*(.15+.85*std::abs(std::cos(phi))));
        QColor color;
        switch (s.foliage) {
        case Blossom: color=i%2 ? "#FFF9F3" : "#F2DCCF"; break;
        default: color=i%2 ? "#719E68" : "#AFCA82"; break;
        }
        color.setAlpha(90+int(z*135));
        p.setBrush(color); p.drawPath(leaf);
        if (s.foliage!=Blossom && z>.5) {
            p.setPen(QPen(color.lighter(145),.085));
            p.drawLine(QPointF(-1,0),QPointF(.65,0));
            p.setPen(Qt::NoPen);
        }
        p.restore();
    }
}
}

struct Field::Data {
    QImage base,mist;
    PeaksHair hair;
    QVector<FrostMotion::Mote> motes;
    Layers art;
    int id,cols;
    QRectF visible;
    QVector<Node> nodes;
    QVector<Cell> cells;
    QRegion active;
};

Field::Field(int id,QImage source,QRectF region)
{
    if (source.width()<2 || source.height()<2 || !Artwork::layered(id) || region.isEmpty()) return;
    auto d=std::make_shared<Data>();
    d->id=id;
    d->base=source.convertToFormat(QImage::Format_RGB32);
    d->art=layers(id);
    d->visible=QRectF(region.x()*550,region.y()*d->art.height,region.width()*550,region.height()*d->art.height);
    // 纯星光场景直接在底图上叠加亮点，不分配或遍历位移网格。
    if (id==Artwork::Surf) {
        data=std::move(d);
        return;
    }
    // 约 4 个画稿像素一个网格节点。只生成有运动的单元，静止区无需逐像素计算。
    const int w=source.width(),h=source.height();
    const bool portrait=id==Artwork::Ember || id==Artwork::Dawn;
    const double pitch=id==Artwork::Voyage ? 2. :
                       id==Artwork::Bond ? 2.5 :
                       id==Artwork::Frost || id==Artwork::Team || portrait ? 3. : 4.;
    const int nx=qMin(w,qCeil(d->visible.width()/pitch)),ny=qMin(h,qCeil(d->visible.height()/pitch));
    d->cols=nx+1;
    d->nodes.reserve((nx+1)*(ny+1));
    for (int j=0;j<=ny;++j)
        for (int i=0;i<=nx;++i)
            d->nodes.push_back({float(d->visible.left()+d->visible.width()*(i*w/nx)/w),
                                float(d->visible.top()+d->visible.height()*(j*h/ny)/h)});
    for (const auto &z:d->art.zones) {
        const float cs=std::cos(z.angle*tau/360.),sn=std::sin(z.angle*tau/360.);
        for (auto &n:d->nodes) {
            const float u=n.x-z.x,v=n.y-z.y;
            const float a=(u*cs+v*sn)/z.rx,b=(v*cs-u*sn)/z.ry;
            const float r=a*a+b*b;
            if (r>=1) continue;
            const float strength=(1-r)*(1-r)*(1+2*r);
            if (strength<=n.weight) continue;
            n.weight=strength; n.type=z.type;
            n.dx=z.dx*strength; n.dy=z.dy*strength;
        }
    }
    const auto applyOutline=[&](auto outline) {
        for (auto &n:d->nodes) {
            const auto bend=outline(n.x,n.y,d->visible);
            if (bend.span.isNull()) continue;
            n.type=bend.type; n.weight=1;
            n.dx=bend.span.x(); n.dy=bend.span.y();
        }
    };
    if (id==Artwork::Team) applyOutline(TeamMotion::at);
    if (id==Artwork::Voyage) applyOutline(VoyageMotion::at);
    if (id==Artwork::Bond) {
        BondMotion::clearStars(d->base,d->visible);
        applyOutline(BondMotion::at);
    }
    if (portrait) applyOutline([id](float x,float y,const QRectF &visible) {
        return PortraitMotion::at(id,x,y,visible);
    });
    if (id==Artwork::Frost) {
        d->motes=FrostMotion::lift(d->base,d->visible);
        applyOutline(FrostMotion::at);
    }
    if (id==Artwork::Moon) {
        for (auto &n:d->nodes) {
            const auto bend=MoonMotion::at(n.x,n.y,d->visible);
            if (bend.span.isNull()) continue;
            n.type=bend.sleeve ? MoonSleeve : MoonHair;
            n.weight=1;
            n.dx=bend.span.x(); n.dy=bend.span.y();
        }
    }
    if (id==Artwork::Peaks) {
        d->mist=mistTexture(d->base,d->visible);
        d->hair=splitPeaksHair(d->base,d->visible);
        // 裁切边缘只收紧法向位移，让发尾、衣摆能沿边滑动，不重复采样最后一行绣纹。
        const auto taper=[](double distance,double span) {
            const double f=qBound(0.,distance/span,1.);
            return float(f*f*(3-2*f));
        };
        for (auto &n:d->nodes) {
            const auto wind=peaksWind(n.x,n.y);
            if (!wind.isNull()) {
                n.type=Wind; n.weight=1;
                n.dx=wind.x(); n.dy=wind.y();
            }
            if (!n.weight) continue;
            n.dx*=taper(qMin(n.x-d->visible.left(),d->visible.right()-n.x),n.type==Vapor?48:16);
            n.dy*=taper(qMin(n.y-d->visible.top(),d->visible.bottom()-n.y),n.type==Vapor?8:32);
        }
    }
    for (int j=0;j<ny;++j) {
        int left=-1;
        for (int i=0;i<nx;++i) {
            const int k=j*d->cols+i;
            bool moving=false,sky=false;
            for (int offset:{0,1,d->cols,d->cols+1}) {
                const auto &n=d->nodes[k+offset];
                moving|=n.weight>0;
                sky|=n.type==Vapor || n.type==VoyageCloud;
            }
            const int x=i*w/nx,y=j*h/ny,bottom=(j+1)*h/ny;
            if (moving) {
                d->cells.push_back({k,x,y,(i+1)*w/nx-x,bottom-y,sky});
                if (left<0) left=x;
            }
            if (left>=0 && (!moving || i==nx-1)) {
                d->active+=QRect(left,y,(moving?w:x)-left,bottom-y);
                left=-1;
            }
        }
    }
    data=std::move(d);
}

Frame Field::render(double seconds) const
{
    if (!data) return {};
    const auto &d=*data;
    const double t=wrap(seconds/24.);
    const float sx=d.base.width()/d.visible.width(),sy=d.base.height()/d.visible.height();
    const int cycles=d.id==Artwork::Voyage ? VoyageMotion::cloudCycles : 1;
    const int blend=qRound(128*(1+std::cos(t*tau*cycles)));
    QVector<Offset> offsets;
    offsets.reserve(d.nodes.size());
    for (const auto &node:d.nodes)
        offsets.push_back(displacement(node,float(t*tau),sx,sy,d.art.direction));
    Frame out{d.base.copy(),d.active};
    if (out.image.isNull()) return {};
    const Sampler sample{reinterpret_cast<const QRgb *>(d.base.constBits()),int(d.base.bytesPerLine()/4),
                         (d.base.width()-1)*256-1,(d.base.height()-1)*256-1};
    const auto &hair=d.hair;
    const Sampler strands{reinterpret_cast<const QRgb *>(hair.foreground.constBits()),
                          int(hair.foreground.bytesPerLine()/4),(hair.area.width()-1)*256-1,
                          (hair.area.height()-1)*256-1};
    const Offset *v=offsets.constData();
    // 双线性插值位移场与底图。两个云层的淡入淡出只在云区发生。
    for (const auto &cell:d.cells) {
        const int n=cell.i,m=n+d.cols;
        const bool layered=hair.area.contains(QRect(cell.x,cell.y,cell.w,cell.h));
        for (int r=0;r<cell.h;++r) {
            const int y=cell.y+r;
            auto *line=reinterpret_cast<QRgb *>(out.image.scanLine(y));
            const float f=float(r)/cell.h;
            auto a=between(v[n],v[m],f), b=between(v[n+1],v[m+1],f);
            // 同行采样坐标是等差数列。只在行首求一次步进，逐像素做定点加法。
            const float step=65536.f/cell.w;
            int ax=(cell.x<<16)-int(a.x*65536),ay=(y<<16)-int(a.y*65536);
            const int dx=65536-int((b.x-a.x)*step),dy=-int((b.y-a.y)*step);
            if (cell.sky) {
                int bx=(cell.x<<16)-int(a.u*65536),by=(y<<16)-int(a.v*65536);
                const int du=65536-int((b.u-a.u)*step),dv=-int((b.v-a.v)*step);
                for (int j=cell.x;j<cell.x+cell.w;++j) {
                    line[j]=mix(sample.at(ax>>8,ay>>8),sample.at(bx>>8,by>>8),blend);
                    ax+=dx; ay+=dy; bx+=du; by+=dv;
                }
            } else if (layered) {
                // 只对预乘透明的发丝做逆向采样。山体始终取目标像素，发丝间隙不会带动山石。
                const auto *rock=reinterpret_cast<const QRgb *>(hair.backdrop.constScanLine(y-hair.area.y()));
                ax-=hair.area.x()<<16;
                ay-=hair.area.y()<<16;
                for (int j=cell.x;j<cell.x+cell.w;++j) {
                    const auto front=strands.at<true>(ax>>8,ay>>8);
                    const auto back=rock[j-hair.area.x()];
                    const auto opacity=qAlpha(front);
                    line[j]=opacity==255 ? front : opacity==0 ? back
                        : mix(back,0,opacity+1)+(front&0xffffffu);
                    ax+=dx; ay+=dy;
                }
            } else {
                for (int j=cell.x;j<cell.x+cell.w;++j) {
                    line[j]=sample.at(ax>>8,ay>>8);
                    ax+=dx; ay+=dy;
                }
            }
        }
    }
    if (d.id==Artwork::Bond) {
        BondMotion::starlight(out.image,d.visible,t,out.dirty);
        return out;
    }
    QPainter painter(&out.image);
    painter.scale(sx,sy); painter.translate(-d.visible.topLeft());
    driftingMist(painter,d.mist,t,out.dirty);
    if (!d.motes.isEmpty()) FrostMotion::drift(painter,d.motes,t,out.dirty);
    particles(painter,d.art,d.id,t,out.dirty);
    painter.end();
    return out;
}

Player::Player(QWidget *view,bool fullWindow)
{
    QObject::connect(&job,&QFutureWatcherBase::finished,view,[this,view,fullWindow] {
        busy=false;
        if (!enabled() || revision!=pending) return;
        const auto result=job.result();
        field=result.field;
        if (result.frame.image.isNull()) return;
        const auto changed=result.frame.dirty|shown.dirty;
        shown=result.frame;
        if (!fullWindow) { view->update(); return; }
        const auto scale=QTransform::fromScale(double(view->width())/base.width(),double(view->height())/base.height());
        QRegion dirty;
        for (const QRect &r:changed) dirty+=scale.mapRect(r).adjusted(-1,-1,1,1);
        view->update(dirty);
    });
}

void Player::reset(int id,const QImage &image,QRectF region)
{
    ++revision;
    preset=image.isNull() ? -1 : id;
    field.reset(); shown={}; base=image; crop=region;
    if (!busy) job.setFuture({});
}

void Player::advance(double seconds)
{
    if (busy || !enabled()) return;
    busy=true; pending=revision;
    job.setFuture(QtConcurrent::run(WorkPools::themes(),[map=field,id=preset,image=base,region=crop,seconds]() mutable {
        if (!map) map=std::make_shared<const Field>(id,image,region);
        return Result{map,map->render(seconds)};
    }));
}
}
