// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/ArtworkLayers.h"
#include "app/Artwork.h"
#include <QPainter>
#include <QPainterPath>

QPointF ArtworkMotion::peaksWind(float x,float y)
{
    if (x<274 || y<76) return {};
    const auto ramp=[](float start,float end,float v) {
        const float u=qBound(0.f,(v-start)/(end-start),1.f);
        return u*u*(3-2*u);
    };
    // 肩、手腕是固定端。风沿发束和衣褶向右传播，不能在头发与披帛相接处突然换向。
    const float cloth=ramp(195,245,y-.20f*(x-430));
    const float reach=ramp(352,500,x);
    // 山体已经独立分层，风场可覆盖最上方的散发，避免同一根发丝在末端被钉住。
    const float upper=76+40*ramp(445,510,x);
    const float wisps=ramp(upper,upper+19,y);
    const float edge=1-.35f*ramp(518,552,x)*(1-ramp(193,235,y));
    const float back=reach*wisps*edge;
    const float sleeve=ramp(274,385,x)*ramp(253,306,y);
    // 右下方薄纱能透出山景，避开透景区域。
    const float veil=ramp(490,535,x)*ramp(236,266,y);
    const float amount=qMax(back,sleeve*.73f)*(1-veil);
    // 发尾收小四成。沿发束与披帛的交界平滑过渡，保留原来的袖摆幅度。
    const float scale=.6f+.4f*cloth;
    return {amount*scale*(4.5f+2*cloth),amount*scale*(15-3*cloth)};
}

namespace {
// 逆光细丝的颜色会混入背后的蓝色山景。沿原画发束勾出取样范围，
// 仅用于分离已有纹理，不在画面上另画头发。与主遮罩共用原图到窗口的变换。
QImage strandMask(QRect area,QRectF visible,double sx,double sy)
{
    QImage mask(area.size(),QImage::Format_Alpha8);
    if (mask.isNull()) return {};
    mask.fill(0);
    QPainter p(&mask);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(-area.left()-visible.left()*sx,-area.top()-visible.top()*sy);
    p.scale(sx*550/1920,sy*309/1080);
    const auto strand=[&](qreal width,QPointF a,QPointF b,QPointF c,QPointF d) {
        QPainterPath curve(a);
        curve.cubicTo(b,c,d);
        p.setPen(QPen(Qt::white,width,Qt::SolidLine,Qt::RoundCap));
        p.drawPath(curve);
    };
    // 耳后游丝、山脊前的细弧和上方分叉。
    strand(9,{1227,270},{1260,312},{1328,332},{1394,345});
    strand(6,{1344,334},{1360,332},{1380,327},{1408,325});
    strand(10,{1385,386},{1496,334},{1534,308},{1626,369});
    strand(9,{1370,395},{1440,362},{1480,330},{1535,335});
    strand(18,{1324,409},{1424,390},{1516,323},{1607,392});
    strand(22,{1342,424},{1478,411},{1555,307},{1652,433});
    strand(13,{1490,390},{1540,373},{1580,380},{1626,407});
    strand(12,{1530,390},{1554,390},{1577,395},{1600,407});
    strand(9,{1390,367},{1406,363},{1436,350},{1455,347});
    strand(13,{1400,418},{1486,394},{1551,389},{1634,429});
    strand(20,{1301,426},{1429,473},{1491,370},{1646,437});
    strand(19,{1342,449},{1463,466},{1517,362},{1660,459});
    strand(11,{1461,435},{1542,392},{1635,411},{1676,471});
    strand(10,{1520,407},{1580,411},{1655,416},{1697,493});
    strand(11,{1578,410},{1614,427},{1652,423},{1680,447});
    strand(12,{1566,418},{1601,429},{1610,442},{1656,470});
    strand(12,{1484,439},{1520,424},{1540,445},{1563,459});
    // 中间长束的亮边与向上翘起的发梢。
    strand(20,{1386,445},{1525,462},{1555,455},{1671,551});
    strand(14,{1487,458},{1545,481},{1601,465},{1648,532});
    strand(13,{1545,490},{1625,529},{1645,531},{1690,571});
    strand(8,{1561,479},{1582,482},{1626,510},{1653,514});
    strand(29,{1447,514},{1580,525},{1628,642},{1786,593});
    strand(33,{1611,533},{1688,589},{1764,618},{1824,551});
    strand(17,{1656,550},{1711,587},{1779,593},{1829,538});
    // 右侧银色发尾及靠近披帛的暗发丝。
    strand(32,{1548,586},{1640,662},{1725,645},{1797,602});
    strand(34,{1584,650},{1694,694},{1757,640},{1839,700});
    strand(14,{1722,622},{1776,626},{1807,623},{1825,668});
    strand(12,{1763,637},{1780,645},{1801,657},{1819,665});
    strand(19,{1707,683},{1739,701},{1760,700},{1781,734});
    strand(14,{1771,680},{1797,700},{1812,709},{1828,719});
    strand(14,{1749,642},{1813,675},{1842,704},{1908,661});
    strand(14,{1753,685},{1802,749},{1890,727},{1910,665});
    strand(14,{1760,706},{1810,735},{1886,725},{1912,664});
    strand(34,{1581,666},{1698,722},{1797,781},{1853,735});
    strand(42,{1547,703},{1626,766},{1726,817},{1804,798});
    strand(40,{1544,699},{1613,801},{1673,803},{1716,817});
    return mask;
}

// 细丝通常比上下两侧都亮或都暗。只保留窄线的局部反差，
// 避免把遮罩内的大块山色、山脊的单向亮度变化也转移到前景。
QRgb lineDetail(const QRgb *row,int x,int w,QRgb above,QRgb below,QRgb front)
{
    if (qAlpha(front)==255) return front;
    const int luma=qGray(row[x]);
    const int a=luma-qGray(above),b=luma-qGray(below);
    if (a*b<=0) return front;
    const int contrast=qMin(qAbs(a),qAbs(b));
    // 横向也有强烈跳变的纹理更可能是山石。细发沿切向应至少有一侧连续。
    const int side=qMin(qAbs(luma-qGray(row[qMax(0,x-1)])),qAbs(luma-qGray(row[qMin(w-1,x+1)])));
    if (contrast<=3 || side*2>=contrast) return front;
    // 将从灰度反差估计出的额外透明度补到色键未覆盖的部分，避免重复加深发束。
    const int range=a<0 ? luma+contrast : 255-luma+contrast;
    const int extra=(255-qAlpha(front))*(contrast-3)/range;
    return front+QRgb(extra)*(a<0 ? 0x01000000u : 0x01010101u);
}

// 轮廓以 1920×1080 标注。先划出发束所在的带状区域，再用山石的蓝绿色
// 分离细发间的背景，避免把山顶、高光和远处的树枝当作会随风移动的头发。
int hairOpacity(float x,float y,QRgb c)
{
    if (y<325) return 0;
    if (x<1280 || y>900 || (x<1640 && y>1.5f*(x-1400)+590)) return 255;
    if ((x>1530 && y<364) || (x>1600 && y<384) || (x>1828 && y<618)) return 0;
    if (x>1640 && y<qMin(557.f,.5f*(x-1640)+520)) return 0;
    if (x>1530 && x<1640 && y>390 && y<408) return 0;
    if (x<1395 && y<397) return qBound(0,(211-qRed(c))*5,255);
    const int key=y>685 ? 23 : (y<410 ? 21 : 28);
    const int chroma=qBound(0,(key-qBlue(c)+qRed(c))*14,255);
    return qMax(chroma,qBound(0,int((y-844)*5),255));
}
}

ArtworkMotion::PeaksHair ArtworkMotion::splitPeaksHair(const QImage &base,const QRectF &visible)
{
    const double sx=base.width()/visible.width(),sy=base.height()/visible.height();
    const QRect area=QRectF((338-visible.left())*sx,(58-visible.top())*sy,212*sx,251*sy)
                         .toAlignedRect().intersected(base.rect());
    if (area.width()<2 || area.height()<2) return {};
    PeaksHair layer{area,QImage(area.size(),QImage::Format_ARGB32_Premultiplied),base.copy(area)};
    if (layer.foreground.isNull() || layer.backdrop.isNull()) return {};
    const int w=area.width(),h=area.height();
    const auto strands=strandMask(area,visible,sx,sy);
    if (strands.isNull()) return {};
    // 遮住发丝再缩小，按有效背景的面积加权。逐级扩散山色填补原先被发丝
    // 遮住的位置，避免逐列拉伸留下竖纹。建图一次，播放时只读取两个缓存。
    QImage samples(area.size(),QImage::Format_ARGB32_Premultiplied);
    if (samples.isNull()) return {};
    const int radius=qMax(1,qRound(3*sy*309/1080));
    for (int y=0;y<h;++y) {
        const float py=(visible.y()+(area.top()+y)/sy)*1080/309;
        const auto *src=reinterpret_cast<const QRgb *>(layer.backdrop.constScanLine(y));
        auto *front=reinterpret_cast<QRgb *>(layer.foreground.scanLine(y));
        auto *bg=reinterpret_cast<QRgb *>(samples.scanLine(y));
        const auto *detail=strands.constScanLine(y);
        const auto *above=reinterpret_cast<const QRgb *>(layer.backdrop.constScanLine(qMax(0,y-radius)));
        const auto *below=reinterpret_cast<const QRgb *>(layer.backdrop.constScanLine(qMin(h-1,y+radius)));
        for (int x=0;x<w;++x) {
            const float px=(visible.x()+(area.left()+x)/sx)*1920/550;
            const int alpha=hairOpacity(px,py,src[x]);
            front[x]=qPremultiply((src[x]&0xffffffu)|(QRgb(alpha)<<24));
            if (detail[x]) front[x]=lineDetail(src,x,w,above[x],below[x],front[x]);
            bg[x]=qAlpha(front[x]) ? 0 : src[x];
        }
    }
    const QSize size(qMax(1,qRound(w/(4*sx))),qMax(1,qRound(h/(4*sy))));
    QImage grid=samples.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    if (grid.isNull()) return {};
    // 让补色比半透明发丝略宽，抹掉抗锯齿边缘的旧发丝轮廓。
    const auto matte=samples.scaled((size*3).boundedTo(area.size()),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                          .scaled(area.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    if (matte.isNull()) return {};
    for (int span=2;span<=16;span*=2) {
        const auto coarse=grid.scaled((size/span).expandedTo({1,1}),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                              .scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        if (coarse.isNull()) return {};
        for (int y=0;y<size.height();++y) {
            for (int x=0;x<size.width();++x) {
                const auto pixel=grid.pixel(x,y);
                const auto sample=qAlpha(pixel)<24 ? coarse.pixel(x,y) : pixel;
                if (qAlpha(sample)>=12) grid.setPixel(x,y,qUnpremultiply(sample)|0xff000000u);
            }
        }
    }
    grid=grid.convertToFormat(QImage::Format_RGB32);
    if (grid.isNull()) return {};
    const auto fill=grid.scaled(area.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    if (fill.isNull()) return {};
    for (int y=0;y<h;++y) {
        const auto *front=reinterpret_cast<const QRgb *>(layer.foreground.constScanLine(y));
        const auto *detail=strands.constScanLine(y);
        auto *bg=reinterpret_cast<QRgb *>(layer.backdrop.scanLine(y));
        const auto *color=reinterpret_cast<const QRgb *>(fill.constScanLine(y));
        const auto *mask=reinterpret_cast<const QRgb *>(matte.constScanLine(y));
        for (int x=0;x<w;++x) {
            // 发丝边缘常只有一个像素，增强已检出细丝周围的补色，消除留在原位的断点。
            const int weight=qMin(255,(detail[x] ? 12 : 3)*(255-qAlpha(mask[x])));
            if (weight==255 || qAlpha(front[x])) bg[x]=color[x];
            else if (weight) {
                const auto blend=[weight](int a,int b) {return (a*(255-weight)+b*weight+127)/255;};
                bg[x]=qRgb(blend(qRed(bg[x]),qRed(color[x])),blend(qGreen(bg[x]),qGreen(color[x])),
                           blend(qBlue(bg[x]),qBlue(color[x])));
            }
        }
    }
    return layer;
}

ArtworkMotion::Layers ArtworkMotion::layers(int id)
{
    Layers s;
    switch (id) {
    case Artwork::Team:
        // 发束、袖口、火焰和上升的火星共用 TeamMotion 中的原画坐标。
        break;
    case Artwork::Peaks:
        s.glow="#FFF4DF"; s.foliage=Blossom;
        s.zones={
            // 从高空到近景逐层提速。顺着山脊留出空隙，不把峰顶带入云层。
            {Vapor,103,32,173,51,4,69,-3},{Vapor,410,23,42,14,-10,14,-2},
            {Vapor,119,104,81,4,0,34,0},{Vapor,221,104,42,4,0,31,0},
            {Vapor,105,168,55,20,-2,46,-2},{Vapor,145,169,39,14,-2,40,-2},
            {Vapor,122,188,27,13,12,28,1},{Vapor,30,177,17,6,4,23,-1},
            {Vapor,67,283,90,22,7,64,-3},{Vapor,145,273,22,19,10,36,-2},
            {Vapor,57,304,90,21,2,70,-4},
            {Strand,271,75,24,6,-66,-1,-2},{Fabric,213,300,40,17,39,1,2}};
        break;
    case Artwork::Frost:
        // 碎晶随风掠过背景。墙面、窗棂和人物轮廓的约束由 FrostMotion 单独处理。
        s.glow="#B7EAFF";
        s.stars={{233,25},{125,170},{58,112},{32,48},{175,67},{41,135},
                 {210,103},{78,79},{170,141},{89,9},{138,52},{242,93},
                 {513,141},{510,214},{532,78},{514,34}};
        break;
    case Artwork::Moon:
        // 星光只在月盘外的夜空闪烁，发束、袖口和金叶交由 MoonMotion 控制。
        s.glow="#FFECC5";
        s.stars={{95,64},{31,46},{60,81},{105,28},{134,141},{30,92},{78,121},
                 {118,95},{49,111},{142,62},{12,130},{93,71},{415,126},{443,96},
                 {468,74},{492,99},{434,152},{499,127},{475,161},{451,107},
                 {445,183},{461,206},{521,189},{496,214},{60,208},{31,212}};
        break;
    case Artwork::Sun:
        s.glow="#FFFDE2"; s.foliage=Bamboo;
        s.stars={{59,34},{105,119},{249,45},{528,44},{475,171},{196,11}};
        s.zones={
            {Vapor,89,85,116,118,-35,32,4},{Vapor,222,66,78,110,6,27,3},
            {Vapor,518,124,57,154,8,18,-2},{Strand,320,50,51,21,-49,-3,3},
            {Strand,389,29,58,26,-14,4,-3},{Strand,403,93,20,55,-14,3,1},
            {Fabric,274,213,32,45,30,-2,2},{Fabric,437,228,25,52,-20,3,2},
            {Fabric,307,302,49,19,-28,-3,3},{Fabric,403,290,37,30,21,2,3}};
        break;
    case Artwork::Village:
        // 左下粉发与右下黑发不参与形变，收紧相邻衣料，避开网格插值的边缘。
        s.zones={
            {Vapor,408,75,61,23,-9,19,-3},{Vapor,79,68,73,14,-13,16,-2},
            {Strand,136,75,27,21,-10,2,-3},{Strand,231,18,36,20,-24,2,-2},
            {Strand,332,34,31,18,19,2,-2},{Strand,459,140,21,12,-4,-2,1},
            {Fabric,68,239,24,14,0,-2,1},{Fabric,102,281,32,26,23,2,3},
            {Fabric,199,231,47,35,16,-2,3},{Fabric,255,164,16,40,12,2,1},
            {Fabric,302,157,31,19,26,-2,1},{Fabric,341,256,31,18,8,2,2},
            {Fabric,400,232,18,43,12,-2,2},{Fabric,523,204,21,35,-23,1,2}};
        break;
    case Artwork::Ember:
    case Artwork::Dawn:
        // 两张近景分别标注人物轮廓，共用 PortraitMotion 的风和浮尘。
        break;
    case Artwork::Bond:
        // 绯衣星河按完整的 4:3 原画定位人物，宽屏预览使用同一套运动轨迹。
        s.height=412;
        break;
    case Artwork::Voyage:
        // 乘风启航只动蓝发末端、两侧云层和光点，衣料、手臂和头部均固定。
        s.height=344; s.glow="#EBFFFF";
        break;
    case Artwork::Surf:
        // 只在天空留白处点亮星光，避开原画的云、人物、署名与海面。
        s.glow="#EBFCFF";
        s.stars={{38,43},{76,23},{119,59},{163,34},{184,76},{216,23},
                 {263,47},{307,22},{339,67},{371,28},{425,41},{467,21},{525,26},
                 {106,93},{133,111},{166,93},{107,148},{156,134},{180,156},
                 {43,222},{97,202},{133,182},{318,102},{339,143},{418,125}};
        break;
    }
    return s;
}
