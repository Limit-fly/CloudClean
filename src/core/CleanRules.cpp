#include <QCoreApplication>
#include "core/CleanRules.h"

#include <QDir>
#include <QFileInfo>

namespace {

QString normalizedDir(const QString &path)
{
    if (path.isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

QString withTrailingSlash(const QString &path)
{
    QString p = normalizedDir(path);
    if (!p.endsWith(QLatin1Char('/'))) {
        p += QLatin1Char('/');
    }
    return p;
}

} // namespace

CleanEnvironment CleanEnvironment::system()
{
    CleanEnvironment env;
    env.sandbox = false;

    // SystemDrive 形如 "C:"，拼接成 "C:/" 作为盘符根目录。
    QString drive = qEnvironmentVariable("SystemDrive");
    if (drive.isEmpty()) {
        drive = QStringLiteral("C:");
    }
    env.root = withTrailingSlash(drive);

    QString windir = qEnvironmentVariable("SystemRoot");
    if (windir.isEmpty()) {
        windir = env.root + QStringLiteral("Windows");
    }
    env.windowsDir = normalizedDir(windir);

    QString local = qEnvironmentVariable("LOCALAPPDATA");
    if (local.isEmpty()) {
        local = QDir::homePath() + QStringLiteral("/AppData/Local");
    }
    env.localAppData = normalizedDir(local);

    QString programData = qEnvironmentVariable("ProgramData");
    if (programData.isEmpty()) {
        programData = env.root + QStringLiteral("ProgramData");
    }
    env.programData = normalizedDir(programData);

    env.recycleBin = env.root + QStringLiteral("$Recycle.Bin");
    return env;
}

CleanEnvironment CleanEnvironment::sandboxAt(const QString &rootDir)
{
    CleanEnvironment env;
    env.sandbox = true;
    env.root = withTrailingSlash(QDir(rootDir).absolutePath());
    env.windowsDir = env.root + QStringLiteral("Windows");
    // 沙盒内统一使用一个虚拟用户目录，便于测试浏览器缓存等用户级规则。
    env.localAppData = env.root + QStringLiteral("Users/Test/AppData/Local");
    env.programData = env.root + QStringLiteral("ProgramData");
    env.recycleBin = env.root + QStringLiteral("$Recycle.Bin");
    return env;
}

QVector<CleanCategoryMeta> CleanRules::categories()
{
    // 图标名对应 ui/IconProvider 中注册的 SVG 图标。
    return {
        {QStringLiteral("sys_temp"), QCoreApplication::translate("CloudClean", "系统临时文件"),
         QCoreApplication::translate("CloudClean", "Windows 和服务账户的临时文件（至少 24 小时未修改）"), QStringLiteral("temp")},
        {QStringLiteral("user_temp"), QCoreApplication::translate("CloudClean", "用户临时文件"),
         QCoreApplication::translate("CloudClean", "当前用户的临时目录与应用崩溃转储"), QStringLiteral("user")},
        {QStringLiteral("sys_logs"), QCoreApplication::translate("CloudClean", "系统日志与错误报告"),
         QCoreApplication::translate("CloudClean", "系统组件日志、Windows 错误报告与内存转储"), QStringLiteral("log")},
        {QStringLiteral("browser"), QCoreApplication::translate("CloudClean", "浏览器缓存"),
         QCoreApplication::translate("CloudClean", "Chrome / Edge / Firefox 的网页缓存（不会清理书签、密码与 Cookie）"), QStringLiteral("browser")},
    };
}

QString CleanRules::resolvePlaceholders(const QString &pattern, const CleanEnvironment &env)
{
    QString p = pattern;
    p.replace(QStringLiteral("{WINDIR}"), env.windowsDir);
    p.replace(QStringLiteral("{LOCALAPPDATA}"), env.localAppData);
    p.replace(QStringLiteral("{PROGRAMDATA}"), env.programData);
    p.replace(QStringLiteral("{RECYCLEBIN}"), env.recycleBin);
    p.replace(QStringLiteral("{ROOT}"), env.root);
    return QDir::cleanPath(QDir::fromNativeSeparators(p));
}

QVector<TargetRule> CleanRules::targetRules(const CleanEnvironment &env)
{
    QVector<TargetRule> rules;

    // 小工具：创建目录型规则并解析占位符。
    auto dirRule = [&env](const QString &id, const QString &categoryId, const QString &name,
                          const QString &description, const QStringList &patterns,
                          const QStringList &filters = QStringList(), bool recursive = true) {
        TargetRule r;
        r.id = id;
        r.categoryId = categoryId;
        r.name = name;
        r.description = description;
        r.nameFilters = filters;
        r.recursive = recursive;
        for (const QString &pattern : patterns) {
            r.pathPatterns.append(resolvePlaceholders(pattern, env));
        }
        return r;
    };

    // ---------------- 系统临时文件 ----------------
    rules.append(dirRule(QStringLiteral("t_windows_temp"), QStringLiteral("sys_temp"),
                         QCoreApplication::translate("CloudClean", "Windows 临时文件夹"),
                         QCoreApplication::translate("CloudClean", "系统服务与应用程序运行时写入的临时文件"),
                         {QStringLiteral("{WINDIR}/Temp")}));
    rules.append(dirRule(QStringLiteral("t_service_temp"), QStringLiteral("sys_temp"),
                         QCoreApplication::translate("CloudClean", "系统服务临时文件"),
                         QCoreApplication::translate("CloudClean", "系统、网络服务和本地服务账户的临时目录"),
                         {QStringLiteral("{WINDIR}/System32/config/systemprofile/AppData/Local/Temp"),
                          QStringLiteral("{WINDIR}/ServiceProfiles/NetworkService/AppData/Local/Temp"),
                          QStringLiteral("{WINDIR}/ServiceProfiles/LocalService/AppData/Local/Temp")}));

    // ---------------- 用户临时文件 ----------------
    rules.append(dirRule(QStringLiteral("t_user_temp"), QStringLiteral("user_temp"),
                         QCoreApplication::translate("CloudClean", "当前用户临时文件夹"),
                         QCoreApplication::translate("CloudClean", "当前用户的 Temp 目录，保留最近 24 小时修改的文件"),
                         {QStringLiteral("{LOCALAPPDATA}/Temp")}));
    // 自定义 TEMP/TMP 不能直接作为递归删除根，避免误指向盘根、下载或文档目录。
    if (!env.sandbox) {
        for (const char *key : {"TEMP", "TMP"}) {
            const QString path = normalizedDir(qEnvironmentVariable(key));
            const QFileInfo info(path);
            if (info.isAbsolute() && (info.fileName().compare("Temp", Qt::CaseInsensitive) == 0
                                      || info.fileName().compare("Tmp", Qt::CaseInsensitive) == 0)
                && (info.absolutePath().compare(env.localAppData, Qt::CaseInsensitive) == 0
                    || info.absolutePath().compare(QDir::homePath(), Qt::CaseInsensitive) == 0)) {
                rules.last().pathPatterns.append(path);
            }
        }
    }
    rules.append(dirRule(QStringLiteral("t_package_temp"), QStringLiteral("user_temp"),
                         QCoreApplication::translate("CloudClean", "应用包临时文件"), QCoreApplication::translate("CloudClean", "仅扫描应用包的 TempState 目录，保留应用数据和设置"),
                         {QStringLiteral("{LOCALAPPDATA}/Packages/*/TempState")}));
    rules.append(dirRule(QStringLiteral("t_shaders"), QStringLiteral("user_temp"),
                         QCoreApplication::translate("CloudClean", "DirectX 着色器缓存"), QCoreApplication::translate("CloudClean", "清理后游戏可能需要重新编译着色器"),
                         {QStringLiteral("{LOCALAPPDATA}/D3DSCache")}));
    rules.append(dirRule(QStringLiteral("t_thumbnails"), QStringLiteral("user_temp"),
                         QCoreApplication::translate("CloudClean", "资源管理器缩略图"), QCoreApplication::translate("CloudClean", "仅匹配缩略图数据库，不递归子目录"),
                         {QStringLiteral("{LOCALAPPDATA}/Microsoft/Windows/Explorer")},
                         {QStringLiteral("thumbcache_*.db")}, false));
    rules.append(dirRule(QStringLiteral("t_crash_dumps"), QStringLiteral("user_temp"),
                         QCoreApplication::translate("CloudClean", "应用崩溃转储"),
                         QCoreApplication::translate("CloudClean", "应用程序崩溃后生成的转储文件（*.dmp）"),
                         {QStringLiteral("{LOCALAPPDATA}/CrashDumps")}, {QStringLiteral("*.dmp")}));

    // ---------------- 系统日志与错误报告 ----------------
    rules.append(dirRule(QStringLiteral("t_cbs_log"), QStringLiteral("sys_logs"),
                         QCoreApplication::translate("CloudClean", "CBS 组件日志"),
                         QCoreApplication::translate("CloudClean", "仅清理归档的 CBS 日志"),
                         {QStringLiteral("{WINDIR}/Logs/CBS")}, {QStringLiteral("CbsPersist_*.log"), QStringLiteral("CbsPersist_*.cab")}));
    rules.append(dirRule(QStringLiteral("t_dism_log"), QStringLiteral("sys_logs"),
                         QCoreApplication::translate("CloudClean", "DISM 日志"),
                         QCoreApplication::translate("CloudClean", "仅清理轮转后的 DISM 日志"),
                         {QStringLiteral("{WINDIR}/Logs/DISM")}, {QStringLiteral("dism.log.bak")}));
    rules.append(dirRule(QStringLiteral("t_wer_archive"), QStringLiteral("sys_logs"),
                         QCoreApplication::translate("CloudClean", "系统错误报告归档"),
                         QCoreApplication::translate("CloudClean", "ProgramData 下已归档的 Windows 错误报告（WER）"),
                         {QStringLiteral("{PROGRAMDATA}/Microsoft/Windows/WER/ReportArchive")}));
    rules.append(dirRule(QStringLiteral("t_wer_queue"), QStringLiteral("sys_logs"),
                         QCoreApplication::translate("CloudClean", "系统错误报告队列"),
                         QCoreApplication::translate("CloudClean", "ProgramData 下排队等待上报的 Windows 错误报告（WER）"),
                         {QStringLiteral("{PROGRAMDATA}/Microsoft/Windows/WER/ReportQueue")}));
    rules.append(dirRule(QStringLiteral("t_wer_user"), QStringLiteral("sys_logs"),
                         QCoreApplication::translate("CloudClean", "用户错误报告"),
                         QCoreApplication::translate("CloudClean", "当前用户的 Windows 错误报告（ReportArchive / ReportQueue）"),
                         {QStringLiteral("{LOCALAPPDATA}/Microsoft/Windows/WER/ReportArchive"),
                          QStringLiteral("{LOCALAPPDATA}/Microsoft/Windows/WER/ReportQueue")}));
    rules.append(dirRule(QStringLiteral("t_minidump"), QStringLiteral("sys_logs"),
                         QCoreApplication::translate("CloudClean", "系统内存转储"),
                         QCoreApplication::translate("CloudClean", "蓝屏时生成的小内存转储文件（*.dmp）"),
                         {QStringLiteral("{WINDIR}/Minidump")}, {QStringLiteral("*.dmp")}));

    // 完整内存转储是 Windows 目录下的单个大文件，用 exactFile 精确限定，避免递归扫描整个 Windows 目录。
    TargetRule memoryDmp;
    memoryDmp.id = QStringLiteral("t_memory_dmp");
    memoryDmp.categoryId = QStringLiteral("sys_logs");
    memoryDmp.name = QCoreApplication::translate("CloudClean", "完整内存转储 (MEMORY.DMP)");
    memoryDmp.description = QCoreApplication::translate("CloudClean", "系统崩溃时生成的完整内存转储文件，体积通常较大");
    memoryDmp.exactFile = resolvePlaceholders(QStringLiteral("{WINDIR}/MEMORY.DMP"), env);
    rules.append(memoryDmp);

    // ---------------- 浏览器缓存 ----------------
    // 只清理 Cache / Code Cache / GPUCache 等可再生的缓存目录；
    // 不触碰 "User Data" 下的书签、密码、Cookie、扩展等用户数据。
    rules.append(dirRule(QStringLiteral("t_chrome_cache"), QStringLiteral("browser"),
                         QCoreApplication::translate("CloudClean", "Google Chrome 缓存"),
                         QCoreApplication::translate("CloudClean", "Chrome 各配置文件的网页缓存与代码缓存（不含书签、密码、Cookie）"),
                         {QStringLiteral("{LOCALAPPDATA}/Google/Chrome/User Data/*/Cache"),
                          QStringLiteral("{LOCALAPPDATA}/Google/Chrome/User Data/*/Code Cache"),
                          QStringLiteral("{LOCALAPPDATA}/Google/Chrome/User Data/*/GPUCache")}));
    rules.append(dirRule(QStringLiteral("t_edge_cache"), QStringLiteral("browser"),
                         QCoreApplication::translate("CloudClean", "Microsoft Edge 缓存"),
                         QCoreApplication::translate("CloudClean", "Edge 各配置文件的网页缓存与代码缓存（不含收藏夹、密码、Cookie）"),
                         {QStringLiteral("{LOCALAPPDATA}/Microsoft/Edge/User Data/*/Cache"),
                          QStringLiteral("{LOCALAPPDATA}/Microsoft/Edge/User Data/*/Code Cache"),
                          QStringLiteral("{LOCALAPPDATA}/Microsoft/Edge/User Data/*/GPUCache")}));
    rules.append(dirRule(QStringLiteral("t_firefox_cache"), QStringLiteral("browser"),
                         QCoreApplication::translate("CloudClean", "Mozilla Firefox 缓存"),
                         QCoreApplication::translate("CloudClean", "Firefox 各配置文件的网页缓存与启动缓存（不含书签、密码、Cookie）"),
                         {QStringLiteral("{LOCALAPPDATA}/Mozilla/Firefox/Profiles/*/cache2"),
                          QStringLiteral("{LOCALAPPDATA}/Mozilla/Firefox/Profiles/*/startupCache")}));

    // Windows.old、升级、更新、传递优化、回收站交由系统处理，不能逐文件破坏其状态。
    // Prefetch 由系统维护。诊断文件可能用于排错，默认不勾选。
    for (TargetRule &rule : rules) {
        rule.recommended = rule.categoryId != "sys_logs" && rule.id != "t_crash_dumps";
        if (rule.categoryId != "browser")
            rule.minimumHours = 24;
    }
    return rules;
}
