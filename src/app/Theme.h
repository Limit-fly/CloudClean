#pragma once

#include "app/SceneStyle.h"
#include <QColor>
#include <QIcon>
#include <QString>

/**
 * @brief 视觉主题：预设、自定义色、深浅模式与全局样式表。
 * 所有界面文件只引用这里的颜色常量与 objectName 约定，便于统一换肤。
 */
class QWidget;
class QLabel;

namespace Theme {

struct Options {
    int preset = 0;
    bool dark = false;
    bool motion = true;
    QColor accent, header; // 无效值表示沿用预设
    int radius = -1;
    SceneStyle scene;
};
inline constexpr int traditionalCount = 4;
inline constexpr int presetCount = 12;
Options current();
Options profile(const QString &file, bool dark);
bool writeProfiles(const QString &file,const Options &selected,const Options &other);
void storeProfile(const QString &file, const Options &options);
inline bool dynamic() { return current().preset >= traditionalCount; }
QString series(int index);
void load(const QString &settings);
void save(const QString &settings, const Options &options);
void apply(const Options &options);
void preview(QWidget *picker, const Options &options);
void previewScene(SceneStyle scene);
void set(QWidget *widget, const QString &source);
QIcon icon(const QString &name,int size,const QColor &base);
void labelIcon(QLabel *label,const QString &name,int size,const QColor &base);
QColor ink(const QColor &base);
QColor header(bool right = false);
QColor primary();
QString presetName(int index);
QColor swatch(int index, bool header);
int corners();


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
    return ink(QColor(QString::fromLatin1(hex)));
}

/// 应用级全局样式表（字体、按钮、输入框、标签页、滚动条、树视图等）。
QString styleSheet();

} // namespace Theme
