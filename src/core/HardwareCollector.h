#pragma once

#include "core/HardwareModels.h"

#include <atomic>

/**
 * @brief 硬件信息采集器：聚合 WMI（ROOT\CIMV2）、Win32 API、CPUID 与 EDID 注册表数据。
 *
 * collect() 会执行若干次 WMI 查询，耗时通常在 1~4 秒，请在后台线程中调用；
 * 单个数据源失败不会中断整体检测，而是记录到 HardwareInfo::warnings 中。
 */
class HardwareCollector {
public:
    static HardwareInfo collect(const std::atomic_bool *cancel = nullptr);
};
