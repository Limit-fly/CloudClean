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

// 独立的实色菜单不会继承动态卡片的透明度；所有文字使用应用翻译表。
QMenu *ContextMenus::create(QWidget *owner)
{
    auto *menu=new QMenu(owner);
    menu->setObjectName("cloudMenu");
    QObject::connect(menu,&QMenu::aboutToHide,menu,&QObject::deleteLater);
    Theme::set(menu,
        "QMenu#cloudMenu { background: #FFFFFF; color: #1F1F1F; border:1px solid #DCDCDE; padding:5px; }"
        "QMenu#cloudMenu::item { background:transparent; color: #1F1F1F; padding:7px 18px; border-radius:5px; }"
        "QMenu#cloudMenu::item:selected { background: #FFE4E4; color: #1F1F1F; }"
        "QMenu#cloudMenu::item:disabled { color: #9A9A9E; }"
        "QMenu#cloudMenu::separator { height:1px; margin:4px 10px; background: #DCDCDE; }");
    return menu;
}

namespace {
template<class F>
void item(QMenu *menu,const QString &text,QKeySequence::StandardKey key,bool enabled,F fn)
{
    // 快捷键只作为提示显示，实际键盘事件仍由原控件处理。
    auto *action=menu->addAction(text+'\t'+QKeySequence(key).toString(QKeySequence::NativeText));
    action->setEnabled(enabled);
    QObject::connect(action,&QAction::triggered,menu,fn);
}
QString copyText() { return QCoreApplication::translate("CloudClean","复制"); }
QString allText() { return QCoreApplication::translate("CloudClean","全选"); }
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
        item(menu,allText(),QKeySequence::SelectAll,!edit->text().isEmpty(),[edit]{ edit->selectAll(); });
        menu->popup(edit->mapToGlobal(pos));
    });
}
