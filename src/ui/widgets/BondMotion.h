// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ui/widgets/ArtworkLayers.h"
class QRegion;

namespace BondMotion {
struct Bend {
    QPointF span;
    ArtworkMotion::Material type=ArtworkMotion::BondHair;
};
Bend at(float x,float y,const QRectF &visible);
QPointF wave(float x,float y,bool sleeve,float angle);
// 首次建图时还原光斑下的夜空，播放时根据移动后的发丝轮廓遮挡星光。
void clearStars(QImage &base,const QRectF &visible);
void starlight(QImage &frame,const QRectF &visible,double cycle,QRegion &dirty);
}
