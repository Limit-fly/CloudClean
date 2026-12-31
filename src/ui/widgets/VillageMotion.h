// SPDX-License-Identifier: GPL-3.0-only
#pragma once
class QPainter;
class QRegion;

namespace VillageMotion {
struct Fire {
    double consumed,heat,sparks;
};
// age 是单片叶子从进入到离开的飞行进度，与全场的循环进度分开。
Fire burn(int index,double age);
// cycle 为整轮动画的归一化进度，轨迹和燃烧进度均由时间确定。
void leaves(QPainter &p,double cycle,QRegion &dirty);
}
