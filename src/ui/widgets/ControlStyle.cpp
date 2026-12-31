// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/ControlStyle.h"
#include "ui/widgets/ContextMenus.h"
#include "app/Theme.h"
#include <QApplication>
#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QLabel>
#include <QPainter>
#include <QProxyStyle>
#include <QScrollBar>
#include <QStyleOption>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

namespace {
// Qt 会把悬浮提示挂到触发控件的样式链上。标题的透明背景和粗体不能传给独立提示窗。
bool isTip(QWidget *w)
{
    return w->windowType()==Qt::ToolTip && qobject_cast<QLabel *>(w);
}

void styleTip(QWidget *tip)
{
    const auto palette=QApplication::palette();
    const auto sheet=QStringLiteral(
        "QToolTip { background-color:%1; color:%2; border:1px solid %3;"
        "border-radius:7px; padding:6px 10px; font-size:13px; font-weight:400; }")
        .arg(palette.toolTipBase().color().name(),palette.toolTipText().color().name(),
             Theme::color("#CECED1").name());
    if (sheet!=tip->styleSheet()) {
        tip->setStyleSheet(sheet);
        tip->adjustSize();
    }
}

// 仅接管符号的绘制。尺寸、命中、快捷键、辅助功能和原生三态切换仍交给 Qt。
class CloudStyle final : public QProxyStyle {
public:
    CloudStyle() : QProxyStyle(QStringLiteral("Fusion")) {}

    int pixelMetric(PixelMetric metric,const QStyleOption *option,const QWidget *widget) const override
    {
        if (metric==PM_IndicatorWidth || metric==PM_IndicatorHeight) return 18;
        return QProxyStyle::pixelMetric(metric,option,widget);
    }

    void drawPrimitive(PrimitiveElement element,const QStyleOption *option,QPainter *p,
                       const QWidget *widget) const override
    {
        if (element==PE_IndicatorCheckBox || element==PE_IndicatorItemViewItemCheck) {
            const auto state=option->state;
            const auto check=state & State_NoChange ? Qt::PartiallyChecked :
                             state & State_On ? Qt::Checked : Qt::Unchecked;
            ControlStyle::drawCheck(*p,option->rect,check,state);
            return;
        }
        QProxyStyle::drawPrimitive(element,option,p,widget);
    }

    void polish(QWidget *widget) override
    {
        QProxyStyle::polish(widget);
        if (auto *box=qobject_cast<QCheckBox *>(widget)) box->setCursor(Qt::PointingHandCursor);
        if (qobject_cast<QScrollBar *>(widget) || qobject_cast<QDialog *>(widget) || isTip(widget))
            widget->installEventFilter(this);
    }

    void unpolish(QWidget *widget) override
    {
        if (qobject_cast<QScrollBar *>(widget) || qobject_cast<QDialog *>(widget) || isTip(widget))
            widget->removeEventFilter(this);
        QProxyStyle::unpolish(widget);
    }

    bool eventFilter(QObject *object,QEvent *event) override
    {
        if (event->type()==QEvent::Show) {
            auto *widget=qobject_cast<QWidget *>(object);
            if (widget && isTip(widget)) styleTip(widget);
        }
#ifdef Q_OS_WIN
        // 只同步应用自己的有框对话框。旧系统不支持时保留系统标题栏，不创建额外句柄。
        if (event->type()==QEvent::Show || event->type()==QEvent::StyleChange) {
            auto *dialog=qobject_cast<QDialog *>(object);
            if (dialog && dialog->property("themeScope").toBool() && dialog->internalWinId()
                && !(dialog->windowFlags() & Qt::FramelessWindowHint)
                && QApplication::platformName()=="windows") {
                constexpr DWORD immersiveDarkMode=20;
                const BOOL dark=Theme::current().dark;
                DwmSetWindowAttribute(reinterpret_cast<HWND>(dialog->internalWinId()),
                                      immersiveDarkMode,&dark,sizeof(dark));
            }
        }
#endif
        // 滚动条会在滚动区域创建后才出现。随样式安装，换肤时不会重复连接信号。
        if (event->type()==QEvent::ContextMenu) {
            auto *bar=qobject_cast<QScrollBar *>(object);
            if (bar && bar->isEnabled() && bar->contextMenuPolicy()==Qt::DefaultContextMenu) {
                auto *request=static_cast<QContextMenuEvent *>(event);
                ContextMenus::scroll(bar,request->pos());
                request->accept();
                return true;
            }
        }
        return QProxyStyle::eventFilter(object,event);
    }
};
}

void ControlStyle::install()
{
    QApplication::setStyle(new CloudStyle);
}

void ControlStyle::drawCheck(QPainter &p,const QRect &rect,Qt::CheckState check,QStyle::State state)
{
    const bool enabled=state & QStyle::State_Enabled;
    const bool active=enabled && (state & (QStyle::State_MouseOver | QStyle::State_HasFocus));
    const bool dark=Theme::current().dark;
    const auto accent=Theme::primary();
    // 深色模式用浅色外框和深色对勾，空框与选中框用不同亮度区分。
    const QColor edge=active ? accent : dark ? QColor("#B6C9E2") : QColor("#5D7089");
    const auto surface=Theme::color(active ? "#FFF1F1" : "#FFFFFF");
    const auto muted=QApplication::palette().color(QPalette::Disabled,QPalette::Text);
    const bool marked=check!=Qt::Unchecked;
    const QColor fill=marked ? (enabled ? accent : muted) : surface;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(QRectF(rect).center());
    const qreal scale=qMin(rect.width(),rect.height())/18.;
    p.scale(scale,scale);
    p.setPen(QPen(marked ? fill : enabled ? edge : muted,active ? 2.0 : 1.55));
    p.setBrush(fill);
    p.drawRoundedRect(QRectF(-7.8,-7.8,15.6,15.6),4.4,4.4);
    if (marked) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(dark ? QColor("#0A182B") : QColor(Qt::white),2.15,
                      Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        if (check==Qt::PartiallyChecked) p.drawLine(QPointF(-4,0),QPointF(4,0));
        else p.drawPolyline(QPolygonF{{-4.2,0},{-1.4,3},{4.5,-3.1}});
    }
    p.restore();
}
