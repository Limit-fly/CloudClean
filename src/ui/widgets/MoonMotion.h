// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QPointF>
#include <QRectF>
class QPainter;
class QRegion;

namespace MoonMotion {
struct Bend {
    QPointF span;
    bool sleeve=false;
};
// 仅在取景范围改变时标记可动部位，每帧只计算风的相位。
Bend at(float x,float y,const QRectF &visible);
float breeze(float x,float y,bool sleeve,float angle);
void leaves(QPainter &p,double cycle,QRegion &dirty);
}
