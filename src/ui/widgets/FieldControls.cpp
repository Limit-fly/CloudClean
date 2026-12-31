// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/FieldControls.h"
#include "ui/widgets/ContextMenus.h"
#include <QContextMenuEvent>
#include "app/Theme.h"
#include <QComboBox>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QSpinBox>
#include <QStyleOption>

namespace {
// 点击区域由样式表定义。按 Qt 实际布局绘制矢量符号，缩放时与命中区域一致。
void drawMark(QPainter &p, const QRect &area, const QColor &color, bool plus)
{
    const QPointF c=QRectF(area).center();
    p.setPen(QPen(color,1.8,Qt::SolidLine,Qt::RoundCap));
    p.drawLine(c-QPointF(4.5,0),c+QPointF(4.5,0));
    if (plus) p.drawLine(c-QPointF(0,4.5),c+QPointF(0,4.5));
}

class Number final : public QSpinBox {
public:
    Number()
    {
        lineEdit()->setTextMargins(11,0,4,0);
        ContextMenus::attach(lineEdit());
        setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
    }

    QSize sizeHint() const override
    {
        // QSpinBox 的宽度估算包含最大数值和单位，但不包含编辑器的文字边距。
        const auto margins=lineEdit()->textMargins();
        return QSpinBox::sizeHint()+QSize(margins.left()+margins.right(),0);
    }

protected:
    void contextMenuEvent(QContextMenuEvent *event) override
    {
        // 数字区外的加减按钮和边框也由同一编辑菜单处理，避免弹出另一套 Qt 菜单。
        lineEdit()->customContextMenuRequested(lineEdit()->mapFrom(this,event->pos()));
        event->accept();
    }

    void paintEvent(QPaintEvent *event) override
    {
        // 保留原生编辑、校验、长按重复和到达上下限时的禁用逻辑。
        QSpinBox::paintEvent(event);
        QStyleOptionSpinBox option;
        initStyleOption(&option);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto steps=stepEnabled();
        for (const bool up:{false,true}) {
            const auto button=up ? QStyle::SC_SpinBoxUp : QStyle::SC_SpinBoxDown;
            const auto area=style()->subControlRect(QStyle::CC_SpinBox,&option,button,this);
            const bool enabled=isEnabled() && steps.testFlag(up ? StepUpEnabled : StepDownEnabled);
            drawMark(p,area,enabled ? Theme::primary() : Theme::color("#CECED1"),up);
        }
    }
};

class Choice final : public QComboBox {
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QComboBox::paintEvent(event);
        QStyleOptionComboBox option;
        initStyleOption(&option);
        const auto area=style()->subControlRect(QStyle::CC_ComboBox,&option,QStyle::SC_ComboBoxArrow,this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(QRectF(area).center());
        if (option.state & QStyle::State_On) p.rotate(180);
        p.setPen(QPen(isEnabled() ? Theme::primary() : Theme::color("#A6A6AA"),
                      1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{-4.5,-2},{0,2.5},{4.5,-2}});
    }
};
}

QComboBox *FieldControls::choice()
{
    auto *box=new Choice;
    box->setProperty("fieldControl",true);
    box->setCursor(Qt::PointingHandCursor);
    // 统一弹出列表的行高和底色，避免动态背景透过菜单。
    auto *list=new QListView;
    list->setObjectName("fieldOptions");
    list->setMouseTracking(true);
    box->setView(list);
    return box;
}

QSpinBox *FieldControls::number()
{
    auto *box=new Number;
    box->setProperty("fieldControl",true);
    return box;
}
