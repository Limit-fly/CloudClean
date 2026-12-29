#include <QCoreApplication>
#include "core/CleanModels.h"

#include <QFileInfo>
#include <QSet>

quint64 CleanTarget::totalBytes() const
{
    quint64 total = 0;
    for (const JunkFile &f : files) {
        total += f.size;
    }
    return total;
}

int CleanTarget::checkedFileCount() const
{
    int count = 0;
    for (const JunkFile &f : files) {
        if (f.matches && f.checked) {
            ++count;
        }
    }
    return count;
}

quint64 CleanTarget::checkedBytes() const
{
    quint64 total = 0;
    for (const JunkFile &f : files) {
        if (f.matches && f.checked) {
            total += f.size;
        }
    }
    return total;
}

bool CleanTarget::allChecked() const
{
    if (files.isEmpty()) {
        return false;
    }
    for (const JunkFile &f : files) {
        if (f.matches && !f.checked) {
            return false;
        }
    }
    return true;
}

bool CleanTarget::noneChecked() const
{
    for (const JunkFile &f : files) {
        if (f.matches && f.checked) {
            return false;
        }
    }
    return true;
}

QString CleanTarget::locationText() const
{
    if (dirs.isEmpty()) {
        return QString();
    }
    if (dirs.size() == 1) {
        return dirs.first();
    }
    return QCoreApplication::translate("CloudClean", "%1 等 %2 个目录").arg(dirs.first()).arg(dirs.size());
}

quint64 CleanCategory::totalBytes() const
{
    quint64 total = 0;
    for (const CleanTarget &t : targets) {
        total += t.totalBytes();
    }
    return total;
}

int CleanCategory::totalFiles() const
{
    int count = 0;
    for (const CleanTarget &t : targets) {
        count += t.files.size();
    }
    return count;
}

int CleanCategory::checkedFileCount() const
{
    int count = 0;
    for (const CleanTarget &t : targets) {
        count += t.checkedFileCount();
    }
    return count;
}

quint64 CleanCategory::checkedBytes() const
{
    quint64 total = 0;
    for (const CleanTarget &t : targets) {
        total += t.checkedBytes();
    }
    return total;
}

bool CleanCategory::allChecked() const
{
    if (targets.isEmpty()) {
        return false;
    }
    for (const CleanTarget &t : targets) {
        if (!t.allChecked()) {
            return false;
        }
    }
    return true;
}

bool CleanCategory::noneChecked() const
{
    for (const CleanTarget &t : targets) {
        if (!t.noneChecked()) {
            return false;
        }
    }
    return true;
}

quint64 CleanScanResult::checkedBytes() const
{
    quint64 total = 0;
    for (const CleanCategory &c : categories) {
        total += c.checkedBytes();
    }
    return total;
}

int CleanScanResult::checkedFileCount() const
{
    int count = 0;
    for (const CleanCategory &c : categories) {
        count += c.checkedFileCount();
    }
    return count;
}

QVector<QString> CleanScanResult::checkedPaths() const
{
    QVector<QString> paths;
    for (const CleanCategory &c : categories) {
        for (const CleanTarget &t : c.targets) {
            for (const JunkFile &f : t.files) {
                if (f.matches && f.checked) {
                    paths.append(f.path);
                }
            }
        }
    }
    return paths;
}
