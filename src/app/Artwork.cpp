// SPDX-License-Identifier: GPL-3.0-only
#include "app/Artwork.h"

QString Artwork::path(int id)
{
    // 只从可执行文件中读取预设。安装、便携和在线更新共用完全一致的资源。
    return QStringLiteral(":/brand/scenes/%1.%2").arg(id).arg(id==Team ? "png" : "jpg");
}

double Artwork::verticalFocus(int id)
{
    // 横向预览和宽屏优先保留头顶。浪花构图需要同时保留前景海面。
    switch (id) {
    case Bond: case Voyage: case Dawn: case Ember: return .08;
    case Moon: case Team: case Surf: return .44;
    default: return layered(id) ? .18 : .5;
    }
}
