#include <QCoreApplication>
#include "core/RegistryCleaner.h"

#include "core/RegistryScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QUuid>
#include <QFileInfo>
#include <QMap>
#include <QVector>

#include <vector>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN

constexpr REGSAM kRegView = KEY_WOW64_64KEY;
constexpr int kMaxExportDepth = 32;

HKEY hiveHandle(RegHive hive)
{
    return hive == RegHive::LocalMachine ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
}

QString sanitizeFileName(const QString &text)
{
    QString out;
    for (const QChar &ch : text) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_') || ch == QLatin1Char('.')) {
            out += ch;
        } else {
            out += QLatin1Char('_');
        }
    }
    if (out.size() > 70) {
        out = out.left(70);
    }
    return out;
}

/// 转义 .reg 字符串值中的反斜杠、引号与换行。
QString escapeRegString(const QString &input)
{
    QString out;
    out.reserve(input.size() + 8);
    for (const QChar &ch : input) {
        switch (ch.unicode()) {
        case '\\': out += QStringLiteral("\\\\"); break;
        case '"': out += QStringLiteral("\\\""); break;
        case '\r': out += QStringLiteral("\\r"); break;
        case '\n': out += QStringLiteral("\\n"); break;
        case '\0': out += QStringLiteral("\\0"); break;
        default: out += ch; break;
        }
    }
    return out;
}

/// 把字节序列格式化为 .reg 使用的 "61,00,62,00" 十六进制串。
QString bytesToHexList(const BYTE *data, DWORD size)
{
    QStringList parts;
    parts.reserve(static_cast<int>(size));
    for (DWORD i = 0; i < size; ++i) {
        parts << QStringLiteral("%1").arg(data[i], 2, 16, QLatin1Char('0'));
    }
    return parts.join(QLatin1Char(','));
}

struct ReadKey {
    HKEY handle = nullptr;
    ~ReadKey() { if (handle) RegCloseKey(handle); }
};

bool safeText(const QString &s)
{
    return !s.contains('\r') && !s.contains('\n') && !s.contains(QChar::Null);
}

// 逐级检查返回码。拒绝不完整的子树、符号链接和无法在 .reg 中安全表示的名字。
bool captureKey(RegHive hive, const QString &path, QString &out, int depth, const QString *only)
{
    if (depth > kMaxExportDepth || path.isEmpty() || !safeText(path) || path.contains(']')
        || out.size() > 16 * 1024 * 1024) return false;
    ReadKey key;
    if (RegOpenKeyExW(hiveHandle(hive), reinterpret_cast<LPCWSTR>(path.utf16()), REG_OPTION_OPEN_LINK,
                      KEY_READ | kRegView, &key.handle) != ERROR_SUCCESS) return false;
    DWORD children = 0, values = 0, maxName = 0, maxData = 0;
    if (RegQueryInfoKeyW(key.handle, nullptr, nullptr, nullptr, &children, nullptr, nullptr,
                         &values, &maxName, &maxData, nullptr, nullptr) != ERROR_SUCCESS
        || maxData > 4 * 1024 * 1024) return false;
    out += "\r\n[" + hiveFullName(hive) + "\\" + path + "]\r\n";
    std::vector<wchar_t> name(maxName + 2);
    std::vector<BYTE> data(maxData + 4);
    for (DWORD i = 0; i < (only ? 1u : values); ++i) {
        DWORD n = DWORD(name.size()), size = DWORD(data.size()), type = 0;
        LONG status = only
            ? RegQueryValueExW(key.handle, reinterpret_cast<LPCWSTR>(only->utf16()), nullptr, &type, data.data(), &size)
            : RegEnumValueW(key.handle, i, name.data(), &n, nullptr, &type, data.data(), &size);
        if (status != ERROR_SUCCESS || type == REG_LINK) return false;
        const QString label = only ? *only : QString::fromWCharArray(name.data(), n);
        if (!safeText(label)) return false;
        out += label.isEmpty() ? QStringLiteral("@=") : "\"" + escapeRegString(label) + "\"=";
        // 普通字符串保持可读，含换行、嵌入 NUL 或其他类型按原始类型与字节导出。
        if (type == REG_SZ && size >= 2 && !(size % 2) && !data[size-1] && !data[size-2]) {
            const auto text = QString::fromWCharArray(reinterpret_cast<const wchar_t *>(data.data()), size / 2 - 1);
            if (safeText(text)) {
                out += "\"" + escapeRegString(text) + "\"\r\n";
                continue;
            }
        }
        out += QStringLiteral("hex(%1):").arg(type, 0, 16);
        for (DWORD pos = 0; pos < size; pos += 24) {
            if (pos) out += ",\\\r\n  ";
            out += bytesToHexList(data.data() + pos, qMin<DWORD>(24, size - pos));
        }
        out += "\r\n";
        if (out.size() > 16 * 1024 * 1024) return false;
    }
    if (!only) {
        for (DWORD i = 0; i < children; ++i) {
            wchar_t child[260];
            DWORD length = 260;
            if (RegEnumKeyExW(key.handle, i, child, &length, nullptr, nullptr, nullptr, nullptr)
                    != ERROR_SUCCESS || !captureKey(hive, path + "\\" + QString::fromWCharArray(child, length),
                                                    out, depth + 1, nullptr)) return false;
        }
    }
    return true;
}
#endif
} // namespace

QByteArray RegistryCleaner::capture(const RegistryEntry &entry)
{
#ifdef Q_OS_WIN
    QString content = QStringLiteral("\uFEFFWindows Registry Editor Version 5.00\r\n");
    if (captureKey(entry.hive, entry.subKey, content, 0, entry.deleteWholeKey ? nullptr : &entry.valueName))
        return QByteArray(reinterpret_cast<const char *>(content.utf16()), content.size() * 2);
#endif
    return {};
}

bool RegistryCleaner::deleteEntry(const RegistryEntry &entry, QString *error)
{
#ifdef Q_OS_WIN
    const HKEY root = hiveHandle(entry.hive);
    const std::wstring subKey = entry.subKey.toStdWString();

    if (entry.deleteWholeKey) {
        // RegDeleteTreeW 已删除指定子键，不再次按名称删除，以免删到刚重建的键。
        const LONG rc = RegDeleteTreeW(root, subKey.c_str());
        if (rc == ERROR_SUCCESS) return true;
        if (error) *error = QCoreApplication::translate("CloudClean", "删除注册表项失败（错误码 %1）").arg(rc);
        return false;
    }

    // 值级删除：RegDeleteValueW 需要先打开父键句柄，再精确删除单个值。
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subKey.c_str(), 0, KEY_SET_VALUE | kRegView, &key) != ERROR_SUCCESS
        && RegOpenKeyExW(root, subKey.c_str(), 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        if (error) {
            *error = QCoreApplication::translate("CloudClean", "无法打开注册表键（权限不足或键不存在）");
        }
        return false;
    }
    const std::wstring valueName = entry.valueName.toStdWString();
    const LONG rc = RegDeleteValueW(key, valueName.c_str());
    RegCloseKey(key);
    if (rc == ERROR_SUCCESS) {
        return true;
    }
    if (error) {
        *error = QCoreApplication::translate("CloudClean", "删除注册表值失败（错误码 %1）").arg(rc);
    }
    return false;
#else
    Q_UNUSED(entry)
    if (error) {
        *error = QCoreApplication::translate("CloudClean", "当前平台不支持注册表清理");
    }
    return false;
#endif
}

RegistryCleanReport RegistryCleaner::clean(const RegistryScanResult &scan,
                                           const QSet<QString> &selectedIds,
                                           const QString &backupRoot,
                                           const std::atomic_bool *cancel)
{
    RegistryCleanReport report;

    // 1) 收集本次要处理的条目（保持扫描顺序）。
    QVector<RegistryEntry> selected;
    for (const RegistryEntry &entry : scan.entries) {
        if (entry.matches && selectedIds.contains(entry.id)) {
            selected.append(entry);
        }
    }
    if (selected.isEmpty()) {
        return report;
    }

    // 2) 创建备份目录：backupRoot/reg_yyyyMMdd_HHmmss_zzz
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    QString backupDir = QDir(backupRoot).absoluteFilePath(QStringLiteral("reg_") + stamp);
    if (QDir(backupDir).exists())
        backupDir += "_" + QUuid::createUuid().toString(QUuid::Id128);
    if (!QDir().mkpath(backupRoot) || !QDir().mkdir(backupDir)) {
        // 备份目录都无法创建时，拒绝执行任何删除操作。
        report.failed = selected.size();
        report.failures.append(QCoreApplication::translate("CloudClean", "无法创建备份目录：%1").arg(backupDir));
        return report;
    }
    report.backupDir = backupDir;

    // 每条独立备份，恢复某个值不会覆盖同一父键下无关的值。
    QSet<QString> saved;
    int serial = 0;
    for (const auto &entry : selected) {
        if (cancel && cancel->load()) { report.canceled = true; break; }
        const auto unchanged = [&entry] {
            return !entry.snapshot.isEmpty() && capture(entry) == entry.snapshot
                && (entry.missingPath.isEmpty() || RegistryScanner::confirmedMissing(entry.missingPath));
        };
        // 旧结果不能冒充当前备份。写入并校验后还要再核对，缩短删除前的竞争窗口。
        if (!unchanged()) {
            ++report.failed;
            report.failures.append(entry.fullPath() + " · " + QCoreApplication::translate("CloudClean", "内容或引用已变化，请重新扫描"));
            continue;
        }
        const QString fileName = QStringLiteral("%1_%2_%3.reg").arg(++serial, 3, 10, QLatin1Char('0'))
            .arg(hiveShortName(entry.hive), sanitizeFileName(entry.deleteWholeKey ? entry.subKey : entry.valueName));
        const QString path = backupDir + '/' + fileName;
        QSaveFile backup(path);
        QFile verify(path);
        const auto &data = entry.snapshot;
        if (!backup.open(QIODevice::WriteOnly) || backup.write(data) != data.size()
            || !backup.commit() || !verify.open(QIODevice::ReadOnly) || verify.readAll() != data) {
            ++report.failed;
            report.failures.append(QCoreApplication::translate("CloudClean", "%1：备份失败，已跳过（%2）")
                                   .arg(entry.name, entry.fullPath()));
            continue;
        }
        saved.insert(entry.id);
        report.backupFiles.append(path);
        QString error;
        if (!unchanged()) {
            error = QCoreApplication::translate("CloudClean", "内容或引用已变化，请重新扫描");
        } else if (deleteEntry(entry, &error)) {
            ++report.removed;
            continue;
        }
        ++report.failed;
        report.failures.append(entry.fullPath() + " · " + error);
    }

    // 5) 写入备份索引，说明每个条目的位置与判定依据，便于用户核对或手动恢复。
    QFile indexFile(backupDir + QStringLiteral("/index.txt"));
    if (indexFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        indexFile.write("\xEF\xBB\xBF"); // UTF-8 BOM，方便 Windows 记事本直接打开
        QString text;
        text += QCoreApplication::translate("CloudClean", "云净清理 - 注册表清理备份索引\r\n");
        text += QCoreApplication::translate("CloudClean", "备份时间：%1\r\n").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        text += QCoreApplication::translate("CloudClean", "说明：双击本目录中的 .reg 文件并确认导入，即可恢复对应注册表键。\r\n\r\n");
        text += QCoreApplication::translate("CloudClean", "本次处理的条目：\r\n");
        for (const RegistryEntry &entry : selected) {
            const bool backedUp = saved.contains(entry.id);
            text += QStringLiteral("[%1] %2\r\n").arg(backedUp ? QCoreApplication::translate("CloudClean", "已备份") : QCoreApplication::translate("CloudClean", "备份失败，已跳过"),
                                                       RegistryScanner::categoryName(entry.categoryId));
            text += QCoreApplication::translate("CloudClean", "    名称：%1\r\n").arg(entry.name);
            text += QCoreApplication::translate("CloudClean", "    操作：%1\r\n").arg(entry.deleteWholeKey ? QCoreApplication::translate("CloudClean", "删除整个注册表项")
                                                                                : QCoreApplication::translate("CloudClean", "删除注册表值"));
            text += QCoreApplication::translate("CloudClean", "    位置：%1\r\n").arg(entry.fullPath());
            text += QCoreApplication::translate("CloudClean", "    依据：%1\r\n\r\n").arg(entry.reason);
        }
        indexFile.write(text.toUtf8());
        indexFile.close();
    }

    return report;
}
