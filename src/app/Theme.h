#pragma once

#include <QColor>
#include <QString>

/**
 * @brief 视觉主题：网易云音乐风格的配色与全局样式表（红 + 白 + 浅灰）。
 * 所有界面文件只引用这里的颜色常量与 objectName 约定，便于统一换肤。
 */
namespace Theme {

inline constexpr const char *kPrimary = "#EC4141";      ///< 网易云红
inline constexpr const char *kPrimaryDark = "#D7353D";
inline constexpr const char *kPrimaryHover = "#F25555";
inline constexpr const char *kPrimarySoft = "#FFF1F1";   ///< 浅红底
inline constexpr const char *kPrimaryBorder = "#FFD9D9";

inline constexpr const char *kText = "#1F1F1F";
inline constexpr const char *kTextRegular = "#333333";
inline constexpr const char *kTextSecondary = "#7A7A7E";
inline constexpr const char *kTextHint = "#A6A6AA";

inline constexpr const char *kBackground = "#FFFFFF";
inline constexpr const char *kSidebar = "#F7F7F8";
inline constexpr const char *kHover = "#F4F4F5";
inline constexpr const char *kBorder = "#EDEDEF";
inline constexpr const char *kSeparator = "#F2F2F3";

inline constexpr const char *kSuccess = "#2FA36B";
inline constexpr const char *kWarning = "#E6A23C";

inline QColor color(const char *hex)
{
    return QColor(QString::fromLatin1(hex));
}

/// 应用级全局样式表（字体、按钮、输入框、标签页、滚动条、树视图等）。
QString styleSheet();

} // namespace Theme
