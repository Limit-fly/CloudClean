#include <QCoreApplication>
#include "ui/HardwareDetailWidget.h"

#include "app/IconProvider.h"
#include "app/Theme.h"

#include <QClipboard>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

namespace {

/// 圆角图标底座（浅红底 + 红色线性图标），详情页头部与卡片共用同一视觉语言。
QLabel *makeIconTile(const QString &iconName, int tileSize, int iconSize, QWidget *parent)
{
    auto *tile = new QLabel(parent);
    tile->setFixedSize(tileSize, tileSize);
    tile->setAlignment(Qt::AlignCenter);
    tile->setPixmap(IconProvider::pixmap(iconName, iconSize, Theme::color(Theme::kPrimary)));
    tile->setStyleSheet(QStringLiteral("background: #FFF1F1; border-radius: %1px;").arg(tileSize / 4));
    return tile;
}

QLabel *makeValueLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // 水平策略设为 Ignored：长路径 / 硬件 ID 不会把布局撑宽，而是在列宽内自动换行。
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    label->setStyleSheet(QStringLiteral("color: #26262A; font-size: 13px; background: transparent;"));
    return label;
}

QLabel *makeKeyLabel(const QString &text, int width, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setFixedWidth(width);
    // 宽度不足时自动换行，避免长标签（如“支持的显示模式（32 位色）”）被裁掉首字。
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setAlignment(Qt::AlignRight | Qt::AlignTop);
    label->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 13px; padding-top: 1px; background: transparent;"));
    return label;
}

/// 分组标题：红色小竖条 + 加粗标题文字（自动换行，适配很长的显卡型号）。
QWidget *makeHeading(const QString &text, QWidget *parent, int leftMargin = 0)
{
    auto *heading = new QWidget(parent);
    auto *row = new QHBoxLayout(heading);
    row->setContentsMargins(leftMargin, 0, 0, 0);
    row->setSpacing(8);
    auto *bar = new QFrame(heading);
    bar->setFixedSize(3, 14);
    bar->setStyleSheet(QStringLiteral("background: #EC4141; border-radius: 1.5px;"));
    auto *title = new QLabel(text, heading);
    title->setWordWrap(true);
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 14px; font-weight: 700; background: transparent;"));
    row->addWidget(bar, 0, Qt::AlignTop);
    row->addWidget(title, 1);
    return heading;
}

/// 设备子分组标题：红色圆点 + 稍小的加粗标题（如 "显卡 1：..." / "网卡 1：..." / "硬盘 1：..."）。
/// 与上方带竖条的分组标题形成清晰的层级区分。
QWidget *makeSubHeading(const QString &text, QWidget *parent)
{
    auto *heading = new QWidget(parent);
    auto *row = new QHBoxLayout(heading);
    row->setContentsMargins(2, 0, 0, 0);
    row->setSpacing(8);
    // 用 7×18 的小容器包住圆点，使其与标题首行文字垂直居中（标题换行时圆点仍停在首行）。
    auto *dotBox = new QWidget(heading);
    dotBox->setFixedSize(7, 18);
    auto *dotLayout = new QVBoxLayout(dotBox);
    dotLayout->setContentsMargins(0, 0, 0, 0);
    auto *dot = new QFrame(dotBox);
    dot->setFixedSize(7, 7);
    dot->setStyleSheet(QStringLiteral("background: #EC4141; border-radius: 3.5px;"));
    dotLayout->addWidget(dot, 0, Qt::AlignCenter);
    auto *title = new QLabel(text, heading);
    title->setWordWrap(true);
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet(QStringLiteral("color: #2A2A2E; font-size: 13px; font-weight: 700; background: transparent;"));
    row->addWidget(dotBox, 0, Qt::AlignTop);
    row->addWidget(title, 1);
    return heading;
}

} // namespace

HardwareDetailWidget::HardwareDetailWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    root->addWidget(m_scroll);

    m_copyResetTimer = new QTimer(this);
    m_copyResetTimer->setSingleShot(true);
    m_copyResetTimer->setInterval(1600);
    // “复制本页”按钮的文案在 1.6 秒后恢复（按钮会随内容重建，故只绑定一次定时器）。
    connect(m_copyResetTimer, &QTimer::timeout, this, [this]() {
        if (m_copyButton) {
            m_copyButton->setText(QCoreApplication::translate("CloudClean", " 复制本页"));
            m_copyButton->setIcon(IconProvider::icon(QStringLiteral("copy"), 14, QColor(0x7A, 0x7A, 0x7E)));
            m_copyButton->setStyleSheet(QString());
        }
    });
}

void HardwareDetailWidget::setDetail(const HardwareDetail &detail)
{
    m_plainText = HardwareContent::detailToPlainText(detail);

    // 重建滚动内容；QScrollArea::setWidget 会接管旧内容的所有权并在之后销毁。
    auto *content = new QWidget();
    content->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(32, 18, 24, 28);
    layout->setSpacing(0);

    layout->addWidget(buildHeader(detail));

    for (const KvSection &section : detail.sections) {
        layout->addSpacing(22);
        layout->addWidget(buildSection(section));
    }
    layout->addStretch(1);

    m_scroll->setWidget(content);
    m_content = content;
    m_scroll->verticalScrollBar()->setValue(0);
}

QWidget *HardwareDetailWidget::buildHeader(const HardwareDetail &detail)
{
    auto *header = new QWidget(m_content);
    auto *row = new QHBoxLayout(header);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(16);

    row->addWidget(makeIconTile(detail.icon, 60, 30, header), 0, Qt::AlignTop);

    auto *textBox = new QVBoxLayout();
    textBox->setContentsMargins(0, 2, 0, 0);
    textBox->setSpacing(5);
    auto *title = new QLabel(detail.title, header);
    title->setWordWrap(true);
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 21px; font-weight: 700; background: transparent;"));
    auto *subtitle = new QLabel(detail.subtitle, header);
    subtitle->setWordWrap(true);
    subtitle->setTextFormat(Qt::PlainText);
    subtitle->setStyleSheet(QStringLiteral("color: #7A7A7E; font-size: 13px; background: transparent;"));
    textBox->addWidget(title);
    textBox->addWidget(subtitle);
    row->addLayout(textBox, 1);

    m_copyButton = new QPushButton(QCoreApplication::translate("CloudClean", " 复制本页"), header);
    m_copyButton->setObjectName(QStringLiteral("mutedLink"));
    m_copyButton->setIcon(IconProvider::icon(QStringLiteral("copy"), 14, QColor(0x7A, 0x7A, 0x7E)));
    m_copyButton->setIconSize(QSize(14, 14));
    m_copyButton->setCursor(Qt::PointingHandCursor);
    m_copyButton->setFocusPolicy(Qt::NoFocus);
    connect(m_copyButton, &QPushButton::clicked, this, &HardwareDetailWidget::copyToClipboard);
    row->addWidget(m_copyButton, 0, Qt::AlignTop);
    return header;
}

QWidget *HardwareDetailWidget::buildSection(const KvSection &section)
{
    auto *wrapper = new QWidget(m_content);
    auto *layout = new QVBoxLayout(wrapper);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // 分组标题：红色小竖条 + 加粗标题
    if (!section.title.isEmpty()) {
        layout->addWidget(makeHeading(section.title, wrapper));
        layout->addSpacing(10);
    }

    bool hasPrevious = false;
    // 1) 并排分栏卡片（内存条 / 显示器）
    if (!section.cards.isEmpty()) {
        layout->addWidget(buildCardsRow(section.cards, section.cardColumns, wrapper));
        hasPrevious = true;
    }
    // 2) 普通键值卡片
    if (!section.rows.isEmpty()) {
        if (hasPrevious) {
            layout->addSpacing(12);
        }
        layout->addWidget(buildKvCard(section.rows, section.columns, wrapper, section.fullWidthRows));
        hasPrevious = true;
    }
    // 3) 带子标题的设备分组（显卡 / 网卡 / 硬盘）
    for (const KvGroup &group : section.groups) {
        if (hasPrevious) {
            layout->addSpacing(14);
        }
        layout->addWidget(buildGroupBlock(group, wrapper));
        hasPrevious = true;
    }
    return wrapper;
}

QWidget *HardwareDetailWidget::buildKvCard(const QVector<QPair<QString, QString>> &rows, int columns, QWidget *parent,
                                          const QVector<int> &wideRows)
{
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("kvCard"));
    card->setStyleSheet(QStringLiteral(
        "QFrame#kvCard { background: #FFFFFF; border: 1px solid #F0F0F2; border-radius: 12px; }"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 2, 22, 2);
    cardLayout->setSpacing(0);

    const int effectiveColumns = (columns == 1) ? 1 : 2;

    // 键列宽度按本卡片最长标签实际测量，避免固定宽度把长标签（如“支持的显示模式（32 位色）”）裁掉首字。
    QFont keyFont = font();
    keyFont.setPixelSize(13);
    const QFontMetrics keyMetrics(keyFont);
    int maxKeyAdvance = 0;
    for (const auto &pair : rows) {
        maxKeyAdvance = qMax(maxKeyAdvance, keyMetrics.horizontalAdvance(pair.first));
    }
    const int baseKeyWidth = (effectiveColumns == 1) ? 148 : 112;
    const int maxKeyWidth = (effectiveColumns == 1) ? 260 : 176;
    const int keyWidth = qBound(baseKeyWidth, maxKeyAdvance + 6, maxKeyWidth);

    // 双列模式：每行最多放两对键值；wideRows 中的行（如网卡 IP 地址）独占整行；
    // 落单的键值或独占行会自动占满整行剩余宽度。
    int i = 0;
    while (i < rows.size()) {
        auto *rowFrame = new QFrame(card);
        rowFrame->setObjectName(QStringLiteral("kvRow"));
        rowFrame->setStyleSheet(QStringLiteral(
            "QFrame#kvRow { background: transparent; border: none; border-bottom: 1px solid #F3F3F4; }"
            "QLabel { border: none; }"));
        auto *rowLayout = new QHBoxLayout(rowFrame);
        rowLayout->setContentsMargins(0, 12, 0, 12);
        rowLayout->setSpacing(0);

        const bool firstIsWide = wideRows.contains(i);
        const int span = (!firstIsWide && effectiveColumns == 2 && i + 1 < rows.size() && !wideRows.contains(i + 1)) ? 2 : 1;
        for (int col = 0; col < span; ++col) {
            const int index = i + col;
            if (col > 0) {
                rowLayout->addSpacing(36);
            }
            const auto &pair = rows.at(index);
            rowLayout->addWidget(makeKeyLabel(pair.first, keyWidth, rowFrame), 0, Qt::AlignTop);
            rowLayout->addSpacing(18);
            rowLayout->addWidget(makeValueLabel(pair.second, rowFrame), 1);
        }
        cardLayout->addWidget(rowFrame);
        i += span;
    }
    return card;
}

QWidget *HardwareDetailWidget::buildGroupBlock(const KvGroup &group, QWidget *parent)
{
    auto *block = new QWidget(parent);
    auto *layout = new QVBoxLayout(block);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // 子分组标题，例如 "显卡 1：Intel(R) HD Graphics 4600" / "网卡 1：Realtek PCIe GbE Family Controller"
    layout->addWidget(makeSubHeading(group.title, block));
    layout->addSpacing(8);
    layout->addWidget(buildKvCard(group.rows, group.columns, block, group.fullWidthRows));
    return block;
}

QWidget *HardwareDetailWidget::buildCardsRow(const QVector<InfoCard> &cards, int maxColumns, QWidget *parent)
{
    auto *row = new QWidget(parent);
    auto *grid = new QGridLayout(row);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(12);

    // 有几栏就分几栏：默认每张卡片占一栏，单行最多 4 栏，超出后自动换行。
    int columns = maxColumns > 0 ? maxColumns : cards.size();
    columns = qBound(1, columns, 4);
    if (cards.size() < columns) {
        columns = qMax(1, cards.size());
    }
    for (int i = 0; i < cards.size(); ++i) {
        grid->addWidget(buildInfoCard(cards.at(i), row), i / columns, i % columns);
    }
    for (int c = 0; c < columns; ++c) {
        grid->setColumnStretch(c, 1);
    }
    return row;
}

QWidget *HardwareDetailWidget::buildInfoCard(const InfoCard &card, QWidget *parent)
{
    auto *frame = new QFrame(parent);
    frame->setObjectName(QStringLiteral("infoCard"));
    frame->setStyleSheet(QStringLiteral(
        "QFrame#infoCard { background: #FFFFFF; border: 1px solid #F0F0F2; border-radius: 12px; }"
        "QLabel { border: none; background: transparent; }"));
    auto *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(16, 14, 16, 8);
    layout->setSpacing(0);

    // 卡片头部：小图标 + 标题（如 "内存条 1"）+ 副标题（插槽 / 显示器名称）
    auto *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(10);
    const QString iconName = card.icon.isEmpty() ? QStringLiteral("chip") : card.icon;
    header->addWidget(makeIconTile(iconName, 32, 17, frame), 0, Qt::AlignTop);

    auto *titleBox = new QVBoxLayout();
    titleBox->setContentsMargins(0, 0, 0, 0);
    titleBox->setSpacing(2);
    auto *title = new QLabel(card.title, frame);
    title->setWordWrap(true);
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet(QStringLiteral("color: #1F1F1F; font-size: 14px; font-weight: 700;"));
    titleBox->addWidget(title);
    if (!card.subtitle.isEmpty()) {
        auto *subtitle = new QLabel(card.subtitle, frame);
        subtitle->setWordWrap(true);
        subtitle->setTextFormat(Qt::PlainText);
        subtitle->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 12px;"));
        titleBox->addWidget(subtitle);
    }
    header->addLayout(titleBox, 1);
    layout->addLayout(header);
    layout->addSpacing(8);

    // 卡片内容：每项竖排（灰色小标签在上、深色值在下），窄栏下也能完整显示。
    for (const auto &pair : card.rows) {
        auto *rowFrame = new QFrame(frame);
        rowFrame->setObjectName(QStringLiteral("infoCardRow"));
        rowFrame->setStyleSheet(QStringLiteral(
            "QFrame#infoCardRow { background: transparent; border: none; border-bottom: 1px solid #F3F3F4; }"));
        auto *rowLayout = new QVBoxLayout(rowFrame);
        rowLayout->setContentsMargins(0, 7, 0, 7);
        rowLayout->setSpacing(2);

        auto *key = new QLabel(pair.first, rowFrame);
        key->setStyleSheet(QStringLiteral("color: #8A8A8E; font-size: 12px;"));
        auto *value = new QLabel(pair.second, rowFrame);
        value->setWordWrap(true);
        value->setTextFormat(Qt::PlainText);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        value->setStyleSheet(QStringLiteral("color: #26262A; font-size: 13px;"));
        rowLayout->addWidget(key);
        rowLayout->addWidget(value);
        layout->addWidget(rowFrame);
    }
    layout->addStretch(1);
    return frame;
}

void HardwareDetailWidget::copyToClipboard()
{
    QGuiApplication::clipboard()->setText(m_plainText);
    if (m_copyButton) {
        m_copyButton->setText(QCoreApplication::translate("CloudClean", " 已复制到剪贴板"));
        m_copyButton->setIcon(IconProvider::icon(QStringLiteral("check"), 14, Theme::color(Theme::kPrimary)));
        m_copyButton->setStyleSheet(QStringLiteral("color: #EC4141;"));
    }
    m_copyResetTimer->start();
}
