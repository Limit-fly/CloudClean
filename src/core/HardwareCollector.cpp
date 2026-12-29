#include <QCoreApplication>
#include "core/HardwareCollector.h"

#include "core/EdidParser.h"
#include "core/SystemMetrics.h"
#include "core/WmiClient.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSettings>
#include <QtMath>

#include <algorithm>
#include <vector>

#ifdef Q_OS_WIN
#include <windows.h>
#include <cpuid.h>
#endif

#ifdef Q_OS_WIN

namespace {

// ---------------------------------------------------------------------------
// 通用小工具
// ---------------------------------------------------------------------------

QString text(const QVariantMap &row, const QString &key)
{
    QString value = row.value(key).toString().trimmed();
    value.remove(QChar(0));
    return value;
}

quint64 number(const QVariantMap &row, const QString &key)
{
    return row.value(key).toULongLong();
}

int integer(const QVariantMap &row, const QString &key)
{
    return row.value(key).toInt();
}

/// 读取注册表中的字符串值（不存在时返回空字符串）。
QString regString(const QString &keyPath, const QString &valueName)
{
    QSettings settings(keyPath, QSettings::NativeFormat);
    return settings.value(valueName).toString().trimmed();
}

/// WMI 日期时间（"20230518131557.500000+480"）→ 本地 QDateTime。
QDateTime parseWmiDateTime(const QString &raw)
{
    if (raw.size() < 14) {
        return QDateTime();
    }
    return QDateTime::fromString(raw.left(14), QStringLiteral("yyyyMMddHHmmss"));
}

/// WMI 日期（"20160525000000.000000-000"）→ "2016-05-25"。
QString formatWmiDate(const QString &raw)
{
    if (raw.size() < 8) {
        return raw;
    }
    return QStringLiteral("%1-%2-%3").arg(raw.mid(0, 4), raw.mid(4, 2), raw.mid(6, 2));
}

QString smbiosMemoryType(int code)
{
    switch (code) {
    case 20: return QStringLiteral("DDR");
    case 21: return QStringLiteral("DDR2");
    case 22: return QStringLiteral("DDR2 FB-DIMM");
    case 24: return QStringLiteral("DDR3");
    case 25: return QStringLiteral("FBD2");
    case 26: return QStringLiteral("DDR4");
    case 27: return QStringLiteral("LPDDR");
    case 28: return QStringLiteral("LPDDR2");
    case 29: return QStringLiteral("LPDDR3");
    case 30: return QStringLiteral("LPDDR4");
    case 34: return QStringLiteral("DDR5");
    case 35: return QStringLiteral("LPDDR5");
    default: return code > 0 ? QCoreApplication::translate("CloudClean", "未知类型 (%1)").arg(code) : QCoreApplication::translate("CloudClean", "未知");
    }
}

QString smbiosFormFactor(int code)
{
    switch (code) {
    case 8: return QStringLiteral("DIMM");
    case 12: return QStringLiteral("SODIMM");
    case 11: return QStringLiteral("RIMM");
    case 13: return QStringLiteral("SRIMM");
    default: return QString();
    }
}

QString chassisTypeText(int code)
{
    switch (code) {
    case 3: case 4: case 5: case 6: case 7: case 15: case 16:
        return QCoreApplication::translate("CloudClean", "台式计算机");
    case 8: case 9: case 10: case 14:
        return QCoreApplication::translate("CloudClean", "笔记本");
    case 13:
        return QCoreApplication::translate("CloudClean", "一体机");
    case 30: case 31: case 32:
        return QCoreApplication::translate("CloudClean", "平板 / 变形本");
    case 17: case 23:
        return QCoreApplication::translate("CloudClean", "服务器");
    case 35:
        return QCoreApplication::translate("CloudClean", "迷你主机");
    default:
        return QCoreApplication::translate("CloudClean", "计算机");
    }
}

// ---------------------------------------------------------------------------
// 操作系统与整机
// ---------------------------------------------------------------------------

void fillOs(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    OsInfo &os = info.os;

    QString error;
    const QVector<QVariantMap> rows = wmi.query(QStringLiteral(
        "SELECT Caption, BuildNumber, OSArchitecture, InstallDate, RegisteredUser, SystemDrive, WindowsDirectory "
        "FROM Win32_OperatingSystem"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    if (!rows.isEmpty()) {
        const QVariantMap &r = rows.first();
        os.productName = text(r, QStringLiteral("Caption"));
        os.build = text(r, QStringLiteral("BuildNumber"));
        os.arch = text(r, QStringLiteral("OSArchitecture"));
        os.installDate = parseWmiDateTime(text(r, QStringLiteral("InstallDate"))).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        os.registeredOwner = text(r, QStringLiteral("RegisteredUser"));
        os.systemDrive = text(r, QStringLiteral("SystemDrive"));
        os.windowsDir = text(r, QStringLiteral("WindowsDirectory"));
    }

    // 注册表补充：DisplayVersion（如 22H2）、UBR（补丁号）与产品名兜底。
    const QString cv = QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion");
    const QString regProduct = regString(cv, QStringLiteral("ProductName"));
    const QString displayVersion = regString(cv, QStringLiteral("DisplayVersion"));
    const QString ubr = regString(cv, QStringLiteral("UBR"));
    const QString build = regString(cv, QStringLiteral("CurrentBuildNumber"));
    if (os.productName.isEmpty()) {
        os.productName = regProduct;
    }
    if (os.build.isEmpty()) {
        os.build = build;
    }
    os.displayVersion = displayVersion;
    os.ubr = ubr;

    // Windows 11 的 ProductName 仍可能写着 Windows 10（build >= 22000 时纠正）。
    if (os.build.toInt() >= 22000 && os.productName.contains(QStringLiteral("Windows 10"))) {
        os.productName.replace(QStringLiteral("Windows 10"), QStringLiteral("Windows 11"));
    }
    if (os.productName.isEmpty()) {
        os.productName = QStringLiteral("Microsoft Windows");
    }
    if (os.arch.isEmpty()) {
        os.arch = sizeof(void *) == 8 ? QCoreApplication::translate("CloudClean", "64 位") : QCoreApplication::translate("CloudClean", "32 位");
    }

    wchar_t buffer[256] = {0};
    DWORD size = 256;
    if (GetComputerNameW(buffer, &size)) {
        os.computerName = QString::fromWCharArray(buffer, static_cast<int>(size));
    }
    os.userName = qEnvironmentVariable("USERNAME");
    if (os.systemDrive.isEmpty()) {
        os.systemDrive = SystemMetrics::systemDriveRoot().left(2);
    }
    if (os.windowsDir.isEmpty()) {
        os.windowsDir = qEnvironmentVariable("SystemRoot");
    }

    const ULONGLONG uptimeMs = GetTickCount64();
    os.uptimeSeconds = static_cast<quint64>(uptimeMs / 1000ULL);
    os.bootTime = QDateTime::currentDateTime().addSecs(-static_cast<qint64>(os.uptimeSeconds));
}

void fillBoard(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    BoardInfo &b = info.board;
    QString error;
    auto fetch = [&](const QString &wql) {
        error.clear();
        const QVector<QVariantMap> rows = wmi.query(wql, &error);
        if (!error.isEmpty()) {
            warn.append(error);
        }
        return rows;
    };

    const auto systemRows = fetch(QStringLiteral(
        "SELECT Manufacturer, Model, SystemType, Domain, PartOfDomain FROM Win32_ComputerSystem"));
    if (!systemRows.isEmpty()) {
        const QVariantMap &r = systemRows.first();
        b.systemVendor = text(r, QStringLiteral("Manufacturer"));
        b.systemModel = text(r, QStringLiteral("Model"));
        b.systemType = text(r, QStringLiteral("SystemType"));
        b.domain = text(r, QStringLiteral("Domain"));
        b.partOfDomain = r.value(QStringLiteral("PartOfDomain")).toBool();
    }

    const auto productRows = fetch(QStringLiteral(
        "SELECT Vendor, Name, Version, IdentifyingNumber, UUID FROM Win32_ComputerSystemProduct"));
    if (!productRows.isEmpty()) {
        const QVariantMap &r = productRows.first();
        if (b.systemVendor.isEmpty()) {
            b.systemVendor = text(r, QStringLiteral("Vendor"));
        }
        if (b.systemModel.isEmpty()) {
            b.systemModel = text(r, QStringLiteral("Name"));
        }
        b.oemVersion = text(r, QStringLiteral("Version"));
        b.systemSerial = text(r, QStringLiteral("IdentifyingNumber"));
        b.uuid = text(r, QStringLiteral("UUID"));
    }

    const auto enclosureRows = fetch(QStringLiteral("SELECT ChassisTypes FROM Win32_SystemEnclosure"));
    if (!enclosureRows.isEmpty()) {
        const QVariantList types = enclosureRows.first().value(QStringLiteral("ChassisTypes")).toList();
        const int code = types.isEmpty() ? 0 : types.first().toInt();
        b.chassisType = chassisTypeText(code);
    }
    if (b.chassisType.isEmpty()) {
        b.chassisType = QCoreApplication::translate("CloudClean", "计算机");
    }

    const auto boardRows = fetch(QStringLiteral(
        "SELECT Manufacturer, Product, Version, SerialNumber FROM Win32_BaseBoard"));
    if (!boardRows.isEmpty()) {
        const QVariantMap &r = boardRows.first();
        b.manufacturer = text(r, QStringLiteral("Manufacturer"));
        b.product = text(r, QStringLiteral("Product"));
        b.version = text(r, QStringLiteral("Version"));
        b.serial = text(r, QStringLiteral("SerialNumber"));
    }

    const auto biosRows = fetch(QStringLiteral(
        "SELECT Manufacturer, SMBIOSBIOSVersion, ReleaseDate, Name FROM Win32_BIOS"));
    if (!biosRows.isEmpty()) {
        const QVariantMap &r = biosRows.first();
        b.biosVendor = text(r, QStringLiteral("Manufacturer"));
        b.biosVersion = text(r, QStringLiteral("SMBIOSBIOSVersion"));
        b.biosName = text(r, QStringLiteral("Name"));
        b.biosDate = formatWmiDate(text(r, QStringLiteral("ReleaseDate")));
    }
}

// ---------------------------------------------------------------------------
// 处理器
// ---------------------------------------------------------------------------

void fillCpu(HardwareInfo &info)
{
    CpuInfo &cpu = info.cpu;

    // 1) 注册表：品牌字符串、Identifier、插槽与标称频率。
    const QString cpuKey = QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0");
    cpu.name = regString(cpuKey, QStringLiteral("ProcessorNameString"));
    cpu.identifier = regString(cpuKey, QStringLiteral("Identifier"));
    cpu.vendor = regString(cpuKey, QStringLiteral("VendorIdentifier"));
    const int regMhz = regString(cpuKey, QStringLiteral("~MHz")).toInt();
    if (regMhz > 0) {
        cpu.maxClockGhz = regMhz / 1000.0; // WMI 不可用时也有标称主频
    }

    // 2) CPUID：厂商、Family/Model/Stepping、特性位与虚拟化支持。
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
    unsigned int a = 0, b = 0, c = 0, d = 0;
    __cpuid(0, a, b, c, d);
    const unsigned int maxBasic = a;
    char vendor[13] = {0};
    memcpy(vendor + 0, &b, 4);
    memcpy(vendor + 4, &d, 4);
    memcpy(vendor + 8, &c, 4);
    const QString cpuidVendor = QString::fromLatin1(vendor, 12).trimmed();
    if (cpu.vendor.isEmpty()) {
        cpu.vendor = cpuidVendor;
    }

    __cpuid(1, a, b, c, d);
    cpu.cpuid = a;
    cpu.stepping = static_cast<int>(a & 0xF);
    const int baseModel = static_cast<int>((a >> 4) & 0xF);
    const int baseFamily = static_cast<int>((a >> 8) & 0xF);
    const int extModel = static_cast<int>((a >> 16) & 0xF);
    const int extFamily = static_cast<int>((a >> 20) & 0xFF);
    cpu.family = (baseFamily == 0xF) ? baseFamily + extFamily : baseFamily;
    cpu.model = (baseFamily == 0x6 || baseFamily == 0xF) ? ((extModel << 4) | baseModel) : baseModel;

    const bool vmx = (c & (1u << 5)) != 0;
    const bool hypervisor = (c & (1u << 31)) != 0;

    QStringList isa;
    if (d & (1u << 23)) isa << QStringLiteral("MMX");
    if (d & (1u << 25)) isa << QStringLiteral("SSE");
    if (d & (1u << 26)) isa << QStringLiteral("SSE2");
    if (c & (1u << 0)) isa << QStringLiteral("SSE3");
    if (c & (1u << 9)) isa << QStringLiteral("SSSE3");
    if (c & (1u << 19)) isa << QStringLiteral("SSE4.1");
    if (c & (1u << 20)) isa << QStringLiteral("SSE4.2");
    if (c & (1u << 28)) isa << QStringLiteral("AVX");

    bool svm = false;
    bool lm = false;
    __cpuid(0x80000000u, a, b, c, d);
    const unsigned int maxExt = a;
    if (maxExt >= 0x80000001u) {
        __cpuid(0x80000001u, a, b, c, d);
        lm = (d & (1u << 29)) != 0;
        svm = (c & (1u << 2)) != 0;
    }
    if (maxBasic >= 7) {
        __cpuid_count(7, 0, a, b, c, d);
        if (b & (1u << 5)) isa << QStringLiteral("AVX2");
        if (b & (1u << 3)) isa << QStringLiteral("BMI1");
        if (b & (1u << 8)) isa << QStringLiteral("BMI2");
    }
    if (lm) {
        isa << QStringLiteral("EM64T");
    }
    cpu.instructions = isa.join(QStringLiteral(" / "));
    cpu.vtSupported = vmx || svm;
    cpu.hypervisorPresent = hypervisor;
    cpu.familyText = QStringLiteral("x86 Family %1 Model %2 Stepping %3")
                         .arg(cpu.family).arg(cpu.model).arg(cpu.stepping);
#endif

    // 3) Win32 拓扑：核心/线程/缓存/地址空间。
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    cpu.pageSize = si.dwPageSize;
    cpu.allocationGranularity = si.dwAllocationGranularity;
    cpu.minAppAddress = reinterpret_cast<quint64>(si.lpMinimumApplicationAddress);
    cpu.maxAppAddress = reinterpret_cast<quint64>(si.lpMaximumApplicationAddress);
    if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64) {
        cpu.architecture = QCoreApplication::translate("CloudClean", "x64架构");
    } else if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64) {
        cpu.architecture = QCoreApplication::translate("CloudClean", "ARM64架构");
    } else {
        cpu.architecture = QCoreApplication::translate("CloudClean", "x86架构");
    }

    cpu.logicalThreads = static_cast<int>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    if (cpu.logicalThreads <= 0) {
        cpu.logicalThreads = static_cast<int>(si.dwNumberOfProcessors);
    }

    DWORD bufferSize = 0;
    GetLogicalProcessorInformationEx(RelationAll, nullptr, &bufferSize);
    if (bufferSize > 0) {
        std::vector<BYTE> buffer(bufferSize);
        if (GetLogicalProcessorInformationEx(RelationAll,
                                             reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()),
                                             &bufferSize)) {
            int cores = 0;
            int packages = 0;
            quint64 l1 = 0, l2 = 0, l3 = 0;
            BYTE *ptr = buffer.data();
            BYTE *end = buffer.data() + bufferSize;
            while (ptr < end) {
                auto *entry = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(ptr);
                if (entry->Size == 0) {
                    break;
                }
                if (entry->Relationship == RelationProcessorCore) {
                    ++cores;
                } else if (entry->Relationship == RelationProcessorPackage) {
                    ++packages;
                } else if (entry->Relationship == RelationCache) {
                    const CACHE_RELATIONSHIP &cache = entry->Cache;
                    const quint64 bytes = cache.CacheSize;
                    if (cache.Level == 1) {
                        l1 += bytes;
                    } else if (cache.Level == 2) {
                        l2 += bytes;
                    } else if (cache.Level == 3) {
                        l3 += bytes;
                    }
                }
                ptr += entry->Size;
            }
            cpu.physicalCores = cores;
            cpu.packages = qMax(1, packages);
            cpu.l1Bytes = l1;
            cpu.l2Bytes = l2;
            cpu.l3Bytes = l3;
        }
    }
    if (cpu.physicalCores <= 0) {
        cpu.physicalCores = cpu.logicalThreads;
    }
}

void fillCpuWmi(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    QString error;
    const auto rows = wmi.query(QStringLiteral(
        "SELECT Name, Manufacturer, MaxClockSpeed, NumberOfCores, NumberOfLogicalProcessors, SocketDesignation, "
        "L2CacheSize, L3CacheSize FROM Win32_Processor"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    if (rows.isEmpty()) {
        return;
    }
    const QVariantMap &r = rows.first();
    CpuInfo &cpu = info.cpu;
    if (cpu.name.isEmpty()) {
        cpu.name = text(r, QStringLiteral("Name"));
    }
    const double ghz = integer(r, QStringLiteral("MaxClockSpeed")) / 1000.0;
    if (ghz > 0) {
        cpu.maxClockGhz = ghz;
    }
    cpu.socket = text(r, QStringLiteral("SocketDesignation"));
    if (cpu.physicalCores <= 0) {
        cpu.physicalCores = integer(r, QStringLiteral("NumberOfCores"));
    }
    if (cpu.logicalThreads <= 0) {
        cpu.logicalThreads = integer(r, QStringLiteral("NumberOfLogicalProcessors"));
    }
    if (cpu.l2Bytes == 0) {
        cpu.l2Bytes = static_cast<quint64>(integer(r, QStringLiteral("L2CacheSize"))) * 1024ULL;
    }
    if (cpu.l3Bytes == 0) {
        cpu.l3Bytes = static_cast<quint64>(integer(r, QStringLiteral("L3CacheSize"))) * 1024ULL;
    }
}

// ---------------------------------------------------------------------------
// 内存
// ---------------------------------------------------------------------------

void fillMemory(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    MemoryInfo &mem = info.memory;

    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        mem.totalBytes = status.ullTotalPhys;
        mem.availableBytes = status.ullAvailPhys;
        mem.loadPercent = static_cast<double>(status.dwMemoryLoad);
        mem.commitLimit = status.ullTotalPageFile;
        mem.commitTotal = status.ullTotalPageFile >= status.ullAvailPageFile
                              ? status.ullTotalPageFile - status.ullAvailPageFile
                              : 0;
    }

    QString error;
    const auto modules = wmi.query(QStringLiteral(
        "SELECT BankLabel, DeviceLocator, Manufacturer, PartNumber, SerialNumber, Capacity, Speed, "
        "ConfiguredClockSpeed, SMBIOSMemoryType, FormFactor FROM Win32_PhysicalMemory"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    for (const QVariantMap &r : modules) {
        MemoryModule m;
        m.bank = text(r, QStringLiteral("BankLabel"));
        m.slot = text(r, QStringLiteral("DeviceLocator"));
        m.manufacturer = text(r, QStringLiteral("Manufacturer"));
        m.partNumber = text(r, QStringLiteral("PartNumber"));
        m.serial = text(r, QStringLiteral("SerialNumber"));
        m.capacityBytes = number(r, QStringLiteral("Capacity"));
        m.speedMhz = integer(r, QStringLiteral("Speed"));
        m.configuredSpeedMhz = integer(r, QStringLiteral("ConfiguredClockSpeed"));
        m.type = smbiosMemoryType(integer(r, QStringLiteral("SMBIOSMemoryType")));
        m.formFactor = smbiosFormFactor(integer(r, QStringLiteral("FormFactor")));
        mem.modules.append(m);
    }
    mem.usedSlots = mem.modules.size();

    error.clear();
    const auto arrays = wmi.query(QStringLiteral(
        "SELECT MemoryDevices, MaxCapacityEx FROM Win32_PhysicalMemoryArray"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    if (!arrays.isEmpty()) {
        const QVariantMap &r = arrays.first();
        mem.totalSlots = integer(r, QStringLiteral("MemoryDevices"));
        const quint64 maxKb = number(r, QStringLiteral("MaxCapacityEx"));
        mem.maxCapacityBytes = maxKb * 1024ULL; // WMI 以 KB 为单位
    }
}

// ---------------------------------------------------------------------------
// 显卡 / 声卡
// ---------------------------------------------------------------------------

void fillGpus(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    QString error;
    const auto rows = wmi.query(QStringLiteral(
        "SELECT Name, AdapterCompatibility, AdapterRAM, DriverVersion, DriverDate, VideoProcessor, "
        "VideoModeDescription, PNPDeviceID, CurrentRefreshRate FROM Win32_VideoController"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    for (const QVariantMap &r : rows) {
        GpuInfo gpu;
        gpu.name = text(r, QStringLiteral("Name"));
        gpu.vendor = text(r, QStringLiteral("AdapterCompatibility"));
        gpu.driverVersion = text(r, QStringLiteral("DriverVersion"));
        gpu.driverDate = formatWmiDate(text(r, QStringLiteral("DriverDate")));
        gpu.videoProcessor = text(r, QStringLiteral("VideoProcessor"));
        gpu.videoMode = text(r, QStringLiteral("VideoModeDescription"));
        gpu.pnpId = text(r, QStringLiteral("PNPDeviceID"));
        gpu.vramBytes = number(r, QStringLiteral("AdapterRAM"));
        gpu.currentRefreshRate = integer(r, QStringLiteral("CurrentRefreshRate"));
        if (!gpu.name.isEmpty()) {
            info.gpus.append(gpu);
        }
    }
}

/// 从注册表读取 PnP 设备的驱动版本：Enum\<设备>\Driver → Control\Class\<驱动类实例>\DriverVersion。
/// 相比遍历 Win32_PnPSignedDriver（本机需 6~7 秒），直接读注册表只需毫秒级时间。
QString driverVersionFromRegistry(const QString &pnpDeviceId)
{
    if (pnpDeviceId.isEmpty()) {
        return QString();
    }
    const QString enumKey = QStringLiteral("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Enum\\") + pnpDeviceId;
    const QString driver = regString(enumKey, QStringLiteral("Driver"));
    if (driver.isEmpty()) {
        return QString();
    }
    return regString(QStringLiteral("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Class\\") + driver,
                     QStringLiteral("DriverVersion"));
}

void fillSounds(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    QString error;
    const auto rows = wmi.query(QStringLiteral(
        "SELECT Name, Manufacturer, Status, DeviceID, PNPDeviceID FROM Win32_SoundDevice"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    for (const QVariantMap &r : rows) {
        SoundInfo sound;
        sound.name = text(r, QStringLiteral("Name"));
        sound.manufacturer = text(r, QStringLiteral("Manufacturer"));
        sound.status = text(r, QStringLiteral("Status"));
        sound.deviceId = text(r, QStringLiteral("DeviceID"));
        sound.pnpId = text(r, QStringLiteral("PNPDeviceID"));
        sound.driverVersion = driverVersionFromRegistry(sound.pnpId);
        if (sound.driverVersion.isEmpty()) {
            sound.driverVersion = driverVersionFromRegistry(sound.deviceId);
        }
        if (!sound.name.isEmpty()) {
            info.sounds.append(sound);
        }
    }
}

// ---------------------------------------------------------------------------
// 网卡
// ---------------------------------------------------------------------------

void fillNetworks(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    QString error;
    const auto configs = wmi.query(QStringLiteral(
        "SELECT Index, IPAddress, DefaultIPGateway, DHCPEnabled FROM Win32_NetworkAdapterConfiguration"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    struct NetConfig {
        QString ips;
        QString gateways;
        QString dhcp;
    };
    QHash<int, NetConfig> configByIndex;
    for (const QVariantMap &r : configs) {
        NetConfig cfg;
        cfg.ips = r.value(QStringLiteral("IPAddress")).toStringList().join(QStringLiteral(", "));
        cfg.gateways = r.value(QStringLiteral("DefaultIPGateway")).toStringList().join(QStringLiteral(", "));
        cfg.dhcp = r.value(QStringLiteral("DHCPEnabled")).toBool() ? QCoreApplication::translate("CloudClean", "已启用") : QCoreApplication::translate("CloudClean", "未启用");
        configByIndex.insert(integer(r, QStringLiteral("Index")), cfg);
    }

    error.clear();
    const auto rows = wmi.query(QStringLiteral(
        "SELECT Index, Name, Manufacturer, MACAddress, AdapterType, Speed, NetConnectionID, PNPDeviceID, "
        "PhysicalAdapter, NetEnabled FROM Win32_NetworkAdapter"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    for (const QVariantMap &r : rows) {
        NetAdapterInfo net;
        net.name = text(r, QStringLiteral("Name"));
        net.manufacturer = text(r, QStringLiteral("Manufacturer"));
        net.macAddress = text(r, QStringLiteral("MACAddress"));
        net.adapterType = text(r, QStringLiteral("AdapterType"));
        net.connectionName = text(r, QStringLiteral("NetConnectionID"));
        net.pnpId = text(r, QStringLiteral("PNPDeviceID"));
        net.physical = r.value(QStringLiteral("PhysicalAdapter")).toBool();
        const quint64 speed = number(r, QStringLiteral("Speed"));
        net.speedBps = speed > 1000000000000ULL ? 0 : speed;
        if (net.name.isEmpty()) {
            continue;
        }
        // 只保留物理网卡、有连接名或有 MAC 的适配器，过滤纯软件的内部条目。
        if (!net.physical && net.connectionName.isEmpty() && net.macAddress.isEmpty()) {
            continue;
        }
        const NetConfig cfg = configByIndex.value(integer(r, QStringLiteral("Index")));
        net.ipAddresses = cfg.ips;
        net.gateways = cfg.gateways;
        net.dhcp = cfg.dhcp;
        if (net.adapterType.isEmpty()) {
            if (net.pnpId.isEmpty()) {
                net.adapterType = QCoreApplication::translate("CloudClean", "虚拟 / 隧道适配器");
            } else if (net.name.contains(QStringLiteral("Wireless"), Qt::CaseInsensitive)
                       || net.name.contains(QStringLiteral("Wi-Fi"), Qt::CaseInsensitive)
                       || net.name.contains(QStringLiteral("无线"))) {
                net.adapterType = QCoreApplication::translate("CloudClean", "无线网卡");
            } else {
                net.adapterType = QCoreApplication::translate("CloudClean", "以太网");
            }
        }
        info.networks.append(net);
    }
}

// ---------------------------------------------------------------------------
// 显示器（Win32 显示设置 + EDID）
// ---------------------------------------------------------------------------

/// 部分驱动把 59.94Hz 截断上报为 59，这里归一化为常见的整数标称刷新率。
int normalizeRefreshRate(int hz)
{
    switch (hz) {
    case 23: return 24;
    case 29: return 30;
    case 49: return 50;
    case 59: return 60;
    case 119: return 120;
    case 143: return 144;
    default: return hz;
    }
}

/// 枚举活动显示器时使用的原始条目。
struct RawMonitorItem {
    HMONITOR handle = nullptr;
    QString device;      ///< "\\.\DISPLAY1"
    bool primary = false;
};

BOOL CALLBACK collectMonitorProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam)
{
    auto *list = reinterpret_cast<QVector<RawMonitorItem> *>(lParam);
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMonitor, &mi)) {
        RawMonitorItem item;
        item.handle = hMonitor;
        item.device = QString::fromWCharArray(mi.szDevice);
        item.primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
        list->append(item);
    }
    return TRUE;
}

typedef HRESULT(WINAPI *GetDpiForMonitorFn)(HMONITOR, int, UINT *, UINT *);

QString productCodeText(int productCode)
{
    return QStringLiteral("0x") + QString::number(productCode, 16).rightJustified(4, QLatin1Char('0')).toUpper();
}

QString serialText(quint32 serial)
{
    if (serial == 0) {
        return QString();
    }
    return QStringLiteral("0x") + QString::number(serial, 16).rightJustified(8, QLatin1Char('0')).toUpper();
}

void fillMonitor(HardwareInfo &info)
{
    MonitorInfo &mon = info.monitor;

    HDC screenDc = GetDC(nullptr);
    const int dpi = GetDeviceCaps(screenDc, LOGPIXELSX);
    ReleaseDC(nullptr, screenDc);
    if (dpi > 0) {
        mon.dpiPercent = qRound(dpi * 100.0 / 96.0);
    }

    // 主显示器当前模式（ENUM_CURRENT_SETTINGS + nullptr 表示主显示设备）
    DEVMODEW dm;
    ZeroMemory(&dm, sizeof(dm));
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm)) {
        mon.width = static_cast<int>(dm.dmPelsWidth);
        mon.height = static_cast<int>(dm.dmPelsHeight);
        mon.bpp = static_cast<int>(dm.dmBitsPerPel);
        mon.refreshRate = normalizeRefreshRate(static_cast<int>(dm.dmDisplayFrequency));
    }

    // 逐个枚举活动显示器（主显示器排在最前），用于"一台一栏"展示。
    QVector<RawMonitorItem> rawMonitors;
    EnumDisplayMonitors(nullptr, nullptr, &collectMonitorProc, reinterpret_cast<LPARAM>(&rawMonitors));
    std::stable_sort(rawMonitors.begin(), rawMonitors.end(), [](const RawMonitorItem &a, const RawMonitorItem &b) {
        return a.primary && !b.primary;
    });
    mon.activeMonitors = qMax(1, rawMonitors.size());

    // 主显示器的友好名称（例如 "Generic PnP Monitor"）。
    DISPLAY_DEVICEW adapter;
    ZeroMemory(&adapter, sizeof(adapter));
    adapter.cb = sizeof(adapter);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &adapter, 0); ++i) {
        if (adapter.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) {
            DISPLAY_DEVICEW target;
            ZeroMemory(&target, sizeof(target));
            target.cb = sizeof(target);
            if (EnumDisplayDevicesW(adapter.DeviceName, 0, &target, 0)) {
                mon.deviceName = QString::fromWCharArray(target.DeviceString).trimmed();
            }
            if (mon.deviceName.isEmpty()) {
                mon.deviceName = QString::fromWCharArray(adapter.DeviceString).trimmed();
            }
            break;
        }
    }

    // 枚举当前显示适配器支持的模式（只保留 32 位色并去重；按分辨率与刷新率从高到低排序，最多列出 24 条）。
    struct DisplayModeItem {
        int width;
        int height;
        int refresh;
    };
    QVector<DisplayModeItem> collected;
    QSet<QString> seenModes;
    DEVMODEW mode;
    for (DWORD i = 0; i < 600; ++i) {
        ZeroMemory(&mode, sizeof(mode));
        mode.dmSize = sizeof(mode);
        if (!EnumDisplaySettingsW(nullptr, i, &mode)) {
            break;
        }
        if (mode.dmBitsPerPel != 32) {
            continue;
        }
        const int w = static_cast<int>(mode.dmPelsWidth);
        const int h = static_cast<int>(mode.dmPelsHeight);
        const int hz = normalizeRefreshRate(static_cast<int>(mode.dmDisplayFrequency));
        const QString key = QStringLiteral("%1x%2@%3").arg(w).arg(h).arg(hz);
        if (!seenModes.contains(key)) {
            seenModes.insert(key);
            collected.append({w, h, hz});
        }
    }
    std::sort(collected.begin(), collected.end(), [](const DisplayModeItem &a, const DisplayModeItem &b) {
        const qint64 areaA = static_cast<qint64>(a.width) * a.height;
        const qint64 areaB = static_cast<qint64>(b.width) * b.height;
        if (areaA != areaB) {
            return areaA > areaB;
        }
        if (a.refresh != b.refresh) {
            return a.refresh > b.refresh;
        }
        return a.width > b.width;
    });
    const int modeLimit = qMin(collected.size(), 24);
    for (int i = 0; i < modeLimit; ++i) {
        const DisplayModeItem &m = collected.at(i);
        // 使用 ASCII 的 "x" 而非乘号 "×"：后者在本机默认字体中缺字形，会显示为空白/方块。
        mon.modes.append(QCoreApplication::translate("CloudClean", "%1x%2 32位@%3Hz").arg(m.width).arg(m.height).arg(m.refresh));
    }

    // 解析注册表中的 EDID（可能包含面板与虚拟显示器等多块）。
    const QVector<EdidInfo> edids = EdidParser::readAllFromRegistry();
    mon.edidBlocks = edids.size();

    // 为主显示器选择汇总 EDID：优先与当前首选分辨率一致且尺寸信息最完整的那块。
    int chosenIndex = -1;
    for (int i = 0; i < edids.size(); ++i) {
        const EdidInfo &e = edids.at(i);
        if (e.preferredWidth == mon.width && e.preferredHeight == mon.height && e.sizeInch > 0.0) {
            if (chosenIndex < 0 || e.sizeInch > edids.at(chosenIndex).sizeInch) {
                chosenIndex = i;
            }
        }
    }
    if (chosenIndex < 0) {
        for (int i = 0; i < edids.size(); ++i) {
            const EdidInfo &e = edids.at(i);
            if (e.sizeInch > 0.0 && (chosenIndex < 0 || e.sizeInch > edids.at(chosenIndex).sizeInch)) {
                chosenIndex = i;
            }
        }
    }
    if (chosenIndex < 0 && !edids.isEmpty()) {
        chosenIndex = 0;
    }
    if (chosenIndex >= 0) {
        const EdidInfo &e = edids.at(chosenIndex);
        mon.manufacturerCode = e.manufacturer;
        mon.productCode = productCodeText(e.productCode);
        mon.serial = serialText(e.serial);
        mon.year = e.year;
        mon.week = e.week;
        mon.widthCm = e.widthCm;
        mon.heightCm = e.heightCm;
        mon.sizeInch = e.sizeInch;
        mon.edidVersion = e.versionText();
    }

    // 逐台活动显示器：设备名称、当前模式、按 MONITOR\<厂商><产品码> 匹配对应 EDID。
    HMODULE shcore = LoadLibraryW(L"shcore.dll");
    auto getDpiForMonitor = shcore
                                ? reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor"))
                                : nullptr;
    QVector<bool> usedEdid(edids.size(), false);

    if (rawMonitors.isEmpty()) {
        RawMonitorItem fallback;
        fallback.primary = true;
        rawMonitors.append(fallback);
    }

    for (const RawMonitorItem &raw : rawMonitors) {
        MonitorDeviceInfo dev;
        dev.primary = raw.primary;
        dev.displayDevice = raw.device;
        dev.dpiPercent = mon.dpiPercent;

        // 该显示器的当前模式
        DEVMODEW mdm;
        ZeroMemory(&mdm, sizeof(mdm));
        mdm.dmSize = sizeof(mdm);
        if (!raw.device.isEmpty()
            && EnumDisplaySettingsW(reinterpret_cast<LPCWSTR>(raw.device.utf16()), ENUM_CURRENT_SETTINGS, &mdm)) {
            dev.width = static_cast<int>(mdm.dmPelsWidth);
            dev.height = static_cast<int>(mdm.dmPelsHeight);
            dev.bpp = static_cast<int>(mdm.dmBitsPerPel);
            dev.refreshRate = normalizeRefreshRate(static_cast<int>(mdm.dmDisplayFrequency));
        }
        if (dev.width <= 0) {
            dev.width = mon.width;
            dev.height = mon.height;
            dev.bpp = mon.bpp;
            dev.refreshRate = mon.refreshRate;
        }

        // 友好名称与设备 ID（"MONITOR\ACR0471\{GUID}\0001"）
        DISPLAY_DEVICEW dd;
        ZeroMemory(&dd, sizeof(dd));
        dd.cb = sizeof(dd);
        if (!raw.device.isEmpty() && EnumDisplayDevicesW(reinterpret_cast<LPCWSTR>(raw.device.utf16()), 0, &dd, 0)) {
            dev.deviceName = QString::fromWCharArray(dd.DeviceString).trimmed();
            dev.deviceId = QString::fromWCharArray(dd.DeviceID).trimmed();
        }
        if (dev.deviceName.isEmpty()) {
            dev.deviceName = raw.primary ? mon.deviceName : QCoreApplication::translate("CloudClean", "显示器");
        }

        if (getDpiForMonitor && raw.handle) {
            UINT dpiX = 0, dpiY = 0;
            if (SUCCEEDED(getDpiForMonitor(raw.handle, 0 /* MDT_EFFECTIVE_DPI */, &dpiX, &dpiY)) && dpiX > 0) {
                dev.dpiPercent = qRound(dpiX * 100.0 / 96.0);
            }
        }

        QString monitorKey;
        if (dev.deviceId.startsWith(QStringLiteral("MONITOR\\"), Qt::CaseInsensitive)) {
            const QString rest = dev.deviceId.mid(8);
            const int slash = rest.indexOf(QLatin1Char('\\'));
            monitorKey = (slash > 0 ? rest.left(slash) : rest).trimmed().toUpper();
        }

        int edidIndex = -1;
        for (int j = 0; j < edids.size() && !monitorKey.isEmpty(); ++j) {
            if (!usedEdid.at(j) && edids.at(j).displayKey.compare(monitorKey, Qt::CaseInsensitive) == 0) {
                edidIndex = j;
                break;
            }
        }
        if (edidIndex < 0 && raw.primary && chosenIndex >= 0 && !usedEdid.at(chosenIndex)) {
            edidIndex = chosenIndex; // 主显示器：设备 ID 未匹配上时退回使用汇总 EDID
        }
        if (edidIndex >= 0) {
            usedEdid[edidIndex] = true;
            const EdidInfo &e = edids.at(edidIndex);
            dev.manufacturerCode = e.manufacturer;
            dev.productCode = productCodeText(e.productCode);
            dev.serial = serialText(e.serial);
            dev.week = e.week;
            dev.year = e.year;
            dev.widthCm = e.widthCm;
            dev.heightCm = e.heightCm;
            dev.sizeInch = e.sizeInch;
            dev.edidVersion = e.versionText();
        } else if (monitorKey.size() >= 3) {
            // 没有 EDID 时，至少从设备 ID 中解析厂商代码与产品代码
            dev.manufacturerCode = monitorKey.left(3);
            bool ok = false;
            const int code = monitorKey.mid(3).toInt(&ok, 16);
            if (ok) {
                dev.productCode = productCodeText(code);
            }
        }
        mon.monitors.append(dev);
    }
    if (shcore) {
        FreeLibrary(shcore);
    }
}

// ---------------------------------------------------------------------------
// 硬盘与分区
// ---------------------------------------------------------------------------

void fillDisks(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    QString error;
    const auto rows = wmi.query(QStringLiteral(
        "SELECT DeviceID, Index, Model, InterfaceType, MediaType, Size, Partitions, SerialNumber, FirmwareRevision, "
        "TotalHeads, TracksPerCylinder, SectorsPerTrack, BytesPerSector, TotalTracks, Status FROM Win32_DiskDrive"),
                                &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    QStringList diskDeviceIds; // 与 info.disks 一一对应的 WMI DeviceID（如 "\\.\PHYSICALDRIVE0"），用于关联分区
    for (const QVariantMap &r : rows) {
        DiskInfo disk;
        disk.model = text(r, QStringLiteral("Model"));
        disk.interfaceType = text(r, QStringLiteral("InterfaceType"));
        disk.mediaType = text(r, QStringLiteral("MediaType"));
        disk.serial = text(r, QStringLiteral("SerialNumber"));
        disk.firmware = text(r, QStringLiteral("FirmwareRevision"));
        disk.status = text(r, QStringLiteral("Status"));
        disk.sizeBytes = number(r, QStringLiteral("Size"));
        disk.partitions = integer(r, QStringLiteral("Partitions"));
        disk.heads = integer(r, QStringLiteral("TotalHeads"));
        disk.tracksPerCylinder = integer(r, QStringLiteral("TracksPerCylinder"));
        disk.sectorsPerTrack = integer(r, QStringLiteral("SectorsPerTrack"));
        disk.bytesPerSector = integer(r, QStringLiteral("BytesPerSector"));
        disk.tracks = number(r, QStringLiteral("TotalTracks"));
        if (disk.tracksPerCylinder > 0 && disk.tracks >= static_cast<quint64>(disk.tracksPerCylinder)) {
            disk.cylinders = disk.tracks / static_cast<quint64>(disk.tracksPerCylinder);
        }
        if (disk.cylinders > 0 && disk.heads > 0 && disk.sectorsPerTrack > 0) {
            disk.sectors = disk.cylinders * static_cast<quint64>(disk.heads) * static_cast<quint64>(disk.sectorsPerTrack);
        } else if (disk.bytesPerSector > 0) {
            disk.sectors = disk.sizeBytes / static_cast<quint64>(disk.bytesPerSector);
        }
        if (!disk.model.isEmpty()) {
            info.disks.append(disk);
            diskDeviceIds.append(text(r, QStringLiteral("DeviceID")));
        }
    }

    error.clear();
    const auto logical = wmi.query(QStringLiteral(
        "SELECT DeviceID, VolumeName, FileSystem, Size, FreeSpace FROM Win32_LogicalDisk WHERE DriveType=3"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    for (const QVariantMap &r : logical) {
        PartitionInfo part;
        part.letter = text(r, QStringLiteral("DeviceID"));
        part.label = text(r, QStringLiteral("VolumeName"));
        part.fileSystem = text(r, QStringLiteral("FileSystem"));
        part.sizeBytes = number(r, QStringLiteral("Size"));
        part.freeBytes = number(r, QStringLiteral("FreeSpace"));
        if (!part.letter.isEmpty()) {
            info.partitions.append(part);
        }
    }

    // 通过 WMI 关联类把每个逻辑分区（C:、D: …）归属到具体的物理硬盘，供"分区信息"注明所属硬盘。
    //   Win32_DiskDrive --(Win32_DiskDriveToDiskPartition)--> Win32_DiskPartition
    //                   --(Win32_LogicalDiskToPartition)--> Win32_LogicalDisk
    if (wmi.isConnected() && !diskDeviceIds.isEmpty() && !info.partitions.isEmpty()) {
        auto wqlEscape = [](QString value) {
            value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
            value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
            return value;
        };
        for (int d = 0; d < diskDeviceIds.size() && d < info.disks.size(); ++d) {
            const QString driveWql = QStringLiteral(
                "ASSOCIATORS OF {Win32_DiskDrive.DeviceID=\"%1\"} WHERE AssocClass=Win32_DiskDriveToDiskPartition")
                                         .arg(wqlEscape(diskDeviceIds.at(d)));
            QString assocError;
            const auto partRows = wmi.query(driveWql, &assocError);
            for (const QVariantMap &partRow : partRows) {
                const QString partDeviceId = text(partRow, QStringLiteral("DeviceID"));
                if (partDeviceId.isEmpty()) {
                    continue;
                }
                const QString logicalWql = QStringLiteral(
                    "ASSOCIATORS OF {Win32_DiskPartition.DeviceID=\"%1\"} WHERE AssocClass=Win32_LogicalDiskToPartition")
                                               .arg(wqlEscape(partDeviceId));
                QString logicalError;
                const auto logicalRows = wmi.query(logicalWql, &logicalError);
                for (const QVariantMap &logicalRow : logicalRows) {
                    const QString letter = text(logicalRow, QStringLiteral("DeviceID"));
                    for (PartitionInfo &part : info.partitions) {
                        if (part.letter.compare(letter, Qt::CaseInsensitive) == 0) {
                            part.diskOrdinal = d + 1; // 与硬盘信息页的"硬盘 N"（info.disks 顺序）一致
                            part.diskModel = info.disks.at(d).model;
                        }
                    }
                }
            }
        }
    }

    // WMI 不可用时，用 Win32 API 兜底枚举固定分区。
    if (info.partitions.isEmpty()) {
        wchar_t drives[512] = {0};
        const DWORD len = GetLogicalDriveStringsW(512, drives);
        for (DWORD i = 0; i < len;) {
            const QString root = QString::fromWCharArray(drives + i);
            i += static_cast<DWORD>(root.size()) + 1;
            if (root.isEmpty() || GetDriveTypeW(reinterpret_cast<LPCWSTR>(root.utf16())) != DRIVE_FIXED) {
                continue;
            }
            PartitionInfo part;
            part.letter = root.left(2);
            ULARGE_INTEGER freeUser, total, freeTotal;
            if (GetDiskFreeSpaceExW(reinterpret_cast<LPCWSTR>(root.utf16()), &freeUser, &total, &freeTotal)) {
                part.sizeBytes = total.QuadPart;
                part.freeBytes = freeUser.QuadPart;
            }
            wchar_t label[MAX_PATH + 1] = {0};
            wchar_t fs[MAX_PATH + 1] = {0};
            if (GetVolumeInformationW(reinterpret_cast<LPCWSTR>(root.utf16()), label, MAX_PATH, nullptr, nullptr, nullptr, fs, MAX_PATH)) {
                part.label = QString::fromWCharArray(label);
                part.fileSystem = QString::fromWCharArray(fs);
            }
            info.partitions.append(part);
        }
    }
}

void fillBattery(HardwareInfo &info, WmiClient &wmi, QStringList &warn)
{
    QString error;
    const auto rows = wmi.query(QStringLiteral(
        "SELECT Name, EstimatedChargeRemaining, BatteryStatus FROM Win32_Battery"), &error);
    if (!error.isEmpty()) {
        warn.append(error);
    }
    if (rows.isEmpty()) {
        info.battery.present = false;
        return;
    }
    const QVariantMap &r = rows.first();
    BatteryInfo &bat = info.battery;
    bat.present = true;
    bat.name = text(r, QStringLiteral("Name"));
    bat.percent = integer(r, QStringLiteral("EstimatedChargeRemaining"));
    switch (integer(r, QStringLiteral("BatteryStatus"))) {
    case 1: bat.status = QCoreApplication::translate("CloudClean", "放电中"); break;
    case 2: bat.status = QCoreApplication::translate("CloudClean", "已接入电源"); break;
    case 3: bat.status = QCoreApplication::translate("CloudClean", "已充满"); break;
    case 6: bat.status = QCoreApplication::translate("CloudClean", "充电中"); break;
    case 9: bat.status = QCoreApplication::translate("CloudClean", "充电中"); break;
    case 11: bat.status = QCoreApplication::translate("CloudClean", "已充满"); break;
    default: bat.status = QCoreApplication::translate("CloudClean", "未知状态"); break;
    }
}

} // namespace

HardwareInfo HardwareCollector::collect(const std::atomic_bool *cancel)
{
    HardwareInfo info;
    QStringList &warn = info.warnings;

    // ---------------- 不依赖 WMI 的部分：CPU / 显示器 / 系统 ----------------
    fillCpu(info);
    fillMonitor(info);
    if (cancel && cancel->load()) {
        return info;
    }

    // ---------------- WMI 部分 ----------------
    WmiClient wmi;
    QString connectError;
    info.wmiAvailable = wmi.connect(&connectError);
    if (!info.wmiAvailable) {
        warn.append(connectError);
    }

    if (info.wmiAvailable) {
        fillOs(info, wmi, warn);
        fillCpuWmi(info, wmi, warn);
        fillMemory(info, wmi, warn);
        fillGpus(info, wmi, warn);
        fillSounds(info, wmi, warn);
        fillNetworks(info, wmi, warn);
        fillBoard(info, wmi, warn);
        fillDisks(info, wmi, warn);
        fillBattery(info, wmi, warn);
        wmi.disconnect();
    } else {
        // WMI 不可用时仍用 Win32 API 提供基础信息，界面不会空白。
        fillDisks(info, wmi, warn);
        fillBoard(info, wmi, warn);
        fillOs(info, wmi, warn);
    }

    // 域 / 工作组信息来自 Win32_ComputerSystem，与主板信息共用同一份查询结果。
    if (info.os.domain.isEmpty()) {
        info.os.domain = info.board.domain;
    }
    // 显示器刷新率缺失时用 WMI 显卡的当前刷新率兜底。
    if (info.monitor.refreshRate <= 0) {
        for (const GpuInfo &gpu : info.gpus) {
            if (gpu.currentRefreshRate > 0) {
                info.monitor.refreshRate = normalizeRefreshRate(gpu.currentRefreshRate);
                break;
            }
        }
    }
    // 如果连内存总量都没取到（异常情况），从系统指标兜底。
    if (info.memory.totalBytes == 0) {
        SystemMetrics::memoryBytes(&info.memory.totalBytes, &info.memory.availableBytes);
    }
    Q_UNUSED(cancel)
    return info;
}

#else // 非 Windows 平台占位实现

HardwareInfo HardwareCollector::collect(const std::atomic_bool *cancel)
{
    Q_UNUSED(cancel)
    HardwareInfo info;
    info.os.productName = QCoreApplication::translate("CloudClean", "非 Windows 平台");
    return info;
}

#endif
