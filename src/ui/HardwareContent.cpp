#include <QCoreApplication>
#include "ui/HardwareContent.h"

#include "core/Format.h"

#include <QSet>
#include <QtMath>

#include <algorithm>

namespace {

const QString kDash = QStringLiteral("—");

QString dashIfEmpty(const QString &text)
{
    const QString trimmed = text.trimmed();
    return trimmed.isEmpty() ? kDash : trimmed;
}

template <typename T, typename Mapper>
QString joinMapped(const QVector<T> &items, Mapper mapper, const QString &separator = QStringLiteral("; "))
{
    QStringList parts;
    for (const T &item : items) {
        const QString text = mapper(item).trimmed();
        if (!text.isEmpty()) {
            parts.append(text);
        }
    }
    return parts.isEmpty() ? kDash : parts.join(separator);
}

/// 紧凑的容量文本：整 GB 显示 "8 GB"、"1.5 GB"，小容量回退到 Format::bytes。
QString compactGb(quint64 bytes)
{
    constexpr double kGb = 1024.0 * 1024.0 * 1024.0;
    if (bytes >= static_cast<quint64>(kGb)) {
        return QStringLiteral("%1 GB").arg(bytes / kGb, 0, 'g', 4);
    }
    return Format::bytes(bytes);
}

QString cacheText(quint64 bytes)
{
    if (bytes == 0) {
        return QCoreApplication::translate("CloudClean", "未获取到");
    }
    return QCoreApplication::translate("CloudClean", "%1（所有核心合计）").arg(Format::bytes(bytes));
}

QString speedText(quint64 bps)
{
    if (bps == 0) {
        return QCoreApplication::translate("CloudClean", "未报告");
    }
    if (bps >= 1000000000ULL) {
        return QStringLiteral("%1 Gbps").arg(bps / 1e9, 0, 'f', 1);
    }
    if (bps >= 1000000ULL) {
        return QStringLiteral("%1 Mbps").arg(qRound(bps / 1e6));
    }
    return QStringLiteral("%1 bps").arg(bps);
}

QStringList uniqueValues(const QStringList &raw)
{
    QStringList out;
    for (const QString &value : raw) {
        const QString trimmed = value.trimmed();
        if (!trimmed.isEmpty() && !out.contains(trimmed, Qt::CaseInsensitive)) {
            out.append(trimmed);
        }
    }
    return out;
}

QPair<QString, QString> row(const QString &label, const QString &value)
{
    return qMakePair(label, value);
}

/// 把逗号分隔的 IP 列表格式化为"每行 4 个、用 ; 隔开"的多行文本。
QString formatIpAddresses(const QString &raw)
{
    QStringList ips;
    for (const QString &part : raw.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            ips.append(trimmed);
        }
    }
    if (ips.isEmpty()) {
        return QCoreApplication::translate("CloudClean", "未分配");
    }
    QStringList lines;
    for (int i = 0; i < ips.size(); i += 4) {
        lines.append(ips.mid(i, 4).join(QStringLiteral("; ")));
    }
    return lines.join(QLatin1Char('\n'));
}

/// 把逗号分隔的网关列表格式化为用 ; 隔开的单行文本。
QString formatGatewayList(const QString &raw)
{
    QStringList items;
    for (const QString &part : raw.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            items.append(trimmed);
        }
    }
    return items.isEmpty() ? QCoreApplication::translate("CloudClean", "无") : items.join(QStringLiteral("; "));
}

QString monitorSizeText(double sizeInch, int widthCm, int heightCm)
{
    if (sizeInch <= 0.0) {
        return QCoreApplication::translate("CloudClean", "未从 EDID 获取到");
    }
    // 使用 ASCII 的 "x" 而非乘号：本机默认字体缺少乘号字形，会显示为空白。
    return QCoreApplication::translate("CloudClean", "%1 英寸（%2cm x %3cm）").arg(qRound(sizeInch)).arg(widthCm).arg(heightCm);
}

QString monitorDateText(int year, int week)
{
    if (year <= 0) {
        return QCoreApplication::translate("CloudClean", "未知");
    }
    return week > 0 ? QCoreApplication::translate("CloudClean", "%1 年（第 %2 周）").arg(year).arg(week) : QCoreApplication::translate("CloudClean", "%1 年").arg(year);
}

// ---------------- 各标签页详情生成 ----------------

HardwareDetail buildCpuDetail(const HardwareInfo &info)
{
    const CpuInfo &cpu = info.cpu;
    HardwareDetail d;
    d.icon = QStringLiteral("chip");
    d.title = dashIfEmpty(cpu.name);
    d.subtitle = !cpu.familyText.isEmpty()
                     ? cpu.familyText
                     : (cpu.identifier.isEmpty() ? QCoreApplication::translate("CloudClean", "处理器信息") : cpu.identifier);

    KvSection basic{QCoreApplication::translate("CloudClean", "基本信息"), {}, 2};
    basic.rows
        << row(QCoreApplication::translate("CloudClean", "核心数"), cpu.physicalCores > 0
                   ? QCoreApplication::translate("CloudClean", "%1 核心 / %2 线程").arg(cpu.physicalCores).arg(cpu.logicalThreads)
                   : kDash)
        << row(QCoreApplication::translate("CloudClean", "数量"), QCoreApplication::translate("CloudClean", "安装了 %1 个处理器").arg(qMax(1, cpu.packages)))
        << row(QCoreApplication::translate("CloudClean", "主频"), cpu.maxClockGhz > 0.0 ? QStringLiteral("%1 GHz").arg(cpu.maxClockGhz, 0, 'f', 1) : kDash)
        << row(QCoreApplication::translate("CloudClean", "插槽"), dashIfEmpty(cpu.socket))
        << row(QCoreApplication::translate("CloudClean", "处理器厂商"), dashIfEmpty(cpu.vendor))
        << row(QCoreApplication::translate("CloudClean", "处理器类型"),
               cpu.family > 0 ? QStringLiteral("Family %1 Model %2 Stepping %3").arg(cpu.family).arg(cpu.model).arg(cpu.stepping) : kDash)
        << row(QCoreApplication::translate("CloudClean", "处理器架构"), dashIfEmpty(cpu.architecture))
        << row(QStringLiteral("CPUID"), cpu.cpuid != 0 ? Format::hex(cpu.cpuid, 8) : kDash);
    d.sections.append(basic);

    KvSection more{QCoreApplication::translate("CloudClean", "更多信息"), {}, 2};
    more.rows
        << row(QCoreApplication::translate("CloudClean", "一级缓存"), cacheText(cpu.l1Bytes))
        << row(QCoreApplication::translate("CloudClean", "二级缓存"), cacheText(cpu.l2Bytes))
        << row(QCoreApplication::translate("CloudClean", "三级缓存"), cacheText(cpu.l3Bytes))
        << row(QCoreApplication::translate("CloudClean", "虚拟内存空间粒度"),
               cpu.allocationGranularity > 0 ? QCoreApplication::translate("CloudClean", "%1 字节").arg(cpu.allocationGranularity) : kDash)
        << row(QCoreApplication::translate("CloudClean", "分页大小"), cpu.pageSize > 0 ? QCoreApplication::translate("CloudClean", "%1 字节").arg(cpu.pageSize) : kDash)
        << row(QCoreApplication::translate("CloudClean", "最小寻址空间"), cpu.minAppAddress > 0 ? Format::hex(cpu.minAppAddress) : kDash)
        << row(QCoreApplication::translate("CloudClean", "最大寻址空间"), cpu.maxAppAddress > 0 ? Format::hex(cpu.maxAppAddress) : kDash)
        << row(QCoreApplication::translate("CloudClean", "VT 虚拟化"), cpu.vtSupported ? QCoreApplication::translate("CloudClean", "已支持（CPU 提供硬件虚拟化指令集）")
                                                             : QCoreApplication::translate("CloudClean", "未检测到 VT / AMD-V 支持"))
        << row(QCoreApplication::translate("CloudClean", "虚拟化状态"), cpu.hypervisorPresent ? QCoreApplication::translate("CloudClean", "Hypervisor 正在运行（系统运行于虚拟化环境中）")
                                                                   : QCoreApplication::translate("CloudClean", "未检测到 Hypervisor"));
    d.sections.append(more);

    KvSection isa{QCoreApplication::translate("CloudClean", "指令集"), {}, 1};
    isa.rows << row(QCoreApplication::translate("CloudClean", "支持的指令集"), dashIfEmpty(cpu.instructions));
    d.sections.append(isa);
    return d;
}

HardwareDetail buildMemoryDetail(const HardwareInfo &info)
{
    const MemoryInfo &mem = info.memory;
    HardwareDetail d;
    d.icon = QStringLiteral("memory");
    d.title = QCoreApplication::translate("CloudClean", "内存条状态");

    quint64 moduleTotal = 0;
    for (const MemoryModule &m : mem.modules) {
        moduleTotal += m.capacityBytes;
    }
    const quint64 total = moduleTotal > 0 ? moduleTotal : mem.totalBytes;
    if (mem.modules.isEmpty()) {
        d.subtitle = QCoreApplication::translate("CloudClean", "未能读取内存条明细（WMI 可能不可用），以下为系统内存总量 %1（约 %2）")
                         .arg(Format::bytes(total), compactGb(total));
    } else {
        d.subtitle = QCoreApplication::translate("CloudClean", "在您的设备中共检测到 %1 条内存，总共 %2 MB（约 %3）")
                         .arg(mem.modules.size())
                         .arg(total / (1024ULL * 1024ULL))
                         .arg(compactGb(total));
    }

    // 1) 有几根内存就分几栏：每根内存一张卡片，栏内竖排展示该内存条的全部信息。
    if (!mem.modules.isEmpty()) {
        KvSection cardsSection;
        cardsSection.title = QCoreApplication::translate("CloudClean", "内存条（共 %1 条）").arg(mem.modules.size());
        for (int i = 0; i < mem.modules.size(); ++i) {
            const MemoryModule &m = mem.modules.at(i);
            const int mhz = m.configuredSpeedMhz > 0 ? m.configuredSpeedMhz : m.speedMhz;
            InfoCard card;
            card.icon = QStringLiteral("memory");
            card.title = QCoreApplication::translate("CloudClean", "内存条 %1").arg(i + 1);
            card.subtitle = !m.slot.isEmpty() ? QCoreApplication::translate("CloudClean", "插槽：%1").arg(m.slot)
                                              : (!m.bank.isEmpty() ? QCoreApplication::translate("CloudClean", "插槽编号：%1").arg(m.bank)
                                                                   : QCoreApplication::translate("CloudClean", "插槽信息未识别"));
            card.rows
                << row(QCoreApplication::translate("CloudClean", "内存厂商"), dashIfEmpty(m.manufacturer))
                << row(QCoreApplication::translate("CloudClean", "内存型号"), dashIfEmpty(m.partNumber))
                << row(QCoreApplication::translate("CloudClean", "序列号"), dashIfEmpty(m.serial))
                << row(QCoreApplication::translate("CloudClean", "内存频率"), mhz > 0 ? QStringLiteral("%1 MHz").arg(mhz) : kDash)
                << row(QCoreApplication::translate("CloudClean", "内存代数"), dashIfEmpty(m.type))
                << row(QCoreApplication::translate("CloudClean", "内存容量"), m.capacityBytes > 0 ? compactGb(m.capacityBytes) : kDash)
                << row(QCoreApplication::translate("CloudClean", "内存形态"), dashIfEmpty(QStringLiteral("%1 %2").arg(m.type, m.formFactor).trimmed()))
                << row(QCoreApplication::translate("CloudClean", "插槽位置"), dashIfEmpty(m.slot))
                << row(QCoreApplication::translate("CloudClean", "插槽编号"), dashIfEmpty(m.bank));
            cardsSection.cards.append(card);
        }
        d.sections.append(cardsSection);
    }

    // 2) 汇总信息：所有内存条的合计数据、插槽占用与系统内存使用情况。
    KvSection summary{QCoreApplication::translate("CloudClean", "汇总信息"), {}, 2};
    summary.rows
        << row(QCoreApplication::translate("CloudClean", "内存条数量"), mem.modules.isEmpty() ? QCoreApplication::translate("CloudClean", "未获取到明细（WMI 可能不可用）")
                                                                   : QCoreApplication::translate("CloudClean", "共 %1 条").arg(mem.modules.size()))
        << row(QCoreApplication::translate("CloudClean", "总计内存容量"), compactGb(total))
        << row(QCoreApplication::translate("CloudClean", "插槽使用"), mem.totalSlots > 0
                   ? QCoreApplication::translate("CloudClean", "已用 %1 / 共 %2").arg(mem.usedSlots).arg(mem.totalSlots)
                   : QCoreApplication::translate("CloudClean", "已用 %1 条（插槽总数未知）").arg(mem.usedSlots))
        << row(QCoreApplication::translate("CloudClean", "最大支持容量"), mem.maxCapacityBytes > 0 ? compactGb(mem.maxCapacityBytes) : kDash)
        << row(QCoreApplication::translate("CloudClean", "内存规格"), joinMapped(mem.modules, [](const MemoryModule &m) {
                   return QStringLiteral("%1 %2").arg(m.type, m.formFactor).trimmed();
               }, QStringLiteral("; ")))
        << row(QCoreApplication::translate("CloudClean", "内存频率汇总"), joinMapped(mem.modules, [](const MemoryModule &m) {
                   const int mhz = m.configuredSpeedMhz > 0 ? m.configuredSpeedMhz : m.speedMhz;
                   return mhz > 0 ? QStringLiteral("%1 MHz").arg(mhz) : QString();
               }, QStringLiteral("; ")));
    d.sections.append(summary);

    quint64 used = mem.totalBytes >= mem.availableBytes ? mem.totalBytes - mem.availableBytes : 0;
    double load = mem.loadPercent;
    if (load <= 0.0 && mem.totalBytes > 0) {
        load = static_cast<double>(used) * 100.0 / static_cast<double>(mem.totalBytes);
    }
    KvSection more{QCoreApplication::translate("CloudClean", "运行状态"), {}, 2};
    more.rows
        << row(QCoreApplication::translate("CloudClean", "上次启动时间"), Format::dateTime(info.os.bootTime))
        << row(QCoreApplication::translate("CloudClean", "系统已运作"), info.os.uptimeSeconds > 0 ? Format::duration(static_cast<qint64>(info.os.uptimeSeconds)) : kDash)
        << row(QCoreApplication::translate("CloudClean", "当前内存占用"), mem.totalBytes > 0
                   ? QCoreApplication::translate("CloudClean", "%1%（已用 %2 / 可用 %3）").arg(load, 0, 'f', 0).arg(Format::bytes(used), Format::bytes(mem.availableBytes))
                   : kDash)
        << row(QCoreApplication::translate("CloudClean", "提交内存"), mem.commitLimit > 0
                   ? QCoreApplication::translate("CloudClean", "已提交 %1 / 上限 %2（物理内存 + 页面文件）").arg(Format::bytes(mem.commitTotal), Format::bytes(mem.commitLimit))
                   : kDash);
    d.sections.append(more);
    return d;
}

HardwareDetail buildGpuDetail(const HardwareInfo &info)
{
    HardwareDetail d;
    d.icon = QStringLiteral("gpu");
    d.title = QCoreApplication::translate("CloudClean", "显卡信息");
    d.subtitle = QCoreApplication::translate("CloudClean", "在您的设备中共检测到 %1 块显卡").arg(info.gpus.size());

    KvSection basic{QCoreApplication::translate("CloudClean", "基本信息"), {}, 2};
    basic.rows
        << row(QCoreApplication::translate("CloudClean", "显卡数量"), QCoreApplication::translate("CloudClean", "%1 块（含虚拟显示适配器）").arg(info.gpus.size()))
        << row(QCoreApplication::translate("CloudClean", "像素位"), info.monitor.bpp > 0 ? QCoreApplication::translate("CloudClean", "%1 位").arg(info.monitor.bpp) : kDash)
        << row(QCoreApplication::translate("CloudClean", "适配器 DAC 类型"), QCoreApplication::translate("CloudClean", "集成 RAMDAC（WMI 未单独报告）"))
        << row(QCoreApplication::translate("CloudClean", "当前刷新率"), info.monitor.refreshRate > 0 ? QStringLiteral("%1 Hz").arg(info.monitor.refreshRate) : kDash)
        << row(QCoreApplication::translate("CloudClean", "当前显示模式"), info.monitor.width > 0 ? QStringLiteral("%1 x %2").arg(info.monitor.width).arg(info.monitor.height) : kDash);
    d.sections.append(basic);

    // 显卡列表：先显示"显卡N：名称"作为分组标题，其下再列出该显卡的详细子项。
    KvSection list{QCoreApplication::translate("CloudClean", "显卡列表"), {}, 2};
    if (info.gpus.isEmpty()) {
        list.rows << row(QCoreApplication::translate("CloudClean", "显卡"), QCoreApplication::translate("CloudClean", "未检测到显卡适配器"));
    }
    for (int i = 0; i < info.gpus.size(); ++i) {
        const GpuInfo &g = info.gpus.at(i);
        KvGroup group;
        group.title = QCoreApplication::translate("CloudClean", "显卡 %1：%2").arg(i + 1).arg(dashIfEmpty(g.name));
        group.columns = 2;
        group.rows
            << row(QCoreApplication::translate("CloudClean", "显卡厂商"), dashIfEmpty(g.vendor))
            << row(QCoreApplication::translate("CloudClean", "显存"), g.vramBytes > 0 ? compactGb(g.vramBytes) : QCoreApplication::translate("CloudClean", "未报告（共享或虚拟显卡）"))
            << row(QCoreApplication::translate("CloudClean", "驱动版本"), dashIfEmpty(g.driverVersion))
            << row(QCoreApplication::translate("CloudClean", "驱动日期"), dashIfEmpty(g.driverDate))
            << row(QCoreApplication::translate("CloudClean", "图形处理器"), dashIfEmpty(g.videoProcessor));
        // PNP 设备 ID 通常较长，独占整行避免在半个栏宽内被折成多行。
        group.fullWidthRows << group.rows.size();
        group.rows << row(QCoreApplication::translate("CloudClean", "PNP 设备 ID"), dashIfEmpty(g.pnpId));
        list.groups.append(group);
    }
    d.sections.append(list);
    return d;
}

HardwareDetail buildSoundDetail(const HardwareInfo &info)
{
    HardwareDetail d;
    d.icon = QStringLiteral("speaker");
    if (info.sounds.isEmpty()) {
        d.title = QCoreApplication::translate("CloudClean", "声卡信息");
        d.subtitle = QCoreApplication::translate("CloudClean", "未检测到声卡设备");
    } else {
        d.title = info.sounds.size() > 1
                      ? QCoreApplication::translate("CloudClean", "%1 等 %2 个设备").arg(info.sounds.first().name).arg(info.sounds.size())
                      : info.sounds.first().name;
        d.subtitle = QCoreApplication::translate("CloudClean", "已获取到您设备中的 %1 个声卡设备").arg(info.sounds.size());
    }

    KvSection basic{QCoreApplication::translate("CloudClean", "基本信息"), {}, 1};
    basic.rows
        << row(QCoreApplication::translate("CloudClean", "声卡名称"), joinMapped(info.sounds, [](const SoundInfo &s) { return s.name; }, QStringLiteral("\n")))
        << row(QCoreApplication::translate("CloudClean", "厂商"), joinMapped(info.sounds, [](const SoundInfo &s) { return s.manufacturer; }))
        << row(QCoreApplication::translate("CloudClean", "驱动版本"), joinMapped(info.sounds, [](const SoundInfo &s) { return s.driverVersion; }, QStringLiteral("\n")))
        << row(QCoreApplication::translate("CloudClean", "设备状态"), joinMapped(info.sounds, [](const SoundInfo &s) { return s.status; }))
        << row(QCoreApplication::translate("CloudClean", "设备 ID（产品 ID）"), joinMapped(info.sounds, [](const SoundInfo &s) { return s.deviceId; }, QStringLiteral("\n")))
        << row(QCoreApplication::translate("CloudClean", "PNP 设备 ID"), joinMapped(info.sounds, [](const SoundInfo &s) { return s.pnpId; }, QStringLiteral("\n")));
    d.sections.append(basic);
    return d;
}

HardwareDetail buildNetworkDetail(const HardwareInfo &info)
{
    HardwareDetail d;
    d.icon = QStringLiteral("wifi");
    d.title = QCoreApplication::translate("CloudClean", "网卡信息");
    d.subtitle = QCoreApplication::translate("CloudClean", "Network card information · 共 %1 个网络适配器").arg(info.networks.size());

    // 物理网卡排在前面，便于用户优先看到真正在用的网卡。
    QVector<NetAdapterInfo> nets = info.networks;
    std::stable_sort(nets.begin(), nets.end(), [](const NetAdapterInfo &a, const NetAdapterInfo &b) {
        return a.physical && !b.physical;
    });

    // 与显卡列表一致：每个网卡一个分组标题"网卡N：名称"，下方列出该网卡的子项。
    KvSection section{QCoreApplication::translate("CloudClean", "网卡列表"), {}, 2};
    if (nets.isEmpty()) {
        section.rows << row(QCoreApplication::translate("CloudClean", "网卡"), QCoreApplication::translate("CloudClean", "未检测到可用的网络适配器"));
    }
    for (int i = 0; i < nets.size(); ++i) {
        const NetAdapterInfo &net = nets.at(i);
        KvGroup group;
        group.title = QCoreApplication::translate("CloudClean", "网卡 %1：%2").arg(i + 1).arg(dashIfEmpty(net.name));
        group.columns = 2;
        group.rows
            << row(QCoreApplication::translate("CloudClean", "厂商"), dashIfEmpty(net.manufacturer))
            << row(QCoreApplication::translate("CloudClean", "MAC 地址"), net.macAddress.isEmpty() ? QCoreApplication::translate("CloudClean", "未提供") : net.macAddress)
            << row(QCoreApplication::translate("CloudClean", "适配器类型"), dashIfEmpty(net.adapterType))
            << row(QCoreApplication::translate("CloudClean", "连接名称"), net.connectionName.isEmpty() ? QCoreApplication::translate("CloudClean", "未连接") : net.connectionName);
        // IP 地址独占整行、不参与双列排版，这样每行 4 个地址（以 "; " 分隔）不会被栏宽再次折行。
        group.fullWidthRows << group.rows.size();
        group.rows << row(QCoreApplication::translate("CloudClean", "IP 地址"), formatIpAddresses(net.ipAddresses));
        group.rows
            << row(QCoreApplication::translate("CloudClean", "默认网关"), formatGatewayList(net.gateways))
            << row(QCoreApplication::translate("CloudClean", "链路速率"), speedText(net.speedBps))
            << row(QCoreApplication::translate("CloudClean", "适配器属性"), net.physical ? QCoreApplication::translate("CloudClean", "物理网卡") : QCoreApplication::translate("CloudClean", "虚拟 / 隧道适配器"));
        section.groups.append(group);
    }
    d.sections.append(section);
    return d;
}

HardwareDetail buildBoardDetail(const HardwareInfo &info)
{
    const BoardInfo &b = info.board;
    HardwareDetail d;
    d.icon = QStringLiteral("board");
    d.title = QCoreApplication::translate("CloudClean", "主板信息");
    d.subtitle = QCoreApplication::translate("CloudClean", "主板、固件与整机识别信息");

    KvSection basic{QCoreApplication::translate("CloudClean", "基本信息"), {}, 2};
    basic.rows
        << row(QCoreApplication::translate("CloudClean", "主板厂商"), dashIfEmpty(b.manufacturer))
        << row(QCoreApplication::translate("CloudClean", "主板型号"), dashIfEmpty(b.product))
        << row(QCoreApplication::translate("CloudClean", "主板版本"), dashIfEmpty(b.version))
        << row(QCoreApplication::translate("CloudClean", "主板序列号"), dashIfEmpty(b.serial))
        << row(QCoreApplication::translate("CloudClean", "固件版本"), dashIfEmpty(b.biosVersion))
        << row(QCoreApplication::translate("CloudClean", "固件日期"), dashIfEmpty(b.biosDate))
        << row(QCoreApplication::translate("CloudClean", "固件厂商"), dashIfEmpty(b.biosVendor))
        << row(QCoreApplication::translate("CloudClean", "OEM 版本"), dashIfEmpty(b.oemVersion))
        << row(QCoreApplication::translate("CloudClean", "系统制造商"), dashIfEmpty(b.systemVendor))
        << row(QCoreApplication::translate("CloudClean", "系统型号"), dashIfEmpty(b.systemModel))
        << row(QCoreApplication::translate("CloudClean", "系统序列号"), dashIfEmpty(b.systemSerial))
        << row(QCoreApplication::translate("CloudClean", "系统 UUID"), dashIfEmpty(b.uuid));
    d.sections.append(basic);

    KvSection more{QCoreApplication::translate("CloudClean", "系统与固件信息"), {}, 2};
    more.rows
        << row(QCoreApplication::translate("CloudClean", "机器类型"), dashIfEmpty(b.chassisType))
        << row(QCoreApplication::translate("CloudClean", "系统类型"), dashIfEmpty(b.systemType))
        << row(QCoreApplication::translate("CloudClean", "域 / 工作组"), b.domain.isEmpty() ? kDash : (b.partOfDomain ? QCoreApplication::translate("CloudClean", "域：") + b.domain : QCoreApplication::translate("CloudClean", "工作组：") + b.domain))
        << row(QCoreApplication::translate("CloudClean", "固件标识"), dashIfEmpty(b.biosName));
    d.sections.append(more);
    return d;
}

HardwareDetail buildMonitorDetail(const HardwareInfo &info)
{
    const MonitorInfo &mon = info.monitor;
    HardwareDetail d;
    d.icon = QStringLiteral("monitor");
    d.title = QCoreApplication::translate("CloudClean", "显示器信息");
    d.subtitle = QCoreApplication::translate("CloudClean", "在您的设备中共检测到 %1 台显示器").arg(qMax(1, mon.activeMonitors));

    // 与内存条一致：每台显示器各占一栏，栏内竖排展示该显示器的分辨率、尺寸、EDID 等信息。
    QVector<MonitorDeviceInfo> devices = mon.monitors;
    if (devices.isEmpty()) {
        // 兜底：EnumDisplayMonitors 未返回结果时，用主显示器的汇总信息构造一栏。
        MonitorDeviceInfo fallback;
        fallback.primary = true;
        fallback.deviceName = mon.deviceName;
        fallback.width = mon.width;
        fallback.height = mon.height;
        fallback.refreshRate = mon.refreshRate;
        fallback.bpp = mon.bpp;
        fallback.dpiPercent = mon.dpiPercent;
        fallback.manufacturerCode = mon.manufacturerCode;
        fallback.productCode = mon.productCode;
        fallback.serial = mon.serial;
        fallback.week = mon.week;
        fallback.year = mon.year;
        fallback.sizeInch = mon.sizeInch;
        fallback.widthCm = static_cast<int>(qRound(mon.widthCm));
        fallback.heightCm = static_cast<int>(qRound(mon.heightCm));
        fallback.edidVersion = mon.edidVersion;
        devices.append(fallback);
    }

    KvSection list;
    list.title = QCoreApplication::translate("CloudClean", "显示器（共 %1 台）").arg(devices.size());
    for (int i = 0; i < devices.size(); ++i) {
        const MonitorDeviceInfo &dev = devices.at(i);
        InfoCard card;
        card.icon = QStringLiteral("monitor");
        card.title = dev.primary ? QCoreApplication::translate("CloudClean", "显示器 %1（主显示器）").arg(i + 1) : QCoreApplication::translate("CloudClean", "显示器 %1").arg(i + 1);
        card.subtitle = dashIfEmpty(dev.deviceName);
        card.rows
            << row(QCoreApplication::translate("CloudClean", "分辨率"), dev.width > 0 ? QStringLiteral("%1 x %2").arg(dev.width).arg(dev.height) : kDash)
            << row(QCoreApplication::translate("CloudClean", "刷新率"), dev.refreshRate > 0 ? QStringLiteral("%1 Hz").arg(dev.refreshRate) : kDash)
            << row(QCoreApplication::translate("CloudClean", "色深"), dev.bpp > 0 ? QCoreApplication::translate("CloudClean", "%1 位真彩色").arg(dev.bpp) : kDash)
            << row(QCoreApplication::translate("CloudClean", "缩放比例"), QStringLiteral("%1%").arg(dev.dpiPercent))
            << row(QCoreApplication::translate("CloudClean", "屏幕尺寸"), monitorSizeText(dev.sizeInch, dev.widthCm, dev.heightCm))
            << row(QCoreApplication::translate("CloudClean", "显示器生产日期"), monitorDateText(dev.year, dev.week))
            << row(QCoreApplication::translate("CloudClean", "EDID 版本"), dashIfEmpty(dev.edidVersion))
            << row(QCoreApplication::translate("CloudClean", "厂商代码"), dashIfEmpty(dev.manufacturerCode))
            << row(QCoreApplication::translate("CloudClean", "产品代码"), dashIfEmpty(dev.productCode))
            << row(QCoreApplication::translate("CloudClean", "显示器序列号"), dashIfEmpty(dev.serial));
        list.cards.append(card);
    }
    d.sections.append(list);

    KvSection modes{QCoreApplication::translate("CloudClean", "显示模式及其它信息"), {}, 1};
    modes.rows
        << row(QCoreApplication::translate("CloudClean", "当前显示模式（主显示器）"),
               mon.width > 0 ? QCoreApplication::translate("CloudClean", "%1 x %2 · %3 位 · %4 Hz").arg(mon.width).arg(mon.height).arg(mon.bpp).arg(mon.refreshRate)
                             : kDash)
        << row(QCoreApplication::translate("CloudClean", "支持的显示模式（32 位色）"), mon.modes.isEmpty() ? kDash : mon.modes.join(QLatin1Char('\n')))
        << row(QCoreApplication::translate("CloudClean", "检测到的 EDID 数量"), QString::number(mon.edidBlocks));
    d.sections.append(modes);
    return d;
}

HardwareDetail buildDiskDetail(const HardwareInfo &info)
{
    HardwareDetail d;
    d.icon = QStringLiteral("disk");
    d.title = QCoreApplication::translate("CloudClean", "硬盘信息");
    d.subtitle = QCoreApplication::translate("CloudClean", "在您的设备中共检测到 %1 块硬盘").arg(info.disks.size());

    // 硬盘列表：每块硬盘一个分组标题"硬盘N：型号"，下方列出该硬盘的详细子项。
    KvSection list{QCoreApplication::translate("CloudClean", "硬盘列表"), {}, 2};
    if (info.disks.isEmpty()) {
        list.rows << row(QCoreApplication::translate("CloudClean", "硬盘"), QCoreApplication::translate("CloudClean", "未检测到硬盘设备"));
    }
    for (int i = 0; i < info.disks.size(); ++i) {
        const DiskInfo &disk = info.disks.at(i);
        KvGroup group;
        group.title = QCoreApplication::translate("CloudClean", "硬盘 %1：%2").arg(i + 1).arg(dashIfEmpty(disk.model));
        group.columns = 2;
        group.rows
            << row(QCoreApplication::translate("CloudClean", "接口类型"), dashIfEmpty(disk.interfaceType))
            << row(QCoreApplication::translate("CloudClean", "硬盘容量"), compactGb(disk.sizeBytes))
            << row(QCoreApplication::translate("CloudClean", "磁头数 / 盘面数"), disk.heads > 0 ? QString::number(disk.heads) : kDash)
            << row(QCoreApplication::translate("CloudClean", "盘柱面数"), disk.cylinders > 0 ? Format::count(disk.cylinders) : kDash)
            << row(QCoreApplication::translate("CloudClean", "盘区数（扇区）"), disk.sectors > 0 ? Format::count(disk.sectors) : kDash)
            << row(QCoreApplication::translate("CloudClean", "分区数量"), QString::number(disk.partitions))
            << row(QCoreApplication::translate("CloudClean", "硬盘状态"), dashIfEmpty(disk.status))
            << row(QCoreApplication::translate("CloudClean", "序列号"), dashIfEmpty(disk.serial))
            << row(QCoreApplication::translate("CloudClean", "固件版本"), dashIfEmpty(disk.firmware))
            << row(QCoreApplication::translate("CloudClean", "介质类型"), dashIfEmpty(disk.mediaType))
            << row(QCoreApplication::translate("CloudClean", "每扇区字节数"), disk.bytesPerSector > 0 ? QString::number(disk.bytesPerSector) : kDash);
        list.groups.append(group);
    }
    d.sections.append(list);

    // 分区信息：每个逻辑分区注明所属物理硬盘（硬盘序号 + 型号）。
    KvSection parts{QCoreApplication::translate("CloudClean", "分区信息"), {}, 1};
    if (info.partitions.isEmpty()) {
        parts.rows << row(QCoreApplication::translate("CloudClean", "逻辑分区"), QCoreApplication::translate("CloudClean", "未检测到固定磁盘分区"));
    }
    for (const PartitionInfo &p : info.partitions) {
        QString owner = QCoreApplication::translate("CloudClean", "未识别所属硬盘");
        if (p.diskOrdinal > 0) {
            owner = p.diskModel.isEmpty() ? QCoreApplication::translate("CloudClean", "硬盘 %1").arg(p.diskOrdinal)
                                          : QCoreApplication::translate("CloudClean", "硬盘 %1（%2）").arg(p.diskOrdinal).arg(p.diskModel);
        }
        const QString displayName = QStringLiteral("%1%2")
                                        .arg(p.letter.isEmpty() ? QCoreApplication::translate("CloudClean", "（无盘符）") : p.letter,
                                             p.label.isEmpty() ? QString() : QStringLiteral(" ") + p.label);
        const quint64 used = p.sizeBytes >= p.freeBytes ? p.sizeBytes - p.freeBytes : 0;
        const double percent = p.sizeBytes > 0 ? static_cast<double>(used) * 100.0 / static_cast<double>(p.sizeBytes) : 0.0;
        const QString detail = QCoreApplication::translate("CloudClean", "所属硬盘：%1\n%2 · 共 %3 · 可用 %4（已用 %5%）")
                                   .arg(owner, dashIfEmpty(p.fileSystem), Format::bytes(p.sizeBytes), Format::bytes(p.freeBytes))
                                   .arg(percent, 0, 'f', 0);
        parts.rows << row(QCoreApplication::translate("CloudClean", "分区 %1").arg(displayName), detail);
    }
    d.sections.append(parts);
    return d;
}

HardwareDetail buildSystemInfoDetail(const HardwareInfo &info)
{
    const OsInfo &os = info.os;
    HardwareDetail d;
    d.icon = QStringLiteral("windows");
    d.title = QStringLiteral("Systeminfo");
    d.subtitle = QCoreApplication::translate("CloudClean", "操作系统与运行环境信息");

    KvSection basic{QCoreApplication::translate("CloudClean", "操作系统"), {}, 2};
    basic.rows
        << row(QCoreApplication::translate("CloudClean", "操作系统"), dashIfEmpty(os.productName))
        << row(QCoreApplication::translate("CloudClean", "功能更新版本"), dashIfEmpty(os.displayVersion))
        << row(QCoreApplication::translate("CloudClean", "内部版本"), os.build.isEmpty() ? kDash : (os.ubr.isEmpty() ? os.build : os.build + QLatin1Char('.') + os.ubr))
        << row(QCoreApplication::translate("CloudClean", "系统架构"), dashIfEmpty(os.arch))
        << row(QCoreApplication::translate("CloudClean", "安装日期"), dashIfEmpty(os.installDate))
        << row(QCoreApplication::translate("CloudClean", "上次启动时间"), Format::dateTime(os.bootTime))
        << row(QCoreApplication::translate("CloudClean", "运行时长"), os.uptimeSeconds > 0 ? Format::duration(static_cast<qint64>(os.uptimeSeconds)) : kDash)
        << row(QCoreApplication::translate("CloudClean", "注册用户"), dashIfEmpty(os.registeredOwner.isEmpty() ? os.userName : os.registeredOwner))
        << row(QCoreApplication::translate("CloudClean", "计算机名"), dashIfEmpty(os.computerName))
        << row(QCoreApplication::translate("CloudClean", "域 / 工作组"), dashIfEmpty(os.domain))
        << row(QCoreApplication::translate("CloudClean", "当前用户"), dashIfEmpty(os.userName))
        << row(QCoreApplication::translate("CloudClean", "系统盘"), dashIfEmpty(os.systemDrive))
        << row(QCoreApplication::translate("CloudClean", "Windows 目录"), dashIfEmpty(os.windowsDir))
        << row(QCoreApplication::translate("CloudClean", "物理内存"), Format::bytes(info.memory.totalBytes));
    d.sections.append(basic);

    if (!info.warnings.isEmpty()) {
        KvSection warn{QCoreApplication::translate("CloudClean", "检测提示"), {}, 1};
        warn.rows << row(QCoreApplication::translate("CloudClean", "部分数据源不可用"), info.warnings.join(QLatin1Char('\n')));
        d.sections.append(warn);
    }
    return d;
}

} // namespace

namespace HardwareContent {

QStringList tabNames()
{
    return {QCoreApplication::translate("CloudClean", "概览"), QCoreApplication::translate("CloudClean", "处理器"), QCoreApplication::translate("CloudClean", "内存条"),
            QCoreApplication::translate("CloudClean", "显卡"), QCoreApplication::translate("CloudClean", "声卡"), QCoreApplication::translate("CloudClean", "网卡"),
            QCoreApplication::translate("CloudClean", "主板"), QCoreApplication::translate("CloudClean", "显示器"), QCoreApplication::translate("CloudClean", "硬盘"),
            QStringLiteral("Systeminfo")};
}

QString overviewOsLine(const HardwareInfo &info)
{
    return info.osShortLine();
}

QVector<OverviewRow> buildOverviewRows(const HardwareInfo &info)
{
    QVector<OverviewRow> rows;

    // 中央处理器
    rows.append({QStringLiteral("chip"), QCoreApplication::translate("CloudClean", "中央处理器"),
                 info.cpu.name.isEmpty() ? kDash
                                         : QCoreApplication::translate("CloudClean", "%1（%2 核 %3 线程）")
                                               .arg(info.cpu.name)
                                               .arg(info.cpu.physicalCores)
                                               .arg(info.cpu.logicalThreads),
                 TabCpu});

    // 内存
    QString memoryText;
    if (info.memory.modules.isEmpty()) {
        memoryText = info.memory.totalBytes > 0 ? Format::bytes(info.memory.totalBytes) : kDash;
    } else {
        QStringList parts;
        quint64 sum = 0;
        for (const MemoryModule &m : info.memory.modules) {
            const int mhz = m.configuredSpeedMhz > 0 ? m.configuredSpeedMhz : m.speedMhz;
            parts << QStringLiteral("%1（%2 MHz）").arg(dashIfEmpty(m.manufacturer)).arg(mhz);
            sum += m.capacityBytes;
        }
        memoryText = QCoreApplication::translate("CloudClean", "%1；共 %2 条，共 %3")
                         .arg(parts.join(QStringLiteral("；")))
                         .arg(info.memory.modules.size())
                         .arg(compactGb(sum > 0 ? sum : info.memory.totalBytes));
    }
    rows.append({QStringLiteral("memory"), QCoreApplication::translate("CloudClean", "内存"), memoryText, TabMemory});

    // 显卡
    rows.append({QStringLiteral("gpu"), QCoreApplication::translate("CloudClean", "显卡"),
                 info.gpus.isEmpty() ? kDash : joinMapped(info.gpus, [](const GpuInfo &g) { return g.name; }),
                 TabGpu});

    // 主板
    const QString boardText = QStringLiteral("%1 %2").arg(info.board.manufacturer, info.board.product).trimmed();
    rows.append({QStringLiteral("board"), QCoreApplication::translate("CloudClean", "主板"), boardText.isEmpty() ? kDash : boardText, TabBoard});

    // 显示器（用 ASCII "x" 表示乘号，避免默认字体缺字）
    rows.append({QStringLiteral("monitor"), QCoreApplication::translate("CloudClean", "显示器"),
                 info.monitor.width > 0
                     ? QCoreApplication::translate("CloudClean", "屏幕分辨率：%1x%2；色深：%3 位；刷新率：%4 Hz")
                           .arg(info.monitor.width).arg(info.monitor.height).arg(info.monitor.bpp).arg(info.monitor.refreshRate)
                     : kDash,
                 TabMonitor});

    // 硬盘
    rows.append({QStringLiteral("disk"), QCoreApplication::translate("CloudClean", "硬盘"),
                 info.disks.isEmpty()
                     ? kDash
                     : QCoreApplication::translate("CloudClean", "%1；共 %2 块").arg(joinMapped(info.disks, [](const DiskInfo &x) { return x.model; }, QStringLiteral("; ")))
                           .arg(info.disks.size()),
                 TabDisk});

    // 网卡
    QStringList netVendors;
    for (const NetAdapterInfo &net : info.networks) {
        netVendors << (net.manufacturer.isEmpty() ? net.name : net.manufacturer);
    }
    const QStringList uniqueVendors = uniqueValues(netVendors);
    rows.append({QStringLiteral("wifi"), QCoreApplication::translate("CloudClean", "网卡"),
                 info.networks.isEmpty()
                     ? kDash
                     : QCoreApplication::translate("CloudClean", "%1；共 %2 个").arg(uniqueVendors.join(QStringLiteral("; "))).arg(info.networks.size()),
                 TabNetwork});

    // 声卡
    rows.append({QStringLiteral("speaker"), QCoreApplication::translate("CloudClean", "声卡"),
                 info.sounds.isEmpty()
                     ? kDash
                     : QCoreApplication::translate("CloudClean", "%1；共 %2 个").arg(joinMapped(info.sounds, [](const SoundInfo &s) { return s.name; }, QStringLiteral("; ")))
                           .arg(info.sounds.size()),
                 TabSound});

    // 电池
    QString batteryText = QCoreApplication::translate("CloudClean", "未检测到电池（台式机）");
    if (info.battery.present) {
        batteryText = dashIfEmpty(info.battery.status);
        if (info.battery.percent >= 0) {
            batteryText += QStringLiteral("：%1%").arg(info.battery.percent);
        }
    }
    rows.append({QStringLiteral("battery"), QCoreApplication::translate("CloudClean", "电池"), batteryText, TabSystemInfo});

    return rows;
}

HardwareDetail buildDetail(HardwareTab tab, const HardwareInfo &info)
{
    switch (tab) {
    case TabCpu: return buildCpuDetail(info);
    case TabMemory: return buildMemoryDetail(info);
    case TabGpu: return buildGpuDetail(info);
    case TabSound: return buildSoundDetail(info);
    case TabNetwork: return buildNetworkDetail(info);
    case TabBoard: return buildBoardDetail(info);
    case TabMonitor: return buildMonitorDetail(info);
    case TabDisk: return buildDiskDetail(info);
    case TabSystemInfo: return buildSystemInfoDetail(info);
    default: {
        HardwareDetail d;
        d.icon = QStringLiteral("computer");
        d.title = info.computerTitle();
        d.subtitle = info.osSummary();
        return d;
    }
    }
}

QString detailToPlainText(const HardwareDetail &detail)
{
    QStringList lines;
    lines << detail.title;
    if (!detail.subtitle.isEmpty()) {
        lines << detail.subtitle;
    }
    for (const KvSection &section : detail.sections) {
        lines << QString();
        lines << QStringLiteral("【%1】").arg(section.title);
        for (const auto &pair : section.rows) {
            lines << QStringLiteral("%1：%2").arg(pair.first, pair.second);
        }
        for (const InfoCard &card : section.cards) {
            const QString suffix = card.subtitle.isEmpty() ? QString() : QStringLiteral("（%1）").arg(card.subtitle);
            lines << QStringLiteral("- %1%2").arg(card.title, suffix);
            for (const auto &pair : card.rows) {
                lines << QStringLiteral("  %1：%2").arg(pair.first, pair.second);
            }
        }
        for (const KvGroup &group : section.groups) {
            lines << QStringLiteral("- %1").arg(group.title);
            for (const auto &pair : group.rows) {
                lines << QStringLiteral("  %1：%2").arg(pair.first, pair.second);
            }
        }
    }
    return lines.join(QLatin1Char('\n'));
}

QString overviewToPlainText(const HardwareInfo &info)
{
    QStringList lines;
    lines << info.computerTitle();
    lines << info.osSummary();
    lines << QString();
    for (const OverviewRow &row : buildOverviewRows(info)) {
        lines << QStringLiteral("%1：%2").arg(row.label, row.value);
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace HardwareContent
