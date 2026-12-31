// SPDX-License-Identifier: GPL-3.0-only
#include "core/ExtraCleanRules.h"
#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>

QString CleanRules::riskName(CleanRisk risk)
{
    switch (risk) {
    case CleanRisk::Recommended: return QCoreApplication::translate("CloudClean","推荐清理");
    case CleanRisk::Review: return QCoreApplication::translate("CloudClean","谨慎清理");
    case CleanRisk::Deep: return QCoreApplication::translate("CloudClean","深度清理");
    case CleanRisk::System: return QCoreApplication::translate("CloudClean","系统管理");
    }
    return {};
}

bool CleanRules::allows(const TargetRule &rule,const QString &name)
{
    if (name.isEmpty() || name.contains('/') || name.contains('\\') || name.contains(':')
        || rule.risk==CleanRisk::System) return false;
    if (!rule.exactFile.isEmpty()) return name.compare("MEMORY.DMP",Qt::CaseInsensitive)==0;
    if (!rule.nameFilters.isEmpty()) return QDir::match(rule.nameFilters,name);

    // Temp 中也可能有文档、解压后的程序等；未知文件名默认保留。
    const auto lower=name.toLower();
    if (rule.categoryId=="sys_temp" || rule.id=="t_user_temp" || rule.id=="t_package_temp")
        return lower.endsWith(".tmp") || lower.endsWith(".temp") || lower.endsWith(".log") || lower.endsWith(".cache");
    if (rule.id=="t_shaders") return lower.endsWith(".bin") || lower.endsWith(".cache");
    if (rule.id.startsWith("t_wer_"))
        return lower.endsWith(".wer") || lower.endsWith(".dmp") || lower.endsWith(".zip") || lower.endsWith(".cab");
    if (rule.categoryId=="browser" || rule.categoryId=="apps") {
        // 专用缓存目录仍须验证文件格式。排除数据库、会话、媒体原件和可执行文件。
        static const QRegularExpression cache(
            R"(^(?:index|the-real-index|data_[0-9]+|f_[a-f0-9]{6,}|[a-f0-9]{16,64}(?:_[0-9s]+)?|.+\.(?:bin|cache))$)");
        return cache.match(lower).hasMatch();
    }
    return false;
}

void ExtraCleanRules::append(QVector<TargetRule> &rules,const CleanEnvironment &env)
{
    // 规则仅使用固定子目录。通配符只能匹配一个目录段，不读取应用配置提供的任意路径。
    const auto add=[&](QString id,QString category,QString name,QStringList patterns,QStringList filters,
                       CleanRisk risk,QString impact,bool recursive=false,int hours=24) {
        TargetRule r;
        r.id=id; r.categoryId=category; r.name=name; r.risk=risk;
        r.impact=impact; r.description=impact; r.minimumHours=hours;
        r.recursive=recursive; r.nameFilters=filters;
        for (const auto &pattern:patterns) {
            const auto path=CleanRules::resolvePlaceholders(pattern,env);
            if (!path.isEmpty() && path.startsWith(env.root,Qt::CaseInsensitive)) r.pathPatterns<<path;
        }
        rules.append(r);
    };
    const auto caution=CleanRisk::Review;
    const auto reload=QCoreApplication::translate("CloudClean","下次使用时会重新生成缓存，首次加载可能变慢或消耗流量。");
    const auto logs=QCoreApplication::translate("CloudClean","删除旧日志后将无法用它们排查历史故障。");
    const auto packages=QCoreApplication::translate("CloudClean","离线构建可能受影响，下次安装可能需要重新下载。保留已安装的依赖。");
    add("t_icons","user_temp",QCoreApplication::translate("CloudClean","资源管理器图标缓存"),
        {"{LOCALAPPDATA}/Microsoft/Windows/Explorer"},{"iconcache_*.db"},caution,
        QCoreApplication::translate("CloudClean","图标需要重新生成，可能暂时显示为空白。不会关闭资源管理器。"));
    add("t_update_logs","sys_logs",QCoreApplication::translate("CloudClean","Windows 更新归档日志"),
        {"{WINDIR}/Logs/WindowsUpdate"},{"WindowsUpdate.*.etl"},CleanRisk::Deep,logs,false,168);
    add("t_cbs_bak","sys_logs",QCoreApplication::translate("CloudClean","组件服务旧日志"),
        {"{WINDIR}/Logs/CBS"},{"CbsPersist_*.bak"},CleanRisk::Deep,logs);
    add("t_recent","privacy",QCoreApplication::translate("CloudClean","最近文档快捷方式"),
        {"{ROAMING}/Microsoft/Windows/Recent"},{"*.lnk"},caution,
        QCoreApplication::translate("CloudClean","移除最近访问记录中的快捷方式，无法从这里再次打开。原文档不受影响。"));
    auto chromium=[&](const QString &id,const QString &name,const QString &root) {
        add(id,"browser",name, {root+"/Cache",root+"/Code Cache",root+"/GPUCache"},{},
            CleanRisk::Recommended,reload,true);
    };
    chromium("t_brave",QCoreApplication::translate("CloudClean","Brave 网页缓存"),"{LOCALAPPDATA}/BraveSoftware/Brave-Browser/User Data/*");
    chromium("t_vivaldi",QCoreApplication::translate("CloudClean","Vivaldi 网页缓存"),"{LOCALAPPDATA}/Vivaldi/User Data/*");
    chromium("t_opera",QCoreApplication::translate("CloudClean","Opera 网页缓存"),"{LOCALAPPDATA}/Opera Software/Opera Stable");
    const auto app=[&](QString id,QString name,QStringList roots) {
        QStringList paths;
        for (const auto &root:roots) paths<<root+"/Cache"<<root+"/Code Cache"<<root+"/GPUCache";
        add(id,"apps",name,paths,{},caution,reload,true);
    };
    app("t_wechat",QCoreApplication::translate("CloudClean","微信网页缓存"),{"{ROAMING}/Tencent/WeChat/All Users/Cef","{LOCALAPPDATA}/Tencent/WeChat/All Users/Cef","{ROAMING}/Tencent/xwechat/Default"});
    app("t_qq",QCoreApplication::translate("CloudClean","QQ 界面缓存"),{"{ROAMING}/Tencent/QQ","{ROAMING}/QQ","{ROAMING}/Tencent/QQNT"});
    app("t_steam",QCoreApplication::translate("CloudClean","Steam 网页缓存"),{"{LOCALAPPDATA}/Steam/htmlcache","{LOCALAPPDATA}/Steam/htmlcache/Default"});
    app("t_code",QCoreApplication::translate("CloudClean","VS Code 界面缓存"),{"{ROAMING}/Code","{ROAMING}/Code - Insiders"});
    app("t_teams",QCoreApplication::translate("CloudClean","Teams 网页缓存"),{"{ROAMING}/Microsoft/Teams"});
    app("t_discord",QCoreApplication::translate("CloudClean","Discord 界面缓存"),{"{ROAMING}/discord"});
    add("t_adobe","apps",QCoreApplication::translate("CloudClean","Adobe 媒体缓存"),
        {"{ROAMING}/Adobe/Common/Media Cache Files"},{"*.pek","*.cfa"},caution,reload);
    add("t_npm","developer",QCoreApplication::translate("CloudClean","npm 旧日志"),{"{LOCALAPPDATA}/npm-cache/_logs","{ROAMING}/npm-cache/_logs"},{"*-debug-*.log","*-debug.log"},caution,logs);
    add("t_pip","developer",QCoreApplication::translate("CloudClean","pip 下载缓存"),{"{LOCALAPPDATA}/pip/Cache/http-v2"},{"*.body"},caution,packages,true);
    add("t_nuget","developer",QCoreApplication::translate("CloudClean","NuGet HTTP 缓存"),{"{LOCALAPPDATA}/NuGet/v3-cache"},{"*.dat"},caution,packages,true);
    add("t_gradle","developer",QCoreApplication::translate("CloudClean","Gradle 后台进程日志"),{"{HOME}/.gradle/daemon/*"},{"daemon-*.out.log"},caution,logs);
    add("t_maven","developer",QCoreApplication::translate("CloudClean","Maven 下载失败标记"),{"{HOME}/.m2/repository"},{"*.lastUpdated"},caution,
        QCoreApplication::translate("CloudClean","仅移除失败标记，下次构建可能重试下载。保留本地仓库里的依赖。"),true);
}
