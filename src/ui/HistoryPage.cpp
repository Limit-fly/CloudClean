#include <QCoreApplication>
#include "ui/HistoryPage.h"

#include "app/IconProvider.h"
#include "app/Theme.h"
#include "core/CleanHistory.h"
#include "core/Format.h"
#include "ui/widgets/MessageDialog.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include "app/WorkPools.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QListWidget>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {
enum Field { Title = Qt::UserRole, Metric, Glyph };

// 每条记录只保存数据。滚动时仅绘制视口内的卡片，换肤无需逐个重设数百个标签。
class HistoryCards final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &) const override { return {320,82}; }
    void paint(QPainter *p,const QStyleOptionViewItem &opt,const QModelIndex &index) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRect box=opt.rect.adjusted(10,5,-10,-5);
        const int y=box.center().y();
        p->setPen(Qt::NoPen);
        p->setBrush(Theme::color("#FCFCFD"));
        p->drawRoundedRect(box,10,10);
        p->setBrush(Theme::color("#FFF1F1"));
        p->drawRoundedRect(QRect(box.left()+14,y-19,38,38),10,10);
        p->drawPixmap(box.left()+23,y-10,IconProvider::pixmap(index.data(Glyph).toString(),20,Theme::primary()));
        auto font=opt.font;
        font.setPixelSize(16);
        font.setBold(true);
        p->setFont(font);
        p->setPen(Theme::primary());
        const auto metric=index.data(Metric).toString();
        const int width=p->fontMetrics().horizontalAdvance(metric);
        p->drawText(box.adjusted(0,0,-18,0),Qt::AlignRight|Qt::AlignVCenter,metric);
        const QRect body=box.adjusted(66,10,-width-32,-10);
        font.setPixelSize(12);
        p->setFont(font);
        p->drawText(body,Qt::AlignTop|Qt::AlignLeft,index.data(Title).toString());
        font.setBold(false);
        font.setPixelSize(13);
        p->setFont(font);
        p->setPen(Theme::color("#26262A"));
        p->drawText(body,Qt::AlignBottom|Qt::AlignLeft,p->fontMetrics().elidedText(
            index.data().toString(),Qt::ElideRight,body.width()));
        p->restore();
    }
};
}

HistoryPage::HistoryPage(CleanHistory *history, QWidget *parent)
    : QWidget(parent)
    , m_history(history)
{
    setObjectName(QStringLiteral("pageRoot"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(32, 24, 32, 14);
    root->setSpacing(14);

    // ---------------- 标题区 ----------------
    auto *header = new QHBoxLayout();
    header->setSpacing(10);
    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(4);
    auto *title = new QLabel(QCoreApplication::translate("CloudClean", "清理记录"), this);
    Theme::set(title,QStringLiteral("color: #1F1F1F; font-size: 26px; font-weight: 700; background: transparent;"));
    m_captionLabel = new QLabel(QCoreApplication::translate("CloudClean", "记录每次垃圾清理与注册表清理的结果，保存在本地 history.json"), this);
    Theme::set(m_captionLabel,QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    titleBox->addWidget(title);
    titleBox->addWidget(m_captionLabel);
    header->addLayout(titleBox);
    header->addStretch(1);

    m_clearButton = new QPushButton(QCoreApplication::translate("CloudClean", "  清空记录"), this);
    m_clearButton->setObjectName(QStringLiteral("pillGhost"));
    m_clearButton->setIcon(Theme::icon(QStringLiteral("clean"), 15, "#55555A"));
    m_clearButton->setIconSize(QSize(15, 15));
    m_clearButton->setCursor(Qt::PointingHandCursor);
    connect(m_clearButton, &QPushButton::clicked, this, &HistoryPage::onClearClicked);
    header->addWidget(m_clearButton, 0, Qt::AlignVCenter);
    root->addLayout(header);

    // ---------------- 列表 / 空状态 ----------------
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("historyCard"));
    Theme::set(card,QStringLiteral(
        "QFrame#historyCard { background: #FFFFFF; border: 1px solid #ECECEF; border-radius: 12px; }"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(1, 1, 1, 1);
    cardLayout->setSpacing(0);

    m_stack = new QStackedWidget(card);
    Theme::set(m_stack,QStringLiteral("QStackedWidget { background: transparent; border: none; }"));

    // 0：空状态
    auto *emptyPage = new QWidget(m_stack);
    auto *emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(24, 24, 24, 24);
    emptyLayout->setSpacing(10);
    emptyLayout->addStretch(1);
    auto *emptyIcon = new QLabel(emptyPage);
    emptyIcon->setFixedSize(76, 76);
    emptyIcon->setAlignment(Qt::AlignCenter);
    Theme::labelIcon(emptyIcon, QStringLiteral("history"), 34, Theme::kPrimary);
    Theme::set(emptyIcon,QStringLiteral("background: #FFF1F1; border-radius: 38px;"));
    emptyLayout->addWidget(emptyIcon, 0, Qt::AlignHCenter);
    auto *emptyTitle = new QLabel(QCoreApplication::translate("CloudClean", "还没有清理记录"), emptyPage);
    emptyTitle->setAlignment(Qt::AlignCenter);
    Theme::set(emptyTitle,QStringLiteral("color: #1F1F1F; font-size: 17px; font-weight: 700; background: transparent;"));
    emptyLayout->addWidget(emptyTitle);
    auto *emptySub = new QLabel(QCoreApplication::translate("CloudClean", "完成一次垃圾清理或注册表清理后，结果会自动记录在这里，方便回顾释放了多少空间"), emptyPage);
    emptySub->setAlignment(Qt::AlignCenter);
    Theme::set(emptySub,QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    emptyLayout->addWidget(emptySub);
    emptyLayout->addStretch(1);
    m_stack->addWidget(emptyPage);

    // 1：记录列表
    m_list=new QListWidget(m_stack);
    m_list->setObjectName("historyList");
    m_list->setItemDelegate(new HistoryCards(m_list));
    m_list->setUniformItemSizes(true);
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    Theme::set(m_list,"QListWidget { background: transparent; border: none; }");
    m_stack->addWidget(m_list);
    cardLayout->addWidget(m_stack);
    root->addWidget(card, 1);
    m_clearButton->setEnabled(false);
}

void HistoryPage::reload()
{
    load(false);
}

void HistoryPage::load(bool clear)
{
    if (!m_history) return;
    if (m_loading) { m_reload=true; return; }
    m_loading=true;
    m_clearButton->setEnabled(false);
    auto *job=new QFutureWatcher<QVector<HistoryRecord>>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job] {
        job->deleteLater();
        m_loading=false;
        if (m_reload) {
            m_reload=false;
            reload();
        } else rebuild(job->result());
    });
    job->setFuture(QtConcurrent::run(WorkPools::history(),[store=*m_history,clear]() mutable {
        if (clear) store.clear();
        return store.records();
    }));
}

void HistoryPage::rebuild(const QVector<HistoryRecord> &records)
{
    m_clearButton->setEnabled(!records.isEmpty());
    m_list->clear();
    if (records.isEmpty()) {
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "记录每次垃圾清理与注册表清理的结果，保存在本地 history.json"));
        m_stack->setCurrentIndex(0);
        return;
    }

    m_captionLabel->setText(QCoreApplication::translate("CloudClean", "共 %1 条记录 · 最新记录在最前 · 保存在本地 history.json").arg(records.size()));

    for (const HistoryRecord &record : records) {
        const bool registry=record.type.contains("Registry",Qt::CaseInsensitive) || record.type.contains(QStringLiteral("注册表"));
        const auto title=registry ? QCoreApplication::translate("CloudClean","注册表清理")
                                  : QCoreApplication::translate("CloudClean","垃圾清理");
        const QString metric=record.freedBytes ? Format::bytes(record.freedBytes) : record.registryRemoved ?
            QCoreApplication::translate("CloudClean","%1 项").arg(record.registryRemoved) : QStringLiteral("—");
        auto *item=new QListWidgetItem(record.summary);
        item->setData(Title,title+"    "+record.time);
        item->setData(Metric,metric);
        item->setData(Glyph,registry ? "registry" : "clean");
        item->setData(Qt::AccessibleTextRole,title+" "+record.time+" "+record.summary+" "+metric);
        item->setToolTip(record.summary.toHtmlEscaped() + (record.freedBytes ?
            "<br>"+QCoreApplication::translate("CloudClean","释放了 %1 字节").arg(Format::count(record.freedBytes)) :
            record.registryRemoved ? "<br>"+QCoreApplication::translate("CloudClean","删除了 %1 项无效注册表项").arg(record.registryRemoved) : QString()));
        m_list->addItem(item);
    }
    m_stack->setCurrentIndex(1);
}

void HistoryPage::onClearClicked()
{
    if (!m_history || m_loading || !m_list->count()) {
        return;
    }
    if (!MessageDialog::confirm(this, QCoreApplication::translate("CloudClean", "确认清空全部清理记录？"),
                                QCoreApplication::translate("CloudClean", "将删除本地历史记录文件，不会影响已经清理的文件，也不会删除注册表备份。"),
                                QCoreApplication::translate("CloudClean", "清空记录"), QCoreApplication::translate("CloudClean", "取消"))) {
        return;
    }
    load(true);
}
