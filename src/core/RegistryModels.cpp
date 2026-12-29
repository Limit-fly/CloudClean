#include <QCoreApplication>
#include "core/RegistryModels.h"

QString hiveFullName(RegHive hive)
{
    return hive == RegHive::LocalMachine ? QStringLiteral("HKEY_LOCAL_MACHINE")
                                         : QStringLiteral("HKEY_CURRENT_USER");
}

QString hiveShortName(RegHive hive)
{
    return hive == RegHive::LocalMachine ? QStringLiteral("HKLM") : QStringLiteral("HKCU");
}

QString RegistryEntry::fullPath() const
{
    QString path = hiveFullName(hive) + QLatin1Char('\\') + subKey;
    if (!deleteWholeKey) {
        path += QLatin1Char('\\');
        path += valueName.isEmpty() ? QCoreApplication::translate("CloudClean", "(默认)") : valueName;
    }
    return path;
}

int RegistryScanResult::checkedCount() const
{
    int count = 0;
    for (const RegistryEntry &e : entries) {
        if (e.matches && e.checked) {
            ++count;
        }
    }
    return count;
}

QVector<QString> RegistryScanResult::checkedIds() const
{
    QVector<QString> ids;
    for (const RegistryEntry &e : entries) {
        if (e.matches && e.checked) {
            ids.append(e.id);
        }
    }
    return ids;
}
