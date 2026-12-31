// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ui/widgets/ArtworkLayers.h"
class QPainter;
class QRegion;

namespace PortraitMotion {
struct Bend {
    QPointF span;
    ArtworkMotion::Material type=ArtworkMotion::PortraitHair;
};
Bend at(int id,float x,float y,const QRectF &visible);
QPointF wave(float x,float y,bool cloth,float angle);
void dust(int id,QPainter &p,double cycle,QRegion &dirty);
}
