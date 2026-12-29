#pragma once

#include "core/HardwareModels.h"

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

/// 硬件信息页的子标签顺序（与参考软件保持一致）。
enum HardwareTab {
    TabOverview = 0,
    TabCpu,
    TabMemory,
    TabGpu,
    TabSound,
    TabNetwork,
    TabBoard,
    TabMonitor,
    TabDisk,
    TabSystemInfo,
    TabCount
};

/// 带标题的设备子分组（显卡 / 网卡 / 硬盘）：先显示"显卡1：<名称>"这样的标题，再在下方列出该设备的子项。
struct KvGroup {
    QString title;                         ///< 子分组标题，例如 "显卡 1：Intel(R) HD Graphics 4600"
    QVector<QPair<QString, QString>> rows; ///< 该设备的子项 (标签, 值)
    int columns = 2;                       ///< 1 = 单列，2 = 双列
    QVector<int> fullWidthRows;            ///< 需要独占整行的行下标（如网卡 IP 地址，保证一行放 4 个）
};

/// 并排分栏卡片（内存条 / 显示器）：每根内存、每台显示器各占一栏，栏内按"标签在上、值在下"竖排。
struct InfoCard {
    QString icon;      ///< 卡片左上角图标名（IconProvider）
    QString title;     ///< 卡片标题，例如 "内存条 1" / "显示器 1（主显示器）"
    QString subtitle;  ///< 卡片副标题，例如插槽位置或显示器名称
    QVector<QPair<QString, QString>> rows; ///< 卡片内的键值项
};

/// 详情页中的一个分组（例如 "基本信息" / "更多信息" / "内存条" / "显卡列表"）。
/// rows、groups、cards 三种内容可按需单独或组合使用。
struct KvSection {
    QString title;
    QVector<QPair<QString, QString>> rows; ///< 普通键值行 (标签, 值)
    int columns = 2;                       ///< 普通行的列数：1 = 单列（长文本 / 列表），2 = 双列
    QVector<KvGroup> groups;               ///< 子分组（每个设备一个标题 + 子项列表）
    QVector<InfoCard> cards;               ///< 并排分栏卡片（每个设备一栏）
    int cardColumns = 0;                   ///< 卡片每行栏数；0 表示按卡片数量自动分栏（每行最多 4 栏）
    QVector<int> fullWidthRows;            ///< 普通键值行中需要独占整行的行下标
};

/// 一个硬件子标签详情页的完整展示内容。
struct HardwareDetail {
    QString icon;      ///< IconProvider 图标名
    QString title;     ///< 页面大标题
    QString subtitle;  ///< 页面副标题
    QVector<KvSection> sections;
};

/// 概览页信息列表中的一行。
struct OverviewRow {
    QString icon;
    QString label;
    QString value;
    int targetTab = -1; ///< 点击后跳转的 HardwareTab
};

/**
 * @brief 硬件展示内容生成器（纯函数，无界面依赖）。
 *
 * 把 HardwareInfo 转换成各标签页的标题、副标题与键值对表格，
 * 让 HardwarePage / HardwareDetailWidget 只负责排版渲染，字段口径集中在这里维护。
 */
namespace HardwareContent {

QStringList tabNames();

/// "Microsoft Windows 10 专业版 Build 19045 64 位" 风格的概览副标题。
QString overviewOsLine(const HardwareInfo &info);

/// 概览页信息列表（中央处理器 / 内存 / 显卡 / 主板 / 显示器 / 硬盘 / 网卡 / 声卡 / 电池）。
QVector<OverviewRow> buildOverviewRows(const HardwareInfo &info);

/// 生成指定标签页的详情内容。
HardwareDetail buildDetail(HardwareTab tab, const HardwareInfo &info);

/// 把详情内容转为纯文本（供"复制本页"使用）。
QString detailToPlainText(const HardwareDetail &detail);

/// 把概览内容转为纯文本（供"复制本页"使用）。
QString overviewToPlainText(const HardwareInfo &info);

} // namespace HardwareContent
