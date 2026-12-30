// SPDX-License-Identifier: GPL-3.0-only
#pragma once
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QMenu;
class QWidget;

namespace ContextMenus {
QMenu *create(QWidget *owner);
void attach(QLabel *label);
void attach(QLineEdit *edit);
void attach(QPlainTextEdit *text);
}
