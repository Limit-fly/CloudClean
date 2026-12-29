#pragma once

/// 主窗口中的一级页面（与 QStackedWidget 索引一致，新增页面保留原有命令行编号）。
enum AppPage {
    PageClean = 0,     ///< 垃圾清理
    PageRegistry = 1,  ///< 注册表清理
    PageHardware = 2,  ///< 硬件信息
    PageHistory = 3,   ///< 清理记录
    PageAbout = 4,     ///< 关于软件
    PageLargeFiles = 5,
    PageUninstall = 6,
    PageSettings = 7,
    PageCount
};
