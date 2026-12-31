// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/SceneRaster.h"
#include <QPainter>
#include "app/Artwork.h"
#include <QImageReader>
#include <array>
#include <cmath>

namespace {
struct Tap {
    int pos[4], weight[4];
};

// Catmull-Rom 四点插值。预先计算坐标和定点权重，避免逐像素重复计算。
QVector<Tap> taps(int input,int output)
{
    QVector<Tap> map(output);
    for (int i=0;i<output;++i) {
        const double x=(i+.5)*input/output-.5;
        const int left=int(std::floor(x));
        const double t=x-left,u=1.-t;
        auto &tap=map[i];
        for (int j=0;j<4;++j) tap.pos[j]=qBound(0,left-1+j,input-1);
        tap.weight[0]=qRound(-128*t*u*u);
        tap.weight[1]=qRound(256*(1.-2.5*t*t+1.5*t*t*t));
        tap.weight[3]=qRound(-128*t*t*u);
        tap.weight[2]=256-tap.weight[0]-tap.weight[1]-tap.weight[3];
    }
    return map;
}

inline QRgb blend(const int *w,QRgb a,QRgb b,QRgb c,QRgb d)
{
    auto part=[=](int shift) {
        return qBound(0,(w[0]*int((a>>shift)&255)+w[1]*int((b>>shift)&255)
                      +w[2]*int((c>>shift)&255)+w[3]*int((d>>shift)&255)+128)>>8,255);
    };
    return qRgb(part(16),part(8),part(0));
}

QImage enlarge(const QImage &image,QSize target)
{
    QImage result(target,QImage::Format_RGB32);
    if (result.isNull()) return {};
    const auto cols=taps(image.width(),target.width()), rows=taps(image.height(),target.height());
    // 四行循环缓冲，避免同时分配两张 4K 中间图。
    std::array<QVector<QRgb>,4> cache;
    int cached[4]={-1,-1,-1,-1};
    for (int y=0;y<target.height();++y) {
        const auto &v=rows[y];
        const QRgb *lines[4];
        for (int n=0;n<4;++n) {
            const int index=v.pos[n], slot=index%4;
            auto &line=cache[slot];
            if (cached[slot]!=index) {
                line.resize(target.width());
                const auto *src=reinterpret_cast<const QRgb *>(image.constScanLine(index));
                for (int x=0;x<target.width();++x) {
                    const auto &h=cols[x];
                    line[x]=blend(h.weight,src[h.pos[0]],src[h.pos[1]],src[h.pos[2]],src[h.pos[3]]);
                }
                cached[slot]=index;
            }
            lines[n]=line.constData();
        }
        auto *dst=reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x=0;x<target.width();++x)
            dst[x]=blend(v.weight,lines[0][x],lines[1][x],lines[2][x],lines[3][x]);
    }
    return result;
}
}

QSize SceneRaster::target(QSize logical,qreal scale,int limit)
{
    if (logical.isEmpty()) return {};
    const QSize physical=logical*scale;
    // 沿用窗口宽高比，超宽屏与竖屏按像素总量限制，避免多个屏幕合并时无限增长。
    const int height=limit==1080 || limit==1440 ? limit : 2160;
    const double budget=height*height*16./9.;
    const double ratio=qMin(1.,qMin(5120./qMax(physical.width(),physical.height()),
        std::sqrt(budget/(double(physical.width())*physical.height()))));
    return (physical*ratio).expandedTo({1,1});
}

QImage SceneRaster::preview(int preset,const QImage &custom,QSize bounds)
{
    if (!custom.isNull()) {
        if (bounds.width()>=custom.width() && bounds.height()>=custom.height()) return custom;
        return custom.scaled(custom.size().scaled(bounds,Qt::KeepAspectRatio).expandedTo({1,1}),
                             Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    }
    QImageReader reader(Artwork::path(preset));
    if (reader.size().isEmpty() || reader.size().width()*qint64(reader.size().height())>32000000) return {};
    reader.setScaledSize(reader.size().scaled(bounds,Qt::KeepAspectRatio));
    return reader.read();
}

QImage SceneRaster::source(int preset, const QImage &custom)
{
    // 高清渲染只读原图，不复用设置面板的小尺寸缩略图。
    if (!custom.isNull()) return custom;
    QImageReader reader(Artwork::path(preset));
    if (reader.size().isEmpty() || reader.size().width()*qint64(reader.size().height())>32000000) return {};
    return reader.read();
}

QRect SceneRaster::crop(QSize source,QSize pixels,int id)
{
    const auto size=pixels.scaled(source,Qt::KeepAspectRatio).expandedTo({1,1});
    return QRect((source.width()-size.width())/2,
                 qRound((source.height()-size.height())*Artwork::verticalFocus(id)),
                 size.width(),size.height());
}

// 在原图采样空间做有限的亮度反锐化。只在放大时执行一次，避免描边过冲和逐帧闪烁。
static QImage detail(const QImage &image)
{
    auto out=image.copy();
    for (int y=1;y<image.height()-1;++y) {
        const auto row=[&](int dy){return reinterpret_cast<const QRgb *>(image.constScanLine(y+dy));};
        auto *dst=reinterpret_cast<QRgb *>(out.scanLine(y));
        const auto *a=row(-1), *b=row(0), *c=row(1);
        for (int x=1;x<image.width()-1;++x) {
            const int diff=4*qGray(b[x])-qGray(a[x])-qGray(c[x])-qGray(b[x-1])-qGray(b[x+1]);
            const int gain=qBound(-9,diff/8,9);
            dst[x]=qRgb(qBound(0,qRed(b[x])+gain,255),qBound(0,qGreen(b[x])+gain,255),
                        qBound(0,qBlue(b[x])+gain,255));
        }
    }
    return out;
}

QImage SceneRaster::render(const QImage &source,QSize pixels,QSize logical,bool dark,int id)
{
    if (source.isNull() || pixels.isEmpty() || logical.isEmpty()) return {};
    // 先居中裁切再缩放，竖图和超宽图都不会创建越界的大画布。
    const QRect region=SceneRaster::crop(source.size(),pixels,id);
    const auto crop=region.size();
    auto tint=dark ? QColor("#081224") : QColor("#F7FBFF");
    const bool up=pixels.width()>crop.width() || pixels.height()>crop.height();
    QImage out;
    if (up) {
        QImage flat(crop,QImage::Format_RGB32);
        if (flat.isNull()) return {};
        flat.fill(tint);
        QPainter p(&flat);
        p.drawImage(flat.rect(),source,region);
        p.end();
        out=enlarge(Artwork::layered(id) ? detail(flat) : flat,pixels);
    } else {
        out=QImage(pixels,QImage::Format_RGB32);
        if (out.isNull()) return {};
        out.fill(tint);
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(out.rect(),source,region);
    }
    // 局部动画需在原始像素上计算，文字衬底最后叠加以保持固定。
    if (out.isNull() || Artwork::layered(id)) return out;
    // 衬底锚定逻辑坐标，在 100% 到 200% 的缩放下均对齐标题和页脚。
    QPainter bg(&out);
    bg.scale(double(pixels.width())/logical.width(),double(pixels.height())/logical.height());
    shade(bg,logical,dark);
    bg.end();
    return out;
}

void SceneRaster::shade(QPainter &bg,QSize logical,bool dark)
{
    auto tint=dark ? QColor("#081224") : QColor("#F7FBFF");
    QLinearGradient fade(0,0,0,logical.height());
    auto stop=[&](double y,int a) {tint.setAlpha(a); fade.setColorAt(qBound(0.,y/logical.height(),1.),tint);};
    stop(0,0); stop(63,0); stop(64,215); stop(156,205); stop(202,15);
    stop(logical.height()-65,12); stop(logical.height()-35,208); stop(logical.height(),212);
    bg.fillRect(QRect(QPoint(),logical),fade);
}
