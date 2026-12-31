#include "core/FileSafety.h"
#include <QDateTime>
#include <QDir>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace FileSafety {
bool plainPath(const QString &path)
{
    if (!QDir::isAbsolutePath(path) || QDir::cleanPath(path) != path || path.startsWith("//"))
        return false;
#ifdef Q_OS_WIN
    if (path.mid(1, 2) != ":/" || path.indexOf(':', 2) >= 0)
        return false;
#endif
    QString part = path;
    for (;;) {
#ifdef Q_OS_WIN
        const DWORD a = GetFileAttributesW(reinterpret_cast<LPCWSTR>(part.utf16()));
        if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_REPARSE_POINT))
            return false;
#else
        if (QFileInfo(part).isSymLink())
            return false;
#endif
        const QString parent = QFileInfo(part).absolutePath();
        if (parent == part)
            return true;
        part = parent;
    }
}

#ifdef Q_OS_WIN
namespace {
quint64 combine(DWORD high, DWORD low) { return (quint64(high) << 32) | low; }

// 按句柄校验最终路径并标记删除，避免检查后再按路径打开另一个文件。
struct OpenFile {
    HANDLE handle;
    explicit OpenFile(const QString &path, bool erase, bool directory = false)
        : handle(CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),
                             FILE_READ_ATTRIBUTES | (erase ? DELETE : 0),
                             erase ? 0 : FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT |
                             (directory ? FILE_FLAG_BACKUP_SEMANTICS : 0), nullptr)) {}
    OpenFile(const OpenFile &) = delete;
    OpenFile &operator=(const OpenFile &) = delete;
    ~OpenFile() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
    bool inspect(JunkFile &file, bool directory = false) const
    {
        BY_HANDLE_FILE_INFORMATION data{};
        if (!GetFileInformationByHandle(handle, &data)
            || (data.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_SYSTEM))
            || bool(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory
            || (!directory && data.nNumberOfLinks != 1))
            return false;
        // TEMP 常含 ADMINI~1 等 8.3 别名，仅展开短名，不能用会跟随联接的 canonicalFilePath。
        wchar_t buffer[1024], longPath[1024];
        QString expected = file.path;
        if (expected.contains('~')) {
            const DWORD len = GetLongPathNameW(reinterpret_cast<LPCWSTR>(expected.utf16()), longPath, 1024);
            if (!len || len >= 1024) return false;
            expected = QDir::fromNativeSeparators(QString::fromWCharArray(longPath, len));
        }
        const DWORD n = GetFinalPathNameByHandleW(handle, buffer, 1024, FILE_NAME_NORMALIZED);
        if (!n || n >= 1024 || QString::fromWCharArray(buffer, n).replace('\\', '/')
            .compare("//?/" + expected, Qt::CaseInsensitive) != 0)
            return false;
        file.fileId = combine(data.nFileIndexHigh, data.nFileIndexLow);
        file.created = combine(data.ftCreationTime.dwHighDateTime, data.ftCreationTime.dwLowDateTime);
        file.size = combine(data.nFileSizeHigh, data.nFileSizeLow);
        file.modifiedMs = qint64(combine(data.ftLastWriteTime.dwHighDateTime,
                                         data.ftLastWriteTime.dwLowDateTime) / 10000) - 11644473600000LL;
        return true;
    }
    bool erase() const
    {
        FILE_DISPOSITION_INFO disposition{TRUE};
        return SetFileInformationByHandle(handle, FileDispositionInfo, &disposition, sizeof(disposition));
    }
};
}
#endif

bool snapshot(const QFileInfo &info, int minimumHours, JunkFile &file, bool includeEmpty)
{
    file.path = info.absoluteFilePath();
    file.name = info.fileName();
#ifdef Q_OS_WIN
    if (!OpenFile(file.path, false).inspect(file))
        return false;
#else
    file.modifiedMs = info.lastModified().toMSecsSinceEpoch();
    file.size = info.size();
#endif
    return (includeEmpty || file.size) && (!minimumHours || file.modifiedMs <= QDateTime::currentMSecsSinceEpoch()
                                                        - minimumHours * 3600000LL);
}

bool removeUnchanged(const JunkFile &file)
{
    if (!plainPath(file.path))
        return false;
    JunkFile now;
    now.path = file.path;
#ifdef Q_OS_WIN
    OpenFile opened(file.path, true);
    return opened.inspect(now) && now.fileId == file.fileId && now.created == file.created
        && now.size == file.size && now.modifiedMs == file.modifiedMs && opened.erase();
#else
    return snapshot(QFileInfo(file.path), 0, now) && now.size == file.size
        && now.modifiedMs == file.modifiedMs && QFile::remove(file.path);
#endif
}

bool removeEmpty(const QString &path)
{
    if (!plainPath(path))
        return false;
#ifdef Q_OS_WIN
    JunkFile now;
    now.path = path;
    OpenFile opened(path, true, true);
    return opened.inspect(now, true) && opened.erase();
#else
    return QDir().rmdir(path);
#endif
}
}
