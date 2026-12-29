#include <QCoreApplication>
#include "core/Format.h"

#include <QLocale>
#include <QStringList>
#include <cmath>

namespace Format {

QString bytes(quint64 value)
{
    // 以 1024 为进制，和 360 / 火绒等清理工具的展示习惯保持一致。
    if (value < 1024ULL) {
        return QStringLiteral("%1 B").arg(value);
    }
    const double kb = static_cast<double>(value) / 1024.0;
    if (kb < 1024.0) {
        return QStringLiteral("%1 KB").arg(kb, 0, 'f', kb < 10.0 ? 1 : 0);
    }
    const double mb = kb / 1024.0;
    if (mb < 1024.0) {
        return QStringLiteral("%1 MB").arg(mb, 0, 'f', 1);
    }
    const double gb = mb / 1024.0;
    if (gb < 100.0) {
        return QStringLiteral("%1 GB").arg(gb, 0, 'f', 2);
    }
    return QStringLiteral("%1 GB").arg(gb, 0, 'f', 1);
}

QString count(quint64 value)
{
    static const QLocale locale(QLocale::Chinese, QLocale::China);
    return locale.toString(static_cast<qulonglong>(value));
}

QString duration(qint64 seconds)
{
    if (seconds < 0) {
        seconds = 0;
    }
    const qint64 days = seconds / 86400;
    const qint64 hours = (seconds % 86400) / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    const qint64 secs = seconds % 60;

    QStringList parts;
    if (days > 0) {
        parts << QCoreApplication::translate("CloudClean", "%1天").arg(days);
    }
    if (days > 0 || hours > 0) {
        parts << QCoreApplication::translate("CloudClean", "%1小时").arg(hours);
    }
    if (days > 0 || hours > 0 || minutes > 0) {
        parts << QCoreApplication::translate("CloudClean", "%1分钟").arg(minutes);
    }
    parts << QCoreApplication::translate("CloudClean", "%1秒").arg(secs);
    return parts.join(QString());
}

QString dateTime(const QDateTime &dt)
{
    if (!dt.isValid()) {
        return QCoreApplication::translate("CloudClean", "未知");
    }
    const QDateTime local = dt.toLocalTime();
    return QCoreApplication::translate("CloudClean", "%1年%2月%3日 %4时%5分%6秒")
        .arg(local.date().year())
        .arg(local.date().month(), 2, 10, QLatin1Char('0'))
        .arg(local.date().day(), 2, 10, QLatin1Char('0'))
        .arg(local.time().hour(), 2, 10, QLatin1Char('0'))
        .arg(local.time().minute(), 2, 10, QLatin1Char('0'))
        .arg(local.time().second(), 2, 10, QLatin1Char('0'));
}

QString hex(quint64 value, int width)
{
    QString s = QString::number(value, 16).toUpper();
    if (width > 0 && s.size() < width) {
        s = QString(width - s.size(), QLatin1Char('0')) + s;
    }
    return QStringLiteral("0x") + s;
}

} // namespace Format
