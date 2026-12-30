// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/UninstallIcons.h"
#include "core/FileSafety.h"
#include <QDir>
#include <QTimer>
#include <QTreeWidget>
#include <QtConcurrent/QtConcurrentRun>
#ifdef Q_OS_WIN
#include <windows.h>
#include <msi.h>
#include <QUuid>
#endif

QImage UninstallIcons::extract(QString source)
{
#ifdef Q_OS_WIN
    // DisplayIcon 允许带引号的路径、逗号文件名以及负资源编号。
    if (source.contains(QChar::Null)) return {};
    // 部分 MSI 只有产品代码，图标在 Windows Installer 的本机产品缓存中。
    // 只读查询 ProductIcon，不打开安装包或请求修复。
    if (source.startsWith("msi:")) {
        const auto product = source.mid(4);
        const QUuid id(product);
        if (id.isNull() || id.toString().compare(product, Qt::CaseInsensitive) != 0) return {};
        wchar_t file[1024];
        DWORD count = 1024;
        if (MsiGetProductInfoW(reinterpret_cast<LPCWSTR>(product.utf16()), INSTALLPROPERTY_PRODUCTICON,
                               file, &count) != ERROR_SUCCESS || !count) return {};
        source = QString::fromWCharArray(file, count);
    }
    int index = 0;
    const auto comma = source.lastIndexOf(',');
    if (comma >= 0) {
        bool ok = false;
        const int number = source.mid(comma + 1).trimmed().toInt(&ok);
        if (ok) {
            index = number;
            source.truncate(comma);
        }
    }
    source = source.trimmed();
    if (source.size() >= 2 && source.startsWith('"') && source.endsWith('"'))
        source = source.mid(1, source.size() - 2);
    source = QDir::fromNativeSeparators(source);
    if (source.mid(1, 2) != ":/" || !source.front().isLetter() || source.contains('"')
        || source.contains('%') || source.contains('*') || source.contains('?')) return {};
    const auto suffix = QFileInfo(source).suffix().toLower();
    if (suffix != "exe" && suffix != "dll" && suffix != "ico") return {};
    const auto path = QDir::toNativeSeparators(source);
    const auto root = path.left(3);
    if (GetDriveTypeW(reinterpret_cast<LPCWSTR>(root.utf16())) != DRIVE_FIXED
        || !FileSafety::plainPath(source) || !QFileInfo(source).isFile()) return {};

    // 只取图标资源，不启动程序、不调用 Shell 扩展。48 像素覆盖常见高 DPI。
    HICON icon = nullptr;
    PrivateExtractIconsW(reinterpret_cast<LPCWSTR>(path.utf16()), index, 48, 48, &icon, nullptr, 1, 0);
    if (!icon) return {};
    const auto image = QImage::fromHICON(icon);
    DestroyIcon(icon);
    return image;
#else
    Q_UNUSED(source);
    return {};
#endif
}

UninstallIcons::UninstallIcons(QTreeWidget *view) : QObject(view)
{
    connect(view->model(), &QAbstractItemModel::modelReset, this, [this] {
        m_pending.clear();
        m_active.clear();
        m_icons.clear();
    });
    connect(&m_worker, &QFutureWatcherBase::finished, this, [this, view] {
        const auto images = m_worker.result();
        // 刷新后丢弃旧批次。图标按来源而非行号匹配，排序和筛选不影响归属。
        for (int i = 0; i < m_active.size(); ++i)
            m_icons.insert(m_active[i], new QPixmap(QPixmap::fromImage(images.at(i))));
        m_active.clear();
        view->viewport()->update();
        dispatch();
    });
}

QPixmap UninstallIcons::request(const QStringList &sources)
{
    // 空图也缓存：登记图标失效后才尝试快捷方式、主程序和卸载器。
    QString source;
    for (const auto &candidate : sources) {
        if (candidate.isEmpty()) continue;
        auto *icon=m_icons.object(candidate);
        if (!icon) { source=candidate; break; }
        if (!icon->isNull()) return *icon;
    }
    if (source.isEmpty()) return {};
    if (m_pending.contains(source) || m_active.contains(source)) return {};
    // 只收集 paint 实际用到的路径。快速滚动时限制排队长度，优先最近的视口。
    if (m_pending.size() >= 64) m_pending.removeFirst();
    m_pending.append(source);
    if (!m_scheduled) {
        m_scheduled = true;
        QTimer::singleShot(0, this, &UninstallIcons::dispatch);
    }
    return {};
}

void UninstallIcons::dispatch()
{
    if (m_pending.isEmpty()) {
        m_scheduled = false;
        return;
    }
    while (!m_pending.isEmpty() && m_active.size() < 8)
        m_active.append(m_pending.takeLast());
    m_worker.setFuture(QtConcurrent::run([sources = m_active] {
        QList<QImage> images;
        for (const auto &source : sources) images.append(extract(source));
        return images;
    }));
}
