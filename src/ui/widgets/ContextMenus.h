// SPDX-License-Identifier: GPL-3.0-only
#pragma once
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QMenu;
class QPoint;
class QScrollBar;
class QWidget;

namespace ContextMenus {
QMenu *create(QWidget *owner);
void scroll(QScrollBar *bar,const QPoint &pos);
void attach(QLabel *label);
void attach(QLineEdit *edit);
void attach(QPlainTextEdit *text);
}
