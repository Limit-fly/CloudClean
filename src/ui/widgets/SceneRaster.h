// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QImage>
class QPainter;

namespace SceneRaster {
// logical 为 Qt 逻辑像素，scale 为窗口当前所在显示器的缩放比。
QSize target(QSize logical,qreal scale,int limit);
QImage preview(int preset, const QImage &custom, QSize bounds);
QImage source(int preset, const QImage &custom = {});
QRect crop(QSize source,QSize pixels,int id);
void shade(QPainter &p,QSize logical,bool dark);
QImage render(const QImage &source,QSize pixels,QSize logical,bool dark,int id=-1);
}
