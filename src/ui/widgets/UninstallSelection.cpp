// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/UninstallSelection.h"
#include "app/Theme.h"
#include "ui/widgets/UninstallIcons.h"
#include <QApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <iterator>

namespace {
constexpr int boxSize=18;

bool toggle(QTreeWidget *table,const QModelIndex &index)
{
    const auto first=index.siblingAtColumn(0);
    const auto state=first.data(Qt::CheckStateRole);
    if (!state.isValid() || !(first.flags() & Qt::ItemIsEnabled)
        || !(first.flags() & Qt::ItemIsUserCheckable)) return false;
    if (!table->isEnabled()) return false;
    return table->model()->setData(first,state.toInt()==Qt::Checked ? Qt::Unchecked : Qt::Checked,
                                   Qt::CheckStateRole);
}

// 不依赖 Windows 原生复选框颜色。空框始终为白色，在浅色表格上用深色描边。
QIcon checkIcon(bool checked,const QColor &accent,bool dark,qreal scale)
{
    QPixmap pixels(QSize(boxSize,boxSize)*scale);
    pixels.setDevicePixelRatio(scale);
    pixels.fill(Qt::transparent);
    QPainter p(&pixels);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(checked ? accent : QColor(Qt::white));
    p.setPen(QPen(dark ? QColor(Qt::white) : checked ? accent : QColor("#50617A"),1.5));
    p.drawRoundedRect(QRectF(1,1,16,16),4,4);
    if (checked) {
        p.setPen(QPen(dark ? QColor("#09172E") : QColor(Qt::white),2.3,
                      Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{4.6,9.1},{7.6,12.1},{13.5,5.9}});
    }
    p.end();
    QIcon icon(pixels);
    icon.addPixmap(pixels,QIcon::Selected);
    return icon;
}

// 有些运行库没有独立图标。用软件名称生成稳定的首字标记，不依赖安装顺序。
void drawInitial(QPainter *painter, const QRect &target, const QString &name)
{
    static constexpr QRgb colors[] = {0xff2366a1, 0xff047769, 0xff6749ac, 0xffad4b35, 0xff476281, 0xffa23869};
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor::fromRgb(colors[qHash(name, 0) % std::size(colors)]));
    painter->drawRoundedRect(target, 5, 5);
    auto font = painter->font();
    font.setPixelSize(12);
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(Qt::white);
    const auto initial = name.front().isHighSurrogate() ? name.left(2) : name.left(1);
    painter->drawText(target, Qt::AlignCenter, initial.toUpper());
}

class UninstallDelegate final : public QStyledItemDelegate {
public:
    explicit UninstallDelegate(QTreeWidget *view) : QStyledItemDelegate(view),m_view(view), m_loader(new UninstallIcons(view)) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        if (index.column() != 0) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        auto *style = m_view->style();
        // 由当前主题计算文字省略和背景范围，为复选框与应用图标保留独立空间。
        const auto area = style->subElementRect(QStyle::SE_ItemViewItemDecoration, &opt, m_view);
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, m_view);
        painter->save();
        painter->setClipRect(opt.rect, Qt::IntersectClip);
        const auto state = index.data(Qt::CheckStateRole);
        if (state.isValid())
            m_icons[state.toInt() == Qt::Checked].paint(painter, area.left(), area.center().y()-8, boxSize, boxSize);
        const QRect target(area.left()+26, area.center().y()-9, 20, 20);
        const auto icon = m_loader->request(index.data(UninstallIcons::SourceRole).toStringList());
        if (icon.isNull()) drawInitial(painter, target, opt.text.isEmpty() ? QStringLiteral("?") : opt.text);
        else {
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawPixmap(target, icon);
        }
        painter->restore();
    }

    bool editorEvent(QEvent *event,QAbstractItemModel *,const QStyleOptionViewItem &,
                     const QModelIndex &index) override
    {
        // 鼠标统一由整行点击处理，阻止 Qt 在复选框内再切换一次。
        if (event->type()!=QEvent::KeyPress) return false;
        const auto *key=static_cast<QKeyEvent *>(event);
        if (key->key()!=Qt::Key_Space && key->key()!=Qt::Key_Select) return false;
        return key->isAutoRepeat() || toggle(m_view,index);
    }

protected:
    void initStyleOption(QStyleOptionViewItem *option,const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option,index);
        const auto state=index.siblingAtColumn(0).data(Qt::CheckStateRole);
        const bool checked=state.isValid() && state.toInt()==Qt::Checked;
        option->state.setFlag(QStyle::State_Selected,checked);
        if (index.column()!=0) return;
        // 复用样式的图标布局，文字省略、对齐、列宽和高 DPI 均由视图处理。
        option->features.setFlag(QStyleOptionViewItem::HasCheckIndicator,false);
        option->features.setFlag(QStyleOptionViewItem::HasDecoration,true);
        option->decorationSize=QSize(49,20);
        const auto accent=Theme::primary();
        const bool dark=Theme::current().dark;
        const auto scale=m_view->devicePixelRatioF();
        if (scale!=m_scale || accent!=m_accent || dark!=m_dark) {
            m_scale=scale;
            m_accent=accent;
            m_dark=dark;
            m_icons[0]=checkIcon(false,accent,dark,scale);
            m_icons[1]=checkIcon(true,accent,dark,scale);
        }
        option->icon=QIcon();
    }
private:
    QTreeWidget *m_view;
    UninstallIcons *m_loader;
    mutable QIcon m_icons[2];
    mutable QColor m_accent;
    mutable qreal m_scale=0;
    mutable bool m_dark=false;
};
}

void setupUninstallSelection(QTreeWidget *table)
{
    table->setItemDelegate(new UninstallDelegate(table));
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setExpandsOnDoubleClick(false);
    QObject::connect(table,&QTreeWidget::clicked,table,[table](const QModelIndex &index){ toggle(table,index); });
    // Qt 将快速连点的第二次点击单独发送为 doubleClicked。
    QObject::connect(table,&QTreeWidget::doubleClicked,table,[table](const QModelIndex &index) {
        if (QApplication::mouseButtons() & Qt::LeftButton) toggle(table,index);
    });
    // Qt 默认只更新发生变化的单元格，勾选高亮则需要覆盖后续各列。
    QObject::connect(table,&QTreeWidget::itemChanged,table,[table](QTreeWidgetItem *row,int column) {
        if (column==0) table->viewport()->update(table->visualItemRect(row));
    });
}
