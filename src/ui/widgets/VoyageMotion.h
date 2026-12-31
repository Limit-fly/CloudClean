// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ui/widgets/ArtworkLayers.h"

namespace VoyageMotion {
struct Bend {
    QPointF span;
    ArtworkMotion::Material type=ArtworkMotion::VoyageHair;
};
struct Light {
    QPointF pos;
    double radius,brightness;
    bool star;
};
Bend at(float x,float y,const QRectF &visible);
QPointF wave(float x,float y,float angle);
QPointF billow(float x,float y,float angle);
constexpr int cloudCycles=2;
QVector<Light> lights(double cycle);
}
