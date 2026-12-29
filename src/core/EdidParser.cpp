#include "core/EdidParser.h"

#include <QtMath>

#ifdef Q_OS_WIN
#include <windows.h>
#include <vector>
#endif

QString EdidInfo::versionText() const
{
    if (version <= 0) {
        return QString();
    }
    return QStringLiteral("%1.%2").arg(version).arg(revision);
}

EdidInfo EdidParser::parse(const QByteArray &edid)
{
    EdidInfo info;
    if (edid.size() < 128) {
        return info;
    }
    const auto *d = reinterpret_cast<const unsigned char *>(edid.constData());

    // EDID 基准块固定头：00 FF FF FF FF FF FF 00
    static const unsigned char kHeader[8] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    for (int i = 0; i < 8; ++i) {
        if (d[i] != kHeader[i]) {
            return info;
        }
    }

    // 厂商 ID：2 字节大端，三个 5 位压缩 ASCII（1=A ... 26=Z）
    const quint16 vendor = static_cast<quint16>((d[8] << 8) | d[9]);
    const int c1 = (vendor >> 10) & 0x1F;
    const int c2 = (vendor >> 5) & 0x1F;
    const int c3 = vendor & 0x1F;
    auto letter = [](int v) -> QChar {
        return (v >= 1 && v <= 26) ? QChar(QLatin1Char('A').unicode() + v - 1) : QLatin1Char('?');
    };
    info.manufacturer = QString() + letter(c1) + letter(c2) + letter(c3);

    info.productCode = d[10] | (d[11] << 8); // 小端
    // 与注册表 Enum\DISPLAY\<厂商><产品码> 的目录名一致，例如 ACR0471。
    info.displayKey = info.manufacturer
                      + QStringLiteral("%1").arg(info.productCode, 4, 16, QLatin1Char('0')).toUpper();
    info.serial = static_cast<quint32>(d[12]) | (static_cast<quint32>(d[13]) << 8)
                  | (static_cast<quint32>(d[14]) << 16) | (static_cast<quint32>(d[15]) << 24);
    info.week = d[16];
    info.year = 1990 + d[17];
    info.version = d[18];
    info.revision = d[19];

    // 第一个详细时序描述符（偏移 54）包含首选分辨率与屏幕物理尺寸。
    const int pixelClock = d[54] | (d[55] << 8);
    if (pixelClock != 0) {
        // 像素数的高 4 位分别位于字节 58 / 61 的低半字节（bits 3-0）。
        const int hActive = d[56] | ((d[58] & 0x0F) << 8);
        const int vActive = d[59] | ((d[61] & 0x0F) << 8);
        info.preferredWidth = hActive;
        info.preferredHeight = vActive;

        // 屏幕可视尺寸以毫米为单位，低 8 位在字节 66 / 67，高 4 位在字节 68 的高 / 低半字节。
        const int hSizeMm = d[66] | ((d[68] & 0xF0) << 4);
        const int vSizeMm = d[67] | ((d[68] & 0x0F) << 8);
        info.widthCm = qRound(hSizeMm / 10.0);
        info.heightCm = qRound(vSizeMm / 10.0);
        if (hSizeMm > 0 && vSizeMm > 0) {
            const double diagMm = std::sqrt(static_cast<double>(hSizeMm) * hSizeMm
                                            + static_cast<double>(vSizeMm) * vSizeMm);
            info.sizeInch = diagMm / 25.4;
        }
    }

    info.valid = true;
    return info;
}

#ifdef Q_OS_WIN

namespace {

QStringList enumSubKeys(HKEY key)
{
    QStringList names;
    DWORD subKeyCount = 0;
    DWORD maxLen = 0;
    if (RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &subKeyCount, &maxLen, nullptr,
                         nullptr, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
        return names;
    }
    std::vector<wchar_t> buffer(maxLen + 2, L'\0');
    for (DWORD i = 0; i < subKeyCount; ++i) {
        DWORD len = static_cast<DWORD>(buffer.size());
        if (RegEnumKeyExW(key, i, buffer.data(), &len, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
            names.append(QString::fromWCharArray(buffer.data(), static_cast<int>(len)));
        }
    }
    return names;
}

} // namespace

QVector<EdidInfo> EdidParser::readAllFromRegistry()
{
    QVector<EdidInfo> list;
    HKEY displayRoot = nullptr;
    const wchar_t *displayPath = L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, displayPath, 0, KEY_READ | KEY_WOW64_64KEY, &displayRoot) != ERROR_SUCCESS) {
        return list;
    }

    const QStringList vendors = enumSubKeys(displayRoot);
    for (const QString &vendor : vendors) {
        HKEY vendorKey = nullptr;
        const QString vendorPath = QStringLiteral("SYSTEM\\CurrentControlSet\\Enum\\DISPLAY\\") + vendor;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, reinterpret_cast<LPCWSTR>(vendorPath.utf16()), 0,
                          KEY_READ | KEY_WOW64_64KEY, &vendorKey) != ERROR_SUCCESS) {
            continue;
        }
        const QStringList instances = enumSubKeys(vendorKey);
        RegCloseKey(vendorKey);

        for (const QString &instance : instances) {
            const QString paramsPath = vendorPath + QLatin1Char('\\') + instance + QStringLiteral("\\Device Parameters");
            HKEY paramsKey = nullptr;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, reinterpret_cast<LPCWSTR>(paramsPath.utf16()), 0,
                              KEY_READ | KEY_WOW64_64KEY, &paramsKey) != ERROR_SUCCESS) {
                continue;
            }
            DWORD type = 0;
            DWORD size = 0;
            if (RegQueryValueExW(paramsKey, L"EDID", nullptr, &type, nullptr, &size) == ERROR_SUCCESS
                && (type == REG_BINARY) && size >= 128) {
                QByteArray data(static_cast<int>(size), '\0');
                if (RegQueryValueExW(paramsKey, L"EDID", nullptr, nullptr,
                                     reinterpret_cast<LPBYTE>(data.data()), &size) == ERROR_SUCCESS) {
                    const EdidInfo info = parse(data);
                    if (info.valid) {
                        list.append(info);
                    }
                }
            }
            RegCloseKey(paramsKey);
        }
    }
    RegCloseKey(displayRoot);
    return list;
}

#else

QVector<EdidInfo> EdidParser::readAllFromRegistry()
{
    return {};
}

#endif
