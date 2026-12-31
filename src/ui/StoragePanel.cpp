// SPDX-License-Identifier: GPL-3.0-only
#include "ui/StoragePanel.h"
#include "ui/CleanupDialogs.h"
#include "ui/widgets/DialogHeading.h"
#include "ui/widgets/MessageDialog.h"
#include "app/WorkPools.h"
#include <QFutureWatcher>
#include <QPushButton>
#include <QtConcurrent/QtConcurrentRun>

StoragePanel::StoragePanel(const AppConfig &config,QWidget *parent):QFrame(parent),m_config(config)
{
    setObjectName("storageCard");
    Theme::set(this,"QFrame#storageCard { background:#FFFFFF; border:1px solid #ECECEF; border-radius:14px; }");
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(14,9,14,9);
    row->setSpacing(8);
    auto *icon=new QLabel;
    Theme::labelIcon(icon,"disk",22,Theme::kPrimary);
    row->addWidget(icon);
    auto *column=new QVBoxLayout;
    column->setSpacing(1);
    auto *title=new QLabel(QCoreApplication::translate("CloudClean","系统空间管理"));
    Theme::set(title,"color:#1F1F1F; font-size:15px; font-weight:700;");
    column->addWidget(title);
    auto *hint=new QLabel(QCoreApplication::translate("CloudClean","单独确认 · 不参与一键清理"));
    Theme::set(hint,"color:#66666A; font-size:12px;");
    column->addWidget(hint);
    row->addLayout(column,1);
    const auto group=[&](QString name,QList<Option> options) {
        auto *button=new QPushButton(name);
        button->setObjectName("themeToggle");
        button->setCursor(Qt::PointingHandCursor);
        row->addWidget(button);
        connect(button,&QPushButton::clicked,this,[this,name,options]{choose(name,options);});
    };
    using A=StorageActions::Action;
    group(QCoreApplication::translate("CloudClean","Windows 清理"),{
        {A::Disk,QCoreApplication::translate("CloudClean","打开磁盘清理"),QCoreApplication::translate("CloudClean","请在 Windows 中核对更新清理和传递优化文件。清除更新文件可能限制补丁卸载，缓存可能需要重新下载。")},
        {A::Storage,QCoreApplication::translate("CloudClean","打开存储设置"),QCoreApplication::translate("CloudClean","在临时文件中检查旧系统 Windows.old。移除后无法回退到旧版本，旧用户文件也可能丢失。请先备份，谨慎勾选下载文件夹。")}
    });
    group("WinSxS",{
        {A::Components,QCoreApplication::translate("CloudClean","清理旧组件"),QCoreApplication::translate("CloudClean","由 DISM 清理已被替代的组件版本，移除后无法恢复。需要管理员授权，可能耗时较长。请勿关闭计算机。")}
    });
    group(QCoreApplication::translate("CloudClean","休眠"),{
        {A::SleepOff,QCoreApplication::translate("CloudClean","关闭休眠"),QCoreApplication::translate("CloudClean","将移除休眠文件并停用休眠、快速启动和混合睡眠。睡眠期间断电可能丢失未保存的工作。请先保存文件。")},
        {A::SleepOn,QCoreApplication::translate("CloudClean","启用休眠"),QCoreApplication::translate("CloudClean","将重新分配休眠文件，占用系统盘空间。需要管理员授权。")}
    });
    group(QCoreApplication::translate("CloudClean","还原与回收站"),{
        {A::Protection,QCoreApplication::translate("CloudClean","打开系统保护"),QCoreApplication::translate("CloudClean","由 Windows 管理系统还原空间。删除还原点后，无法再用这些还原点恢复系统。")},
        {A::Recycle,QCoreApplication::translate("CloudClean","查看回收站"),QCoreApplication::translate("CloudClean","将打开回收站供你逐项核对。清空后无法再从回收站还原文件。")}
    });
    const auto privacy=QCoreApplication::translate("CloudClean","仅删除当前用户对应的历史记录，原文件保留。备份可能包含隐私文本，可从注册表备份还原。资源管理器可能需刷新。");
    group(QCoreApplication::translate("CloudClean","隐私记录"),{
        {A::RunHistory,QCoreApplication::translate("CloudClean","清除运行记录"),privacy},
        {A::SearchHistory,QCoreApplication::translate("CloudClean","清除资源管理器搜索记录"),privacy}
    });
    connect(this,&StoragePanel::activityChanged,hint,[hint,idle=hint->text()](bool running) {
        hint->setText(running ? QCoreApplication::translate("CloudClean","正在执行，请稍候…") : idle);
    });
}

void StoragePanel::choose(const QString &title,const QList<Option> &options)
{
    QDialog dialog(this);
    Theme::attach(&dialog);
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(520);
    auto *layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(22,18,22,18);
    layout->setSpacing(14);
    layout->addLayout(DialogHeading::create(&dialog,title,"disk"));
    const bool preview=m_config.sandbox || m_config.env.sandbox;
    if (preview) layout->addWidget(new QLabel(QCoreApplication::translate("CloudClean","沙盒中仅供预览")));
    int index=-1;
    for (int i=0;i<options.size();++i) {
        auto *label=new QLabel(options[i].impact);
        label->setWordWrap(true);
        layout->addWidget(label);
        auto *button=new QPushButton(options[i].label);
        button->setObjectName("pillGhost");
        button->setAutoDefault(false);
        button->setEnabled(!preview);
        layout->addWidget(button,0,Qt::AlignLeft);
        connect(button,&QPushButton::clicked,&dialog,[&dialog,&index,i]{index=i;dialog.accept();});
    }
    auto *cancel=new QPushButton(QCoreApplication::translate("CloudClean","取消"));
    cancel->setObjectName("pillSoft");
    cancel->setDefault(true);
    layout->addWidget(cancel,0,Qt::AlignRight);
    connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    if (dialog.exec()==QDialog::Accepted && index>=0 && !preview) execute(options[index]);
}

void StoragePanel::execute(const Option &option)
{
    if (!CleanupDialogs::confirmAction(this,m_config.appDataDir+"/settings.ini",option.label,option.impact)) return;
    // UAC 和外部进程等待放到后台。仅系统委托窗口启动成功时不显示结果。
    auto *task=new QFutureWatcher<QString>(this);
    connect(task,&QFutureWatcher<QString>::finished,this,[this,task,label=option.label] {
        const auto result=task->result();
        task->deleteLater();
        emit activityChanged(false);
        if (!result.isEmpty()) MessageDialog::info(this,label,result);
    });
    emit activityChanged(true);
    task->setFuture(QtConcurrent::run(WorkPools::pages(),[action=option.action,config=m_config] {
        return StorageActions::execute(action,config);
    }));
}
