#include "app/Theme.h"
#include <QCoreApplication>
#include "ui/ToolsPages.h"
#include "ui/DiskUsageView.h"
#include "ui/RemovalDialog.h"
#include "core/AppResidue.h"
#include "ui/widgets/ContextMenus.h"
#include "ui/widgets/FieldControls.h"
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QTabWidget>
#include "core/Format.h"
#include "ui/widgets/MessageDialog.h"
#include "ui/widgets/UninstallSelection.h"
#include "ui/widgets/UninstallIcons.h"
#include <QtConcurrent/QtConcurrentRun>
#ifdef Q_OS_WIN
#include <windows.h>
#include <shlobj.h>
#endif
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
QPushButton *button(QHBoxLayout *bar, const QString &text, bool primary = false)
{
    auto *b = new QPushButton(text);
    b->setObjectName(primary ? "pillPrimary" : "pillGhost");
    b->setCursor(Qt::PointingHandCursor);
    bar->addWidget(b);
    return b;
}

QHBoxLayout *header(QWidget *page, const QString &title, const QString &hint)
{
    page->setObjectName("pageRoot");
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(32, 24, 32, 20);
    layout->setSpacing(14);
    auto *heading = new QLabel(title);
    Theme::set(heading,"font-size:26px;font-weight:700");
    layout->addWidget(heading);
    auto *description = new QLabel(hint);
    description->setWordWrap(true);
    Theme::set(description,"color:#717178");
    layout->addWidget(description);
    auto *actions = new QWidget(page);
    actions->setObjectName("toolRow");
    Theme::set(actions,"QWidget#toolRow { background: %SURFACE%; border-radius:10px; }");
    auto *bar = new QHBoxLayout(actions);
    bar->setContentsMargins(10,6,10,6);
    bar->setSpacing(12);
    layout->addWidget(actions);
    return bar;
}

QTreeWidget *table(QWidget *page, QLabel *&summary, const QStringList &labels,
                   QHBoxLayout *summaryActions = nullptr)
{
    summary = new QLabel;
    summary->setTextFormat(Qt::PlainText);
    Theme::set(summary,"background:#FFF4F4;color:#1F1F1F;padding:12px;border-radius:9px");
    summary->setWordWrap(true);
    if (summaryActions) {
        auto *strip = new QWidget(page);
        strip->setObjectName("selectionStrip");
        Theme::set(strip,"QWidget#selectionStrip{background:#FFF4F4;border-radius:9px;}");
        Theme::set(summary,"color:#1F1F1F;background:transparent;padding:6px");
        summaryActions->setContentsMargins(6, 5, 12, 5);
        summaryActions->insertWidget(0, summary, 1);
        strip->setLayout(summaryActions);
        page->layout()->addWidget(strip);
    } else {
        page->layout()->addWidget(summary);
    }
    auto *view = new QTreeWidget;
    view->setRootIsDecorated(false);
    view->setUniformRowHeights(true);
    view->setHeaderLabels(labels);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    Theme::set(view,"QTreeWidget{border:1px solid #ECECEF;border-radius:10px;background: #FFFFFF;}"
                        "QTreeWidget::item{height:36px;padding:0 6px;}"
                        "QTreeWidget::item:selected{background:#FFE9E9;color:#1F1F1F;}"
                        "QHeaderView::section{padding:9px;background:#F6F6F8;border:none;color:#55555A;}");
    page->layout()->addWidget(view);
    return view;
}

class SizeRow : public QTreeWidgetItem {
public:
    SizeRow(QTreeWidget *table, const QStringList &columns, int sizeColumn, quint64 bytes)
        : QTreeWidgetItem(table, columns), column(sizeColumn)
    {
        setData(column, Qt::UserRole, bytes);
        setText(column, bytes ? Format::bytes(bytes) : QStringLiteral("—"));
        for (int i = 0; i < columnCount(); ++i) setToolTip(i, text(i).toHtmlEscaped());
    }
    bool operator<(const QTreeWidgetItem &other) const override
    {
        if (treeWidget()->sortColumn() == column)
            return data(column, Qt::UserRole).toULongLong() < other.data(column, Qt::UserRole).toULongLong();
        return QTreeWidgetItem::operator<(other);
    }
private:
    int column;
};

void filterRows(QTreeWidget *table, const QString &text)
{
    for (int i = 0; i < table->topLevelItemCount(); ++i) {
        auto *item = table->topLevelItem(i);
        bool show = text.isEmpty();
        for (int c = 0; !show && c < table->columnCount(); ++c)
            show = item->text(c).contains(text, Qt::CaseInsensitive);
        item->setHidden(!show);
    }
}
}

LargeFilesPage::LargeFilesPage(const AppConfig &config, QWidget *parent)
    : QWidget(parent), m_path(config.env.root)
{
    auto *bar = header(this, QCoreApplication::translate("CloudClean", "大文件查找"),
        QCoreApplication::translate("CloudClean", "按逻辑大小列出最大的 500 个文件。双击在资源管理器中定位，不会自动删除。"));
    auto *path = new QLabel;
    path->setTextFormat(Qt::PlainText);
    path->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    path->setText(QDir::toNativeSeparators(m_path));
    bar->addWidget(path, 1);
    m_pick = button(bar, QCoreApplication::translate("CloudClean", "选择目录"));
    m_pick->setEnabled(!config.sandbox);
    connect(m_pick, &QPushButton::clicked, this, [this, path] {
        const auto dir = QFileDialog::getExistingDirectory(this, QCoreApplication::translate("CloudClean", "选择目录"), m_path);
        if (!dir.isEmpty()) {
            m_path = dir;
            path->setText(QDir::toNativeSeparators(dir));
            path->setToolTip(path->text());
            m_table->clear();
            m_usage->setScan({});
            m_summary->setText(QCoreApplication::translate("CloudClean", "选择最小文件大小，然后开始扫描"));
        }
    });
    auto *minimum=new QLabel(QCoreApplication::translate("CloudClean", "至少"));
    bar->addWidget(minimum);
    m_threshold = FieldControls::number();
    minimum->setBuddy(m_threshold);
    m_threshold->setAccessibleName(minimum->text()+" (MB)");
    ContextMenus::attach(m_threshold->findChild<QLineEdit *>());
    m_threshold->setRange(1, 1048576);
    m_threshold->setValue(100);
    m_threshold->setSuffix(" MB");
    bar->addWidget(m_threshold);
    m_locate = button(bar, QCoreApplication::translate("CloudClean", "定位文件"));
    m_locate->setEnabled(false);
    m_start = button(bar, QCoreApplication::translate("CloudClean", "开始扫描"), true);
    m_start->setProperty("actionId", "largeScan");
    m_table = table(this, m_summary, {QCoreApplication::translate("CloudClean", "文件名"), QCoreApplication::translate("CloudClean", "大小"), QCoreApplication::translate("CloudClean", "路径")});
    layout()->removeWidget(m_table);
    auto *tabs = new QTabWidget;
    tabs->setObjectName("diskTabs");
    tabs->addTab(m_table, QCoreApplication::translate("CloudClean", "大文件列表"));
    m_usage = new DiskUsageView;
    tabs->addTab(m_usage, QCoreApplication::translate("CloudClean", "磁盘占用与树状图"));
    layout()->addWidget(tabs);
    connect(tabs, &QTabWidget::currentChanged, this, [this](int i) { m_locate->setVisible(i == 0); });
    m_table->setObjectName("largeFilesTable");
    m_table->setColumnWidth(0, 260);
    m_table->setColumnWidth(1, 130);
    m_summary->setText(QCoreApplication::translate("CloudClean", "选择最小文件大小，然后开始扫描"));
    connect(m_table, &QTreeWidget::itemSelectionChanged, this, [this] {
        m_locate->setEnabled(!m_table->selectedItems().isEmpty());
    });
    connect(m_table, &QTreeWidget::itemDoubleClicked, this, &LargeFilesPage::locate);
    connect(m_locate, &QPushButton::clicked, this, &LargeFilesPage::locate);
    connect(m_start, &QPushButton::clicked, this, &LargeFilesPage::scan);
    // 定时拉取最新计数，不让高频扫描进度挤占 GUI 事件队列。
    m_progressTimer=new QTimer(this);
    connect(m_progressTimer,&QTimer::timeout,this,[this] {
        const auto n=m_progress->count.load();
        if (n) m_summary->setText(QCoreApplication::translate("CloudClean", "已扫描 %1 个文件").arg(Format::count(n)));
    });
    connect(&m_worker, &QFutureWatcher<DiskScan>::finished, this, &LargeFilesPage::display);
}

LargeFilesPage::~LargeFilesPage()
{
    if (m_progress) m_progress->cancel=true;
}

void LargeFilesPage::scan()
{
    if (m_running) {
        m_progress->cancel=true;
        m_start->setEnabled(false);
        return;
    }
    m_running = true;
    m_progress=std::make_shared<ScanProgress>();
    m_progressTimer->start(150);
    m_usage->setScan({});
    m_table->clear();
    m_start->setText(QCoreApplication::translate("CloudClean", "停止扫描"));
    m_summary->setText(QCoreApplication::translate("CloudClean", "扫描中…"));
    m_pick->setProperty("available", m_pick->isEnabled());
    m_pick->setEnabled(false);
    m_threshold->setEnabled(false);
    m_worker.setFuture(QtConcurrent::run([state=m_progress,dir=m_path,mb=m_threshold->value()] {
        return LargeFiles::scan(dir,quint64(mb)*1024*1024,500,state->cancel,
                                [state](quint64 n) { state->count=n; });
    }));
}

void LargeFilesPage::display()
{
    m_progressTimer->stop();
    m_running = false;
    m_pick->setEnabled(m_pick->property("available").toBool());
    m_threshold->setEnabled(true);
    m_start->setEnabled(true);
    m_start->setText(QCoreApplication::translate("CloudClean", "开始扫描"));
    const auto result = m_worker.result();
    m_usage->setScan(result);
    QList<QTreeWidgetItem *> rows;
    rows.reserve(result.largest.size());
    for (const auto &file : result.largest)
        rows.append(new SizeRow(nullptr, {QFileInfo(file.path).fileName(), {}, QDir::toNativeSeparators(file.path)}, 1, file.bytes));
    // 一次插入所有行，避免逐项通知视图和重复排序。
    m_table->setSortingEnabled(false);
    m_table->header()->setSortIndicator(1,Qt::DescendingOrder);
    m_table->addTopLevelItems(rows);
    m_table->setSortingEnabled(true);
    filter(m_filter);
    m_summary->setText((result.canceled ? QCoreApplication::translate("CloudClean", "已停止：") : QString())
        + QCoreApplication::translate("CloudClean", "扫描 %1 个文件 · 符合 %2 个 · 列出 %3 个 · 跳过 %4 个链接或不可访问项")
          .arg(Format::count(result.visited), Format::count(result.matched))
          .arg(result.largest.size()).arg(result.skipped) + QCoreApplication::translate("CloudClean", " · 用时 %1 秒").arg(result.elapsedMs / 1000., 0, 'f', 2));
}

void LargeFilesPage::filter(const QString &text)
{
    m_filter = text.trimmed();
    filterRows(m_table, m_filter);
}

void LargeFilesPage::locate()
{
    auto *row = m_table->currentItem();
    if (!row || row->isHidden()) return;
    const QString path = row->text(2);
#ifdef Q_OS_WIN
    // 直接把文件标识交给资源管理器，路径中的逗号等字符不会被解释为命令参数。
    if (QFileInfo(path).isFile()) {
        auto *id = ILCreateFromPathW(reinterpret_cast<LPCWSTR>(path.utf16()));
        if (id) {
            const HRESULT hr = SHOpenFolderAndSelectItems(id, 0, nullptr, 0);
            ILFree(id);
            if (SUCCEEDED(hr)) return;
        }
    }
#endif
    m_summary->setText(QCoreApplication::translate("CloudClean", "无法定位文件，请重新扫描"));
}

UninstallPage::UninstallPage(const AppConfig &config, QWidget *parent)
    : QWidget(parent), m_session(std::make_shared<Uninstaller::Session>(config.sandbox)), m_sandbox(config.sandbox)
{
    auto *bar = header(this, QCoreApplication::translate("CloudClean", "软件卸载"),
        QCoreApplication::translate("CloudClean", "点击任意列勾选软件，再次点击取消。卸载前将逐项确认。系统组件和更新不列出，灰色条目请使用 Windows 设置。"));
    m_backupRoot = config.backupRoot;
    auto *settings = button(bar, QCoreApplication::translate("CloudClean", "已安装的应用"));
    settings->setEnabled(!m_sandbox);
    connect(settings, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl("ms-settings:appsfeatures")); });
    bar->addStretch();
    m_residue = new QCheckBox(QCoreApplication::translate("CloudClean", "卸载后检查残留"));
    m_residue->setChecked(true);
    bar->addWidget(m_residue);
    m_mode = FieldControls::choice();
    m_mode->setObjectName("uninstallMode");
    m_mode->addItems({QCoreApplication::translate("CloudClean", "普通卸载"), QCoreApplication::translate("CloudClean", "静默卸载"), QCoreApplication::translate("CloudClean", "强制卸载")});
    m_mode->setEnabled(!m_sandbox);
    m_residue->setEnabled(!m_sandbox);
    bar->addWidget(m_mode);
    m_refresh = button(bar, QCoreApplication::translate("CloudClean", "刷新"));
    m_start = button(bar, QCoreApplication::translate("CloudClean", "卸载所选"), true);
    auto *actions = new QHBoxLayout;
    m_all = button(actions, QCoreApplication::translate("CloudClean", "全选"));
    m_invert = button(actions, QCoreApplication::translate("CloudClean", "反选"));
    m_clear = button(actions, QCoreApplication::translate("CloudClean", "取消全选"));
    for (auto *action : {m_all, m_invert, m_clear}) {
        action->setObjectName("linkButton");
        action->setToolTip(QCoreApplication::translate("CloudClean", "仅更改当前可见且可卸载的项目"));
        action->setEnabled(false);
    }
    connect(m_all, &QPushButton::clicked, this, [this] { selectVisible(Selection::All); });
    connect(m_invert, &QPushButton::clicked, this, [this] { selectVisible(Selection::Invert); });
    connect(m_clear, &QPushButton::clicked, this, [this] { selectVisible(Selection::Clear); });
    m_table = table(this, m_summary, {QCoreApplication::translate("CloudClean", "软件名称"), QCoreApplication::translate("CloudClean", "版本"), QCoreApplication::translate("CloudClean", "发布者"),
                                    QCoreApplication::translate("CloudClean", "估计大小"), QCoreApplication::translate("CloudClean", "范围"),
                                    QCoreApplication::translate("CloudClean", "安装时间"), QCoreApplication::translate("CloudClean", "安装路径")}, actions);
    m_table->setObjectName("uninstallTable");
    setupUninstallSelection(m_table);
    m_table->header()->setSortIndicator(0, Qt::AscendingOrder);
    m_table->setColumnWidth(0, 246);
    m_table->setColumnWidth(1, 96);
    m_table->setColumnWidth(2, 135);
    m_table->setColumnWidth(3, 92);
    m_table->setColumnWidth(4, 86);
    m_table->setColumnWidth(5, 114);
    m_table->setColumnWidth(6, 206);
    m_table->headerItem()->setToolTip(5,QCoreApplication::translate("CloudClean","安装程序登记的日期，可能是最近一次更新或修复日期。"));
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table,&QWidget::customContextMenuRequested,this,&UninstallPage::showContextMenu);
    connect(&m_details,&QFutureWatcherBase::finished,this,&UninstallPage::loadDetails);
    m_start->setEnabled(false);
    m_refresh->setEnabled(!m_sandbox);
    connect(m_mode, &QComboBox::currentIndexChanged, this, [this](int mode) {
        m_residue->setEnabled(!m_sandbox && mode != 2);
        // 切换卸载方式后清空旧选择，避免把普通卸载队列误用于强制模式。
        if (m_loaded && !m_running && !m_sandbox) applyMode();
    });
    connect(m_refresh, &QPushButton::clicked, this, &UninstallPage::refresh);
    connect(m_start, &QPushButton::clicked, this, &UninstallPage::begin);
    connect(m_table, &QTreeWidget::itemChanged, this, &UninstallPage::updateSelection);
    connect(&m_worker, &QFutureWatcher<QVector<InstalledApp>>::finished, this, &UninstallPage::display);
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, [this] {
        quint32 code = 0;
        if (!m_session->finished(code)) return;
        m_timer->stop();
        m_outcome = QCoreApplication::translate("CloudClean", "%1 的卸载程序已退出，代码 %2。请核对刷新后的列表。")
                        .arg(m_queue.at(m_index++).name).arg(code);
        if (code == 0 && m_residue->isChecked()) {
            RemovalDialog dialog(m_queue.at(m_index - 1), false, m_backupRoot, this);
            dialog.exec();
        }
        if (code != 0) m_queue.clear();
        next();
    });
}

UninstallPage::~UninstallPage()
{
    m_session->cancelPending();
}

void UninstallPage::ensureLoaded()
{
    if (!m_loaded) refresh();
}

void UninstallPage::refresh()
{
    m_loaded = true;
    if (m_sandbox) {
        m_summary->setText(QCoreApplication::translate("CloudClean", "沙盒模式不读取或卸载本机软件"));
        return;
    }
    m_waitingDetails=false;
    m_running = true;
    setSelectionActions(0, 0);
    m_mode->setEnabled(false);
    m_residue->setEnabled(false);
    m_refresh->setEnabled(false);
    m_start->setEnabled(false);
    m_table->setEnabled(false);
    m_summary->setText(QCoreApplication::translate("CloudClean", "正在读取已安装的软件…"));
    m_worker.setFuture(QtConcurrent::run(Uninstaller::inventory, m_sandbox, false));
}

void UninstallPage::display()
{
    m_apps = m_worker.result();
    const QSignalBlocker blocker(m_table);
    m_table->setUpdatesEnabled(false);
    m_table->setSortingEnabled(false);
    m_table->clear();
    // 离线创建各行，附加数据时不触发 model 通知，最后批量插入并按当前列排序。
    QList<QTreeWidgetItem *> rows;
    rows.reserve(m_apps.size());
    for (int i = 0; i < m_apps.size(); ++i) {
        const auto &app = m_apps.at(i);
        const auto date=InstallDetails::date(app.installDate);
        auto *row = new SizeRow(nullptr, {app.name, app.version, app.publisher, {},
            app.user ? QCoreApplication::translate("CloudClean", "当前用户") : QCoreApplication::translate("CloudClean", "所有用户"),
            date.isValid() ? date.toString(Qt::ISODate) : QStringLiteral("—"),
            app.location.isEmpty() ? QStringLiteral("—") : QDir::toNativeSeparators(app.location)}, 3, app.bytes);
        row->setData(0, Qt::UserRole, i);
        const auto normal = Uninstaller::commandFor(app, false);
        const auto quiet = Uninstaller::commandFor(app, true);
        row->setData(0, UninstallIcons::SourceRole, QStringList{app.displayIcon});
        row->setData(6, Qt::UserRole, app.location);
        // 缓存仅供展示，执行时 Session 仍重新核验命令及注册记录。
        row->setData(0, ModesRole, (normal.valid() ? 1 : 0) | (quiet.valid() ? 2 : 0)
                     | (app.windowsInstaller ? 0 : 4));
        rows.append(row);
    }
    m_table->addTopLevelItems(rows);
    m_table->setSortingEnabled(true);
    m_table->setEnabled(true);
    m_mode->setEnabled(true);
    m_residue->setEnabled(m_mode->currentIndex() != 2);
    m_refresh->setEnabled(true);
    m_running = false;
    if (!m_filter.isEmpty()) filterRows(m_table, m_filter);
    applyMode();
    m_table->setUpdatesEnabled(true);
    // 首屏就绪后再合并 MSI、开始菜单和程序目录信息，后台不访问列表对象。
    m_waitingDetails=true;
    m_details.setFuture(QtConcurrent::run(InstallDetails::collect,m_apps));
}

void UninstallPage::loadDetails()
{
    if (!m_waitingDetails || m_running || !m_details.isFinished()) return;
    m_waitingDetails=false;
    const auto details=m_details.result();
    if (details.size()!=m_apps.size()) return;
    const QSignalBlocker blocker(m_table);
    m_table->setUpdatesEnabled(false);
    m_table->setSortingEnabled(false);
    for (int i=0; i<m_table->topLevelItemCount(); ++i) {
        auto *row=m_table->topLevelItem(i);
        const auto &info=details.at(row->data(0,Qt::UserRole).toInt());
        row->setData(0,UninstallIcons::SourceRole,info.icons);
        if (info.installed.isValid()) row->setText(5,info.installed.toString(Qt::ISODate));
        row->setToolTip(5,info.installed.isValid() ? row->text(5) : QCoreApplication::translate("CloudClean","未登记"));
        if (!info.folder.isEmpty()) {
            row->setText(6,QDir::toNativeSeparators(info.folder));
            row->setData(6,Qt::UserRole,info.folder);
            auto hint=row->text(6).toHtmlEscaped();
            if (info.inferred) hint+="\n"+QCoreApplication::translate("CloudClean","根据程序位置推断");
            row->setToolTip(6,hint);
        }
    }
    m_table->setSortingEnabled(true);
    filter(m_filter);
    m_table->setUpdatesEnabled(true);
}

void UninstallPage::showContextMenu(const QPoint &position)
{
    auto *row=m_table->itemAt(position);
    if (!row || m_running) return;
    // 菜单打开后排序或刷新可能改变行号，操作仅持有当次点击的值。
    const auto folder=row->data(6,Qt::UserRole).toString();
    const auto name=row->text(0);
    auto *menu=ContextMenus::create(m_table);
    const auto title=QCoreApplication::translate("CloudClean","打开安装目录");
    auto *open=menu->addAction(Theme::icon("folder",16,Theme::kPrimary),title);
    open->setEnabled(!m_sandbox && InstallDetails::canOpen(folder));
    connect(open,&QAction::triggered,this,[this,folder,title] {
        if (m_sandbox || m_running) return;
        if (!InstallDetails::canOpen(folder) || !QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
            MessageDialog::info(this,title,QCoreApplication::translate("CloudClean","无法打开安装目录，请检查路径是否存在。"));
    });
    auto *copy=menu->addAction(QCoreApplication::translate("CloudClean","复制安装路径"));
    copy->setEnabled(!folder.isEmpty());
    connect(copy,&QAction::triggered,this,[folder]{ QApplication::clipboard()->setText(QDir::toNativeSeparators(folder)); });
    auto *copyName=menu->addAction(QCoreApplication::translate("CloudClean","复制软件名称"));
    connect(copyName,&QAction::triggered,this,[name]{ QApplication::clipboard()->setText(name); });
    menu->popup(m_table->viewport()->mapToGlobal(position));
}

void UninstallPage::applyMode()
{
    const QSignalBlocker blocker(m_table);
    const int mask = 1 << m_mode->currentIndex();
    for (int i = 0; i < m_table->topLevelItemCount(); ++i) {
        auto *row = m_table->topLevelItem(i);
        const bool enabled = row->data(0, ModesRole).toInt() & mask;
        row->setDisabled(!enabled);
        row->setData(0, Qt::CheckStateRole, enabled ? QVariant(int(Qt::Unchecked)) : QVariant());
    }
    m_table->viewport()->update();
    updateSelection();
}

void UninstallPage::filter(const QString &text)
{
    m_filter = text.trimmed();
    filterRows(m_table, m_filter);
    updateSelection();
}

namespace {
bool selectable(const QTreeWidgetItem *row)
{
    return !row->isHidden() && !row->isDisabled() && row->flags().testFlag(Qt::ItemIsUserCheckable)
        && row->data(0, Qt::CheckStateRole).isValid();
}
}

void UninstallPage::setSelectionActions(int available, int checked)
{
    m_all->setEnabled(checked < available);
    m_invert->setEnabled(available > 0);
    m_clear->setEnabled(checked > 0);
}

void UninstallPage::selectVisible(Selection selection)
{
    if (m_running || !m_table->isEnabled()) return;
    // 批量操作仅更新一次队列和汇总，不改变被搜索框隐藏的勾选。
    const QSignalBlocker blocker(m_table);
    for (int i = 0; i < m_table->topLevelItemCount(); ++i) {
        auto *row = m_table->topLevelItem(i);
        if (!selectable(row)) continue;
        const bool check = selection == Selection::All
            || (selection == Selection::Invert && row->checkState(0) != Qt::Checked);
        row->setCheckState(0, check ? Qt::Checked : Qt::Unchecked);
    }
    m_table->viewport()->update();
    updateSelection();
}

void UninstallPage::updateSelection()
{
    if (m_running) return;
    m_queue.clear();
    int available = 0, checked = 0;
    for (int i = 0; i < m_table->topLevelItemCount(); ++i) {
        auto *row = m_table->topLevelItem(i);
        if (!selectable(row)) continue;
        ++available;
        if (row->checkState(0) != Qt::Checked) continue;
        ++checked;
        if (!m_sandbox) m_queue.append(m_apps.at(row->data(0, Qt::UserRole).toInt()));
    }
    setSelectionActions(available, checked);
    if (m_sandbox) return;
    m_summary->setText(m_outcome + QCoreApplication::translate("CloudClean", "共 %1 个软件 · 已选 %2 个可见项目").arg(m_apps.size()).arg(m_queue.size()));
    m_start->setEnabled(!m_queue.isEmpty());
}

void UninstallPage::begin()
{
    if (m_sandbox || m_running || m_queue.isEmpty()) return;
    m_running = true;
    setSelectionActions(0, 0);
    m_table->setEnabled(false);
    m_start->setEnabled(false);
    m_mode->setEnabled(false);
    m_residue->setEnabled(false);
    m_refresh->setEnabled(false);
    m_index = 0;
    m_outcome.clear();
    next();
}

void UninstallPage::next()
{
    if (m_index >= m_queue.size()) {
        refresh();
        return;
    }
    const auto &app = m_queue.at(m_index);
    if (m_mode->currentIndex() == 2) {
        RemovalDialog dialog(app, true, m_backupRoot, this);
        dialog.exec();
        ++m_index;
        QTimer::singleShot(0, this, &UninstallPage::next);
        return;
    }
    const bool quiet = m_mode->currentIndex() == 1;
    const auto command = Uninstaller::commandFor(app, quiet);
    if (!MessageDialog::confirm(this, QCoreApplication::translate("CloudClean", "确认卸载？（%1 / %2）").arg(m_index + 1).arg(m_queue.size()),
            (quiet ? QCoreApplication::translate("CloudClean", "静默模式可能直接删除软件，无后续向导。\n") : QString()) + QCoreApplication::translate("CloudClean", "%1\n%2  %3\n\n仅在信任以下卸载程序时继续：\n%4\n%5")
                .arg(app.name, app.publisher, app.version, command.program, command.arguments),
            QCoreApplication::translate("CloudClean", "运行卸载程序"), QCoreApplication::translate("CloudClean", "取消队列"))) {
        refresh();
        return;
    }
    // 仅在用户逐项确认后启动。重新枚举、进程检查和 Shell 调用均可能等待系统响应。
    enum class Launch { Started, Busy, Failed };
    auto *job=new QFutureWatcher<Launch>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job,name=app.name] {
        job->deleteLater();
        if (job->result()==Launch::Started) {
            m_timer->start(500);
            return;
        }
        if (job->result()==Launch::Busy)
            MessageDialog::info(this,name,QCoreApplication::translate("CloudClean", "程序仍在运行，请完全退出后重试。"));
        else m_outcome=QCoreApplication::translate("CloudClean", "启动取消、无法跟踪进程或注册信息已变更，队列已停止。");
        refresh();
    });
    m_summary->setText(QCoreApplication::translate("CloudClean", "正在等待 %1 的卸载程序退出…").arg(app.name));
    job->setFuture(QtConcurrent::run([session=m_session,app,quiet] {
        if (quiet && AppResidue::running(app)) return Launch::Busy;
#ifdef Q_OS_WIN
        const auto com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
#endif
        const auto started=session->start(app,quiet);
#ifdef Q_OS_WIN
        if (SUCCEEDED(com)) CoUninitialize();
#endif
        return started ? Launch::Started : Launch::Failed;
    }));
}
