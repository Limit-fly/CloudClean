#include <QCoreApplication>
#include "core/HardwareModels.h"

QString HardwareInfo::computerTitle() const
{
    const QString vendor = board.systemVendor.trimmed();
    const QString model = board.systemModel.trimmed();
    if (!vendor.isEmpty() && !model.isEmpty()) {
        return vendor + QLatin1Char(' ') + model;
    }
    if (!model.isEmpty()) {
        return model;
    }
    if (!vendor.isEmpty()) {
        return vendor + QLatin1Char(' ') + (board.chassisType.isEmpty() ? QCoreApplication::translate("CloudClean", "计算机") : board.chassisType);
    }
    return QCoreApplication::translate("CloudClean", "本机计算机");
}

QString HardwareInfo::osShortLine() const
{
    QString line = os.productName;
    if (!os.build.isEmpty()) {
        line += QStringLiteral(" Build ") + os.build;
        if (!os.ubr.isEmpty()) {
            line += QLatin1Char('.') + os.ubr;
        }
    }
    if (!os.arch.isEmpty()) {
        line += QLatin1Char(' ') + os.arch;
    }
    return line.trimmed();
}

QString HardwareInfo::osSummary() const
{
    QString line = os.productName;
    if (!os.build.isEmpty()) {
        line += QStringLiteral(" Build ") + os.build;
    }
    if (!os.arch.isEmpty()) {
        line += QStringLiteral(" · ") + os.arch;
    }
    return line;
}
