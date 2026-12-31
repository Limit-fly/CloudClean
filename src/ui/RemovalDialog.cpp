#include "ui/widgets/ContextMenus.h"
#include "app/Theme.h"
#include <QCoreApplication>
#include "ui/RemovalDialog.h"
#include "ui/widgets/MessageDialog.h"
#include "ui/widgets/DialogHeading.h"
#include "core/Format.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

RemovalDialog::RemovalDialog(const InstalledApp &app, bool force, const QString &backupRoot, QWidget *parent)
    : QDialog(parent), m_backupRoot(backupRoot)
{
    Theme::attach(this);
    resize(860, 580);
    setWindowTitle((force ? QCoreApplication::translate("CloudClean", "强制卸载") : QCoreApplication::translate("CloudClean", "卸载后残留")) + " · " + app.name);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(24,20,24,20);
    box->setSpacing(12);
    box->addLayout(DialogHeading::create(this,windowTitle(),force ? "alert" : "clean"));
    m_hint = new QLabel(QCoreApplication::translate("CloudClean", "正在检查专用目录和注册表引用…"));
    m_hint->setTextFormat(Qt::PlainText);
    m_hint->setWordWrap(true);
    box->addWidget(m_hint);
    m_tree = new QTreeWidget;
    m_tree->setRootIsDecorated(false);
    m_tree->setHeaderLabels({QCoreApplication::translate("CloudClean", "类型"),QCoreApplication::translate("CloudClean", "位置"),QCoreApplication::translate("CloudClean", "范围")});
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_tree->setColumnWidth(0,148);
    m_tree->setColumnWidth(2,156);
    Theme::set(m_tree,"QTreeWidget::item{height:34px; padding:0 6px;}");
    box->addWidget(m_tree,3);
    m_detail = new QPlainTextEdit;
    m_detail->setReadOnly(true);
    ContextMenus::attach(m_detail);
    m_detail->setPlaceholderText(QCoreApplication::translate("CloudClean", "选择一行查看路径和文件清单"));
    box->addWidget(m_detail,2);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    m_close = new QPushButton(QCoreApplication::translate("CloudClean", "关闭"));
    m_apply = new QPushButton(QCoreApplication::translate("CloudClean", "清理所选"));
    m_close->setObjectName("pillGhost");
    m_apply->setObjectName("pillPrimary");
    m_apply->setEnabled(false);
    m_close->setDefault(true);
    buttons->addWidget(m_close);
    buttons->addWidget(m_apply);
    box->addLayout(buttons);
    connect(m_close, &QPushButton::clicked, this, &RemovalDialog::reject);
    connect(m_apply, &QPushButton::clicked, this, &RemovalDialog::apply);
    connect(m_tree, &QTreeWidget::itemChanged, this, [this] {
        bool any = false;
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
            any |= m_tree->topLevelItem(i)->checkState(0) == Qt::Checked;
        m_apply->setEnabled(any);
    });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        if (!item) return;
        const int index = m_tree->indexOfTopLevelItem(item);
        QStringList lines{item->text(1)};
        if (index < m_plan.folders.size()) {
            const auto &folder = m_plan.folders.at(index);
            if (!folder.shortcutTarget.isEmpty()) lines << "→ " + folder.shortcutTarget;
            for (const auto &file : folder.files) lines << Format::bytes(file.size) + "   " + file.path;
            if (folder.skipped) lines << QCoreApplication::translate("CloudClean", "已排除 %1 个链接、只读或不可访问项").arg(folder.skipped);
        } else {
            const auto &entry = m_plan.registry.entries.at(index - m_plan.folders.size());
            lines << entry.reason;
        }
        m_detail->setPlainText(lines.join('\n'));
    });
    connect(&m_scan, &QFutureWatcher<RemovalPlan>::finished, this, &RemovalDialog::showPlan);
    connect(&m_clean, &QFutureWatcher<RemovalResult>::finished, this, &RemovalDialog::finish);
    m_scan.setFuture(QtConcurrent::run(AppResidue::inspect, app, force));
}

void RemovalDialog::reject()
{
    if (!m_clean.isRunning()) QDialog::reject();
}

void RemovalDialog::showPlan()
{
    m_plan = m_scan.result();
    if (m_plan.blocked) {
        m_hint->setText(m_plan.active ? QCoreApplication::translate("CloudClean", "程序仍在运行，请完全退出后重试。") : QCoreApplication::translate("CloudClean", "安装记录仍存在、已变化或受 MSI 管理。请刷新列表，优先使用原卸载程序。"));
        return;
    }
    m_hint->setText((m_plan.force ? QCoreApplication::translate("CloudClean", "强制卸载会跳过原卸载器。") : QString())
        + QCoreApplication::translate("CloudClean", "逐项核对后勾选。目录中的文件将永久删除，可能包含个人数据。注册表先备份，文件不备份。"));
    for (const auto &folder : m_plan.folders) {
        quint64 bytes = 0;
        for (const auto &file : folder.files) bytes += file.size;
        auto *row = new QTreeWidgetItem(m_tree, {folder.shortcutTarget.isEmpty() ? QCoreApplication::translate("CloudClean", "目录") : QCoreApplication::translate("CloudClean", "快捷方式"),folder.path,
              QCoreApplication::translate("CloudClean", "%1 个文件 · %2").arg(folder.files.size()).arg(Format::bytes(bytes))});
        row->setCheckState(0, Qt::Unchecked);
    }
    for (const auto &entry : m_plan.registry.entries) {
        auto *row = new QTreeWidgetItem(m_tree, {QCoreApplication::translate("CloudClean", "注册表"),entry.fullPath(),
                   entry.deleteWholeKey ? QCoreApplication::translate("CloudClean", "整个子键") : QCoreApplication::translate("CloudClean", "单个值")});
        row->setCheckState(0, Qt::Unchecked);
    }
    if (!m_tree->topLevelItemCount()) m_hint->setText(QCoreApplication::translate("CloudClean", "没有找到可确认归属的残留项。"));
    else m_tree->setCurrentItem(m_tree->topLevelItem(0));
}

void RemovalDialog::apply()
{
    QSet<QString> folders, keys;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        if (m_tree->topLevelItem(i)->checkState(0) != Qt::Checked) continue;
        if (i < m_plan.folders.size()) folders.insert(m_plan.folders.at(i).path);
        else keys.insert(m_plan.registry.entries.at(i - m_plan.folders.size()).id);
    }
    if (keys.isEmpty() && folders.isEmpty()) return;
    if (!MessageDialog::confirm(this, QCoreApplication::translate("CloudClean", "确认永久删除？"),
            QCoreApplication::translate("CloudClean", "将清理 %1 个目录或快捷方式和 %2 个注册表项。请先退出程序并备份个人文件。")
                .arg(folders.size()).arg(keys.size()), QCoreApplication::translate("CloudClean", "永久删除"), QCoreApplication::translate("CloudClean", "取消"))) return;
    m_tree->setEnabled(false);
    m_apply->setEnabled(false);
    m_close->setEnabled(false);
    m_hint->setText(QCoreApplication::translate("CloudClean", "正在备份并清理…"));
    m_clean.setFuture(QtConcurrent::run(AppResidue::remove, m_plan, folders, keys, m_backupRoot));
}

void RemovalDialog::finish()
{
    const auto r = m_clean.result();
    QStringList details = r.registry.failures;
    if (!r.registry.backupDir.isEmpty()) details.prepend(r.registry.backupDir);
    if (r.registry.failed) details << QCoreApplication::translate("CloudClean", "注册表处理失败，未继续删除文件。");
    m_hint->setText(r.blocked ? QCoreApplication::translate("CloudClean", "安装记录已变化，操作已停止。") :
        QCoreApplication::translate("CloudClean", "已删除 %1 个文件和 %2 个注册表项，跳过或失败 %3 项。")
        .arg(r.files.removedFiles).arg(r.registry.removed).arg(r.files.failedFiles + r.registry.failed));
    m_detail->setPlainText(details.join('\n'));
    m_close->setEnabled(true);
}
