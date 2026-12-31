// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QString>

// 稳定编号写入设置，资源文件和运动轨迹使用同一编号，升级时保留已有选择。
namespace Artwork {
enum Id { Team=12, Peaks, Frost, Moon, Sun, Village, Ember, Dawn, Bond, Voyage, Surf, End };
inline bool layered(int id) { return id>=Team && id<End; }
QString path(int id);
double verticalFocus(int id);
}
