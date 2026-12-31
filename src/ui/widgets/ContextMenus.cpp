// SPDX-License-Identifier: GPL-3.0-only
#include "ui/widgets/ContextMenus.h"
#include "app/Theme.h"
#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSpinBox>
#include <QStyleOptionSlider>

// 独立的实色菜单不会继承动态卡片的透明度；所有文字使用应用翻译表。
QMenu *ContextMenus::create(QWidget *owner)
{
    auto *menu=new QMenu(owner);
    menu->setObjectName("cloudMenu");
    menu->setWindowFlag(Qt::FramelessWindowHint);
    menu->setAttribute(Qt::WA_TranslucentBackground);
    QObject::connect(menu,&QMenu::aboutToHide,menu,&QObject::deleteLater);
    Theme::set(menu,
        "QMenu#cloudMenu { background: #FFFFFF; color: #1F1F1F; border:1px solid #DDDDDE;"
        " border-radius:12px; padding:6px; font-size:13px; font-weight:400; }"
        "QMenu#cloudMenu::item { background:transparent; color: #1F1F1F; padding:8px 16px; border-radius:7px; }"
        "QMenu#cloudMenu::icon { padding-left:7px; }"
        "QMenu#cloudMenu::item:selected:enabled { background: #FFE9E9; color: #1F1F1F; }"
        "QMenu#cloudMenu::item:disabled { color: %MUTED%; }"
        "QMenu#cloudMenu::separator { height:1px; margin:4px 8px; background: #E4E4E7; }");
    return menu;
}

namespace {
template<class F>
void item(QMenu *menu,const QString &text,QKeySequence::StandardKey key,bool enabled,F fn)
{
    // 快捷键只作为提示显示，实际键盘事件仍由原控件处理。
    const char *glyph=key==QKeySequence::Copy ? "copy" : key==QKeySequence::SelectAll ? "selectAll" :
        key==QKeySequence::Undo ? "undo" : key==QKeySequence::Redo ? "redo" :
        key==QKeySequence::Paste ? "paste" : key==QKeySequence::Cut ? "cut" : "clean";
    auto *action=menu->addAction(Theme::icon(glyph,16,Theme::kPrimary),
                                 text+'\t'+QKeySequence(key).toString(QKeySequence::NativeText));
    action->setEnabled(enabled);
    QObject::connect(action,&QAction::triggered,menu,fn);
}
QString copyText() { return QCoreApplication::translate("CloudClean","复制"); }
QString allText() { return QCoreApplication::translate("CloudClean","全选"); }
}

// 按实际滑块长度换算鼠标位置，不假定内容步长或 DPI。各方向的动作以视觉顺序为准。
void ContextMenus::scroll(QScrollBar *bar,const QPoint &pos)
{
    auto *menu=create(bar);
    const bool vertical=bar->orientation()==Qt::Vertical;
    const bool reversed=bar->invertedAppearance() != (!vertical && bar->isRightToLeft());
    QStyleOptionSlider opt;
    opt.initFrom(bar);
    opt.orientation=bar->orientation();
    opt.minimum=bar->minimum();
    opt.maximum=bar->maximum();
    opt.pageStep=bar->pageStep();
    opt.sliderPosition=bar->sliderPosition();
    opt.upsideDown=bar->invertedAppearance();
    if (!vertical) opt.state|=QStyle::State_Horizontal;
    const auto part=[&](QStyle::SubControl c) {
        return bar->style()->subControlRect(QStyle::CC_ScrollBar,&opt,c,bar);
    };
    const auto groove=part(QStyle::SC_ScrollBarGroove);
    const auto thumb=part(QStyle::SC_ScrollBarSlider);
    const int length=vertical ? thumb.height() : thumb.width();
    const int offset=vertical ? pos.y()-groove.top() : pos.x()-groove.left();
    const int span=(vertical ? groove.height() : groove.width())-length;
    const auto target=QStyle::sliderValueFromPosition(opt.minimum,opt.maximum,offset-length/2,span,reversed);
    auto *here=menu->addAction(QCoreApplication::translate("CloudClean","滚动到此处"));
    here->setEnabled(span>0 && opt.maximum>opt.minimum);
    QObject::connect(here,&QAction::triggered,bar,[bar,target]{bar->setValue(target);});
    const auto pair=[&](const QString &first,const QString &last,
                        QAbstractSlider::SliderAction minus,QAbstractSlider::SliderAction plus) {
        menu->addSeparator();
        for (bool end:{false,true}) {
            auto *action=menu->addAction(end ? last : first);
            const bool increase=end!=reversed;
            action->setEnabled(increase ? bar->value()<opt.maximum : bar->value()>opt.minimum);
            QObject::connect(action,&QAction::triggered,bar,[bar,command=increase ? plus : minus] {
                bar->triggerAction(command);
            });
        }
    };
    pair(vertical ? QCoreApplication::translate("CloudClean","回到顶部") : QCoreApplication::translate("CloudClean","移到最左端"),
         vertical ? QCoreApplication::translate("CloudClean","移到底部") : QCoreApplication::translate("CloudClean","移到最右端"),
         QAbstractSlider::SliderToMinimum,QAbstractSlider::SliderToMaximum);
    pair(vertical ? QCoreApplication::translate("CloudClean","向上翻页") : QCoreApplication::translate("CloudClean","向左翻页"),
         vertical ? QCoreApplication::translate("CloudClean","向下翻页") : QCoreApplication::translate("CloudClean","向右翻页"),
         QAbstractSlider::SliderPageStepSub,QAbstractSlider::SliderPageStepAdd);
    pair(vertical ? QCoreApplication::translate("CloudClean","向上滚动") : QCoreApplication::translate("CloudClean","向左滚动"),
         vertical ? QCoreApplication::translate("CloudClean","向下滚动") : QCoreApplication::translate("CloudClean","向右滚动"),
         QAbstractSlider::SliderSingleStepSub,QAbstractSlider::SliderSingleStepAdd);
    menu->popup(bar->mapToGlobal(pos));
}

void ContextMenus::attach(QLabel *label)
{
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    label->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(label,&QWidget::customContextMenuRequested,label,[label](const QPoint &pos) {
        auto *menu=create(label);
        const auto selected=label->selectedText();
        item(menu,copyText(),QKeySequence::Copy,!selected.isEmpty(),[selected] {
            QApplication::clipboard()->setText(selected);
        });
        item(menu,allText(),QKeySequence::SelectAll,!label->text().isEmpty(),[label] {
            label->setSelection(0,label->text().size());
        });
        menu->popup(label->mapToGlobal(pos));
    });
}

void ContextMenus::attach(QPlainTextEdit *text)
{
    text->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(text,&QWidget::customContextMenuRequested,text,[text](const QPoint &pos) {
        auto *menu=create(text);
        item(menu,copyText(),QKeySequence::Copy,text->textCursor().hasSelection(),[text]{ text->copy(); });
        item(menu,allText(),QKeySequence::SelectAll,!text->document()->isEmpty(),[text]{ text->selectAll(); });
        menu->popup(text->viewport()->mapToGlobal(pos));
    });
}

void ContextMenus::attach(QLineEdit *edit)
{
    edit->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(edit,&QWidget::customContextMenuRequested,edit,[edit](const QPoint &pos) {
        auto *menu=create(edit);
        const bool selected=edit->hasSelectedText();
        const bool writable=!edit->isReadOnly();
        item(menu,QCoreApplication::translate("CloudClean","撤销"),QKeySequence::Undo,
             writable && edit->isUndoAvailable(),[edit]{ edit->undo(); });
        item(menu,QCoreApplication::translate("CloudClean","重做"),QKeySequence::Redo,
             writable && edit->isRedoAvailable(),[edit]{ edit->redo(); });
        menu->addSeparator();
        item(menu,QCoreApplication::translate("CloudClean","剪切"),QKeySequence::Cut,
             writable && selected,[edit]{ edit->cut(); });
        item(menu,copyText(),QKeySequence::Copy,selected,[edit]{ edit->copy(); });
        const auto *mime=QApplication::clipboard()->mimeData();
        item(menu,QCoreApplication::translate("CloudClean","粘贴"),QKeySequence::Paste,
             writable && mime && mime->hasText(),[edit]{ edit->paste(); });
        item(menu,QCoreApplication::translate("CloudClean","删除"),QKeySequence::Delete,
             writable && selected,[edit]{ edit->del(); });
        menu->addSeparator();
        auto *spin=qobject_cast<QSpinBox *>(edit->parentWidget());
        item(menu,allText(),QKeySequence::SelectAll,!edit->text().isEmpty(),[edit,spin]{
            if (spin) spin->selectAll(); else edit->selectAll();
        });
        if (spin) {
            menu->addSeparator();
            auto *up=menu->addAction(QCoreApplication::translate("CloudClean","增大数值"));
            auto *down=menu->addAction(QCoreApplication::translate("CloudClean","减小数值"));
            up->setEnabled(writable && spin->value()<spin->maximum());
            down->setEnabled(writable && spin->value()>spin->minimum());
            QObject::connect(up,&QAction::triggered,spin,&QSpinBox::stepUp);
            QObject::connect(down,&QAction::triggered,spin,&QSpinBox::stepDown);
        }
        menu->popup(edit->mapToGlobal(pos));
    });
}
