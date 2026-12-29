#include "app/Theme.h"
#include "ui/widgets/CheckDelegate.h"

#include "app/IconProvider.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

namespace {

constexpr int kBaseLeft = 14;   ///< 第一列左侧留白
constexpr int kLevelIndent = 20;///< 每层缩进（= 箭头宽度 + 间距，保证文件行与文件夹行复选框左对齐）
constexpr int kArrowSize = 16;
constexpr int kCheckSize = 16;
constexpr int kIconSize = 18;
constexpr int kRightPadding = 16; ///< 与表头单元格左右内边距保持一致

bool isCategoryKind(int kind)
{
    return kind == CheckDelegate::CategoryKind || kind == CheckDelegate::RegistryCategoryKind;
}

} // namespace

CheckDelegate::CheckDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

CheckDelegate::RowLayout CheckDelegate::layoutRow(const QStyleOptionViewItem &option, int level, int kind,
                                                  bool hasArrow, bool hasIcon) const
{
    Q_UNUSED(kind)
    RowLayout layout;
    // 每层缩进 20px：文件夹行 = 基础 + 1*20 + 箭头(16+4)，文件行 = 基础 + 2*20，两者复选框左边缘对齐。
    int x = option.rect.left() + kBaseLeft + level * kLevelIndent;
    const int centerY = option.rect.top() + option.rect.height() / 2;

    if (hasArrow) {
        layout.hasArrow = true;
        layout.arrowRect = QRect(x, centerY - kArrowSize / 2, kArrowSize, kArrowSize);
        x += kArrowSize + 4;
    }

    layout.checkRect = QRect(x, centerY - kCheckSize / 2, kCheckSize, kCheckSize);
    x += kCheckSize + 10;

    if (hasIcon) {
        layout.iconX = x;
        x += kIconSize + 8;
    }
    layout.textX = x;
    return layout;
}

void CheckDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::TextAntialiasing, true);

    // 行级数据（勾选状态 / 类型 / 层级 / 对齐方式）统一存放在第 0 列，右侧列通过 sibling 读取。
    const QModelIndex first = index.siblingAtColumn(0);
    const int kind = first.data(KindRole).toInt();
    const int level = first.data(LevelRole).toInt();
    const int checkState = first.data(CheckRole).toInt();
    const bool hovered = option.state & QStyle::State_MouseOver;

    // 行悬停底色（网易云列表的浅灰 hover）
    if (hovered) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(Theme::color("#FAFAFB"));
        painter->drawRoundedRect(option.rect.adjusted(4, 2, -4, -2), 8, 8);
    }

    // ---------------- 右侧数值列（大小 / 文件数） ----------------
    if (index.column() > 0) {
        QFont font = option.font;
        font.setPixelSize(13);
        font.setBold(isCategoryKind(kind));
        painter->setFont(font);
        const bool sizeColumn = index.column() == 1;
        QColor color;
        if (isCategoryKind(kind)) {
            color = Theme::color("#1F1F1F"); // 分类行：加粗深色
        } else if (sizeColumn) {
            color = Theme::color("#3A3A3E"); // 大小列 / 类别列
        } else if (kind == RegistryEntryKind) {
            color = Theme::color("#6A6A70"); // 注册表判定依据：中等灰度，保证可读性
        } else {
            color = Theme::color("#9A9A9E"); // 清理树的文件数：浅灰
        }
        painter->setPen(color);
        const bool alignLeft = first.data(AlignLeftRole).toBool();
        QFontMetrics metrics(font);
        const QString fullText = index.data(Qt::DisplayRole).toString();
        if (alignLeft) {
            const QRect textRect = option.rect.adjusted(kRightPadding, 0, -kRightPadding, 0);
            painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                              metrics.elidedText(fullText, Qt::ElideRight, textRect.width()));
        } else {
            const QRect textRect = option.rect.adjusted(0, 0, -kRightPadding, 0);
            painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignRight,
                              metrics.elidedText(fullText, Qt::ElideRight, textRect.width()));
        }
        painter->restore();
        return;
    }

    // ---------------- 第一列：箭头 + 复选框 + 图标 + 文字 ----------------
    const bool hasArrow = index.data(KindRole).toInt() != FileKind
                          && index.data(KindRole).toInt() != RegistryEntryKind
                          && (index.model()->hasChildren(index) || index.data(ExpandedRole).toBool());
    const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
    const bool hasIcon = !icon.isNull();
    const RowLayout layout = layoutRow(option, level, kind, hasArrow, hasIcon);

    // 展开箭头
    if (layout.hasArrow) {
        bool expanded = index.data(ExpandedRole).toBool() || (option.state & QStyle::State_Open);
        const QString arrowName = expanded ? QStringLiteral("chevronDown") : QStringLiteral("chevronRight");
        const QPixmap arrow = IconProvider::pixmap(arrowName, kArrowSize, Theme::color("#9A9A9E"));
        painter->drawPixmap(layout.arrowRect, arrow);
    }

    // 复选框
    {
        const QRectF box = QRectF(layout.checkRect).adjusted(0.5, 0.5, -0.5, -0.5);
        if (checkState == 1 || checkState == 2) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(Theme::color("#EC4141"));
            painter->drawRoundedRect(box, 4, 4);
            painter->setPen(QPen(Theme::current().dark ? QColor("#111827") : QColor(Qt::white), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            if (checkState == 1) {
                QPainterPath tick;
                tick.moveTo(box.left() + 3.6, box.top() + 8.2);
                tick.lineTo(box.left() + 6.6, box.top() + 11.1);
                tick.lineTo(box.left() + 11.6, box.top() + 5.4);
                painter->setBrush(Qt::NoBrush);
                painter->drawPath(tick);
            } else {
                painter->drawLine(QPointF(box.left() + 4.0, box.center().y()),
                                  QPointF(box.right() - 4.0, box.center().y()));
            }
        } else {
            painter->setPen(QPen(Theme::color(hovered ? "#EC4141" : "#C9C9CC"), 1.3));
            painter->setBrush(Theme::color(Theme::kBackground));
            painter->drawRoundedRect(box, 4, 4);
        }
    }

    // 图标
    if (hasIcon) {
        const QPixmap pm = icon.pixmap(QSize(kIconSize, kIconSize), QIcon::Normal, QIcon::Off);
        const int centerY = option.rect.top() + option.rect.height() / 2;
        painter->drawPixmap(layout.iconX, centerY - kIconSize / 2, pm);
    }

    // 主标题 + 灰色辅标题
    const int contentRight = option.rect.right() - kRightPadding;
    const int available = qMax(0, contentRight - layout.textX);
    const QString primaryText = index.data(Qt::DisplayRole).toString();
    QString secondaryText = index.data(SecondaryRole).toString();

    QFont primaryFont = option.font;
    const bool category = isCategoryKind(kind);
    primaryFont.setPixelSize(category ? 14 : 13);
    primaryFont.setBold(category);
    QFontMetrics primaryMetrics(primaryFont);

    int primaryWidth = primaryMetrics.horizontalAdvance(primaryText);
    if (primaryWidth > available) {
        painter->setFont(primaryFont);
        painter->setPen(Theme::color("#1F1F1F"));
        painter->drawText(QRect(layout.textX, option.rect.top(), available, option.rect.height()),
                          Qt::AlignVCenter | Qt::AlignLeft,
                          primaryMetrics.elidedText(primaryText, Qt::ElideRight, available));
        painter->restore();
        return;
    }

    QColor primaryColor = Theme::color("#1F1F1F");
    if (kind == FolderKind) {
        primaryColor = Theme::color("#2A2A2E");
    } else if (kind == FileKind) {
        primaryColor = Theme::color("#4A4A4F");
    }
    painter->setFont(primaryFont);
    painter->setPen(primaryColor);
    painter->drawText(QRect(layout.textX, option.rect.top(), primaryWidth + 2, option.rect.height()),
                      Qt::AlignVCenter | Qt::AlignLeft, primaryText);

    if (!secondaryText.isEmpty()) {
        QFont secondaryFont = option.font;
        secondaryFont.setPixelSize(12);
        QFontMetrics secondaryMetrics(secondaryFont);
        const int secondaryX = layout.textX + primaryWidth + 10;
        const int secondaryAvailable = contentRight - secondaryX;
        if (secondaryAvailable > 28) {
            painter->setFont(secondaryFont);
            painter->setPen(Theme::color("#9E9EA3"));
            painter->drawText(QRect(secondaryX, option.rect.top(), secondaryAvailable, option.rect.height()),
                              Qt::AlignVCenter | Qt::AlignLeft,
                              secondaryMetrics.elidedText(secondaryText, Qt::ElideMiddle, secondaryAvailable));
        }
    }

    painter->restore();
}

QSize CheckDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    Q_UNUSED(option)
    const int kind = index.data(KindRole).toInt();
    return QSize(160, isCategoryKind(kind) ? 46 : 40);
}

bool CheckDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                                const QModelIndex &index)
{
    Q_UNUSED(model)
    if (event->type() != QEvent::MouseButtonRelease || index.column() != 0) {
        return false;
    }
    auto *mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() != Qt::LeftButton) {
        return false;
    }

    const int kind = index.data(KindRole).toInt();
    const int level = index.data(LevelRole).toInt();
    const bool hasArrow = (kind != FileKind && kind != RegistryEntryKind)
                          && (index.model()->hasChildren(index) || index.data(ExpandedRole).toBool());
    const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
    const RowLayout layout = layoutRow(option, level, kind, hasArrow, !icon.isNull());
    const QPoint pos = mouse->pos();

    if (layout.checkRect.adjusted(-4, -6, 6, 6).contains(pos)) {
        emit checkClicked(index);
        return true;
    }
    if (layout.hasArrow && layout.arrowRect.adjusted(-4, -8, 6, 8).contains(pos)) {
        emit expandClicked(index);
        return true;
    }
    return false;
}
