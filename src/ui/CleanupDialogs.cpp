// SPDX-License-Identifier: GPL-3.0-only
#include "ui/CleanupDialogs.h"
#include "ui/widgets/DialogHeading.h"
#include "ui/widgets/MessageDialog.h"
#include "ui/widgets/ContextMenus.h"
#include "core/Format.h"
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace {
constexpr auto promptKey="cleanup/showConsequences";
QString preference()
{
    return QCoreApplication::translate("CloudClean","每次清理敏感项前提示后果");
}

QPushButton *button(QHBoxLayout *row,const QString &text,bool primary=false)
{
    auto *b=new QPushButton(text);
    b->setObjectName(primary ? "pillPrimary" : "pillGhost");
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    row->addWidget(b);
    return b;
}

// 只有点“继续”才写偏好。取消、关闭、Esc 都不产生授权；最终确认始终执行。
bool warning(QWidget *parent,const QString &settings,const QString &impact)
{
    QSettings prefs(settings,QSettings::IniFormat);
    if (!prefs.value(promptKey,true).toBool()) return true;
    QDialog dialog(parent);
    dialog.setObjectName("cleanupWarning");
    Theme::attach(&dialog);
    dialog.setWindowTitle(QCoreApplication::translate("CloudClean","请核对清理后果"));
    dialog.setMinimumWidth(540);
    auto *layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(22,20,22,20);
    layout->setSpacing(14);
    layout->addLayout(DialogHeading::create(&dialog,dialog.windowTitle(),"alert"));
    auto *body=new QPlainTextEdit(&dialog);
    body->setReadOnly(true);
    body->setPlainText(impact);
    body->setFixedHeight(qBound(106,84+impact.size()/3,242));
    ContextMenus::attach(body);
    layout->addWidget(body);
    auto *each=new QCheckBox(preference());
    each->setObjectName("warnEachTime");
    each->setChecked(true);
    layout->addWidget(each);
    auto *hint=new QLabel(QCoreApplication::translate("CloudClean","可在「清理范围」重新开启。最终确认不会关闭。"));
    hint->setWordWrap(true);
    Theme::set(hint,"color:#66666A; font-size:12px;");
    layout->addWidget(hint);
    auto *row=new QHBoxLayout;
    row->addStretch();
    auto *cancel=button(row,QCoreApplication::translate("CloudClean","取消"));
    cancel->setDefault(true);
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(button(row,QCoreApplication::translate("CloudClean","继续核对"),true),&QPushButton::clicked,&dialog,&QDialog::accept);
    layout->addLayout(row);
    if (dialog.exec()!=QDialog::Accepted) return false;
    prefs.setValue(promptKey,each->isChecked());
    return true;
}
}

bool CleanupDialogs::confirmFiles(QWidget *parent,const QString &settings,const CleanScanResult &result,const QString &summary)
{
    QStringList details,names;
    for (const auto &category:result.categories) for (const auto &target:category.targets) {
        if (target.risk==CleanRisk::Recommended || !target.checkedFileCount()) continue;
        const auto line=CleanRules::riskName(target.risk)+" · "+target.name+" ("+Format::bytes(target.checkedBytes())+")";
        names<<line;
        details<<line+"\n"+target.impact;
    }
    if (!details.isEmpty() && !warning(parent,settings,details.join("\n\n"))) return false;
    const auto text=names.isEmpty() ? summary : summary+"\n\n"+names.join('\n');
    return MessageDialog::confirm(parent,QCoreApplication::translate("CloudClean","确认清理垃圾文件？"),text,
        QCoreApplication::translate("CloudClean","立即清理"),QCoreApplication::translate("CloudClean","再想想"));
}

bool CleanupDialogs::confirmAction(QWidget *parent,const QString &settings,const QString &action,const QString &impact)
{
    return warning(parent,settings,action+"\n\n"+impact) && MessageDialog::confirm(parent,action,impact,
        QCoreApplication::translate("CloudClean","确认执行"),QCoreApplication::translate("CloudClean","取消"));
}

void CleanupDialogs::showScope(QWidget *parent,const QString &settings)
{
    QDialog dialog(parent);
    dialog.setObjectName("cleanupScope");
    Theme::attach(&dialog);
    dialog.setWindowTitle(QCoreApplication::translate("CloudClean","清理范围"));
    dialog.resize(720,550);
    auto *layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(22,18,22,18);
    layout->setSpacing(12);
    layout->addLayout(DialogHeading::create(&dialog,dialog.windowTitle(),"shield"));
    QStringList sections;
    const auto categories=CleanRules::categories();
    for (const auto &category:categories) {
        sections<<category.name+"  ·  "+category.description;
    }
    sections<<QCoreApplication::translate("CloudClean","浏览器历史、下载记录和 Cookie 请在浏览器中按 Ctrl+Shift+Delete 后按需选择。删除 Cookie 可能退出登录，清理历史可能影响同步设备。");
    auto *body=new QPlainTextEdit;
    body->setPlainText(sections.join("\n\n"));
    body->setReadOnly(true);
    ContextMenus::attach(body);
    layout->addWidget(body);
    auto *guide=new QLabel(QCoreApplication::translate("CloudClean","仅推荐项默认勾选。谨慎项和深度项需手选，系统管理单独确认。列表只显示有结果的类别。"));
    guide->setWordWrap(true);
    layout->addWidget(guide);
    QSettings prefs(settings,QSettings::IniFormat);
    auto *check=new QCheckBox(preference());
    check->setObjectName("warnEachTime");
    check->setChecked(prefs.value(promptKey,true).toBool());
    layout->addWidget(check);
    auto *row=new QHBoxLayout;
    row->addStretch();
    QObject::connect(button(row,QCoreApplication::translate("CloudClean","取消")),&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(button(row,QCoreApplication::translate("CloudClean","保存设置"),true),&QPushButton::clicked,&dialog,&QDialog::accept);
    layout->addLayout(row);
    if (dialog.exec()==QDialog::Accepted) prefs.setValue(promptKey,check->isChecked());
}
