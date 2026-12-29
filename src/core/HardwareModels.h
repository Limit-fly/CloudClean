#pragma once

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>

/// 处理器信息（CPUID + 注册表 + Win32 缓存/核心拓扑）。
struct CpuInfo {
    QString name;           ///< 品牌字符串，如 "Intel(R) Core(TM) i7-4790 CPU @ 3.60GHz"
    QString vendor;         ///< "GenuineIntel" / "AuthenticAMD"
    QString identifier;     ///< 注册表 ProcessorNameString 对应的 Identifier
    QString socket;         ///< 插槽标识，如 "SOCKET 0"
    QString architecture;   ///< "x64架构" / "x86架构"
    QString familyText;     ///< "x86 Family 6 Model 12 Stepping 3"
    QString instructions;   ///< 支持的指令集（MMX / SSE2 / AVX2 / EM64T ...）
    int physicalCores = 0;
    int logicalThreads = 0;
    int packages = 1;
    int family = 0;
    int model = 0;
    int stepping = 0;
    double maxClockGhz = 0.0;
    quint32 cpuid = 0;      ///< CPUID(1).EAX 原始值（与参考软件 "CPUID BFEBFBFF000306C3" 对应）
    quint64 l1Bytes = 0;    ///< 所有核心 L1 缓存合计
    quint64 l2Bytes = 0;
    quint64 l3Bytes = 0;
    quint32 pageSize = 0;
    quint32 allocationGranularity = 0;
    quint64 minAppAddress = 0;
    quint64 maxAppAddress = 0;
    bool vtSupported = false;      ///< CPU 是否支持硬件虚拟化（VMX / SVM）
    bool hypervisorPresent = false;///< 当前是否运行在 Hypervisor 之上
};

struct MemoryModule {
    QString bank;
    QString slot;
    QString manufacturer;
    QString partNumber;
    QString serial;
    QString type;          ///< "DDR3" / "DDR4" / "DDR5" ...
    QString formFactor;    ///< "DIMM" / "SODIMM" ...
    quint64 capacityBytes = 0;
    int speedMhz = 0;
    int configuredSpeedMhz = 0;
};

struct MemoryInfo {
    QVector<MemoryModule> modules;
    int totalSlots = 0;
    int usedSlots = 0;
    quint64 maxCapacityBytes = 0;
    quint64 totalBytes = 0;      ///< 系统可用物理内存总量（GlobalMemoryStatusEx）
    quint64 availableBytes = 0;
    quint64 commitTotal = 0;     ///< 已提交虚拟内存
    quint64 commitLimit = 0;
    double loadPercent = 0.0;
};

struct GpuInfo {
    QString name;
    QString vendor;
    QString driverVersion;
    QString driverDate;
    QString videoProcessor;
    QString videoMode;
    QString pnpId;
    QString dacType;
    quint64 vramBytes = 0;
    int currentRefreshRate = 0;
};

struct SoundInfo {
    QString name;
    QString manufacturer;
    QString status;
    QString deviceId;
    QString pnpId;
    QString driverVersion;
};

struct NetAdapterInfo {
    QString name;
    QString manufacturer;
    QString macAddress;
    QString adapterType;
    QString connectionName;
    QString pnpId;
    QString ipAddresses;
    QString gateways;
    QString dhcp;
    quint64 speedBps = 0;
    bool physical = false;
};

struct BoardInfo {
    QString manufacturer;
    QString product;
    QString version;
    QString serial;
    QString biosVendor;
    QString biosVersion;
    QString biosName;
    QString biosDate;
    QString oemVersion;
    QString systemVendor;
    QString systemModel;
    QString systemSerial;
    QString uuid;
    QString chassisType;
    QString systemType;
    QString domain;
    bool partOfDomain = false;
};

/// 单台活动显示器的独立信息（显示器页按"一台一栏"展示）。
struct MonitorDeviceInfo {
    QString deviceName;        ///< 友好名称，如 "Generic PnP Monitor"
    QString deviceId;          ///< 例如 "MONITOR\ACR0471\{...}\0001"
    QString displayDevice;     ///< 例如 "\\.\DISPLAY1"
    int width = 0;
    int height = 0;
    int refreshRate = 0;
    int bpp = 0;
    int dpiPercent = 100;
    bool primary = false;
    QString manufacturerCode;
    QString productCode;
    QString serial;
    int week = 0;
    int year = 0;
    double sizeInch = 0.0;
    int widthCm = 0;
    int heightCm = 0;
    QString edidVersion;
};

struct MonitorInfo {
    QString deviceName;
    QString manufacturerCode; ///< EDID 三字母厂商代码，如 "ACR"
    QString productCode;
    QString serial;
    int width = 0;
    int height = 0;
    int refreshRate = 0;
    int bpp = 0;
    int dpiPercent = 100;
    int week = 0;
    int year = 0;
    double sizeInch = 0.0;
    double widthCm = 0.0;
    double heightCm = 0.0;
    QString edidVersion;      ///< 例如 "1.3"
    int edidBlocks = 0;       ///< 注册表中检测到的有效 EDID 数量（含虚拟显示器）
    int activeMonitors = 1;   ///< 当前活动的物理显示器数量（EnumDisplayMonitors）
    QStringList modes;        ///< 支持的主要显示模式
    QVector<MonitorDeviceInfo> monitors; ///< 逐台活动显示器（主显示器排在最前）
};

struct DiskInfo {
    QString model;
    QString interfaceType;
    QString mediaType;
    QString serial;
    QString firmware;
    QString status;
    quint64 sizeBytes = 0;
    quint64 cylinders = 0;
    quint64 tracks = 0;
    quint64 sectors = 0;
    int partitions = 0;
    int heads = 0;
    int sectorsPerTrack = 0;
    int bytesPerSector = 0;
    int tracksPerCylinder = 0;
};

struct PartitionInfo {
    QString letter;      ///< "C:" 或 ""（无盘符）
    QString label;
    QString fileSystem;
    quint64 sizeBytes = 0;
    quint64 freeBytes = 0;
    int diskOrdinal = 0; ///< 所属物理硬盘序号（1 起始，与硬盘信息页的"硬盘 N"一致）；0 = 未识别
    QString diskModel;   ///< 所属物理硬盘型号
};

struct OsInfo {
    QString productName;
    QString displayVersion;
    QString build;
    QString ubr;
    QString arch;
    QString installDate;
    QString registeredOwner;
    QString computerName;
    QString userName;
    QString domain;
    QString systemDrive;
    QString windowsDir;
    QDateTime bootTime;
    quint64 uptimeSeconds = 0;
};

struct BatteryInfo {
    bool present = false;
    QString name;
    QString status;
    int percent = -1;
};

/**
 * @brief 一次硬件检测的完整结果，供各硬件子页面展示。
 */
struct HardwareInfo {
    bool wmiAvailable = false;
    QStringList warnings;

    CpuInfo cpu;
    MemoryInfo memory;
    QVector<GpuInfo> gpus;
    QVector<SoundInfo> sounds;
    QVector<NetAdapterInfo> networks;
    BoardInfo board;
    MonitorInfo monitor;
    QVector<DiskInfo> disks;
    QVector<PartitionInfo> partitions;
    OsInfo os;
    BatteryInfo battery;

    /// 整机标题，例如 "Acer Aspire TC-651"。
    QString computerTitle() const;
    /// 系统摘要，例如 "Microsoft Windows 10 专业版 Build 19045 · 64 位"。
    QString osSummary() const;
    /// 参考软件格式的简短系统行："Microsoft Windows 10 专业版 Build 19045 64 位"。
    QString osShortLine() const;
};

Q_DECLARE_METATYPE(HardwareInfo)
