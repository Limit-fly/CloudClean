// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ui/widgets/ArtworkLayers.h"
class QPainter;
class QRegion;

namespace TeamMotion {
struct Bend {
    QPointF span;
    ArtworkMotion::Material type=ArtworkMotion::TeamHair;
};
Bend at(float x,float y,const QRectF &visible);
QPointF wave(float x,float y,ArtworkMotion::Material type,float angle);
void fire(QPainter &p,double cycle,QRegion &dirty);
}
