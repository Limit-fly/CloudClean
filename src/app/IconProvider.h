#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

/**
 * @brief 线性 SVG 图标工厂。
 *
 * 所有图标以内联 SVG 字符串保存，通过 QtSvg 在运行时按指定颜色与尺寸渲染，
 * 不需要外部图标文件或资源包；同一 (名称, 尺寸, 颜色) 会缓存像素图。
 */
namespace IconProvider {

/// 渲染为指定颜色的像素图（自动适配当前屏幕缩放比例）。
QPixmap pixmap(const QString &name, int size, const QColor &color);

/// 普通单色图标。
QIcon icon(const QString &name, int size, const QColor &color = QColor(QStringLiteral("#55555A")));

/// 双态图标：未选中用 offColor，选中（QIcon::On）用 onColor，用于左侧导航按钮。
QIcon dualIcon(const QString &name, int size, const QColor &offColor, const QColor &onColor);

} // namespace IconProvider
