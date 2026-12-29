#pragma once

#include <QString>
#include <QDateTime>

/**
 * @brief 统一的显示格式化工具（字节数 / 数量 / 时长 / 日期）。
 * 所有页面只通过这里生成展示文本，避免各处格式不一致。
 */
namespace Format {

/// 人类可读的字节数，例如 "1.23 GB"、"37.5 MB"、"512 KB"、"0 B"（按 1024 进制）。
QString bytes(quint64 value);

/// 带千分位的整数，例如 "1,234,567"。
QString count(quint64 value);

/// 中文时长，例如 "414小时40分钟13秒" 或 "2天3小时5分钟1秒"。
QString duration(qint64 seconds);

/// "2026年12月11日 10时44分57秒" 风格的本地时间。
QString dateTime(const QDateTime &dt);

/// 十六进制字符串（大写），可用于 CPUID / 地址展示。
QString hex(quint64 value, int width = 0);

} // namespace Format
