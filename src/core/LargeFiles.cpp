#include "core/LargeFiles.h"
#include "core/FileSafety.h"
#include <QDir>
#include <QElapsedTimer>
#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include <windows.h>

namespace {
bool better(const LargeFile &a, const LargeFile &b)
{
    return a.bytes != b.bytes ? a.bytes > b.bytes : a.path < b.path;
}

// 每个线程独立维护前 N 项，扫描结束后再归并，热路径不需要锁。
void offer(QVector<LargeFile> &heap, int limit, const LargeFile &entry)
{
    if (heap.size() == limit) {
        if (!better(entry, heap.first())) return;
        std::pop_heap(heap.begin(), heap.end(), better);
        heap.removeLast();
    }
    heap.append(entry);
    std::push_heap(heap.begin(), heap.end(), better);
}

struct Task { int index; QString path; };
struct Local {
    QVector<LargeFile> heap;
    quint64 skipped = 0, matched = 0;
};

void enumerate(const QString &dir, DiskFolder &folder, QStringList &children, Local &local,
               quint64 minimum, int limit, const std::atomic_bool &cancel)
{
    const auto native = (QStringLiteral("\\\\?\\") + QDir::toNativeSeparators(dir)).toStdWString();
    const DWORD attrs = GetFileAttributesW(native.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
        ++local.skipped;
        return;
    }
    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileExW((native + (native.back() == L'\\' ? L"*" : L"\\*")).c_str(),
                                    FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0);
    if (search == INVALID_HANDLE_VALUE) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) ++local.skipped;
        return;
    }
    const QString prefix = dir.endsWith('/') ? dir : dir + '/';
    do {
        if (cancel.load(std::memory_order_relaxed)) break;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            ++local.skipped;
            continue;
        }
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (wcscmp(data.cFileName, L".") && wcscmp(data.cFileName, L".."))
                children << QString::fromWCharArray(data.cFileName);
            continue;
        }
        const quint64 bytes = (quint64(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        ++folder.files;
        folder.directBytes += bytes;
        if (bytes >= minimum) ++local.matched;
        const bool top = bytes >= minimum && (local.heap.size() < limit || bytes >= local.heap.first().bytes);
        const bool sample = bytes && (folder.samples.size() < 8 || bytes >= folder.samples.first().bytes);
        if (!top && !sample) continue;
        const auto name = QString::fromWCharArray(data.cFileName);
        if (sample) offer(folder.samples, 8, {name, bytes});
        if (top) offer(local.heap, limit, {prefix + name, bytes});
    } while (FindNextFileW(search, &data));
    if (!cancel && GetLastError() != ERROR_NO_MORE_FILES) ++local.skipped;
    FindClose(search);
    folder.bytes = folder.directBytes;
}
}

DiskScan LargeFiles::scan(const QString &root, quint64 minimum, int limit,
                          const std::atomic_bool &cancel, const std::function<void(quint64)> &progress)
{
    QElapsedTimer clock;
    clock.start();
    DiskScan result;
    result.root = QDir::cleanPath(root);
    if (limit < 1 || !FileSafety::plainPath(result.root) || !QFileInfo(result.root).isDir()) {
        ++result.skipped;
        return result;
    }
    result.folders.append(DiskFolder{});
    result.folders[0].name = result.root;
    QVector<Task> pending{{0, result.root}};
    std::mutex mutex;
    std::condition_variable ready;
    int active = 0;
    quint64 reported = 0;
    const int count = qBound(1, int(std::thread::hardware_concurrency()), 4);
    std::vector<Local> locals(count);
    auto run = [&](Local &local) {
        for (;;) {
            Task task;
            {
                std::unique_lock lock(mutex);
                ready.wait(lock, [&] { return cancel || !pending.isEmpty() || !active; });
                if (cancel || pending.isEmpty()) return;
                task = pending.takeLast();
                ++active;
            }
            DiskFolder folder;
            QStringList children;
            enumerate(task.path, folder, children, local, minimum, limit, cancel);
            {
                std::lock_guard lock(mutex);
                auto &nodes = result.folders;
                result.visited += folder.files;
                folder.name = nodes[task.index].name;
                folder.parent = nodes[task.index].parent;
                if (!task.path.endsWith('/')) task.path += '/';
                for (const auto &name : children) {
                    const int index = nodes.size();
                    folder.children.append(index);
                    DiskFolder child;
                    child.name = name;
                    child.parent = task.index;
                    nodes.append(std::move(child));
                    pending.append({index, task.path + name});
                }
                nodes[task.index] = std::move(folder);
                --active;
                if (progress && result.visited - reported >= 4096) {
                    reported = result.visited;
                    progress(reported);
                }
            }
            ready.notify_all();
        }
    };
    std::vector<std::thread> threads;
    for (int i = 1; i < count; ++i)
        threads.emplace_back(run, std::ref(locals[i]));
    run(locals[0]);
    for (auto &worker : threads) worker.join();
    for (const auto &local : locals) {
        result.skipped += local.skipped;
        result.matched += local.matched;
        for (const auto &entry : local.heap) offer(result.largest, limit, entry);
    }
    std::sort_heap(result.largest.begin(), result.largest.end(), better);
    // 逆序汇总所有文件的逻辑大小，树图不受大文件阈值影响。
    for (int i = result.folders.size() - 1; i > 0; --i) {
        const auto &folder = result.folders.at(i);
        auto &parent = result.folders[folder.parent];
        parent.bytes += folder.bytes;
        parent.files += folder.files;
    }
    result.canceled = cancel.load();
    result.elapsedMs = clock.elapsed();
    return result;
}
