// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "app/Theme.h"
#include <QHBoxLayout>
#include <QLabel>

namespace DialogHeading {
// 标题使用纯文本（可能包含应用名称），图标随主题刷新，不额外引入窗口或动画。
inline QHBoxLayout *create(QWidget *owner,const QString &title,const QString &glyph)
{
    auto *row=new QHBoxLayout;
    row->setSpacing(11);
    auto *label=new QLabel(title,owner);
    label->setTextFormat(Qt::PlainText);
    label->setObjectName("dialogHeading");
    label->setWordWrap(true);
    Theme::set(label,"color:#1F1F1F; font-size:18px; font-weight:700; background:transparent;");
    auto *icon=new QLabel(owner);
    icon->setFixedSize(36,36);
    icon->setAlignment(Qt::AlignCenter);
    Theme::labelIcon(icon,glyph,21,Theme::kPrimary);
    Theme::set(icon,"background:#FFF1F1; border-radius:10px;");
    row->addWidget(icon,0,Qt::AlignVCenter);
    row->addWidget(label,1);
    return row;
}
}
