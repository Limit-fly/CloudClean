#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

/// 从显示器 EDID 中解析出的信息。
struct EdidInfo {
    bool valid = false;
    QString manufacturer;   ///< 三字母厂商代码（如 DEL / ACR / AUS）
    QString displayKey;     ///< 厂商代码 + 4 位十六进制产品代码（如 "ACR0471"），用于与显示器设备 ID 匹配
    int productCode = 0;
    quint32 serial = 0;
    int week = 0;
    int year = 0;
    int version = 0;
    int revision = 0;
    int preferredWidth = 0;
    int preferredHeight = 0;
    int widthCm = 0;        ///< EDID 记录的屏幕可视区域宽度（厘米，取整）
    int heightCm = 0;
    double sizeInch = 0.0;  ///< 对角线英寸数

    /// "1.3" 形式的 EDID 版本号。
    QString versionText() const;
};

/**
 * @brief EDID（显示器扩展显示标识数据）解析器。
 *
 * 前 128 字节为基准块，包含厂商代码、产品代码、生产周/年、首选分辨率与屏幕物理尺寸。
 * 显示器列表从注册表 HKLM\SYSTEM\CurrentControlSet\Enum\DISPLAY 下读取。
 */
class EdidParser {
public:
    /// 解析一个 EDID 基准块；数据非法（长度不足或缺少 00 FF FF FF FF FF FF 00 头）时 valid=false。
    static EdidInfo parse(const QByteArray &edid);

    /// 枚举注册表中所有显示器的 EDID（只读），返回有效解析结果列表。
    static QVector<EdidInfo> readAllFromRegistry();
};
