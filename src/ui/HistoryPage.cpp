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
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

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
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 26px; font-weight: 700; background: transparent;"));
    m_captionLabel = new QLabel(QCoreApplication::translate("CloudClean", "记录每次垃圾清理与注册表清理的结果，保存在本地 history.json"), this);
    m_captionLabel->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    titleBox->addWidget(title);
    titleBox->addWidget(m_captionLabel);
    header->addLayout(titleBox);
    header->addStretch(1);

    m_clearButton = new QPushButton(QCoreApplication::translate("CloudClean", "  清空记录"), this);
    m_clearButton->setObjectName(QStringLiteral("pillGhost"));
    m_clearButton->setIcon(IconProvider::icon(QStringLiteral("clean"), 15, QColor(0x55, 0x55, 0x5A)));
    m_clearButton->setIconSize(QSize(15, 15));
    m_clearButton->setCursor(Qt::PointingHandCursor);
    connect(m_clearButton, &QPushButton::clicked, this, &HistoryPage::onClearClicked);
    header->addWidget(m_clearButton, 0, Qt::AlignVCenter);
    root->addLayout(header);

    // ---------------- 列表 / 空状态 ----------------
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("historyCard"));
    card->setStyleSheet(QStringLiteral(
        "QFrame#historyCard { background: #FFFFFF; border: 1px solid #ECECEF; border-radius: 12px; }"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(1, 1, 1, 1);
    cardLayout->setSpacing(0);

    m_stack = new QStackedWidget(card);
    m_stack->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; border: none; }"));

    // 0：空状态
    auto *emptyPage = new QWidget(m_stack);
    auto *emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(24, 24, 24, 24);
    emptyLayout->setSpacing(10);
    emptyLayout->addStretch(1);
    auto *emptyIcon = new QLabel(emptyPage);
    emptyIcon->setFixedSize(76, 76);
    emptyIcon->setAlignment(Qt::AlignCenter);
    emptyIcon->setPixmap(IconProvider::pixmap(QStringLiteral("history"), 34, Theme::color(Theme::kPrimary)));
    emptyIcon->setStyleSheet(QStringLiteral("background: #FFF1F1; border-radius: 38px;"));
    emptyLayout->addWidget(emptyIcon, 0, Qt::AlignHCenter);
    auto *emptyTitle = new QLabel(QCoreApplication::translate("CloudClean", "还没有清理记录"), emptyPage);
    emptyTitle->setAlignment(Qt::AlignCenter);
    emptyTitle->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 17px; font-weight: 700; background: transparent;"));
    emptyLayout->addWidget(emptyTitle);
    auto *emptySub = new QLabel(QCoreApplication::translate("CloudClean", "完成一次垃圾清理或注册表清理后，结果会自动记录在这里，方便回顾释放了多少空间"), emptyPage);
    emptySub->setAlignment(Qt::AlignCenter);
    emptySub->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 13px; background: transparent;"));
    emptyLayout->addWidget(emptySub);
    emptyLayout->addStretch(1);
    m_stack->addWidget(emptyPage);

    // 1：记录列表
    auto *scroll = new QScrollArea(m_stack);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_listContainer = new QWidget();
    m_listContainer->setStyleSheet(QStringLiteral("background: transparent;"));
    m_listLayout = new QVBoxLayout(m_listContainer);
    m_listLayout->setContentsMargins(16, 14, 16, 14);
    m_listLayout->setSpacing(10);
    m_listLayout->addStretch(1);
    scroll->setWidget(m_listContainer);
    m_stack->addWidget(scroll);

    cardLayout->addWidget(m_stack);
    root->addWidget(card, 1);

    reload();
}

void HistoryPage::reload()
{
    rebuild();
}

void HistoryPage::rebuild()
{
    const QVector<HistoryRecord> records = m_history ? m_history->records() : QVector<HistoryRecord>{};
    m_clearButton->setEnabled(!records.isEmpty());

    // 清空旧卡片（保留末尾的 stretch）。
    while (m_listLayout->count() > 0) {
        QLayoutItem *item = m_listLayout->takeAt(0);
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    if (records.isEmpty()) {
        m_captionLabel->setText(QCoreApplication::translate("CloudClean", "记录每次垃圾清理与注册表清理的结果，保存在本地 history.json"));
        m_stack->setCurrentIndex(0);
        m_listLayout->addStretch(1);
        return;
    }

    m_captionLabel->setText(QCoreApplication::translate("CloudClean", "共 %1 条记录 · 最新记录在最前 · 保存在本地 history.json").arg(records.size()));

    for (const HistoryRecord &record : records) {
        auto *row = new QFrame(m_listContainer);
        row->setObjectName(QStringLiteral("historyRow"));
        row->setStyleSheet(QStringLiteral(
            "QFrame#historyRow { background: #FCFCFD; border: 1px solid #F1F1F3; border-radius: 10px; }"
            "QLabel { background: transparent; border: none; }"));
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(14, 12, 18, 12);
        rowLayout->setSpacing(12);

        const bool isRegistry = record.type.contains("Registry", Qt::CaseInsensitive) || record.type.contains(QString::fromUtf8("注册表"));
        auto *tile = new QLabel(row);
        tile->setFixedSize(38, 38);
        tile->setAlignment(Qt::AlignCenter);
        tile->setPixmap(IconProvider::pixmap(isRegistry ? QStringLiteral("registry") : QStringLiteral("clean"), 19,
                                            Theme::color(Theme::kPrimary)));
        tile->setStyleSheet(QStringLiteral("background: #FFF1F1; border-radius: 10px;"));
        rowLayout->addWidget(tile, 0, Qt::AlignVCenter);

        auto *textBox = new QVBoxLayout();
        textBox->setSpacing(3);
        auto *topLine = new QHBoxLayout();
        topLine->setSpacing(8);
        auto *typeChip = new QLabel(isRegistry ? QCoreApplication::translate("CloudClean", "注册表清理") : QCoreApplication::translate("CloudClean", "垃圾清理"), row);
        typeChip->setStyleSheet(QStringLiteral(
            "background: #FFF1F1; color: #EC4141; border-radius: 8px; padding: 1px 8px; font-size: 11px; font-weight: 600;"));
        auto *timeLabel = new QLabel(record.time, row);
        timeLabel->setStyleSheet(QStringLiteral("color: #9A9A9E; font-size: 12px;"));
        topLine->addWidget(typeChip);
        topLine->addWidget(timeLabel);
        topLine->addStretch(1);
        textBox->addLayout(topLine);

        auto *summary = new QLabel(record.summary, row);
        summary->setWordWrap(true);
        summary->setTextFormat(Qt::PlainText);
        summary->setStyleSheet(QStringLiteral("color: #26262A; font-size: 13px;"));
        textBox->addWidget(summary);
        rowLayout->addLayout(textBox, 1);

        // 右侧突出展示释放的空间（注册表清理没有空间变化，则展示删除项数）。
        auto *metric = new QLabel(row);
        if (record.freedBytes > 0) {
            metric->setText(Format::bytes(record.freedBytes));
            metric->setToolTip(QCoreApplication::translate("CloudClean", "释放了 %1 字节").arg(Format::count(record.freedBytes)));
        } else if (record.registryRemoved > 0) {
            metric->setText(QCoreApplication::translate("CloudClean", "%1 项").arg(record.registryRemoved));
            metric->setToolTip(QCoreApplication::translate("CloudClean", "删除了 %1 项无效注册表项").arg(record.registryRemoved));
        } else {
            metric->setText(QStringLiteral("—"));
        }
        metric->setStyleSheet(QStringLiteral("color: #EC4141; font-size: 16px; font-weight: 700;"));
        rowLayout->addWidget(metric, 0, Qt::AlignVCenter);

        m_listLayout->addWidget(row);
    }
    m_listLayout->addStretch(1);
    m_stack->setCurrentIndex(1);
}

void HistoryPage::onClearClicked()
{
    if (!m_history || m_history->records().isEmpty()) {
        return;
    }
    if (!MessageDialog::confirm(this, QCoreApplication::translate("CloudClean", "确认清空全部清理记录？"),
                                QCoreApplication::translate("CloudClean", "将删除本地历史记录文件，不会影响已经清理的文件，也不会删除注册表备份。"),
                                QCoreApplication::translate("CloudClean", "清空记录"), QCoreApplication::translate("CloudClean", "取消"))) {
        return;
    }
    m_history->clear();
    rebuild();
}
