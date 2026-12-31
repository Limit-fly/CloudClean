/**
 * 核心逻辑自动化测试（控制台程序，不依赖界面）。
 *
 * 覆盖范围：
 *  A. 格式化与配置解析
 *  B. 沙盒垃圾扫描（规则/过滤/去重/通配目录/取消）
 *  C. 沙盒清理（勾选子集、空目录回收、被占用文件失败上报、越界路径保护）
 *  D. 注册表无效项扫描（模拟 HKCU\Software\CloudCleanSelfTest，不触碰真实注册表项）
 *  E. 注册表清理（自动备份、精确删除、有效项保留）
 *  F. EDID 解析（合成 EDID 数据）
 *  G. 真实硬件采集（WMI / Win32 / CPUID / EDID）
 *  H. 清理历史持久化
 *
 * 控制台保留测试名称；中文明细写入 Markdown 报告文件（UTF-8）。
 */
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>

#include "core/AppConfig.h"
#include "core/ReleaseClient.h"
#include <QTimer>
#include <QEventLoop>
#include <QTcpServer>
#include <QTcpSocket>
#include <QNetworkProxy>
#include "core/CleanEngine.h"
#include "core/StorageActions.h"
#include "core/StorageSpace.h"
#include "core/LargeFiles.h"
#include "core/Uninstaller.h"
#include "core/AppResidue.h"
#include <QThread>
#include <QStandardPaths>
#include "core/FileSafety.h"
#include "core/CleanHistory.h"
#include "core/CleanModels.h"
#include "core/CleanRules.h"
#include "core/EdidParser.h"
#include "core/FileScanner.h"
#include "core/Format.h"
#include "core/HardwareCollector.h"
#include "core/RegistryCleaner.h"
#include <QProcess>
#include "core/RegistryScanner.h"
#include "core/SystemMetrics.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

static int g_pass = 0;
static int g_fail = 0;
static QString g_report;
static QString g_section;

static void section(const QString &name)
{
    g_section = name;
    g_report += QStringLiteral("\n## %1\n\n").arg(name);
    QTextStream(stdout) << "\n== " << name << " ==\n";
}

static void check(bool ok, const QString &name, const QString &detail = QString())
{
    if (ok) {
        ++g_pass;
    } else {
        ++g_fail;
    }
    QTextStream(stdout) << (ok ? "[PASS] " : "[FAIL] ") << name << "\n";
    g_report += QStringLiteral("- %1 **%2**%3\n")
                    .arg(ok ? QStringLiteral("✅") : QStringLiteral("❌"), name,
                         detail.isEmpty() ? QString() : QStringLiteral(" — ") + detail);
}

// ---------------------------------------------------------------------------
// 文件与注册表测试辅助
// ---------------------------------------------------------------------------

static void makeFile(const QString &path, qint64 size, char fill = 'x')
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return;
    }
    if (size > 0) {
        QByteArray block(64 * 1024, fill);
        qint64 left = size;
        while (left > 0) {
            const qint64 n = qMin<qint64>(left, block.size());
            f.write(block.constData(), n);
            left -= n;
        }
    }
    f.flush();
    f.setFileTime(QDateTime::currentDateTimeUtc().addDays(-2), QFileDevice::FileModificationTime);
    f.close();
}

static bool fileExists(const QString &path)
{
    return QFileInfo::exists(path);
}

#ifdef Q_OS_WIN
static HKEY regCreateKey(const QString &subKey)
{
    HKEY key = nullptr;
    const std::wstring path = subKey.toStdWString();
    RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0,
                    KEY_ALL_ACCESS | KEY_WOW64_64KEY, nullptr, &key, nullptr);
    return key;
}

static void regSetString(const QString &subKey, const QString &valueName, const QString &value)
{
    HKEY key = regCreateKey(subKey);
    if (!key) {
        return;
    }
    const std::wstring name = valueName.toStdWString();
    const std::wstring data = value.toStdWString();
    RegSetValueExW(key, name.empty() ? nullptr : name.c_str(), 0, REG_SZ,
                   reinterpret_cast<const BYTE *>(data.c_str()),
                   static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

static bool regKeyExists(const QString &subKey)
{
    HKEY key = nullptr;
    const std::wstring path = subKey.toStdWString();
    const bool ok = RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &key) == ERROR_SUCCESS;
    if (ok) {
        RegCloseKey(key);
    }
    return ok;
}

static bool regValueExists(const QString &subKey, const QString &valueName)
{
    HKEY key = nullptr;
    const std::wstring path = subKey.toStdWString();
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) {
        return false;
    }
    const std::wstring name = valueName.toStdWString();
    const bool exists = RegQueryValueExW(key, name.c_str(), nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(key);
    return exists;
}

static void regDeleteSubKey(const QString &subKey)
{
    const std::wstring path = subKey.toStdWString();
    RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
    RegDeleteKeyExW(HKEY_CURRENT_USER, path.c_str(), KEY_WOW64_64KEY, 0);
}
#endif

// ---------------------------------------------------------------------------
// A. 格式化与配置
// ---------------------------------------------------------------------------

static void testFormatAndConfig(const QString &tempRoot)
{
    section(QStringLiteral("A. 格式化与配置解析"));

    check(Format::bytes(0) == QStringLiteral("0 B"), QStringLiteral("0 字节格式化"), Format::bytes(0));
    check(Format::bytes(512) == QStringLiteral("512 B") || Format::bytes(512) == QStringLiteral("0.5 KB"),
          QStringLiteral("小字节格式化"), Format::bytes(512));
    check(Format::bytes(1536) == QStringLiteral("1.5 KB"), QStringLiteral("1.5 KB 格式化"), Format::bytes(1536));
    check(Format::bytes(5ULL * 1024 * 1024) == QStringLiteral("5.0 MB"), QStringLiteral("MB 格式化"),
          Format::bytes(5ULL * 1024 * 1024));
    check(Format::bytes(1234567890ULL) == QStringLiteral("1.15 GB"), QStringLiteral("GB 格式化"),
          Format::bytes(1234567890ULL));
    check(Format::count(1234567) == QStringLiteral("1,234,567"), QStringLiteral("千分位计数"), Format::count(1234567));
    check(Format::duration(414 * 3600 + 40 * 60 + 13) == QStringLiteral("17天6小时40分钟13秒"),
          QStringLiteral("时长包含天数"), Format::duration(414 * 3600 + 40 * 60 + 13));
    check(Format::duration(3661) == QStringLiteral("1小时1分钟1秒"), QStringLiteral("时长不含天"),
          Format::duration(3661));

    const QString sandbox = QDir(tempRoot).absoluteFilePath(QStringLiteral("cfg_sandbox"));
    const AppConfig cfg = AppConfig::fromCommandLine(
        {QStringLiteral("app.exe"), QStringLiteral("--sandbox-root"), sandbox,
         QStringLiteral("--open-page"), QStringLiteral("2"), QStringLiteral("--hw-tab"), QStringLiteral("3"),
         QStringLiteral("--auto-expand")});
    check(cfg.sandbox && cfg.env.sandbox, QStringLiteral("--sandbox-root 启用沙盒环境"));
    check(cfg.env.windowsDir == QDir(sandbox).absolutePath() + QStringLiteral("/Windows"),
          QStringLiteral("沙盒 Windows 目录映射正确"), cfg.env.windowsDir);
    check(cfg.historyFile.startsWith(QDir(sandbox).absolutePath()) && cfg.backupRoot.startsWith(QDir(sandbox).absolutePath()),
          QStringLiteral("沙盒历史与备份目录位于沙盒内"), cfg.historyFile);
    check(cfg.initialPage == 2 && cfg.initialHardwareTab == 3 && cfg.autoExpand,
          QStringLiteral("页面与展开参数解析正确"));

    const AppConfig real = AppConfig::fromCommandLine({QStringLiteral("app.exe")});
    check(!real.sandbox && !real.env.sandbox, QStringLiteral("默认启动为真实系统模式"));
    check(real.env.root.compare(SystemMetrics::systemDriveRoot(), Qt::CaseInsensitive) == 0,
          QStringLiteral("真实模式根目录为系统盘"), real.env.root);
}

// ---------------------------------------------------------------------------
// B + C. 沙盒扫描与清理
// ---------------------------------------------------------------------------

struct SandboxFixture {
    QString root;
    CleanEnvironment env;
    // 预期纳入清理的文件：路径 → 大小
    QVector<QPair<QString, quint64>> included;
    // 预期不得纳入清理的文件
    QStringList excluded;
    quint64 totalBytes = 0;
    QString lockedPath;
};

static SandboxFixture buildSandbox(const QString &baseDir)
{
    SandboxFixture fx;
    fx.root = QDir(baseDir).absoluteFilePath(QStringLiteral("C"));
    fx.env = CleanEnvironment::sandboxAt(fx.root);

    auto add = [&fx](const QString &path, quint64 size) {
        makeFile(path, static_cast<qint64>(size));
        fx.included.append({QDir::cleanPath(path), size});
        fx.totalBytes += size;
    };
    auto exclude = [&fx](const QString &path, qint64 size) {
        makeFile(path, size);
        fx.excluded.append(QDir::cleanPath(path));
    };

    const QString win = fx.env.windowsDir;
    const QString local = fx.env.localAppData;

    // 系统临时文件
    add(win + "/Temp/a.tmp", 1048576);
    add(win + "/Temp/b.log", 2048);
    add(win + "/Temp/sub/c.tmp", 524288);
    fx.lockedPath = QDir::cleanPath(win + "/Temp/locked.tmp");
    add(fx.lockedPath, 65536);
    exclude(win + "/Temp/empty.tmp", 0); // 0 字节文件不纳入
    exclude(win + "/SoftwareDistribution/Download/update.cab", 4194304);
    exclude(win + "/ServiceProfiles/NetworkService/AppData/Local/Microsoft/Windows/DeliveryOptimization/Cache/do.bin", 524288);
    exclude(win + "/Prefetch/app.pf", 4096);
    exclude(win + "/Prefetch/ReadyBoot/trace.fx", 8192); // 非 *.pf 不纳入

    add(win + "/ServiceProfiles/LocalService/AppData/Local/Temp/service.tmp", 4096);
    add(win + "/Logs/CBS/CbsPersist_123.cab", 1024);
    add(win + "/Logs/DISM/dism.log.bak", 2048);
    add(local + "/Packages/Vendor.App/TempState/x.tmp", 4096);
    add(local + "/D3DSCache/test.bin", 2048);
    add(local + "/Microsoft/Windows/Explorer/thumbcache_96.db", 1024);
    exclude(local + "/Microsoft/Windows/Explorer/other.db", 1024);
    exclude(local + "/Microsoft/Windows/Explorer/sub/thumbcache_96.db", 1024);
    exclude(local + "/Packages/Vendor.App/LocalState/keep.db", 4096);
    exclude(local + "/Microsoft/Windows/WER/keep.txt", 1024);
    exclude(fx.root + "/Windows.old/Users/Test/Documents/keep.txt", 256);
    // 用户临时文件
    add(local + "/Temp/user.tmp", 3145728);
    add(local + "/Temp/sub/deep.tmp", 4096);
    add(local + "/CrashDumps/app.dmp", 262144);
    exclude(local + "/CrashDumps/readme.txt", 100); // 非 *.dmp 不纳入

    // 系统日志与错误报告
    exclude(win + "/Logs/CBS/cbs.log", 16384);
    exclude(win + "/Logs/CBS/cbs.txt", 1024); // 非 *.log 不纳入
    exclude(win + "/Logs/CBS/locked.log", 4096);
    exclude(win + "/Logs/DISM/dism.log", 8192);
    add(fx.env.programData + "/Microsoft/Windows/WER/ReportArchive/arc.zip", 8192);
    add(fx.env.programData + "/Microsoft/Windows/WER/ReportQueue/que.zip", 4096);
    add(local + "/Microsoft/Windows/WER/ReportArchive/user.zip", 2048);
    add(win + "/Minidump/010126-01.dmp", 131072);
    add(win + "/MEMORY.DMP", 2097152);

    // 浏览器缓存（书签等用户数据不得纳入）
    const QString chrome = local + "/Google/Chrome/User Data";
    add(chrome + "/Default/Cache/f_000001", 1048576);
    add(chrome + "/Default/Code Cache/js/0123456789abcdef_0", 524288);
    add(chrome + "/Profile 1/GPUCache/data_0", 131072);
    exclude(chrome + "/Default/Bookmarks", 4096);
    add(local + "/Microsoft/Edge/User Data/Default/Cache/f_000002", 655360);
    add(local + "/Mozilla/Firefox/Profiles/abcd.default/cache2/entries/"+QString(40,'A'), 262144);
    add(local + "/Mozilla/Firefox/Profiles/abcd.default/startupCache/startupCache.8.little", 32768);

    // 回收站
    exclude(fx.env.recycleBin + "/S-1-5-21-1000/$RABC123.txt", 1572864);

    // 旧系统残留
    exclude(fx.root + "/Windows.old/Windows/System32/old.dll", 3000000);
    exclude(fx.root + "/Windows.old/Windows/System32/drivers/old.sys", 500000);
    exclude(fx.root + "/$WINDOWS.~BT/Sources/setup.bin", 1000000);

    // 规则范围之外的"重要文件"，任何情况下都不应被删除
    exclude(win + "/System32/important.dll", 4096);
    exclude(chrome + "/Default/Preferences", 2048);

    return fx;
}

static CleanScanResult scanSandbox(const SandboxFixture &fx, int *progressCalls = nullptr)
{
    FileScanner scanner(fx.env);
    return scanner.scan([progressCalls](const QString &, const QString &) {
        if (progressCalls) {
            ++(*progressCalls);
        }
    });
}

static const CleanTarget *findTarget(const CleanScanResult &result, const QString &targetId)
{
    for (const CleanCategory &c : result.categories) {
        for (const CleanTarget &t : c.targets) {
            if (t.id == targetId) {
                return &t;
            }
        }
    }
    return nullptr;
}

static bool targetContainsPath(const CleanScanResult &result, const QString &path)
{
    for (const CleanCategory &c : result.categories) {
        for (const CleanTarget &t : c.targets) {
            for (const JunkFile &f : t.files) {
                if (f.path.compare(path, Qt::CaseInsensitive) == 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

static void testSandboxScanAndClean(const QString &tempRoot)
{
    section(QStringLiteral("B. 沙盒垃圾扫描（规则 / 过滤 / 通配目录 / 取消）"));

    SandboxFixture fx = buildSandbox(tempRoot);
    int progressCalls = 0;
    CleanScanResult result = scanSandbox(fx, &progressCalls);

    check(!result.canceled, QStringLiteral("扫描正常完成"));
    check(result.categories.size() == 4, QStringLiteral("扫描到 4 个分类"), QString::number(result.categories.size()));
    check(result.totalTargets == 17, QStringLiteral("扫描到 17 个非空清理目标（文件夹）"), QString::number(result.totalTargets));
    check(result.totalFiles == fx.included.size(), QStringLiteral("文件总数与预期一致"),
          QStringLiteral("实际 %1 / 预期 %2").arg(result.totalFiles).arg(fx.included.size()));
    check(result.totalBytes == fx.totalBytes, QStringLiteral("总清理大小与预期一致"),
          QStringLiteral("%1 字节 / 预期 %2 字节").arg(result.totalBytes).arg(fx.totalBytes));
    check(progressCalls >= result.totalTargets, QStringLiteral("扫描进度回调覆盖所有目标"),
          QStringLiteral("回调 %1 次").arg(progressCalls));

    // 逐文件核对：应纳入的全部出现，不应纳入的全部未出现
    int matched = 0;
    QStringList missingIncluded;
    QStringList wronglyIncluded;
    for (const auto &item : fx.included) {
        if (targetContainsPath(result, item.first)) {
            ++matched;
        } else {
            missingIncluded << item.first;
        }
    }
    for (const QString &path : fx.excluded) {
        if (targetContainsPath(result, path)) {
            wronglyIncluded << path;
        }
    }
    check(missingIncluded.isEmpty(), QStringLiteral("所有应清理文件均被扫描到"),
          missingIncluded.isEmpty() ? QStringLiteral("%1 个文件全部命中").arg(matched)
                                    : QStringLiteral("漏扫：") + missingIncluded.join(QStringLiteral("；")));
    check(wronglyIncluded.isEmpty(), QStringLiteral("0 字节文件、非匹配扩展名与用户数据未被纳入"),
          wronglyIncluded.isEmpty() ? QStringLiteral("empty.tmp / trace.fx / cbs.txt / readme.txt / Bookmarks / Preferences 均未出现")
                                    : QStringLiteral("误纳入：") + wronglyIncluded.join(QStringLiteral("；")));

    const CleanTarget *chrome = findTarget(result, QStringLiteral("t_chrome_cache"));
    check(chrome && chrome->dirs.size() == 3, QStringLiteral("Chrome 多配置规则展开 3 个缓存目录"),
          chrome ? chrome->locationText() : QStringLiteral("未找到目标"));
    check(chrome && chrome->files.size() == 3 && chrome->files[0].size == 1048576 && chrome->files[1].size == 524288,
          QStringLiteral("文件夹内文件按大小降序排列"));
    check(chrome && chrome->locationText().contains(QStringLiteral("等 3 个目录")),
          QStringLiteral("多目录目标的路径摘要正确"), chrome ? chrome->locationText() : QString());

    const CleanTarget *temp = findTarget(result, QStringLiteral("t_windows_temp"));
    check(temp && temp->files.size() == 4, QStringLiteral("Windows 临时文件夹列出 4 个非空文件"),
          temp ? QString::number(temp->files.size()) : QStringLiteral("未找到"));
    check(temp && temp->totalBytes() == 1048576 + 2048 + 524288 + 65536, QStringLiteral("文件夹大小合计正确"));

    // 取消标志：扫描立即中止
    std::atomic_bool cancelFlag{true};
    FileScanner cancelScanner(fx.env);
    const CleanScanResult canceled = cancelScanner.scan({}, &cancelFlag);
    check(canceled.canceled && canceled.categories.isEmpty(), QStringLiteral("取消标志可中止扫描"));

    if (result.isEmpty()) return;
    // 模型勾选统计
    CleanScanResult model = result;
    model.categories[0].targets[0].files[0].checked = false;
    check(model.checkedFileCount() == result.checkedFileCount() - 1
              && model.checkedBytes() == result.checkedBytes() - 1048576
              && model.categories[0].targets[0].noneChecked() == false
              && model.categories[0].targets[0].allChecked() == false,
          QStringLiteral("取消勾选单个文件后统计与半选状态正确"));
    check(model.categories[0].checkedFileCount() < model.categories[0].totalFiles(),
          QStringLiteral("分类级勾选统计反映子项状态"));

    section(QStringLiteral("C. 沙盒清理（勾选子集 / 空目录回收 / 占用跳过 / 越界保护）"));

    CleanEngine engine(fx.env);

    // C1. 勾选子集清理
    QSet<QString> selected;
    const QString fTempA = QDir::cleanPath(fx.env.windowsDir + "/Temp/a.tmp");
    const QString fTempB = QDir::cleanPath(fx.env.windowsDir + "/Temp/b.log");
    const QString fTempSub = QDir::cleanPath(fx.env.windowsDir + "/Temp/sub/c.tmp");
    const QString fChrome = QDir::cleanPath(fx.env.localAppData + "/Google/Chrome/User Data/Default/Cache/f_000001");
    const QString fMemory = QDir::cleanPath(fx.env.windowsDir + "/MEMORY.DMP");
    const QString fRecycle = QDir::cleanPath(fx.env.recycleBin + "/S-1-5-21-1000/$RABC123.txt");
    selected << fTempA << fTempSub << fChrome << fMemory << fRecycle;
    check(!engine.cleanSelected(result,{fMemory}).removedFiles && fileExists(fMemory),
          "即使路径出现在调用参数中也不得删除未选中的转储");
    for (auto &category:result.categories)
        for (auto &target:category.targets)
            for (auto &file:target.files) if (file.path==fMemory) file.checked=true;
    const quint64 expectedFreed = 1048576 + 524288 + 1048576 + 2097152;

    int progressDone = 0;
    const CleanReport r1 = engine.cleanSelected(result, selected, [&progressDone](int, int, const QString &) { ++progressDone; });
    check(r1.removedFiles == 4 && r1.failedFiles == 0 && r1.bytesFreed == expectedFreed,
          QStringLiteral("勾选 4 个文件清理成功，释放大小准确"),
          QStringLiteral("删除 %1，失败 %2，释放 %3 字节").arg(r1.removedFiles).arg(r1.failedFiles).arg(r1.bytesFreed));
    check(progressDone == 4, QStringLiteral("清理进度回调 4 次"), QString::number(progressDone));
    check(!fileExists(fTempA) && !fileExists(fTempSub) && !fileExists(fChrome) && !fileExists(fMemory) && fileExists(fRecycle),
          QStringLiteral("仅删除允许的 4 个文件，保留回收站"));
    check(fileExists(fTempB), QStringLiteral("未勾选的 b.log 保持不变"));
    check(fileExists(fx.env.windowsDir + "/SoftwareDistribution/Download/update.cab"), QStringLiteral("未勾选的更新缓存保持不变"));
    check(!QDir(fx.env.windowsDir + "/Temp/sub").exists(), QStringLiteral("清理后空的子目录 sub 被回收"));
    check(QDir(fx.env.windowsDir + "/Temp").exists(), QStringLiteral("清理目标根目录 Temp 本身不会被删除"));
    check(QDir(fx.env.localAppData + "/Google/Chrome/User Data/Default/Cache").exists(),
          QStringLiteral("Chrome 缓存根目录（空）保留，不做越权删除"));
    check(fileExists(fx.env.localAppData + "/Google/Chrome/User Data/Default/Bookmarks"),
          QStringLiteral("Chrome 书签等用户数据完好"));
    check(r1.removedEmptyDirs >= 1, QStringLiteral("空目录回收计数正确"), QString::number(r1.removedEmptyDirs));

    // C2. 被占用文件跳过 + 只读文件处理 + 范围外文件保护
    CleanScanResult afterClean = scanSandbox(fx);
    check(afterClean.totalBytes == fx.totalBytes - expectedFreed,
          QStringLiteral("清理后重新扫描的总大小正确减少"),
          QStringLiteral("剩余 %1 字节").arg(afterClean.totalBytes));

    QFile lockFile(fx.lockedPath);
    const bool lockedOpened = lockFile.open(QIODevice::ReadOnly); // QFile 不共享删除权限，可模拟"被占用"
    QSet<QString> selected2;
    selected2 << fx.lockedPath << fTempB << QDir::cleanPath(fx.env.windowsDir + "/System32/important.dll");
    // 将 b.log 设为只读，验证清理器会保留只读属性
    QFile::setPermissions(fTempB, QFile::ReadOwner | QFile::ReadUser);
    const CleanReport r2 = engine.cleanSelected(afterClean, selected2);
    check(lockedOpened, QStringLiteral("测试前成功锁定 locked.tmp"));
    check(r2.removedFiles == 0 && r2.failedFiles == 2,
          QStringLiteral("被占用与只读文件均跳过"),
          QStringLiteral("删除 %1，失败 %2").arg(r2.removedFiles).arg(r2.failedFiles));
    check(r2.bytesFreed == 0, QStringLiteral("跳过的文件不计释放大小"), QString::number(r2.bytesFreed));
    check(fileExists(fTempB) && !(QFile::permissions(fTempB) & QFile::WriteOwner), QStringLiteral("只读文件与属性保留"));
    check(fileExists(fx.lockedPath), QStringLiteral("被占用的 locked.tmp 保持原样，未被破坏"));
    check(r2.failures.size() == 2 && r2.failures.first().contains(QStringLiteral("locked.tmp")),
          QStringLiteral("失败明细包含占用文件路径"), r2.failures.join(QStringLiteral(" | ")));
    check(fileExists(fx.env.windowsDir + "/System32/important.dll"),
          QStringLiteral("传入范围外路径不会删除目标目录之外的文件"));
    lockFile.close();
    QFile::setPermissions(fTempB, QFile::ReadOwner | QFile::WriteOwner);

    // 关闭占用后再次清理锁定文件：应成功
    CleanScanResult afterClean2 = scanSandbox(fx);
    QSet<QString> selected3;
    selected3 << fx.lockedPath;
    const CleanReport r3 = engine.cleanSelected(afterClean2, selected3);
    check(r3.removedFiles == 1 && r3.failedFiles == 0 && !fileExists(fx.lockedPath),
          QStringLiteral("解除占用后再次清理成功"));

    // C3. 安全边界判断
    check(CleanEngine::isPathInside(QStringLiteral("C:/Temp/a.tmp"), QStringLiteral("C:/Temp")), QStringLiteral("isPathInside 正向判断"));
    check(!CleanEngine::isPathInside(QStringLiteral("C:/Temp2/a.tmp"), QStringLiteral("C:/Temp")), QStringLiteral("isPathInside 拒绝前缀相同但不同目录"));
    check(!CleanEngine::isPathInside(QStringLiteral("C:/Temp/../Windows/a.dll"), QStringLiteral("C:/Temp")), QStringLiteral("isPathInside 拒绝 ../ 路径穿越"));
    check(!CleanEngine::isPathInside(QStringLiteral("D:/Temp/a.tmp"), QStringLiteral("C:/Temp")), QStringLiteral("isPathInside 拒绝跨盘符"));

    // C4. 清理全部剩余项后，应只剩范围外的重要文件
    CleanScanResult remaining = scanSandbox(fx);
    check(remaining.checkedFileCount() < remaining.totalFiles, QStringLiteral("诊断文件默认未选中"));
    for (auto &cat : remaining.categories)
        for (auto &target : cat.targets)
            for (auto &file : target.files) file.checked = true;
    const QVector<QString> remainingPaths = remaining.checkedPaths();
    const QSet<QString> remainingSet(remainingPaths.begin(), remainingPaths.end());
    const CleanReport r4 = engine.cleanSelected(remaining, remainingSet);
    Q_UNUSED(r4)
    CleanScanResult finalScan = scanSandbox(fx);
    check(finalScan.isEmpty(), QStringLiteral("全部勾选清理后沙盒中不再有可清理文件"),
          QStringLiteral("剩余 %1 个文件").arg(finalScan.totalFiles));
    check(fileExists(fx.env.windowsDir + "/System32/important.dll")
              && fileExists(fx.env.localAppData + "/Google/Chrome/User Data/Default/Bookmarks")
              && fileExists(fx.env.localAppData + "/Google/Chrome/User Data/Default/Preferences"),
          QStringLiteral("规则范围外的用户数据与系统文件全部保留"));
}

// ---------------------------------------------------------------------------
// 应用缓存与清理安全边界
// ---------------------------------------------------------------------------

static void testAppCacheCleanup(const QString &tempRoot)
{
    section("聊天与浏览器缓存真实删除和数据边界");
    const auto env=CleanEnvironment::sandboxAt(tempRoot+"/app-caches");
    const auto l=env.localAppData,r=env.roaming;
    const auto wx=r+"/Tencent/xwechat/radium/web/profiles/";
    const auto web=wx+"webview_0123456789abcdef";
    const auto qq=r+"/QQ";
    const auto browser=l+"/Tencent/QQBrowser/User Data";
    const auto profile=browser+"/Profile 2";
    const QStringList recommended{
        profile+"/Cache/Cache_Data/f_000a01",profile+"/Code Cache/wasm/0123456789abcdef_1",
        profile+"/Code Cache/js/index-dir/the-real-index",profile+"/DawnWebGPUCache/data_1",
        browser+"/ShaderCache/GPUCache/data_0",r+"/360se6/User Data/Default/Cache/index",
        l+"/360ChromeX/Chrome/User Data/Default/GPUCache/data_2",
        l+"/360Chrome/Chrome/User Data/Default/Code Cache/js/abcdef0123456789_0",
        l+"/Microsoft/Edge/User Data/GraphiteDawnCache/data_3",
        l+"/Google/Chrome/User Data/Default/DawnGraphiteCache/data_2",
        l+"/Opera Software/Opera GX Stable/Default/Cache/Cache_Data/f_012345"};
    const QStringList review{
        web+"/Cache/Cache_Data/f_000001",web+"/Code Cache/js/0123456789abcdef_0",
        wx+"multitab/Cache/Cache_Data/data_0",wx+"game_aabbccdd/GPUCache/index",
        wx+"web_shell/Code Cache/wasm/index",qq+"/DawnCache/data_1",qq+"/Cache/Cache_Data/f_00000a",
        r+"/QQNT/GPUCache/data_2",r+"/Tencent/QQ/Default/Code Cache/js/0123456789abcdef_0",
        r+"/Slack/GPUCache/index",r+"/Cursor/Code Cache/webui_js/index",
        r+"/obsidian/Cache/Cache_Data/f_000abc",r+"/Notion/GPUCache/data_0",
        l+"/Packages/MSTeams_8wekyb3d8bbwe/LocalCache/Microsoft/MSTeams/EBWebView/Default/Cache/Cache_Data/f_123abc"};
    const QStringList kept{
        env.home+"/Documents/xwechat_files/wxid_test/db_storage/message/message_0.db",
        env.home+"/Documents/WeChat Files/test/FileStorage/MsgAttach/f_000001",
        env.home+"/Documents/Tencent Files/1234/nt_qq/nt_data/Pic/0123456789abcdef_0",
        r+"/Tencent/xwechat/radium/cache/index",wx+"messages/Cache/Cache_Data/f_000001",
        web+"/Cache/Cache_Data/photo.jpg",web+"/Cache/Cache_Data/voice.amr",web+"/Cache/Cache_Data/file.bin",
        web+"/Cache/Cache_Data/"+QString(32,'a'),web+"/Cache/Cache_Data/Msg/data_0",
        qq+"/Cache/Cache_Data/chat.db",qq+"/Cache/Cache_Data/file.cache",qq+"/Cache/FileRecv/index",
        qq+"/nt_qq/nt_db/nt_msg.db",qq+"/Local Storage/leveldb/data_1",qq+"/IndexedDB/index",
        qq+"/Cache/Cache_Data/data_8",qq+"/Cache/Cache_Data/f_123456.exe",qq+"/Cache/Cache_Data/f_123456.jpg",
        browser+"/Downloads/Cache/f_000001",browser+"/Profile Backup/Cache/data_0",profile+"/Network/Cookies",
        profile+"/Bookmarks",profile+"/History",profile+"/Login Data",profile+"/Extensions/index",
        profile+"/Service Worker/CacheStorage/index",profile+"/Cache/Cache_Data/backup.bin",
        profile+"/Cache/Cache_Data/Downloads/f_123456",profile+"/Cache/Cache_Data/0123456789abcdef",
        l+"/Mozilla/Firefox/Profiles/test.default/cache2/entries/data_0"};
    for (const auto &p:recommended+review+kept) makeFile(p,512);
    const auto recent=web+"/Cache/Cache_Data/f_0000ff";
    QFile active(recent);
    const bool written=active.open(QIODevice::WriteOnly) && active.write("new")==3;
    active.close();
    const auto preserved=[&] {
        for (const auto &path:kept) {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly) || f.readAll()!=QByteArray(512,'x')) return false;
        }
        QFile f(recent);
        return written && f.open(QIODevice::ReadOnly) && f.readAll()=="new";
    };
    FileScanner scanner(env);
    CleanEngine engine(env);
    auto result=scanner.scan();
    const auto initial=result.checkedPaths();
    check(result.totalFiles==recommended.size()+review.size() && preserved()
          && initial.size()==recommended.size()
          && std::all_of(recommended.begin(),recommended.end(),[&](const auto &p){return initial.contains(p);})
          && std::all_of(review.begin(),review.end(),[&](const auto &p){return targetContainsPath(result,p);}),
          "仅命中明确的浏览器和软件缓存，聊天缓存未勾选",QString::number(result.totalFiles));
    const auto first=engine.cleanSelected(result,QSet<QString>(initial.begin(),initial.end()));
    check(first.removedFiles==recommended.size() && !first.failedFiles && first.bytesFreed==512*quint64(recommended.size())
          && preserved() && std::all_of(review.begin(),review.end(),fileExists),
          "推荐清理只移除浏览器缓存",QString::number(first.removedFiles));
    result=scanner.scan();
    QSet<QString> selected;
    // 模拟界面传回越界目录与错误文件名，使用真实快照，确保是规则复检而非时间戳拦截。
    for (auto &c:result.categories) for (auto &t:c.targets) if (t.id=="t_wechat") {
        for (const auto &path:{web+"/Cache/Cache_Data/file.bin",web+"/Cache/Cache_Data/Msg/data_0",recent}) {
            JunkFile fake;
            if (FileSafety::snapshot(QFileInfo(path),0,fake)) {
                t.dirs<<QFileInfo(path).absolutePath();
                t.files<<fake;
                selected<<path;
            }
        }
    }
    const auto refused=engine.cleanSelected(result,selected);
    check(refused.failedFiles==3 && !refused.removedFiles && preserved(),"执行时拒绝伪造路径、通用二进制文件和新写入的缓存");
    result=scanner.scan();
    selected.clear();
    for (auto &c:result.categories) for (auto &t:c.targets) for (auto &f:t.files) {
        f.checked=true;
        selected<<f.path;
    }
    makeFile(review.first(),256,'y');
    const auto second=engine.cleanSelected(result,selected);
    check(second.removedFiles==review.size()-1 && second.failedFiles==1 && QFileInfo(review.first()).size()==256
          && second.bytesFreed==512*quint64(review.size()-1) && preserved(),
          "手动勾选后清理应用缓存，跳过扫描后被改写的文件",QString::number(second.removedFiles));
    result=scanner.scan();
    for (auto &c:result.categories) for (auto &t:c.targets) for (auto &f:t.files) f.checked=true;
    check(result.totalFiles==1 && engine.cleanSelected(result,{review.first()}).removedFiles==1
          && scanner.scan().isEmpty() && preserved(),
          "复扫清理余项，逐字节验证聊天、附件、登录凭据、离线数据和近期文件",QString::number(kept.size()+1));
}

static void testCleanupProfiles(const QString &tempRoot)
{
    section("八类清理与敏感数据保护");
    const auto env=CleanEnvironment::sandboxAt(tempRoot+"/cleanup-profiles");
    const auto l=env.localAppData, r=env.roaming, w=env.windowsDir;
    const QStringList recommended{w+"/Temp/old.tmp",l+"/Temp/stale.log",
        l+"/BraveSoftware/Brave-Browser/User Data/Default/Cache/Cache_Data/f_000012",
        l+"/Vivaldi/User Data/Profile 1/GPUCache/data_0",l+"/Opera Software/Opera Stable/Cache/index"};
    const QStringList review{r+"/Microsoft/Windows/Recent/example.lnk",l+"/Microsoft/Windows/Explorer/iconcache_32.db",
        r+"/Code/Cache/Cache_Data/f_000003",r+"/Tencent/QQ/GPUCache/data_1",
        r+"/Tencent/WeChat/All Users/Cef/Code Cache/js/f_000011",l+"/Steam/htmlcache/Default/Cache/index",
        r+"/Microsoft/Teams/Cache/data_0",r+"/discord/GPUCache/data_1",r+"/Adobe/Common/Media Cache Files/test.pek",
        l+"/npm-cache/_logs/old-debug-0.log",l+"/pip/Cache/http-v2/0/abc.body",l+"/NuGet/v3-cache/x/test.dat",
        env.home+"/.gradle/daemon/8.7/daemon-123.out.log",env.home+"/.m2/repository/group/artifact.jar.lastUpdated",
        w+"/Minidump/test.dmp",w+"/Logs/CBS/CbsPersist_123.bak"};
    const QStringList protectedFiles{w+"/Temp/notes.txt",l+"/Temp/user.docx",w+"/Temp/app.dll",w+"/Temp/setup.msi",
        w+"/WinSxS/control.tmp",w+"/Installer/keep.msp",env.root+"Windows.old/Users/file.tmp",
        env.root+"hiberfil.sys",env.recycleBin+"/user/$Rfile",r+"/Microsoft/Windows/Recent/Original.docx",
        r+"/Microsoft/Windows/Recent/sub/other.lnk",r+"/Code/User/settings.json",r+"/Code/Cache/notes.txt",
        r+"/Tencent/QQ/Cache/chat.db",r+"/Tencent/WeChat/Msg/keep.db",l+"/Steam/htmlcache/Default/Cookies",
        l+"/pip/Cache/wheels/pinned.whl",env.home+"/.m2/repository/group/artifact.jar",
        env.home+"/.gradle/gradle.properties",l+"/BraveSoftware/Brave-Browser/User Data/Default/History"};
    for (const auto &p:recommended+review+protectedFiles) makeFile(p,128);
    // QFileInfo::exists 对 Windows 快捷方式检查的是目标，窗口快捷方式文件本身要单独验证。
    const auto intact=[](const QStringList &paths) {
        QStringList changed;
        for (const auto &path:paths) {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly) || file.readAll()!=QByteArray(128,'x')) changed<<path;
        }
        return changed.join("; ");
    };
    check(intact(recommended+review+protectedFiles).isEmpty(),"全部测试样本写入成功",intact(recommended+review+protectedFiles));
    auto result=FileScanner(env).scan();
    check(CleanRules::categories().size()==8 && result.categories.size()==7,"七类文件结果与独立系统空间管理");
    const auto initial=result.checkedPaths();
    check(initial.size()==recommended.size() && std::all_of(recommended.begin(),recommended.end(),
        [&](const auto &p){return initial.contains(p);}),"默认仅勾选推荐目标");
    check(result.totalFiles==recommended.size()+review.size() &&
        std::all_of(review.begin(),review.end(),[&](const auto &p){return targetContainsPath(result,p);}),
        "隐私、软件、开发和深度规则命中测试样本",QString::number(result.totalFiles));
    CleanEngine engine(env);
    const auto first=engine.cleanSelected(result,QSet<QString>(initial.begin(),initial.end()));
    check(first.removedFiles==recommended.size() && first.bytesFreed==quint64(recommended.size()*128)
          && intact(review+protectedFiles).isEmpty(),"真实删除推荐样本，保留全部敏感项",intact(review+protectedFiles));
    result=FileScanner(env).scan();
    for(auto &c:result.categories) for(auto &t:c.targets) for(auto &f:t.files) f.checked=true;
    const auto selected=result.checkedPaths();
    const auto second=engine.cleanSelected(result,QSet<QString>(selected.begin(),selected.end()));
    check(second.removedFiles==review.size() && !second.failedFiles && FileScanner(env).scan().isEmpty(),
          "明确选择后真实删除诊断、快捷方式与应用缓存样本",QString::number(second.removedFiles));
    check(intact(protectedFiles).isEmpty(),
          "保留系统组件、补丁、用户文档、聊天、浏览记录和开发依赖",intact(protectedFiles));
    AppConfig config;
    config.env=env;
    check(StorageActions::execute(StorageActions::Action::Components,config).contains("沙盒")
          && StorageActions::execute(StorageActions::Action::RunHistory,config).contains("沙盒"),
          "沙盒阻断系统组件维护和真实历史操作");
    using A=StorageActions::Action;
    const auto sample=QStringLiteral("Windows Explorer Reported Size of Component Store : 16.00 GB\n"
        "Actual Size of Component Store : 8,25 GB\nBackups and Disabled Features : 500 MB\n"
        "Cache and Temporary Data : 12 MB\nNumber of Reclaimable Packages : 3");
    auto report=StorageSpace::parseComponents(sample);
    check(report.used==8448LL*1024*1024 && report.estimate==512LL*1024*1024 && report.upperBound
        && report.available,"只认 DISM 实际组件大小，非共享部分标注为上限");
    const auto zero=StorageSpace::parseComponents(sample.chopped(1)+"0");
    // Windows 11 ARM 虚拟机中 DISM 返回成功，独立复查仍为 12.95 GB 和 2 个候选包。
    const auto observed=StorageSpace::parseComponents(
        "Actual Size of Component Store : 12.95 GB\nBackups and Disabled Features : 3.74 GB\n"
        "Cache and Temporary Data : 0 bytes\nNumber of Reclaimable Packages : 2");
    const auto unchanged=StorageSpace::compareComponents(observed,observed);
    check(!unchanged.ok && unchanged.noMeasuredChange && unchanged.after.used==observed.used && unchanged.after.count==2 &&
          !unchanged.after.available && unchanged.after.estimate<0 && unchanged.message.contains("未测到"),
          "DISM 成功但无可测变化时不报释放、不沿用旧上限");
    auto reduced=observed;
    reduced.used-=1024*1024;
    check(StorageSpace::compareComponents(observed,reduced).ok &&
          !StorageSpace::compareComponents(observed,{}).ok,"组件占用下降与无法复测分开处理");
    check(!zero.available && zero.estimate==0 && !StorageSpace::parseComponents("unavailable").available,
        "无可回收包或分析失败时不开放操作");
    bool blocked=true;
    for (auto a:{A::Components,A::Recycle,A::Protection,A::Disk,A::Delivery,A::Storage,A::SleepOn,A::SleepOff,A::RunHistory,A::SearchHistory})
        blocked &= !StorageSpace::inspect(a,config).available && !StorageSpace::perform(a,config,report).ok;
    check(blocked,"沙盒拒绝全部维护操作和真实读数");
#ifdef Q_OS_WIN
    // 真正的快捷方式指向沙盒内的文档。修改 .lnk 自身的时间，不能修改目标。
    const auto original=r+"/Microsoft/Windows/Recent/Original.docx";
    const auto shortcut=r+"/Microsoft/Windows/Recent/actual.lnk";
    const bool linked=QFile::link(original,shortcut);
    QFile link(shortcut);
    const bool aged=linked && link.open(QIODevice::ReadWrite)
        && link.setFileTime(QDateTime::currentDateTimeUtc().addDays(-3),QFileDevice::FileModificationTime);
    link.close();
    auto links=FileScanner(env).scan();
    for (auto &category:links.categories) for (auto &target:category.targets)
        for (auto &file:target.files) file.checked=true;
    check(aged && links.totalFiles==1 && CleanEngine(env).cleanSelected(links,{shortcut}).removedFiles==1
        && GetFileAttributesW(reinterpret_cast<LPCWSTR>(shortcut.utf16()))==INVALID_FILE_ATTRIBUTES
        && intact({original}).isEmpty(),"实际删除 Windows 快捷方式，逐字节保留目标文档");
#endif
}

#if defined(Q_OS_WIN) && defined(CLOUDCLEAN_TESTS)
static void testPrivateHistory(const QString &tempRoot)
{
    const auto root=QStringLiteral("Software\\CloudCleanHistoryTest_%1").arg(QCoreApplication::applicationPid());
    if (regKeyExists(root)) { check(false,"历史测试键冲突"); return; }
    AppConfig config;
    config.env.sandbox=false;
    config.backupRoot=tempRoot+"/history-backups";
    const auto run=root+"\\RunMRU",search=root+"\\WordWheelQuery";
    regSetString(run,"a","test command");
    regSetString(run,"MRUList","a");
    regSetString(run,"keep","unchanged");
    regSetString(search,"keep","unchanged");
    HKEY key=regCreateKey(search);
    if (key) {
        const BYTE bytes[]={1,0,2,0,0,0};
        RegSetValueExW(key,L"0",0,REG_BINARY,bytes,sizeof(bytes));
        RegSetValueExW(key,L"MRUListEx",0,REG_BINARY,bytes,sizeof(bytes));
        RegCloseKey(key);
    }
    QList<RegistryEntry> entries;
    for (const auto &path:{run,search}) {
        const QStringList names=path==run ? QStringList{"a","MRUList"} : QStringList{"0","MRUListEx"};
        for (const auto &name:names) {
            RegistryEntry e;
            e.subKey=path; e.valueName=name;
            e.snapshot=RegistryCleaner::capture(e);
            entries.append(e);
        }
    }
    using A=StorageActions::Action;
    const auto first=StorageSpace::inspect(A::RunHistory,config);
    check(first.count==2 && first.used>0 && first.estimate==0,"隐私记录按有效载荷计量，不承诺注册表文件缩小");
    regSetString(run,"a","other command");
    check(!StorageSpace::perform(A::RunHistory,config,first).ok && regValueExists(run,"a"),"拒绝清理确认后已变化的历史记录");
    regSetString(run,"a","test command");
    check(StorageSpace::perform(A::RunHistory,config,first).ok,"操作后重新测量历史记录");
    check(!regValueExists(run,"a") && !regValueExists(run,"MRUList") && regValueExists(run,"keep")
        && regValueExists(search,"0"),"运行记录清理保留无关值和搜索记录");
    StorageActions::execute(StorageActions::Action::SearchHistory,config);
    check(!regValueExists(search,"0") && !regValueExists(search,"MRUListEx") && regValueExists(search,"keep"),
        "搜索记录清理仅移除预期二进制值");
    int restored=0;
    for (const auto &dir:QDir(config.backupRoot).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot)) {
        for (const auto &file:QDir(dir.absoluteFilePath()).entryInfoList({"*.reg"},QDir::Files)) {
            QFile backup(file.absoluteFilePath());
            if (!backup.open(QIODevice::ReadOnly)) continue;
            const auto bytes=backup.readAll();
            // 只允许原样导入本次测试键的四份已知快照。
            if (std::any_of(entries.begin(),entries.end(),[&](const auto &e){return !bytes.isEmpty() && e.snapshot==bytes;})
                && QProcess::execute(qEnvironmentVariable("SystemRoot")+"/System32/reg.exe",
                    {"import",QDir::toNativeSeparators(file.absoluteFilePath()),"/reg:64"})==0) ++restored;
        }
    }
    check(restored==4 && std::all_of(entries.begin(),entries.end(),[](const auto &e){
        return !e.snapshot.isEmpty() && RegistryCleaner::capture(e)==e.snapshot;
    }),"Windows 实际导入并逐字节还原运行和搜索记录");
    regDeleteSubKey(root);
}
#endif

static void testWindowsTools(const QString &tempRoot)
{
    section(QStringLiteral("新增 Windows 工具与清理边界"));
    const auto env = CleanEnvironment::sandboxAt(tempRoot + "/extra");
    const auto dir = env.localAppData + "/Temp";
    const auto old = dir + "/Low/old.tmp";
    const auto recent = dir + "/recent.tmp";
    makeFile(old, 1024);
    QDir().mkpath(dir + "/emptySibling");
    QFile current(recent);
    if (!current.open(QIODevice::WriteOnly)) { check(false, "Temp fixture"); return; }
    current.write("new");
    current.close();
    FileScanner scanner(env);
    auto result = scanner.scan();
    check(result.totalFiles == 1 && !targetContainsPath(result, recent), QStringLiteral("最近 24 小时文件不进入清单"));
    if (!result.isEmpty()) {
        auto filtered = result;
        filtered.categories[0].targets[0].files[0].matches = false;
        check(filtered.checkedPaths().isEmpty() && !filtered.checkedBytes() && !filtered.checkedFileCount(),
              QStringLiteral("过滤隐藏文件不参与勾选清单与统计"));
    }
    CleanEngine cleaner(env);
    makeFile(old, 2048);
    check(cleaner.cleanSelected(result, {old}).removedFiles == 0 && fileExists(old),
          QStringLiteral("扫描后变化的文件不得删除"));
    const auto keep = env.root + "Documents/keep.txt";
    makeFile(keep, 123);
    JunkFile fake;
    FileSafety::snapshot(QFileInfo(keep), 0, fake);
    if (!result.isEmpty()) {
        auto &target = result.categories[0].targets[0];
        target.dirs << QFileInfo(keep).absolutePath();
        target.files.append(fake);
        check(!cleaner.cleanSelected(result, {keep}).removedFiles && fileExists(keep),
              QStringLiteral("伪造清理目录无法绕开规则"));
    }
    check(cleaner.cleanSelected(scanner.scan(), {old}).removedFiles == 1
          && QDir(dir + "/Low").exists() && QDir(dir + "/emptySibling").exists(),
          QStringLiteral("保留 Low 和未选中文件所在范围之外的空目录"));
    makeFile(dir + "/a.bin", 300);
    makeFile(dir + "/b.bin", 300);
    makeFile(dir + "/nested/max.bin", 500);
    std::atomic_bool stop{false};
    const auto list = LargeFiles::scan(env.root, 123, 2, stop);
    check(list.matched == 4 && list.largest.size() == 2 && list.largest.first().bytes == 500
          && list.largest.last().path.endsWith("a.bin"), QStringLiteral("大文件最小阈值、前 N 项和同大小排序"));
    check(!list.folders.isEmpty() && list.folders.first().files == list.visited
          && list.folders.first().bytes == 1226, QStringLiteral("磁盘树包含阈值以下文件，父目录汇总准确"));
    stop = true;
    check(LargeFiles::scan(env.root, 0, 10, stop).canceled, QStringLiteral("大文件可取消"));
    const auto msi = Uninstaller::parse("MsiExec.exe /I{12345678-1234-1234-1234-123456789abc} /quiet");
    check(msi.valid() && msi.arguments == "/x {12345678-1234-1234-1234-123456789abc} /norestart",
          QStringLiteral("MSI 维护命令转换为交互卸载，忽略额外开关"));
    const auto exe = Uninstaller::parse(R"("C:\Program Files\App\unins.exe" /remove)");
    check(exe.valid() && exe.arguments == "/remove", QStringLiteral("正确分离带空格的卸载路径和参数"));
    check(!Uninstaller::parse("cmd.exe /c foo").valid()
          && !Uninstaller::parse("C:/Windows/System32/cmd.exe /c foo").valid()
          && !Uninstaller::parse("C:/Program Files/App/app.exe").valid()
          && !Uninstaller::parse("msiexec.exe /Ibroken").valid(), QStringLiteral("拒绝歧义、解释器与错误产品代码"));
    Uninstaller::Session session(true);
    check(Uninstaller::inventory(true).isEmpty() && !session.start({}), QStringLiteral("沙盒卸载保护"));
}

static void testRemoval(const QString &tempRoot)
{
    section(QStringLiteral("模拟软件卸载、静默命令和残留复核"));
    InstalledApp msi;
    msi.command = "msiexec /i{12345678-1234-1234-1234-123456789abc} /foo";
    check(Uninstaller::commandFor(msi,true).arguments == "/x {12345678-1234-1234-1234-123456789abc} /norestart /qn",
          QStringLiteral("静默 MSI 不保留任意附加参数"));
    InstalledApp model;
    model.name = "ExampleSuite";
    model.command = "C:/ExampleSuite/uninstall.exe";
    check(!Uninstaller::commandFor(model,true).valid(),QStringLiteral("没有发布者静默命令时不猜测开关"));
    check(!AppResidue::dedicated(tempRoot + "/Example",{tempRoot},model,{}),
          QStringLiteral("拒绝仅有产品名前缀相同的目录"));
    InstalledApp sibling;
    sibling.location = tempRoot + "/ExampleSuite/Shared";
    check(!AppResidue::dedicated(tempRoot,{tempRoot},model,{})
          && !AppResidue::dedicated(tempRoot + "/ExampleSuite",{tempRoot},model,{sibling})
          && AppResidue::dedicated(tempRoot + "/ExampleSuite",{tempRoot},model,{}),
          QStringLiteral("拒绝共享目录与根目录，接受独占应用目录"));
    // 只注册本次新建的唯一测试键。模拟程序是当前测试 EXE 的专用无副作用入口。
    QTemporaryDir data(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/CloudCleanFixtureXXXXXX");
    if (!data.isValid()) { check(false, "temporary app folder"); return; }
    const auto name = QFileInfo(data.path()).fileName();
    const auto path = QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\") + name;
    HKEY key = nullptr;
    DWORD disposition = 0;
    const LONG rc = RegCreateKeyExW(HKEY_CURRENT_USER,reinterpret_cast<LPCWSTR>(path.utf16()),0,nullptr,0,
                                     KEY_WRITE | KEY_WOW64_64KEY,nullptr,&key,&disposition);
    if (key) RegCloseKey(key);
    if (rc != ERROR_SUCCESS || disposition != REG_CREATED_NEW_KEY) {
        check(false, "unique test registration"); return;
    }
    const auto exe = "\"" + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + "\"";
    regSetString(path,"DisplayName",name);
    regSetString(path,"DisplayIcon",exe + ",-7");
    regSetString(path,"InstallDate","20240229");
    regSetString(path,"UninstallString",exe + " --mock-normal");
    regSetString(path,"QuietUninstallString",exe + " --mock-quiet");
    regSetString(path,"InstallLocation",data.path());
    const auto file = data.path() + "/preview.bin";
    makeFile(file, 100);
    makeFile(data.path() + "/empty.tmp", 0);
    InstalledApp item;
    for (const auto &app : Uninstaller::inventory(false))
        if (app.user && app.key == name && app.name == name && app.command == exe + " --mock-normal"
            && app.quietCommand == exe + " --mock-quiet") item = app;
    check(!item.key.isEmpty(),QStringLiteral("枚举独立模拟卸载记录"));
    check(item.installDate=="20240229",QStringLiteral("读取登记的安装日期"));
    check(item.displayIcon == exe + ",-7",QStringLiteral("保留带引号的图标路径和资源编号"));
    if (!item.key.isEmpty()) {
        Uninstaller::Session session(false);
        quint32 code = 99;
        bool started = session.start(item,true);
        for (int i = 0; started && i < 200 && !session.finished(code); ++i) QThread::msleep(25);
        check(started && code == 0,QStringLiteral("启动模拟静默卸载器并核对退出码"));
        check(AppResidue::inspect(item,false).blocked,QStringLiteral("原安装记录未消失时阻止卸载后残留清理"));
        regSetString(path,"SystemComponent","1");
        check(AppResidue::inspect(item,false).blocked && AppResidue::inspect(item,true).blocked,
              QStringLiteral("变为隐藏组件时拒绝强制卸载和残留清理"));
        regSetString(path,"SystemComponent","0");
        auto plan = AppResidue::inspect(item,true);
        check(!plan.blocked && plan.folders.size() == 1 && plan.registry.entries.size() == 1,
              QStringLiteral("强制模式仅列出模拟程序专用目录及卸载键"));
        if (!plan.blocked && plan.registry.entries.size() == 1 && plan.folders.size() == 1
            && plan.registry.entries.first().subKey.compare(path,Qt::CaseInsensitive) == 0
            && plan.folders.first().path == data.path()) {
            auto removed = AppResidue::remove(plan,{}, {plan.registry.entries.first().id},tempRoot + "/remove-backup");
            check(removed.registry.removed == 1 && removed.registry.backupFiles.size() == 1
                  && !regKeyExists(path) && fileExists(file),QStringLiteral("强制移除模拟卸载键，已备份且未碰未选目录"));
            auto left = AppResidue::inspect(item,false);
            makeFile(data.path() + "/created-later.bin",10);
            auto cleanup = AppResidue::remove(left,{data.path()},{},tempRoot + "/remove-backup");
            check(!cleanup.blocked && cleanup.files.removedFiles == 2 && !fileExists(file)
                  && fileExists(data.path() + "/created-later.bin"),
                  QStringLiteral("清理卸载后残留和空文件，保留预览后新建的文件"));
        }
    }
    if (regKeyExists(path)) regDeleteSubKey(path);
    check(!regKeyExists(path),QStringLiteral("模拟软件测试键已回收"));
}

static void testRegistry(const QString &tempRoot)
{
    section(QStringLiteral("D. 注册表无效项扫描（模拟 HKCU\\Software\\CloudCleanSelfTest）"));

    const QString root = QStringLiteral("Software\\CloudCleanSelfTest_") + QFileInfo(tempRoot).fileName();

    // 命令行路径提取单测
    check(RegistryScanner::extractExecutablePath(QStringLiteral("\"C:\\Program Files\\App\\unins000.exe\" /SILENT"))
              == QStringLiteral("C:/Program Files/App/unins000.exe"),
          QStringLiteral("提取带引号且含空格的路径"));
    check(RegistryScanner::extractExecutablePath(QStringLiteral("C:\\Program Files\\App\\app.exe --minimized"))
              == QStringLiteral("C:/Program Files/App/app.exe"),
          QStringLiteral("提取未加引号且含空格的路径"));
    check(RegistryScanner::extractExecutablePath(QStringLiteral("C:\\Program Files\\App\\app.exe,0"))
              == QStringLiteral("C:/Program Files/App/app.exe"),
          QStringLiteral("提取 DisplayIcon 中带 ,0 的路径"));
    check(RegistryScanner::extractExecutablePath(QStringLiteral("%WINDIR%\\System32\\notepad.exe"))
              .compare(QStringLiteral("C:/Windows/System32/notepad.exe"), Qt::CaseInsensitive) == 0
              || RegistryScanner::extractExecutablePath(QStringLiteral("%WINDIR%\\System32\\notepad.exe"))
                     .endsWith(QStringLiteral("/Windows/System32/notepad.exe"), Qt::CaseInsensitive),
          QStringLiteral("提取并展开环境变量路径"), RegistryScanner::extractExecutablePath(QStringLiteral("%WINDIR%\\System32\\notepad.exe")));
    check(RegistryScanner::extractExecutablePath(QStringLiteral("notepad.exe")).compare(QStringLiteral("notepad.exe")) == 0,
          QStringLiteral("相对命令保持原样（后续不判定）"));

#ifdef Q_OS_WIN


    // --- 准备测试数据 ---
    // 1. 无效卸载项：卸载程序、安装目录、图标全部不存在
    regSetString(root + "\\Uninstall\\FakeAppA", QStringLiteral("DisplayName"), QStringLiteral("Fake App A"));
    regSetString(root + "\\Uninstall\\FakeAppA", QStringLiteral("UninstallString"), QStringLiteral("\"C:\\NoSuchDir\\fakea.exe\" /uninstall"));
    // 2. 有效卸载项：卸载程序存在
    regSetString(root + "\\Uninstall\\ValidApp", QStringLiteral("DisplayName"), QStringLiteral("Valid App"));
    regSetString(root + "\\Uninstall\\ValidApp", QStringLiteral("UninstallString"), QStringLiteral("\"C:\\Windows\\System32\\notepad.exe\""));
    // 3. MSI 卸载项：交给系统维护，不判定
    regSetString(root + "\\Uninstall\\MsiApp", QStringLiteral("DisplayName"), QStringLiteral("MSI App"));
    regSetString(root + "\\Uninstall\\MsiApp", QStringLiteral("UninstallString"), QStringLiteral("MsiExec.exe /I{12345678-1234-1234-1234-123456789012}"));
    // 4. 有有效安装目录的卸载项：保守跳过
    regSetString(root + "\\Uninstall\\WithInstallLoc", QStringLiteral("DisplayName"), QStringLiteral("InstallLoc App"));
    regSetString(root + "\\Uninstall\\WithInstallLoc", QStringLiteral("UninstallString"), QStringLiteral("C:\\NoSuchDir\\unins.exe"));
    regSetString(root + "\\Uninstall\\WithInstallLoc", QStringLiteral("InstallLocation"), QStringLiteral("C:\\Windows"));

    // 5. 失效启动项 + 6. 有效启动项 + 7. 相对命令启动项（不判定）
    regSetString(root + "\\Run", QStringLiteral("StaleStartup"), QStringLiteral("\"C:\\NoSuchDir\\stale.exe\" --minimized"));
    regSetString(root + "\\Run", QStringLiteral("GoodStartup"), QStringLiteral("%WINDIR%\\System32\\notepad.exe"));
    regSetString(root + "\\Run", QStringLiteral("RelativeStartup"), QStringLiteral("notepad.exe"));

    // 8. SharedDLLs：丢失的 DLL + 存在的 DLL
    regSetString(root + "\\SharedDLLs", QStringLiteral("C:\\NoSuchDir\\missing.dll"), QStringLiteral("1"));
    regSetString(root + "\\SharedDLLs", QStringLiteral("C:\\Windows\\System32\\kernel32.dll"), QStringLiteral("1"));

    // 9. App Paths：失效项 + 有效项
    regSetString(root + "\\AppPaths\\Fake.exe", QString(), QStringLiteral("C:\\NoSuchDir\\fake.exe"));
    regSetString(root + "\\AppPaths\\Good.exe", QString(), QStringLiteral("C:\\Windows\\System32\\notepad.exe"));

    // 10. MuiCache：失效程序 + 有效程序
    regSetString(root + "\\MuiCache", QStringLiteral("C:\\NoSuchDir\\ghost.exe.FriendlyAppName"), QStringLiteral("Ghost App"));
    regSetString(root + "\\MuiCache", QStringLiteral("C:\\NoSuchDir\\ghost.exe.ApplicationCompany"), QStringLiteral("Ghost Corp"));
    regSetString(root + "\\MuiCache", QStringLiteral("C:\\Windows\\System32\\notepad.exe.FriendlyAppName"), QStringLiteral("Notepad"));

    regSetString(root + "\\AppPaths\\Quoted.exe", QString(), "\"C:\\Windows\\System32\\notepad.exe\"");
    regSetString(root + "\\Run", "Network", "\\\\offline\\share\\foo.exe");
    regSetString(root + "\\Run", "UnknownVariable", "C:\\%CLOUDCLEAN_UNKNOWN%\\foo.exe");
    regSetString(root + "\\Uninstall\\Mixed", "DisplayName", "Mixed");
    regSetString(root + "\\Uninstall\\Mixed", "UninstallString", "C:\\NoSuchDir\\none.exe");
    regSetString(root + "\\Uninstall\\Mixed", "QuietUninstallString", "relative.exe /q");
    regSetString(root + "\\Uninstall\\FakeAppA\\Nested", "Unicode", "中文 \"quoted\" \\ text");
    HKEY typed = regCreateKey(root + "\\Uninstall\\FakeAppA\\Nested");
    if (typed) {
        const BYTE binary[] = {0, 3, 0, 255};
        const wchar_t multi[] = L"One\0Two\0";
        const wchar_t expand[] = L"%WINDIR%\\Test";
        const DWORD number = 0x12345678;
        const quint64 big = 0x123456789ULL;
        RegSetValueExW(typed,L"Binary",0,REG_BINARY,binary,sizeof(binary));
        RegSetValueExW(typed,L"Multi",0,REG_MULTI_SZ,(const BYTE*)multi,sizeof(multi));
        RegSetValueExW(typed,L"Expand",0,REG_EXPAND_SZ,(const BYTE*)expand,sizeof(expand));
        RegSetValueExW(typed,L"Number",0,REG_DWORD,(const BYTE*)&number,sizeof(number));
        RegSetValueExW(typed,L"Big",0,REG_QWORD,(const BYTE*)&big,sizeof(big));
        RegCloseKey(typed);
    }
    const RegistryScope scope = RegistryScope::test(root);
    const RegistryScanResult result = RegistryScanner::scan(scope);

    int uninstallCount = 0, startupCount = 0, sharedCount = 0, appPathCount = 0, muiCount = 0;
    QStringList names;
    for (const RegistryEntry &e : result.entries) {
        names << e.name;
        if (e.categoryId == QStringLiteral("uninstall")) ++uninstallCount;
        if (e.categoryId == QStringLiteral("startup")) ++startupCount;
        if (e.categoryId == QStringLiteral("shared_dll")) ++sharedCount;
        if (e.categoryId == QStringLiteral("app_paths")) ++appPathCount;
        if (e.categoryId == QStringLiteral("mui_cache")) ++muiCount;
    }
    check(result.entries.size() == 6, QStringLiteral("共检出 6 条无效注册表项"),
          QStringLiteral("%1 条：%2").arg(result.entries.size()).arg(names.join(QStringLiteral("、"))));
    check(uninstallCount == 1 && startupCount == 1 && sharedCount == 1 && appPathCount == 1 && muiCount == 2,
          QStringLiteral("五类规则包含两种 MuiCache 后缀"),
          QStringLiteral("卸载 %1 / 启动 %2 / DLL %3 / 路径 %4 / 缓存 %5")
              .arg(uninstallCount).arg(startupCount).arg(sharedCount).arg(appPathCount).arg(muiCount));
    check(names.contains(QStringLiteral("Fake App A")) && names.contains(QStringLiteral("StaleStartup"))
              && names.contains(QStringLiteral("missing.dll")) && names.contains(QStringLiteral("Fake.exe"))
              && names.contains(QStringLiteral("Ghost App")),
          QStringLiteral("命中项名称正确"));
    check(!names.contains(QStringLiteral("Valid App")) && !names.contains(QStringLiteral("MSI App"))
              && !names.contains(QStringLiteral("InstallLoc App")) && !names.contains(QStringLiteral("GoodStartup"))
              && !names.contains(QStringLiteral("RelativeStartup")) && !names.contains(QStringLiteral("Good.exe"))
              && !names.contains(QStringLiteral("Notepad")),
          QStringLiteral("有效项 / MSI / 相对命令 / 安装目录有效项均未被误判"));
    check(RegistryScanner::categoryName(QStringLiteral("uninstall")) == QStringLiteral("无效的卸载项"),
          QStringLiteral("分类名称映射正确"));
    check(result.checkedCount() == 2 && result.checkedIds().size() == 2, QStringLiteral("仅默认勾选失效的 MuiCache"));

    bool wholeKeyFlagsOk = true;
    for (const RegistryEntry &e : result.entries) {
        if (e.categoryId == QStringLiteral("uninstall") || e.categoryId == QStringLiteral("app_paths")) {
            wholeKeyFlagsOk = wholeKeyFlagsOk && e.deleteWholeKey;
        } else {
            wholeKeyFlagsOk = wholeKeyFlagsOk && !e.deleteWholeKey;
        }
    }
    check(wholeKeyFlagsOk, QStringLiteral("卸载项 / App Paths 为整键删除，启动项 / DLL / MuiCache 为值删除"));

    section(QStringLiteral("E. 注册表清理（自动备份 + 精确删除 + 有效项保留）"));

    const QString backupRoot = QDir(tempRoot).absoluteFilePath(QStringLiteral("reg_backups"));
    // 只勾选 4 条，留下 MuiCache 项验证"部分勾选"
    QSet<QString> selectedIds;
    for (const RegistryEntry &e : result.entries) {
        if (e.categoryId != QStringLiteral("mui_cache")) {
            selectedIds.insert(e.id);
        }
    }
    const RegistryCleanReport report1 = RegistryCleaner::clean(result, selectedIds, backupRoot);
    check(report1.removed == 4 && report1.failed == 0, QStringLiteral("第一次清理删除 4 条无效项"),
          QStringLiteral("删除 %1，失败 %2").arg(report1.removed).arg(report1.failed));
    check(QDir(report1.backupDir).exists() && report1.backupFiles.size() == 4,
          QStringLiteral("删除前生成 4 个 .reg 备份文件"), report1.backupDir);
    check(fileExists(report1.backupDir + "/index.txt"), QStringLiteral("生成备份索引 index.txt"));
    bool backupsNonEmpty = true;
    for (const QString &file : report1.backupFiles) {
        backupsNonEmpty = backupsNonEmpty && QFileInfo(file).size() > 0;
    }
    check(backupsNonEmpty, QStringLiteral("所有 .reg 备份文件非空"));

    // 检查备份内容包含被删项的文本（reg export 为 UTF-16LE）
    bool backupHasFakeApp = false;
    // 长键路径会导致备份文件名被截断，应按备份内容校验。
    for (const QString &file : report1.backupFiles) {
        QFile backup(file);
        if (!backup.open(QIODevice::ReadOnly)) continue;
        const QByteArray raw = backup.readAll();
        const auto contents = QString::fromUtf16(reinterpret_cast<const char16_t *>(raw.constData()), raw.size() / 2);
        if (contents.contains("FakeAppA") && contents.contains("Fake App A"))
            backupHasFakeApp = true;
    }
    check(backupHasFakeApp, QStringLiteral("备份内容包含被删除的卸载项（可导入恢复）"));

    // 已勾选项确实被删除
    check(!regKeyExists(root + "\\Uninstall\\FakeAppA"), QStringLiteral("无效卸载项 FakeAppA 整键已删除"));
    check(!regValueExists(root + "\\Run", QStringLiteral("StaleStartup")), QStringLiteral("失效启动项 StaleStartup 值已删除"));
    check(!regValueExists(root + "\\SharedDLLs", QStringLiteral("C:\\NoSuchDir\\missing.dll")),
          QStringLiteral("丢失 DLL 的 SharedDLLs 值已删除"));
    check(!regKeyExists(root + "\\AppPaths\\Fake.exe"), QStringLiteral("失效 App Paths 项 Fake.exe 整键已删除"));

    // 未勾选项与有效项保持原样
    check(regValueExists(root + "\\MuiCache", QStringLiteral("C:\\NoSuchDir\\ghost.exe.FriendlyAppName")),
          QStringLiteral("未勾选的 MuiCache 项保持不变"));
    check(regKeyExists(root + "\\Uninstall\\ValidApp") && regKeyExists(root + "\\Uninstall\\MsiApp")
              && regKeyExists(root + "\\Uninstall\\WithInstallLoc")
              && regValueExists(root + "\\Run", QStringLiteral("GoodStartup"))
              && regValueExists(root + "\\Run", QStringLiteral("RelativeStartup"))
              && regValueExists(root + "\\SharedDLLs", QStringLiteral("C:\\Windows\\System32\\kernel32.dll"))
              && regKeyExists(root + "\\AppPaths\\Good.exe")
              && regValueExists(root + "\\MuiCache", QStringLiteral("C:\\Windows\\System32\\notepad.exe.FriendlyAppName")),
          QStringLiteral("有效项与未判定项全部保留"));

    // 再次扫描：只剩 MuiCache 一条，然后清理它
    const RegistryScanResult scan2 = RegistryScanner::scan(scope);
    check(scan2.entries.size() == 2 && scan2.entries.first().categoryId == QStringLiteral("mui_cache"),
          QStringLiteral("第二次扫描只剩 2 条 MuiCache 项"), QString::number(scan2.entries.size()));
    if (scan2.entries.isEmpty()) { regDeleteSubKey(root); return; }
    QString friendly;
    for (const auto &entry : scan2.entries)
        if (entry.valueName.endsWith(".FriendlyAppName")) friendly = entry.id;
    const RegistryCleanReport report2 = RegistryCleaner::clean(scan2, {friendly}, backupRoot);
    check(report2.removed == 1 && report2.failed == 0
              && !regValueExists(root + "\\MuiCache", QStringLiteral("C:\\NoSuchDir\\ghost.exe.FriendlyAppName")),
          QStringLiteral("第二次清理删除 MuiCache 缓存值成功"));
    check(regValueExists(root + "\\MuiCache", QStringLiteral("C:\\NoSuchDir\\ghost.exe.ApplicationCompany")),
          QStringLiteral("值级删除只移除对应缓存值，不误删同程序其他值"));
    check(report1.backupDir != report2.backupDir && QDir(report2.backupDir).exists(),
          QStringLiteral("两次清理使用独立备份目录，互不覆盖"));

    // 空选择不产生备份、不做任何删除
    const RegistryCleanReport reportEmpty = RegistryCleaner::clean(scan2, QSet<QString>(), backupRoot);
    check(reportEmpty.removed == 0 && reportEmpty.failed == 0 && reportEmpty.backupDir.isEmpty(),
          QStringLiteral("空勾选不执行清理也不生成备份"));

    // 使用 Windows 原生导入独立测试键，核对键、值、类型和字节，避免只检查文件存在。
    regSetString(root + "\\Run", "GoodStartup", "ChangedAfterBackup");
    bool imported = true;
    for (const auto &file : report1.backupFiles + report2.backupFiles) {
        QFile backup(file);
        if (!backup.open(QIODevice::ReadOnly)) { imported = false; continue; }
        const auto raw = backup.readAll();
        const auto text = QString::fromUtf16(reinterpret_cast<const char16_t *>(raw.constData()), raw.size()/2);
        const auto sections = text.split("\r\n[");
        if (sections.size() < 2) imported = false;
        for (int i = 1; i < sections.size(); ++i)
            if (!sections[i].startsWith("HKEY_CURRENT_USER\\" + root + "\\")) imported = false;
        if (imported) imported = QProcess::execute(qEnvironmentVariable("SystemRoot") + "/System32/reg.exe",
                                                   {"import", QDir::toNativeSeparators(file), "/reg:64"}) == 0;
    }
    check(imported, QStringLiteral("Windows 实际导入五份 .reg 备份成功"));
    bool identical = imported && result.entries.size() == 6;
    for (const auto &entry : result.entries)
        identical &= RegistryCleaner::capture(entry) == entry.snapshot;
    check(identical && regKeyExists(root + "\\Uninstall\\FakeAppA\\Nested"),
          QStringLiteral("还原后子键、默认值、Unicode、二进制、DWORD、QWORD、环境变量及多字符串逐字节一致"));
    RegistryEntry other;
    other.subKey = root + "\\Run";
    other.valueName = "GoodStartup";
    const auto otherData = RegistryCleaner::capture(other);
    check(QString::fromUtf16(reinterpret_cast<const char16_t *>(otherData.constData()), otherData.size()/2)
          .contains("ChangedAfterBackup"), QStringLiteral("值级还原未覆盖其他启动项的新值"));
    regSetString(root + "\\Run", "StaleStartup", "C:\\Windows\\System32\\notepad.exe");
    for (const auto &entry : result.entries) if (entry.valueName == "StaleStartup") {
        auto stale = RegistryCleaner::clean(result,{entry.id},backupRoot);
        check(stale.failed == 1 && stale.backupFiles.isEmpty() && regValueExists(root + "\\Run", "StaleStartup"),
              QStringLiteral("扫描后发生变化的值不删除、不导出旧快照"));
    }
    // 清理测试键
    regDeleteSubKey(root);
    check(!regKeyExists(root), QStringLiteral("测试注册表键已清理，未残留"));
#else
    check(false, QStringLiteral("注册表测试仅在 Windows 上运行"));
#endif
}

// ---------------------------------------------------------------------------
// F. EDID 解析
// ---------------------------------------------------------------------------

static void testEdid()
{
    section(QStringLiteral("F. EDID 合成数据解析"));

    QByteArray edid(128, '\0');
    auto setByte = [&edid](int index, unsigned char value) {
        edid[index] = static_cast<char>(value);
    };
    const unsigned char header[8] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    for (int i = 0; i < 8; ++i) {
        setByte(i, header[i]);
    }
    // 厂商 "ACR"：A=1, C=3, R=18 → (1<<10)|(3<<5)|18 = 0x0472
    setByte(8, 0x04);
    setByte(9, 0x72);
    setByte(10, 0x34); // 产品码 0x1234（小端）
    setByte(11, 0x12);
    setByte(12, 0x78); setByte(13, 0x56); setByte(14, 0x34); setByte(15, 0x12); // 序列号 0x12345678
    setByte(16, 20);       // 第 20 周
    setByte(17, 25);       // 1990 + 25 = 2015 年
    setByte(18, 1);        // EDID 1.3
    setByte(19, 3);
    // 第一个详细时序描述符：像素时钟 148.5MHz → 0x3A3A? 任意非零即可
    setByte(54, 0x02);
    setByte(55, 0x3A);
    setByte(56, 0x80); setByte(57, 0x07); // 水平有效像素低 8 位 0x80
    setByte(58, 0x07);                    // 水平有效像素高 4 位 0x7（位于低半字节）→ 0x780 = 1920
    setByte(59, 0x38); setByte(60, 0x04); // 垂直有效像素低 8 位 0x38
    setByte(61, 0x04);                    // 垂直有效像素高 4 位 0x4 → 0x438 = 1080
    // 可视尺寸：480mm × 270mm。低 8 位在 66/67，高 4 位在 68 的高/低半字节。
    setByte(66, 480 & 0xFF); // 0xE0
    setByte(67, 270 & 0xFF); // 0x0E
    setByte(68, ((480 >> 8) << 4) | ((270 >> 8) & 0x0F));

    const EdidInfo info = EdidParser::parse(edid);
    check(info.valid, QStringLiteral("合法 EDID 解析成功"));
    check(info.manufacturer == QStringLiteral("ACR"), QStringLiteral("厂商代码解析为 ACR"), info.manufacturer);
    check(info.productCode == 0x1234, QStringLiteral("产品代码解析正确"), QStringLiteral("0x%1").arg(info.productCode, 4, 16, QLatin1Char('0')));
    check(info.serial == 0x12345678u, QStringLiteral("序列号解析正确"));
    check(info.week == 20 && info.year == 2015, QStringLiteral("生产日期解析为 2015 年第 20 周"));
    check(info.versionText() == QStringLiteral("1.3"), QStringLiteral("EDID 版本为 1.3"), info.versionText());
    check(info.preferredWidth == 1920 && info.preferredHeight == 1080, QStringLiteral("首选分辨率 1920×1080"));
    check(info.widthCm == 48 && info.heightCm == 27, QStringLiteral("物理尺寸 48cm × 27cm"));
    check(qAbs(info.sizeInch - 21.6) < 0.3, QStringLiteral("对角线约 22 英寸（实际 21.6）"),
          QStringLiteral("%1 英寸").arg(info.sizeInch, 0, 'f', 1));

    QByteArray bad = edid;
    bad[1] = 0x00;
    check(!EdidParser::parse(bad).valid, QStringLiteral("头部损坏的 EDID 被拒绝"));
    check(!EdidParser::parse(QByteArray(64, '\0')).valid, QStringLiteral("长度不足的 EDID 被拒绝"));
}

// ---------------------------------------------------------------------------
// G. 真实硬件采集
// ---------------------------------------------------------------------------

static void testHardwareLive()
{
    section(QStringLiteral("G. 真实硬件采集（WMI / Win32 / CPUID / EDID）"));

    QElapsedTimer timer;
    timer.start();
    const HardwareInfo info = HardwareCollector::collect();
    const qint64 elapsed = timer.elapsed();

    QTextStream(stdout) << "[INFO] hardware collect elapsed " << elapsed << " ms, warnings=" << info.warnings.size() << "\n";

    check(!info.cpu.name.isEmpty(), QStringLiteral("CPU 名称"), info.cpu.name);
    check(info.cpu.physicalCores > 0 && info.cpu.logicalThreads >= info.cpu.physicalCores,
          QStringLiteral("CPU 核心 / 线程数"),
          QStringLiteral("%1 核心 / %2 线程").arg(info.cpu.physicalCores).arg(info.cpu.logicalThreads));
    check(info.cpu.cpuid != 0 && info.cpu.family > 0, QStringLiteral("CPUID 信息"),
          QStringLiteral("%1，%2").arg(Format::hex(info.cpu.cpuid, 8), info.cpu.familyText));
    check(info.cpu.l2Bytes > 0 && info.cpu.l3Bytes > 0, QStringLiteral("CPU 二 / 三级缓存"),
          QStringLiteral("L1 %1 KB / L2 %2 KB / L3 %3 KB")
              .arg(info.cpu.l1Bytes / 1024).arg(info.cpu.l2Bytes / 1024).arg(info.cpu.l3Bytes / 1024));
    check(info.cpu.pageSize == 4096 && info.cpu.allocationGranularity == 65536,
          QStringLiteral("分页大小 4096 / 分配粒度 65536"),
          QStringLiteral("%1 / %2").arg(info.cpu.pageSize).arg(info.cpu.allocationGranularity));
    check(!info.cpu.architecture.isEmpty() && !info.cpu.instructions.isEmpty(),
          QStringLiteral("CPU 架构与指令集"), info.cpu.architecture + QStringLiteral("：") + info.cpu.instructions);

    check(!info.os.productName.contains(QStringLiteral("非 Windows")), QStringLiteral("操作系统名称"), info.os.productName);
    check(!info.os.build.isEmpty() && info.os.uptimeSeconds > 0, QStringLiteral("系统版本与运行时长"),
          QStringLiteral("%1，运行 %2").arg(info.os.build, Format::duration(static_cast<qint64>(info.os.uptimeSeconds))));
    check(!info.board.chassisType.isEmpty() && !info.board.systemType.isEmpty(), QStringLiteral("整机类型"),
          info.computerTitle() + QStringLiteral(" · ") + info.board.chassisType + QStringLiteral(" · ") + info.board.systemType);

    check(info.memory.totalBytes > 0, QStringLiteral("物理内存总量"), Format::bytes(info.memory.totalBytes));
    check(!info.memory.modules.isEmpty() && info.memory.modules.first().capacityBytes > 0,
          QStringLiteral("内存条明细（厂商 / 容量 / 频率）"),
          info.memory.modules.isEmpty() ? QStringLiteral("无") :
              QStringLiteral("%1 条，首条 %2 %3 %4 %5 MHz")
                  .arg(info.memory.modules.size())
                  .arg(info.memory.modules.first().manufacturer, info.memory.modules.first().partNumber,
                       Format::bytes(info.memory.modules.first().capacityBytes))
                  .arg(info.memory.modules.first().configuredSpeedMhz));
    check(!info.gpus.isEmpty() && !info.gpus.first().name.isEmpty(), QStringLiteral("显卡列表"),
          QStringLiteral("%1 块：%2").arg(info.gpus.size()).arg(info.gpus.value(0).name));
    // 无声卡的托管虚拟机也要核对采集结果，不能直接跳过该测试。
    bool countKnown=false;
    const int expected=qEnvironmentVariableIntValue("CLOUDCLEAN_SOUND_COUNT",&countKnown);
    check(countKnown ? info.sounds.size()==expected : !info.sounds.isEmpty(), QStringLiteral("声卡列表"),
          QStringLiteral("%1 个").arg(info.sounds.size()));
    check(!info.networks.isEmpty(), QStringLiteral("网卡列表"), QStringLiteral("%1 个").arg(info.networks.size()));
    check(!info.board.manufacturer.isEmpty() && !info.board.product.isEmpty() && !info.board.biosVersion.isEmpty(),
          QStringLiteral("主板与 BIOS"), QStringLiteral("%1 %2 / BIOS %3").arg(info.board.manufacturer, info.board.product, info.board.biosVersion));
    check(info.monitor.width > 0 && info.monitor.height > 0 && info.monitor.bpp > 0,
          QStringLiteral("显示器当前模式"),
          QStringLiteral("%1×%2 %3 位 %4Hz 缩放 %5%")
              .arg(info.monitor.width).arg(info.monitor.height).arg(info.monitor.bpp)
              .arg(info.monitor.refreshRate).arg(info.monitor.dpiPercent));
    check(!info.monitor.modes.isEmpty(), QStringLiteral("显示器支持模式数量"), QString::number(info.monitor.modes.size()));
    check(!info.monitor.monitors.isEmpty() && info.monitor.monitors.first().width > 0
              && info.monitor.monitors.first().primary,
          QStringLiteral("逐台显示器明细（主显示器排在最前）"),
          QStringLiteral("%1 台；首台 %2 x %3 %4Hz，EDID %5，厂商 %6")
              .arg(info.monitor.monitors.size())
              .arg(info.monitor.monitors.value(0).width).arg(info.monitor.monitors.value(0).height)
              .arg(info.monitor.monitors.value(0).refreshRate)
              .arg(info.monitor.monitors.value(0).edidVersion, info.monitor.monitors.value(0).manufacturerCode));
    bool modesUseAsciiX = true;
    for (const QString &mode : info.monitor.modes) {
        if (mode.contains(QChar(0x00D7))) {
            modesUseAsciiX = false;
        }
    }
    check(modesUseAsciiX, QStringLiteral("显示模式文本不含缺字形的乘号（使用 ASCII x）"));
    check(!info.disks.isEmpty() && info.disks.first().sizeBytes > 0, QStringLiteral("物理硬盘列表"),
          QStringLiteral("%1 块：%2").arg(info.disks.size()).arg(info.disks.value(0).model));
    check(!info.partitions.isEmpty() && !info.partitions.first().letter.isEmpty(), QStringLiteral("逻辑分区列表"),
          QStringLiteral("%1 个分区").arg(info.partitions.size()));
    int mappedPartitions = 0;
    QStringList mappedText;
    for (const PartitionInfo &p : info.partitions) {
        if (p.diskOrdinal > 0) {
            ++mappedPartitions;
            mappedText << QStringLiteral("%1→硬盘%2(%3)").arg(p.letter).arg(p.diskOrdinal).arg(p.diskModel);
        }
    }
    check(mappedPartitions >= 1 && mappedPartitions == info.partitions.size(),
          QStringLiteral("分区归属物理硬盘识别"), mappedText.join(QStringLiteral("，")));
    check(info.wmiAvailable, QStringLiteral("WMI 服务可用（ROOT\\CIMV2）"));
    if (!info.monitor.edidVersion.isEmpty()) {
        QTextStream(stdout) << "[INFO] EDID: " << info.monitor.manufacturerCode.toLatin1().constData()
                            << " " << info.monitor.edidVersion.toLatin1().constData()
                            << " " << info.monitor.sizeInch << " inch\n";
    }
    check(elapsed < 15000, QStringLiteral("硬件检测耗时在 15 秒以内"), QStringLiteral("%1 ms").arg(elapsed));

    // 实时指标
    const double cpu = SystemMetrics::sampleCpuPercent(150);
    const double mem = SystemMetrics::memoryPercent();
    const DiskUsage disk = SystemMetrics::diskUsage();
    check(cpu >= 0.0 && cpu <= 100.0, QStringLiteral("CPU 实时占用率"), QStringLiteral("%1%").arg(cpu, 0, 'f', 1));
    check(mem > 0.0 && mem <= 100.0, QStringLiteral("内存实时占用率"), QStringLiteral("%1%").arg(mem, 0, 'f', 1));
    check(disk.totalBytes > 0 && disk.usedBytes + disk.freeBytes == disk.totalBytes,
          QStringLiteral("系统盘容量统计"), QStringLiteral("已用 %1 / 共 %2（%3%）")
              .arg(Format::bytes(disk.usedBytes), Format::bytes(disk.totalBytes)).arg(disk.usedPercent, 0, 'f', 1));
}

// ---------------------------------------------------------------------------
// H. 历史记录
// ---------------------------------------------------------------------------

static void testHistory(const QString &tempRoot)
{
    section(QStringLiteral("H. 清理历史持久化"));

    const QString file = QDir(tempRoot).absoluteFilePath(QStringLiteral("history.json"));
    CleanHistory history(file);
    check(history.records().isEmpty(), QStringLiteral("初始历史为空"));

    HistoryRecord r1;
    r1.time = QStringLiteral("2026-12-28 17:30:00");
    r1.type = QStringLiteral("垃圾清理");
    r1.summary = QStringLiteral("清理 5 个文件，释放 5.0 MB");
    r1.freedBytes = 5 * 1024 * 1024;
    r1.removedFiles = 5;
    history.add(r1);

    HistoryRecord r2;
    r2.time = QStringLiteral("2026-12-28 17:35:00");
    r2.type = QStringLiteral("注册表清理");
    r2.summary = QStringLiteral("删除 4 项无效注册表项");
    r2.registryRemoved = 4;
    history.add(r2);

    CleanHistory reloaded(file);
    const auto list = reloaded.records();
    check(list.size() == 2, QStringLiteral("写入两条记录并重新读取成功"), QString::number(list.size()));
    check(!list.isEmpty() && list.first().type == QStringLiteral("注册表清理") && list.last().type == QStringLiteral("垃圾清理"),
          QStringLiteral("最新记录排在最前"));
    check(!list.isEmpty() && list.last().freedBytes == 5 * 1024 * 1024 && list.last().removedFiles == 5,
          QStringLiteral("记录字段（释放大小 / 文件数）完整"));

    reloaded.clear();
    check(!QFileInfo::exists(file) && reloaded.records().isEmpty(), QStringLiteral("清空历史会删除记录文件"));
}

// ---------------------------------------------------------------------------

// 只在测试目标中注入回环地址，桌面程序仍强制使用官方发布地址。
struct ReleaseClientProbe {
    enum Case { Retry, Cancel, Digest, Timeout };
    static bool run(Case scenario,const QString &path)
    {
        QTcpServer server;
        if (!server.listen(QHostAddress::LocalHost,0)) return false;
        const QByteArray payload("complete fixture");
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write("previous")!=8) return false;
        file.close();
        int requests=0, saved=0, failed=0;
        ReleaseClient client;
        client.m_http.setProxy(QNetworkProxy::NoProxy);
        client.m_asset.url=QUrl(QString("http://127.0.0.1:%1/test.zip").arg(server.serverPort()));
        client.m_asset.size=payload.size();
        client.m_asset.sha256=QCryptographicHash::hash(payload,QCryptographicHash::Sha256);
        if (scenario==Timeout) client.m_inactivity.setInterval(400);
        QEventLoop loop;
        QObject::connect(&server,&QTcpServer::newConnection,&loop,[&] {
            auto *socket=server.nextPendingConnection();
            QObject::connect(socket,&QTcpSocket::readyRead,&loop,[&,socket] {
                if (!socket->canReadLine() || socket->property("answered").toBool()) return;
                socket->setProperty("answered",true);
                socket->readAll();
                ++requests;
                if (scenario==Timeout && requests==1) return;
                if (scenario==Cancel || (scenario==Retry && requests==1)) {
                    socket->write("HTTP/1.1 503 Busy\r\nConnection: close\r\nContent-Length: 32\r\n\r\n"+QByteArray(32,'x'));
                } else {
                    socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: "+QByteArray::number(payload.size())+"\r\n\r\n");
                    if (scenario==Retry && requests==2) socket->write(payload.left(4));
                    else socket->write(scenario==Digest ? QByteArray(payload.size(),'!') : payload);
                }
                socket->disconnectFromHost();
            });
        });
        QObject::connect(&client,&ReleaseClient::saved,&loop,[&]{++saved; loop.quit();});
        QObject::connect(&client,&ReleaseClient::failed,&loop,[&]{++failed; loop.quit();});
        QTimer cancel;
        if (scenario==Cancel) {
            QObject::connect(&cancel,&QTimer::timeout,&loop,[&] {
                if (client.m_backoff.isActive()) client.cancel();
            });
            cancel.start(10);
        }
        QTimer::singleShot(9000,&loop,&QEventLoop::quit);
        client.download(path);
        loop.exec();
        if (!file.open(QIODevice::ReadOnly) || client.m_backoff.isActive() || client.m_reply) return false;
        if (scenario==Retry || scenario==Timeout)
            return requests==(scenario==Retry ? 3 : 2) && saved==1 && !failed && file.readAll()==payload;
        return requests==1 && failed==1 && !saved && file.readAll()=="previous";
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains("--mock-quiet")) return 0;
    if (app.arguments().contains("--mock-normal")) return 17;
    QCoreApplication::setApplicationName(QStringLiteral("CloudCleanCoreTests"));

    g_report = QStringLiteral("# 云净清理 · 核心逻辑自动化测试报告\n\n");
    g_report += QStringLiteral("- 运行时间：%1\n").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    g_report += QStringLiteral("- 测试程序：`bin/core_tests.exe`（Qt %1，%2）\n").arg(QString::fromLatin1(qVersion()), QSysInfo::prettyProductName());

    // 可选：对真实注册表执行一次只读扫描并导出明细（供人工核查规则误报，不会删除任何内容）。
    if (QCoreApplication::arguments().contains("--verify-release")) {
        // 显式联网验收，下载到临时目录，不替换已安装的文件。
        ReleaseClient client;
        QTemporaryDir temp;
        if (!temp.isValid()) return 1;
        QObject::connect(&client,&ReleaseClient::failed,[](const QString &error) {
            qWarning() << error;
            QCoreApplication::exit(1);
        });
        QObject::connect(&client,&ReleaseClient::checked,[&](bool available) {
            if (available) client.download(temp.filePath(client.release().name));
            else { qWarning() << "Expected a release newer than 1.2.0"; QCoreApplication::exit(1); }
        });
        QObject::connect(&client,&ReleaseClient::saved,[](const QString &path) {
            qInfo() << "Verified" << QFileInfo(path).fileName() << QFileInfo(path).size();
            QCoreApplication::exit(0);
        });
        int lastStep = -1;
        QObject::connect(&client,&ReleaseClient::progress,[&](int percent) {
            if (percent / 10 != lastStep) {
                lastStep = percent / 10;
                qInfo() << "Download" << percent;
            }
        });
        QTimer::singleShot(1200000,&client,[&] {
            qWarning() << "Timed out";
            client.cancel();
            QCoreApplication::exit(2);
        });
        client.check("1.2.0");
        return QCoreApplication::exec();
    }
    const int regRealArg = QCoreApplication::arguments().indexOf(QStringLiteral("--reg-real"));
    if (regRealArg >= 0) {
        QElapsedTimer regTimer;
        regTimer.start();
        const RegistryScanResult realReg = RegistryScanner::scan(RegistryScope::system());
        const qint64 ms = regTimer.elapsed();
        QString dump = QStringLiteral("# 真实注册表只读扫描明细\n\n");
        dump += QStringLiteral("- 耗时：%1 ms，检查记录 %2 条，判定无效 %3 条\n\n").arg(ms).arg(realReg.scannedValues).arg(realReg.entries.size());
        for (const RegistryEntry &e : realReg.entries) {
            dump += QStringLiteral("- [%1] **%2**\n  - 位置：`%3`\n  - 依据：%4\n  - 操作：%5\n")
                        .arg(RegistryScanner::categoryName(e.categoryId), e.name, e.fullPath(), e.reason,
                             e.deleteWholeKey ? QStringLiteral("删除整个注册表项") : QStringLiteral("删除注册表值"));
        }
        QString outPath = QStringLiteral("docs/registry_scan_real.txt");
        if (regRealArg + 1 < QCoreApplication::arguments().size()) {
            outPath = QCoreApplication::arguments().at(regRealArg + 1);
        }
        QDir().mkpath(QFileInfo(outPath).absolutePath());
        QFile dumpFile(outPath);
        if (dumpFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            dumpFile.write(dump.toUtf8());
            dumpFile.close();
        }
        QTextStream(stdout) << "[REG] DONE ms=" << ms << " scanned=" << realReg.scannedValues << " invalid=" << realReg.entries.size() << "\n";
        for (const RegistryEntry &e : realReg.entries) {
            QTextStream(stdout) << "[REG] " << e.categoryId.toLatin1().constData() << " | " << e.name
                                << " | " << e.reason.toLatin1().constData() << "\n";
        }
        return 0;
    }

    const int bench = QCoreApplication::arguments().indexOf("--disk-bench");
    if (bench > 0 && bench + 1 < argc) {
        QElapsedTimer timer;
        std::atomic_bool cancel(false);
        timer.start();
        const auto data = LargeFiles::scan(QCoreApplication::arguments().at(bench + 1), 1048576, 500, cancel);
        QTextStream(stdout) << "ms=" << timer.elapsed() << " files=" << data.visited
                            << " matches=" << data.matched << " skipped=" << data.skipped << "\n";
        return data.visited ? 0 : 1;
    }
    if (QCoreApplication::arguments().contains("--inventory-count")) {
        const auto apps = Uninstaller::inventory(false);
        int supported = 0;
        for (const auto &app : apps) supported += Uninstaller::parse(app.command).valid();
        QTextStream(stdout) << "apps=" << apps.size() << " supported=" << supported << "\n";
        return 0;
    }
    // 可选：只对真实 C 盘执行一次扫描并输出耗时统计（供人工核查，不删除任何文件）。
    if (QCoreApplication::arguments().contains(QStringLiteral("--scan-real"))) {
        QElapsedTimer scanTimer;
        scanTimer.start();
        qint64 lastProgress = 0;
        int step = 0;
        FileScanner scanner(CleanEnvironment::system());
        const CleanScanResult real = scanner.scan([&](const QString &, const QString &) {
            const qint64 now = scanTimer.elapsed();
            QTextStream(stdout) << "[SCAN] target#" << ++step << " after " << (now - lastProgress) << " ms (t=" << now << " ms)\n";
            lastProgress = now;
        });
        QTextStream(stdout) << "[SCAN] DONE totalMs=" << scanTimer.elapsed() << " categories=" << real.categories.size()
                            << " targets=" << real.totalTargets << " files=" << real.totalFiles << " bytes=" << real.totalBytes << "\n";
        for (const CleanCategory &c : real.categories) {
            QTextStream(stdout) << "[SCAN] cat " << c.id.toLatin1().constData() << " targets=" << c.targets.size()
                                << " files=" << c.totalFiles() << " bytes=" << c.totalBytes() << "\n";
            for (const CleanTarget &t : c.targets) {
                QTextStream(stdout) << "[SCAN]   target " << t.id.toLatin1().constData() << " files=" << t.files.size()
                                    << " bytes=" << t.totalBytes() << " dirs=" << t.dirs.size() << " exact=" << !t.exactPath.isEmpty() << "\n";
            }
        }
        return 0;
    }

    QTemporaryDir temp;
    temp.setAutoRemove(true);
    if (!temp.isValid()) {
        QTextStream(stderr) << "cannot create temp dir\n";
        return 2;
    }

    section(QStringLiteral("在线更新网络恢复与文件保护"));
    const QString fixture=temp.filePath("fixture.zip");
    check(ReleaseClientProbe::run(ReleaseClientProbe::Retry,fixture),QStringLiteral("503 和断流后重新下载并独立校验"));
    check(ReleaseClientProbe::run(ReleaseClientProbe::Timeout,fixture),QStringLiteral("传输超时后自动恢复"));
    check(ReleaseClientProbe::run(ReleaseClientProbe::Cancel,fixture),QStringLiteral("退避期间取消不重试，保留原文件"));
    check(ReleaseClientProbe::run(ReleaseClientProbe::Digest,fixture),QStringLiteral("错误摘要直接失败，保留原文件"));
    using Net=QNetworkReply;
    check(ReleaseClient::retryDelay(1,503,Net::ServiceUnavailableError)==1000
          && ReleaseClient::retryDelay(2,0,Net::TimeoutError)==3000
          && ReleaseClient::retryDelay(1,429,Net::UnknownServerError,5)==5000
          && ReleaseClient::retryDelay(1,403,Net::ContentAccessDenied,0,true)==1000
          && !ReleaseClient::retryDelay(3,503,Net::ServiceUnavailableError),
          QStringLiteral("更新请求对网络波动与限流退避，最多三次"));
    check(!ReleaseClient::retryDelay(1,0,Net::OperationCanceledError)
          && !ReleaseClient::retryDelay(1,0,Net::SslHandshakeFailedError)
          && !ReleaseClient::retryDelay(1,403,Net::ContentAccessDenied)
          && !ReleaseClient::retryDelay(1,404,Net::ContentNotFoundError)
          && !ReleaseClient::retryDelay(1,200,Net::NoError)
          && !ReleaseClient::retryDelay(1,429,Net::UnknownServerError,120),
          QStringLiteral("取消、TLS、权限、内容校验和过长限流不自动重试"));
    testFormatAndConfig(temp.path());
    testSandboxScanAndClean(temp.path());
    testWindowsTools(temp.path());
    testCleanupProfiles(temp.path());
    testAppCacheCleanup(temp.path());
#if defined(Q_OS_WIN) && defined(CLOUDCLEAN_TESTS)
    testPrivateHistory(temp.path());
#endif
    testRemoval(temp.path());
    section(QStringLiteral("在线更新元数据验证"));
    ReleaseAsset release;
    const QByteArray metadata = R"({"draft":false,"prerelease":false,"tag_name":"v1.12.2","assets":[{"name":"CloudClean-1.12.2-win64.zip","size":103,"digest":"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","browser_download_url":"https://github.com/Limit-fly/CloudClean/releases/download/v1.12.2/CloudClean-1.12.2-win64.zip"}]})";
    check(ReleaseClient::parse(metadata,"1.12.1",release) == ReleaseClient::Available
          && release.sha256.size()==32 && release.version=="1.12.2",QStringLiteral("按版本号识别更高的正式版"));
    check(ReleaseClient::parse(metadata,"1.12.2",release) == ReleaseClient::Current
          && ReleaseClient::parse(metadata,"2.0.0",release) == ReleaseClient::Current,QStringLiteral("禁止重复更新或降级"));
    for (const auto &bad : {QByteArray(metadata).replace("github.com","example.org"),
                            QByteArray(metadata).replace("sha256","md5"),
                            QByteArray(metadata).replace("false","true"),
                            QByteArray(metadata).replace("103","999999999")})
        check(ReleaseClient::parse(bad,"1.3.0",release) == ReleaseClient::Invalid && release.url.isEmpty(),
              QStringLiteral("拒绝非官方地址、无效摘要、预发布或超大包"));
    testRegistry(temp.path());
    testEdid();
    testHardwareLive();
    testHistory(temp.path());

    g_report += QStringLiteral("\n## 总结\n\n");
    g_report += QStringLiteral("- 通过：**%1** 项\n- 失败：**%2** 项\n- 结果：%3\n")
                    .arg(g_pass).arg(g_fail).arg(g_fail == 0 ? QStringLiteral("✅ 全部通过") : QStringLiteral("❌ 存在失败项"));

    const QStringList args = QCoreApplication::arguments();
    const int reportArg = args.indexOf(QStringLiteral("--report"));
    if (reportArg >= 0 && reportArg + 1 < args.size()) {
        const QString reportPath = args.at(reportArg + 1);
        QDir().mkpath(QFileInfo(reportPath).absolutePath());
        QFile out(reportPath);
        if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            out.write(g_report.toUtf8());
            out.close();
        }
    }

    QTextStream(stdout) << "\nTOTAL PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
