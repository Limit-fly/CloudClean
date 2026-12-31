// SPDX-License-Identifier: GPL-3.0-only
#pragma once

class QComboBox;
class QSpinBox;

namespace FieldControls {
// 使用标准 Qt 输入控件，页面只需配置内容和信号。
QComboBox *choice();
QSpinBox *number();
}
