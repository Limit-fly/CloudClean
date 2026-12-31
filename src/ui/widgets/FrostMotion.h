// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ui/widgets/ArtworkLayers.h"
class QPainter;
class QRegion;

namespace FrostMotion {
struct Bend {
    QPointF span;
    ArtworkMotion::Material type=ArtworkMotion::FrostHair;
};
Bend at(float x,float y,const QRectF &visible);
QPointF wave(float x,float y,ArtworkMotion::Material type,float angle);

struct Mote {
    QRectF area;
    QImage texture;
    int index;
};
// 每次更换底图或裁切范围时提取一次原画中的碎晶，逐帧复用透明纹理。
QVector<Mote> lift(QImage &base,const QRectF &visible);
void drift(QPainter &p,const QVector<Mote> &motes,double cycle,QRegion &dirty);
}
