// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QVector>
#include <QColor>
#include <QPointF>
#include <QImage>

namespace ArtworkMotion {
// 坐标在宽 550 的画稿上标注。长短轴和旋角沿发束、飘带、云丝与浪脊方向取值。
// 椭圆边缘以零斜率衰减，留出脸、手、文字和硬质物件的固定锚区。
enum Material { Strand, Fabric, Vapor, Ripple, Flame, Wind, MoonHair, MoonSleeve,
                FrostHair, FrostFringe, FrostSleeve, FrostWater, TeamHair, TeamSleeve,
                PortraitHair, PortraitCloth, BondHair, BondSleeve, VoyageHair, VoyageCloud };
struct Zone {
    Material type;
    float x,y,rx,ry,angle,dx,dy;
};
enum Scatter { None, Blossom, Bamboo };
struct Layers {
    int height=309;
    QVector<Zone> zones;
    QColor glow;
    Scatter foliage=None;
    int direction=1;
    QVector<QPointF> stars;
};
Layers layers(int id);
// 云海流岚的发束、披帛在轮廓上相接，共用连续的风场，返回画稿坐标下的摆幅。
QPointF peaksWind(float x,float y);

// 只缓存发丝与山体交叠的局部。前景为预乘透明色，背景由原图及被遮挡处的补色组成。
struct PeaksHair {
    QRect area;
    QImage foreground,backdrop;
};
PeaksHair splitPeaksHair(const QImage &base,const QRectF &visible);
}
