#include <QCoreApplication>
#include "ui/AboutPage.h"
#include <QPushButton>
#include "core/ReleaseClient.h"
#include <QIcon>

#include "app/IconProvider.h"
#include "app/Theme.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

AboutPage::AboutPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("pageRoot"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    root->addWidget(scroll);

    auto *content = new QWidget();
    Theme::set(content,QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(32, 24, 24, 24);
    layout->setSpacing(14);

    // ---------------- 品牌卡片 ----------------
    auto *hero = new QFrame(content);
    hero->setObjectName(QStringLiteral("aboutHero"));
    Theme::set(hero,QStringLiteral(
        "QFrame#aboutHero { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #E0343C, stop:0.52 #EC4141, stop:1 #F46A6E);"
        " border-radius: 16px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *heroLayout = new QHBoxLayout(hero);
    heroLayout->setContentsMargins(26, 24, 26, 24);
    heroLayout->setSpacing(18);

    auto *logo = new QLabel(hero);
    logo->setFixedSize(64, 64);
    logo->setAlignment(Qt::AlignCenter);
    logo->setPixmap(QIcon(":/brand/cloudclean.ico").pixmap(56,56));
    Theme::set(logo,QStringLiteral("background: #FFFFFF; border-radius: 32px;"));
    heroLayout->addWidget(logo, 0, Qt::AlignVCenter);

    auto *heroText = new QVBoxLayout();
    heroText->setSpacing(6);
    auto *titleRow = new QHBoxLayout();
    titleRow->setSpacing(10);
    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "云净清理 CloudClean"), hero);
    Theme::set(title,QStringLiteral("color: #FFFFFF; font-size: 24px; font-weight: 700;"));
    auto *version = new QLabel("v" + ReleaseClient::version() + "  Windows", hero);
    Theme::set(version,QStringLiteral(
        "background: rgba(255,255,255,0.20); color: #FFFFFF; border-radius: 9px; padding: 2px 10px; font-size: 11px;"));
    titleRow->addWidget(title);
    titleRow->addWidget(version, 0, Qt::AlignVCenter);
    titleRow->addStretch(1);
    heroText->addLayout(titleRow);

    auto *desc = new QLabel(QCoreApplication::translate("CloudClean", "清理系统盘与无效注册表项，卸载桌面软件，查看硬件信息。\n"
                                           "先看清每一项将被清理的文件夹与文件，再由你决定清理什么。"),
                            hero);
    desc->setWordWrap(true);
    Theme::set(desc,QStringLiteral("color: rgba(255,255,255,0.90); font-size: 13px;"));
    heroText->addWidget(desc);
    heroLayout->addLayout(heroText, 1);
    layout->addWidget(hero);
    auto *check = new QPushButton(QCoreApplication::translate("CloudClean","检查更新"),content);
    check->setObjectName("pillGhost");
    connect(check,&QPushButton::clicked,this,&AboutPage::checkRequested);
    layout->addWidget(check,0,Qt::AlignRight);

    // ---------------- 功能卡片（2×2） ----------------
    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(14);
    grid->addWidget(buildFeatureCard(QStringLiteral("clean"), QCoreApplication::translate("CloudClean", "垃圾清理"),
                                     QCoreApplication::translate("CloudClean", "检查临时文件、浏览器缓存、缩略图与诊断信息。更新缓存、旧系统和回收站请通过 Windows 存储设置管理。"),
                                     content), 0, 0);
    grid->addWidget(buildFeatureCard(QStringLiteral("registry"), QCoreApplication::translate("CloudClean", "注册表清理"),
                                     QCoreApplication::translate("CloudClean", "检测无效卸载项、失效启动项、丢失的共享 DLL 注册、失效的 App Paths 与 MuiCache。删除前自动导出 .reg 备份并生成索引，可随时恢复。"),
                                     content), 0, 1);
    grid->addWidget(buildFeatureCard(QStringLiteral("chip"), QCoreApplication::translate("CloudClean", "硬件信息"),
                                     QCoreApplication::translate("CloudClean", "概览页展示整机型号与实时 CPU / 内存占用，点击任意一行或子标签可查看处理器、内存条、显卡、声卡、网卡、主板、显示器、硬盘与 Systeminfo 详情。"),
                                     content), 1, 0);
    grid->addWidget(buildFeatureCard(QStringLiteral("shield"), QCoreApplication::translate("CloudClean", "安全与解耦"),
                                     QCoreApplication::translate("CloudClean", "只删除扫描清单中且被勾选的文件，拒绝符号链接与越界路径，被占用的文件自动跳过并如实报告；核心逻辑、后台线程与界面分层独立，便于后续扩展规则。"),
                                     content), 1, 1);
    grid->addWidget(buildFeatureCard("folder", QCoreApplication::translate("CloudClean", "大文件查找"),
                                     QCoreApplication::translate("CloudClean", "在系统盘或指定目录中按大小筛选文件，双击定位。"), content), 2, 0);
    grid->addWidget(buildFeatureCard("apps", QCoreApplication::translate("CloudClean", "软件卸载"),
                                     QCoreApplication::translate("CloudClean", "支持普通、静默和强制卸载，逐项预览残留文件、快捷方式及注册表记录。"), content), 2, 1);
    layout->addLayout(grid);

    // ---------------- 技术与说明 ----------------
    auto *notes = new QFrame(content);
    notes->setObjectName(QStringLiteral("aboutNotes"));
    Theme::set(notes,QStringLiteral(
        "QFrame#aboutNotes { background: #FFFFFF; border: 1px solid #ECECEF; border-radius: 14px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *notesLayout = new QVBoxLayout(notes);
    notesLayout->setContentsMargins(22, 18, 22, 18);
    notesLayout->setSpacing(8);
    auto *notesTitle = new QLabel(QCoreApplication::translate("CloudClean", "技术与说明"), notes);
    Theme::set(notesTitle,QStringLiteral("color: #1F1F1F; font-size: 14px; font-weight: 700;"));
    notesLayout->addWidget(notesTitle);

    const QStringList bullets = {
        QCoreApplication::translate("CloudClean", "技术栈：C++17 + Qt 6.12.0（MinGW 64 位），界面全部使用 Qt Widgets 与内联 SVG 图标绘制，无第三方运行时依赖。"),
        QCoreApplication::translate("CloudClean", "清理规则：规则表位于 src/core/CleanRules.cpp，所有规则只删除文件、不删除目标根目录，不触碰文档、程序安装目录与浏览器书签 / 密码 / Cookie。"),
        QCoreApplication::translate("CloudClean", "注册表判定：采用保守策略，仅当命令指向的绝对路径文件确认不存在、且无有效安装目录或图标时才判定为无效；MSI 安装项一律跳过。"),
        QCoreApplication::translate("CloudClean", "硬件数据源：WMI（ROOT\\CIMV2）、Win32 API、CPUID 指令、注册表 EDID 解析；实时占用率通过 GetSystemTimes / GlobalMemoryStatusEx 采样。"),
        QCoreApplication::translate("CloudClean", "扫描、历史和备份保留在本机。更新检查会访问 GitHub，不上传扫描结果。启动检查默认关闭，可在设置中开启。"),
    };
    for (const QString &bullet : bullets) {
        auto *label = new QLabel(QStringLiteral("· ") + bullet, notes);
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
        Theme::set(label,QStringLiteral("color: #5E5E63; font-size: 12px;"));
        notesLayout->addWidget(label);
    }
    layout->addWidget(notes);
    layout->addStretch(1);

    scroll->setWidget(content);
}

QWidget *AboutPage::buildFeatureCard(const QString &icon, const QString &title, const QString &description, QWidget *parent)
{
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("featureCard"));
    Theme::set(card,QStringLiteral(
        "QFrame#featureCard { background: #FFFFFF; border: 1px solid #ECECEF; border-radius: 14px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(8);

    auto *tile = new QLabel(card);
    tile->setFixedSize(40, 40);
    tile->setAlignment(Qt::AlignCenter);
    Theme::labelIcon(tile, icon, 20, Theme::kPrimary);
    Theme::set(tile,QStringLiteral("background: #FFF1F1; border-radius: 11px;"));
    layout->addWidget(tile);

    auto *titleLabel = new QLabel(title, card);
    Theme::set(titleLabel,QStringLiteral("color: #1F1F1F; font-size: 15px; font-weight: 700;"));
    layout->addWidget(titleLabel);

    auto *descLabel = new QLabel(description, card);
    descLabel->setWordWrap(true);
    descLabel->setTextFormat(Qt::PlainText);
    Theme::set(descLabel,QStringLiteral("color: #6C6C71; font-size: 12px;"));
    layout->addWidget(descLabel, 1);
    return card;
}
