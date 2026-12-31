// SPDX-License-Identifier: GPL-3.0-only
#include "core/AppCacheRules.h"
#include "core/FileSafety.h"
#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>

namespace {
// 只展开一层配置目录。普通用户文件夹即使含有 Cache 子目录也不能成为清理根。
QStringList profiles(const QString &base,const QRegularExpression &names)
{
    QStringList result;
    if (!FileSafety::plainPath(base)) return result;
    const auto dirs=QDir(base).entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::Unsorted);
    for (const auto &name:dirs)
        if (names.match(name).hasMatch() && FileSafety::plainPath(base+"/"+name))
            result.append(base+"/"+name);
    return result;
}

// Chromium 网络缓存有旧版、Cache_Data 和简单缓存三种布局。拒绝对子树递归，
// 特别是 Service Worker、IndexedDB、Local Storage、离线内容和下载目录。
void addWebCache(QStringList &paths,const QString &profile)
{
    for (const auto *leaf:{"/Cache","/Cache/Cache_Data","/Code Cache/js","/Code Cache/wasm",
                           "/Code Cache/webui_js","/GPUCache","/DawnCache","/DawnGraphiteCache",
                           "/DawnWebGPUCache"}) {
        const auto dir=profile+leaf;
        paths<<dir;
        if (dir.endsWith("/Cache_Data") || dir.contains("/Code Cache/") || dir.endsWith("/Cache"))
            paths<<dir+"/index-dir";
    }
}
}

bool AppCacheRules::allows(const TargetRule &rule,const QString &name)
{
    // 不接收通用 .bin/.cache、裸媒体哈希或任意扩展名。删除前由 CleanEngine 再次校验。
    static const QRegularExpression chromium(
        R"(\A(?:index|the-real-index|data_[0-3]|f_[0-9a-f]{6,8}|[0-9a-f]{16}_[01s])\z)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression firefox(
        R"(\A(?:[0-9a-f]{40}|startupCache\.[48]\.(?:little|big))\z)",
        QRegularExpression::CaseInsensitiveOption);
    return (rule.id=="t_firefox_cache" ? firefox : chromium).match(name).hasMatch();
}

void AppCacheRules::append(QVector<TargetRule> &rules,const CleanEnvironment &env)
{
    const auto web=QCoreApplication::translate("CloudClean","仅清理超过 24 小时的网页、代码和图形缓存。保留书签、密码、Cookie、历史记录和离线站点数据。");
    const auto app=QCoreApplication::translate("CloudClean","仅清理超过 24 小时的界面缓存。请先退出软件，下次打开可能需要重新加载。");
    const auto chat=QCoreApplication::translate("CloudClean","请先退出聊天软件。仅清理超过 24 小时的网页和界面缓存，保留聊天记录、图片、语音、收发文件和登录数据。");
    const auto resolve=[&](const QString &pattern) {
        const auto dir=CleanRules::resolvePlaceholders(pattern,env);
        return dir.startsWith(env.root,Qt::CaseInsensitive) && !dir.contains('*') ? dir : QString();
    };
    const auto add=[&](const QString &id,const QString &name,const QString &description,
                       const QStringList &paths,bool browser) {
        if (paths.isEmpty()) return;
        TargetRule rule;
        rule.id=id;
        rule.name=name;
        rule.description=rule.impact=description;
        rule.categoryId=browser ? "browser" : "apps";
        rule.risk=browser ? CleanRisk::Recommended : CleanRisk::Review;
        rule.minimumHours=24;
        rule.recursive=false;
        rule.pathPatterns=paths;
        rules.append(rule);
    };

    const auto browser=[&](const QString &id,const QString &name,const QStringList &roots,bool opera=false) {
        QStringList paths;
        static const QRegularExpression profile(R"(\A(?:Default|Profile [0-9]+|Guest Profile)\z)");
        for (const auto &pattern:roots) {
            const auto base=resolve(pattern);
            if (base.isEmpty() || !FileSafety::plainPath(base)) continue;
            if (opera) addWebCache(paths,base);
            for (const auto &dir:profiles(base,profile)) addWebCache(paths,dir);
            for (const auto *leaf:{"/ShaderCache","/ShaderCache/GPUCache","/GrShaderCache","/GraphiteDawnCache"})
                paths<<base+leaf;
        }
        add(id,name,web,paths,true);
    };
    browser("t_chrome_cache",QCoreApplication::translate("CloudClean","Google Chrome 缓存"),
            {"{LOCALAPPDATA}/Google/Chrome/User Data","{LOCALAPPDATA}/Google/Chrome Beta/User Data",
             "{LOCALAPPDATA}/Google/Chrome SxS/User Data"});
    browser("t_edge_cache",QCoreApplication::translate("CloudClean","Microsoft Edge 缓存"),
            {"{LOCALAPPDATA}/Microsoft/Edge/User Data","{LOCALAPPDATA}/Microsoft/Edge Beta/User Data",
             "{LOCALAPPDATA}/Microsoft/Edge Dev/User Data"});
    browser("t_brave",QCoreApplication::translate("CloudClean","Brave 网页缓存"),{"{LOCALAPPDATA}/BraveSoftware/Brave-Browser/User Data"});
    browser("t_vivaldi",QCoreApplication::translate("CloudClean","Vivaldi 网页缓存"),{"{LOCALAPPDATA}/Vivaldi/User Data"});
    browser("t_opera",QCoreApplication::translate("CloudClean","Opera 网页缓存"),
            {"{LOCALAPPDATA}/Opera Software/Opera Stable","{LOCALAPPDATA}/Opera Software/Opera GX Stable"},true);
    browser("t_qqbrowser",QCoreApplication::translate("CloudClean","QQ 浏览器缓存"),
            {"{LOCALAPPDATA}/Tencent/QQBrowser/User Data","{ROAMING}/Tencent/QQBrowser/User Data"});
    browser("t_360se",QCoreApplication::translate("CloudClean","360 安全浏览器缓存"),
            {"{ROAMING}/360se6/User Data","{LOCALAPPDATA}/360se6/User Data"});
    browser("t_360chrome",QCoreApplication::translate("CloudClean","360 极速浏览器缓存"),
            {"{LOCALAPPDATA}/360Chrome/Chrome/User Data","{LOCALAPPDATA}/360ChromeX/Chrome/User Data"});
    QStringList firefox;
    for (const auto &dir:profiles(resolve("{LOCALAPPDATA}/Mozilla/Firefox/Profiles"),
                                  QRegularExpression(R"(\A[a-zA-Z0-9]+\..+\z)")))
        firefox<<dir+"/cache2/entries"<<dir+"/startupCache";
    add("t_firefox_cache",QCoreApplication::translate("CloudClean","Mozilla Firefox 缓存"),
        QCoreApplication::translate("CloudClean","Firefox 各配置文件的网页缓存与启动缓存（不含书签、密码、Cookie）"),firefox,true);

    const auto software=[&](const QString &id,const QString &name,const QStringList &roots,bool messenger=false) {
        QStringList paths;
        for (const auto &pattern:roots) {
            const auto base=resolve(pattern);
            if (base.isEmpty() || !FileSafety::plainPath(base)) continue;
            addWebCache(paths,base);
        }
        add(id,name,messenger ? chat : app,paths,false);
    };
    // 微信 4 的 Radium 按网页容器隔离。绝不遍历 xwechat_files、WeChat Files、
    // Tencent Files、nt_qq 数据库或按账号存放的消息、表情、附件与小程序存储。
    QStringList wechat{"{ROAMING}/Tencent/WeChat/All Users/Cef","{LOCALAPPDATA}/Tencent/WeChat/All Users/Cef",
                       "{ROAMING}/Tencent/WeChat/All Users/Cef/Default","{ROAMING}/Tencent/xwechat/Default"};
    wechat+=profiles(resolve("{ROAMING}/Tencent/xwechat/radium/web/profiles"),
                     QRegularExpression(R"(\A(?:web_shell|(?:game|multitab|webview)(?:_[0-9a-fA-F]{8,64})?)\z)"));
    software("t_wechat",QCoreApplication::translate("CloudClean","微信网页缓存"),wechat,true);
    software("t_qq",QCoreApplication::translate("CloudClean","QQ 界面缓存"),
             {"{ROAMING}/Tencent/QQ","{ROAMING}/QQ","{ROAMING}/Tencent/QQNT","{ROAMING}/QQNT",
              "{ROAMING}/nt_qq","{ROAMING}/Tencent/QQ/Default","{LOCALAPPDATA}/Tencent/QQ/Default"},true);
    software("t_steam",QCoreApplication::translate("CloudClean","Steam 网页缓存"),{"{LOCALAPPDATA}/Steam/htmlcache","{LOCALAPPDATA}/Steam/htmlcache/Default"});
    software("t_code",QCoreApplication::translate("CloudClean","VS Code 界面缓存"),{"{ROAMING}/Code","{ROAMING}/Code - Insiders"});
    software("t_teams",QCoreApplication::translate("CloudClean","Teams 网页缓存"),
             {"{ROAMING}/Microsoft/Teams","{LOCALAPPDATA}/Packages/MSTeams_8wekyb3d8bbwe/LocalCache/Microsoft/MSTeams/EBWebView/Default"},true);
    software("t_discord",QCoreApplication::translate("CloudClean","Discord 界面缓存"),{"{ROAMING}/discord","{ROAMING}/discordptb","{ROAMING}/discordcanary"},true);
    software("t_slack",QCoreApplication::translate("CloudClean","Slack 界面缓存"),{"{ROAMING}/Slack"},true);
    software("t_cursor",QCoreApplication::translate("CloudClean","Cursor 界面缓存"),{"{ROAMING}/Cursor"});
    software("t_obsidian",QCoreApplication::translate("CloudClean","Obsidian 界面缓存"),{"{ROAMING}/obsidian"});
    software("t_notion",QCoreApplication::translate("CloudClean","Notion 界面缓存"),{"{ROAMING}/Notion"});
}
