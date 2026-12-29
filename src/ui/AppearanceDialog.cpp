// SPDX-License-Identifier: GPL-3.0-only
#include "ui/AppearanceDialog.h"
#include "app/Theme.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>

namespace {
QIcon sample(const QColor &color)
{
    QPixmap swatch(20,20);
    swatch.fill(color);
    return QIcon(swatch);
}
}

AppearanceDialog::AppearanceDialog(const QString &settings, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(QCoreApplication::translate("CloudClean","外观设置"));
    setMinimumWidth(640);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(26,24,26,24);
    layout->setSpacing(20);
    auto *top = new QHBoxLayout;
    auto *title = new QLabel(QCoreApplication::translate("CloudClean","选择界面主题"));
    Theme::set(title,"font-size:21px;font-weight:700;");
    top->addWidget(title);
    top->addStretch();
    auto *dark = new QCheckBox(QCoreApplication::translate("CloudClean","深色模式"));
    dark->setObjectName("darkMode");
    const auto initial = Theme::current();
    dark->setChecked(initial.dark);
    top->addWidget(dark);
    layout->addLayout(top);

    auto *tiles = new QHBoxLayout;
    auto *group = new QButtonGroup(this);
    for (int i=0;i<4;++i) {
        auto *tile = new QPushButton(Theme::presetName(i));
        tile->setObjectName("preset"+QString::number(i));
        tile->setCheckable(true);
        tile->setChecked(initial.preset==i);
        tile->setMinimumHeight(65);
        tile->setCursor(Qt::PointingHandCursor);
        // 静态色板不跟随预览色变化。
        tile->setStyleSheet(QStringLiteral(
            "QPushButton{border:3px solid transparent; border-radius:12px; color:white;"
            "font-weight:600; padding:8px; background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 %1,stop:1 %2);}"
            "QPushButton:checked{border:3px solid #F8BB4D;}").arg(Theme::swatch(i,true).name(),Theme::swatch(i,false).name()));
        group->addButton(tile,i);
        tiles->addWidget(tile,1);
    }
    layout->addLayout(tiles);

    auto *colors = new QHBoxLayout;
    auto *accent = new QPushButton(QCoreApplication::translate("CloudClean","强调色"));
    auto *header = new QPushButton(QCoreApplication::translate("CloudClean","顶栏颜色"));
    accent->setObjectName("pillGhost");
    header->setObjectName("pillGhost");
    colors->addWidget(accent);
    colors->addWidget(header);
    colors->addStretch();
    colors->addWidget(new QLabel(QCoreApplication::translate("CloudClean","圆角")));
    auto *radius = new QSlider(Qt::Horizontal);
    radius->setObjectName("themeRadius");
    radius->setRange(0,16);
    radius->setTracking(false);
    radius->setMinimumWidth(110);
    colors->addWidget(radius);
    auto *value = new QLabel;
    value->setMinimumWidth(42);
    colors->addWidget(value);
    layout->addLayout(colors);
    auto *bottom = new QHBoxLayout;
    auto *reset = new QPushButton(QCoreApplication::translate("CloudClean","恢复预设"));
    auto *cancel = new QPushButton(QCoreApplication::translate("CloudClean","取消"));
    auto *save = new QPushButton(QCoreApplication::translate("CloudClean","应用主题"));
    reset->setObjectName("linkButton");
    cancel->setObjectName("pillGhost");
    save->setObjectName("pillPrimary");
    bottom->addWidget(reset);
    bottom->addStretch();
    bottom->addWidget(cancel);
    bottom->addWidget(save);
    layout->addLayout(bottom);

    const auto sync = [=] {
        const auto o=Theme::current();
        accent->setIcon(sample(o.accent.isValid()?o.accent:Theme::swatch(o.preset,false)));
        header->setIcon(sample(o.header.isValid()?o.header:Theme::swatch(o.preset,true)));
        const QSignalBlocker block(radius);
        radius->setValue(Theme::corners());
        value->setText(QString::number(radius->value())+" px");
    };
    sync();
    auto select = [=](int i) {
        Theme::Options o;
        o.preset=i; o.dark=dark->isChecked();
        Theme::apply(o);
        sync();
    };
    connect(group,&QButtonGroup::idClicked,this,select);
    connect(reset,&QPushButton::clicked,this,[=]{ select(group->checkedId()); });
    connect(dark,&QCheckBox::toggled,this,[](bool checked) {
        auto o=Theme::current(); o.dark=checked; Theme::apply(o);
    });
    connect(radius,&QSlider::valueChanged,this,[=](int r) {
        auto o=Theme::current(); o.radius=r; Theme::apply(o); sync();
    });
    for (auto *button : {accent,header}) connect(button,&QPushButton::clicked,this,[=] {
        auto o=Theme::current();
        auto &field = button == header ? o.header : o.accent;
        const auto picked = QColorDialog::getColor(field.isValid()?field:Theme::swatch(o.preset,button==header),this,button->text());
        if (picked.isValid()) { field=picked; Theme::apply(o); sync(); }
    });
    // 关闭窗口或取消时还原完整配色，只有明确点击应用才保存。
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    connect(save,&QPushButton::clicked,this,&QDialog::accept);
    connect(this,&QDialog::rejected,this,[=]{ Theme::apply(initial); });
    connect(this,&QDialog::accepted,this,[=]{ Theme::save(settings,Theme::current()); });
}
