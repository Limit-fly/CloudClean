// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QStyle>

namespace ControlStyle {
// 入口和测试程序共用同一个 Fusion 基础样式。
void install();
void drawCheck(QPainter &p, const QRect &rect, Qt::CheckState check, QStyle::State state);
}
