// SPDX-License-Identifier: GPL-3.0-only
#include "ui/StoragePanel.h"
#include "ui/CleanupDialogs.h"
#include "app/WorkPools.h"
#include "app/Theme.h"
#include "core/Format.h"
#include <QApplication>
#include <QDir>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QMap>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QtConcurrent/QtConcurrentRun>
#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace {
QPushButton *makeButton(const QString &text)
{
    auto *button=new QPushButton(text);
    button->setObjectName("themeToggle");
    button->setCursor(Qt::PointingHandCursor);
    return button;
}
QLabel *label(const QString &text,bool secondary=false)
{
    auto *item=new QLabel(text);
    item->setTextFormat(Qt::PlainText);
    Theme::set(item,secondary ? "color:#66666A; font-size:12px; background:transparent;"
                              : "color:#1F1F1F; font-size:14px; font-weight:600; background:transparent;");
    return item;
}
}

StoragePanel::StoragePanel(const AppConfig &config,QWidget *parent):QFrame(parent),m_config(config)
{
    setObjectName("storageView");
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(28,20,28,18);
    layout->setSpacing(10);
    auto *top=new QHBoxLayout;
    auto *title=label(QCoreApplication::translate("CloudClean","系统空间管理"));
    Theme::set(title,"font-size:23px; font-weight:700; color:#1F1F1F;");
    top->addWidget(title,1);
    m_admin=makeButton(QCoreApplication::translate("CloudClean","管理员分析"));
    m_admin->setVisible(!config.sandbox && !config.env.sandbox && !StorageSpace::elevated());
    connect(m_admin,&QPushButton::clicked,this,&StoragePanel::openAdmin);
    m_reload=makeButton(QCoreApplication::translate("CloudClean","刷新占用"));
    connect(m_reload,&QPushButton::clicked,this,&StoragePanel::refresh);
    m_back=makeButton(parent ? QCoreApplication::translate("CloudClean","返回垃圾清理") : QCoreApplication::translate("CloudClean","关闭窗口"));
    connect(m_back,&QPushButton::clicked,this,&StoragePanel::back);
    top->addWidget(m_admin);
    top->addWidget(m_reload);
    top->addWidget(m_back);
    layout->addLayout(top);
    auto *hint=label(QCoreApplication::translate("CloudClean","按项目单独管理，数据可能重叠，请勿相加。≤ 表示估算上限，实际释放量可能更少。"),true);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto *scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *paper=new QFrame;
    paper->setObjectName("storageRows");
    Theme::set(paper,"QFrame#storageRows { background:#FFFFFF; border:1px solid #ECECEF; border-radius:14px; }");
    scroll->setWidget(paper);
    layout->addWidget(scroll,1);
    auto *grid=new QGridLayout(paper);
    grid->setContentsMargins(18,15,18,15);
    grid->setHorizontalSpacing(20);
    grid->setVerticalSpacing(7);
    grid->setColumnMinimumWidth(1,116);
    grid->setColumnMinimumWidth(2,126);
    grid->setColumnStretch(0,1);
    grid->addWidget(label(QCoreApplication::translate("CloudClean","管理项目"),true),0,0);
    grid->addWidget(label(QCoreApplication::translate("CloudClean","当前占用"),true),0,1,Qt::AlignRight);
    grid->addWidget(label(QCoreApplication::translate("CloudClean","预计可释放"),true),0,2,Qt::AlignRight);
    grid->addWidget(label(QCoreApplication::translate("CloudClean","操作"),true),0,3,Qt::AlignCenter);
    const QMap<Action,QString> glyphs{
        {Action::Disk,"windows"},{Action::Delivery,"wifi"},{Action::Storage,"folder"},
        {Action::Components,"apps"},{Action::SleepOff,"battery"},{Action::Protection,"shield"},
        {Action::Recycle,"recycle"},{Action::RunHistory,"history"},{Action::SearchHistory,"search"}};
    const auto add=[&](Action action,const QString &name,const QString &verb,const QString &impact) {
        const int index=m_rows.size(),line=index*3+1;
        auto *divider=new QFrame;
        divider->setFixedHeight(1);
        Theme::set(divider,"background:#ECECEF;");
        grid->addWidget(divider,line,0,1,4);
        Row row{action,name,impact,label("—"),label("—"),label({},true),makeButton(verb),{}};
        row.note->setWordWrap(true);
        row.button->setEnabled(false);
        row.button->setAccessibleName(name+" "+verb);
        row.button->setToolTip(impact);
        auto *heading=label(name);
        heading->setToolTip(impact);
        auto *icon=new QLabel;
        Theme::labelIcon(icon,glyphs.value(action),19,Theme::kPrimary);
        icon->setFixedSize(34,34);
        icon->setAlignment(Qt::AlignCenter);
        Theme::set(icon,"background:#FFF1F1; border-radius:10px;");
        auto *item=new QHBoxLayout;
        item->setSpacing(12);
        item->addWidget(icon);
        auto *text=new QVBoxLayout;
        text->setSpacing(3);
        text->addWidget(heading);
        text->addWidget(row.note);
        item->addLayout(text,1);
        grid->addLayout(item,line+1,0,2,1);
        Theme::set(row.estimate,"color:#EC4141; font-size:14px; font-weight:600; background:transparent;");
        Theme::set(row.button,"QPushButton:disabled { color:#7A7A7E; border:1px solid #ECECEF; background:#F7F7F8; }");
        grid->addWidget(row.used,line+1,1,2,1,Qt::AlignRight|Qt::AlignVCenter);
        grid->addWidget(row.estimate,line+1,2,2,1,Qt::AlignRight|Qt::AlignVCenter);
        grid->addWidget(row.button,line+1,3,2,1);
        connect(row.button,&QPushButton::clicked,this,[this,index]{run(index);});
        m_rows.append(row);
    };
    const auto clean=QCoreApplication::translate("CloudClean","清理此项");
    add(Action::Disk,QCoreApplication::translate("CloudClean","Windows 更新清理"),clean,
        QCoreApplication::translate("CloudClean","仅清理 Windows 判定可移除的旧更新，部分更新可能无法再卸载。"));
    add(Action::Delivery,QCoreApplication::translate("CloudClean","传递优化缓存"),clean,
        QCoreApplication::translate("CloudClean","移除传递优化缓存后，Windows 可能需要重新下载内容。"));
    add(Action::Storage,QCoreApplication::translate("CloudClean","旧系统文件 · Windows.old"),clean,
        QCoreApplication::translate("CloudClean","将丢失旧系统回退能力，旧用户目录中的个人文件也可能丢失。请先备份。"));
    add(Action::Components,QCoreApplication::translate("CloudClean","WinSxS 组件存储"),clean,
        QCoreApplication::translate("CloudClean","仅清理已被替代的组件版本，不重置组件基线。请勿中断或关闭计算机。"));
    add(Action::SleepOff,QCoreApplication::translate("CloudClean","系统休眠文件"),QCoreApplication::translate("CloudClean","关闭休眠"),
        QCoreApplication::translate("CloudClean","关闭休眠将影响快速启动和混合睡眠。请保存工作，以免睡眠期间断电导致数据丢失。"));
    add(Action::Protection,QCoreApplication::translate("CloudClean","系统还原点"),QCoreApplication::translate("CloudClean","移除最早一个"),
        QCoreApplication::translate("CloudClean","仅移除上面列出的最早还原点，无法再恢复到该状态。始终保留最新还原点。"));
    add(Action::Recycle,QCoreApplication::translate("CloudClean","系统盘回收站"),QCoreApplication::translate("CloudClean","清空回收站"),
        QCoreApplication::translate("CloudClean","将永久删除当前用户在系统盘回收站中的所有项目，无法撤销。"));
    const auto privacy=QCoreApplication::translate("CloudClean","仅清除当前用户的对应历史记录，保留原文件。注册表备份可能含隐私信息。");
    add(Action::RunHistory,QCoreApplication::translate("CloudClean","运行记录"),clean,privacy);
    add(Action::SearchHistory,QCoreApplication::translate("CloudClean","资源管理器搜索记录"),clean,privacy);
    grid->setRowStretch(m_rows.size()*3+1,1);
    // 先查快速项目，再启动更新和组件分析。显示顺序与后台执行顺序解耦。
    for (auto action:{Action::SleepOff,Action::Recycle,Action::RunHistory,Action::SearchHistory,
                      Action::Protection,Action::Delivery,Action::Storage,Action::Disk,Action::Components}) {
        for (int i=0;i<m_rows.size();++i)
            if (m_rows[i].action==action) m_order<<i;
    }
    m_progress=new QProgressBar;
    m_progress->setFixedHeight(5);
    m_progress->setTextVisible(false);
    m_progress->hide();
    layout->addWidget(m_progress);
    m_result=label({},true);
    m_result->setWordWrap(true);
    m_result->setObjectName("storageResult");
    layout->addWidget(m_result);
}

void StoragePanel::busy(bool value)
{
    m_running=value;
    const bool admin=StorageSpace::elevated();
    for (auto &row:m_rows) {
        // 独立项目完成分析即可操作。更新、旧系统与组件清理需等维护处理器空闲。
        const bool independent=row.action==Action::Recycle || row.action==Action::RunHistory
            || row.action==Action::SearchHistory || row.action==Action::SleepOff;
        row.button->setEnabled(!value && row.reading.available && (!m_analyzing || independent)
            && (!StorageSpace::privileged(row.action) || admin));
    }
    m_reload->setEnabled(!value && !m_analyzing);
    m_back->setEnabled(!value);
    m_admin->setEnabled(!value && !m_analyzing);
    m_progress->setVisible(value || m_analyzing);
    emit activityChanged(value || m_analyzing);
}

void StoragePanel::render(int index,const StorageSpace::Reading &reading)
{
    auto &row=m_rows[index];
    row.reading=reading;
    row.used->setText(reading.used<0 ? QStringLiteral("—") : Format::bytes(reading.used));
    row.estimate->setText(reading.estimate<0 ? (reading.available || reading.count>0 ? QCoreApplication::translate("CloudClean","无法估算") : QStringLiteral("—"))
        : (reading.upperBound ? QStringLiteral("≤ ") : QString())+Format::bytes(reading.estimate));
    row.note->setText(reading.detail);
    if (row.action==Action::SleepOff) {
        row.button->setText(reading.used==0 && !reading.available ? QCoreApplication::translate("CloudClean","不支持休眠")
            : reading.used==0 ? QCoreApplication::translate("CloudClean","启用休眠") : QCoreApplication::translate("CloudClean","关闭休眠"));
        row.button->setAccessibleName(row.button->text());
        row.button->setToolTip(reading.used==0 ? QCoreApplication::translate("CloudClean","重新分配休眠文件，将占用系统盘空间。") : row.impact);
    }
}

// 逐项显示结果。同一时间只有一个 Windows 维护处理器在运行。
void StoragePanel::refresh()
{
    if (m_running || m_analyzing) return;
    m_analyzing=true;
    m_hasResult=false;
    for (auto &row:m_rows) {
        row.reading={};
        row.used->setText("—");
        row.estimate->setText("—");
        row.note->setText(QCoreApplication::translate("CloudClean","等待分析"));
    }
    busy(false);
    m_progress->setRange(0,m_order.size());
    readNext(0);
}

void StoragePanel::readNext(int position)
{
    m_progress->setValue(position);
    if (position>=m_order.size()) {
        m_analyzing=false;
        if (!m_hasResult) m_result->setText(m_config.sandbox || m_config.env.sandbox ? QCoreApplication::translate("CloudClean","沙盒中仅供预览")
            : QCoreApplication::translate("CloudClean","分析完成。请核对项目后单独操作。"));
        busy(m_running);
        return;
    }
    const int index=m_order[position];
    m_rows[index].note->setText(QCoreApplication::translate("CloudClean","正在分析…"));
    if (!m_hasResult) m_result->setText(QCoreApplication::translate("CloudClean","正在分析 %1…").arg(m_rows[index].name));
    auto *job=new QFutureWatcher<StorageSpace::Reading>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job,index,position]{
        render(index,job->result());
        job->deleteLater();
        busy(m_running);
        readNext(position+1);
    });
    job->setFuture(QtConcurrent::run(WorkPools::pages(),StorageSpace::inspect,m_rows[index].action,m_config));
}

void StoragePanel::run(int index)
{
    auto &row=m_rows[index];
    if (m_running || !row.button->isEnabled() || m_config.sandbox || m_config.env.sandbox) return;
    auto action=row.action;
    if (action==Action::SleepOff && row.reading.used==0) action=Action::SleepOn;
    const auto title=row.name+" · "+row.button->text();
    const auto summary=row.note->text()+"\n"+QCoreApplication::translate("CloudClean","当前占用 %1 · 预计可释放 %2").arg(row.used->text(),row.estimate->text());
    if (!CleanupDialogs::confirmAction(this,m_config.appDataDir+"/settings.ini",title,summary+"\n\n"+row.button->toolTip())) return;
    m_hasResult=true;
    busy(true);
    if (!m_analyzing) m_progress->setRange(0,0);
    m_result->setText(QCoreApplication::translate("CloudClean","正在执行并复测 %1，请勿中断…").arg(row.name));
    auto *job=new QFutureWatcher<StorageSpace::Outcome>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job,index,action]{
        const auto outcome=job->result();
        job->deleteLater();
        const auto message=m_rows[index].name+" · "+outcome.message;
        // 更新清理与组件存储可能命中相同文件，因此两项都要刷新。
        if (action==Action::Disk || action==Action::Components) {
            m_result->setText(message+"  "+QCoreApplication::translate("CloudClean","正在刷新关联项…"));
            auto *related=new QFutureWatcher<StorageSpace::Reading>(this);
            const Action linked=action==Action::Disk ? Action::Components : Action::Disk;
            int other=0;
            while (other<m_rows.size() && m_rows[other].action!=linked) ++other;
            if (other==m_rows.size()) {
                related->deleteLater();
                render(index,outcome.after);
                m_result->setText(message);
                busy(false);
                return;
            }
            connect(related,&QFutureWatcherBase::finished,this,[this,index,other,related,message,outcome] {
                render(index,outcome.after);
                render(other,related->result());
                related->deleteLater();
                m_result->setText(message);
                busy(false);
            });
            related->setFuture(QtConcurrent::run(WorkPools::pages(),StorageSpace::inspect,m_rows[other].action,m_config));
            return;
        }
        render(index,outcome.after);
        m_result->setText(message);
        busy(false);
    });
    job->setFuture(QtConcurrent::run(WorkPools::pages(),StorageSpace::perform,action,m_config,row.reading));
}

void StoragePanel::openAdmin()
{
#ifdef Q_OS_WIN
    if (m_running || m_config.sandbox || m_config.env.sandbox || StorageSpace::elevated()) return;
    // 只启动云净自己的管理视图，不接受路径、命令或删除参数。授权不会触发任何清理。
    const auto exe=QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
    const auto rc=ShellExecuteW(reinterpret_cast<HWND>(winId()),L"runas",exe.c_str(),L"--storage-view",nullptr,SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(rc)<=32)
        m_result->setText(QCoreApplication::translate("CloudClean","未获得管理员授权，未执行操作。"));
#endif
}
