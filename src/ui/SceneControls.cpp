// SPDX-License-Identifier: GPL-3.0-only
#include "ui/SceneControls.h"
#include "app/Theme.h"
#include "ui/widgets/MessageDialog.h"
#include "ui/widgets/FieldControls.h"
#include <QFileDialog>
#include "app/WorkPools.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>

SceneControls::SceneControls(QWidget *parent) : QWidget(parent)
{
    auto *layout=new QGridLayout(this);
    layout->setContentsMargins(8,2,0,2);
    layout->setHorizontalSpacing(10);
    layout->setVerticalSpacing(10);
    auto add=[&](int row,const QString &name,const QString &title,int low,int high) {
        auto *bar=new QSlider(Qt::Horizontal);
        bar->setObjectName(name);
        bar->setAccessibleName(title);
        bar->setRange(low,high);
        bar->setMinimumWidth(100);
        bar->setPageStep(5);
        auto *label=new QLabel(title);
        label->setBuddy(bar);
        auto *value=new QLabel;
        value->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        value->setMinimumWidth(52);
        layout->addWidget(label,row,0);
        layout->addWidget(bar,row,1);
        layout->addWidget(value,row,2);
        auto display=[=](int n) {
            value->setText(row==2 ? QString::number(n/100.,'f',2)+"×" : QString::number(n)+"%");
        };
        display(low);
        connect(bar,&QSlider::valueChanged,this,display);
        connect(bar,&QSlider::valueChanged,this,&SceneControls::preview);
        return bar;
    };
    m_background=add(0,"sceneBackground",QCoreApplication::translate("CloudClean","背景透明度"),0,100);
    m_card=add(1,"sceneCard",QCoreApplication::translate("CloudClean","卡片透明度"),0,SceneStyle::maxCard);
    m_speed=add(2,"sceneSpeed",QCoreApplication::translate("CloudClean","动画速度"),SceneStyle::minSpeed,SceneStyle::maxSpeed);
    auto *qualityLabel=new QLabel(QCoreApplication::translate("CloudClean","背景清晰度"));
    m_quality=FieldControls::choice();
    qualityLabel->setBuddy(m_quality);
    m_quality->setObjectName("sceneQuality");
    m_quality->setAccessibleName(qualityLabel->text());
    m_quality->addItem(QCoreApplication::translate("CloudClean","自动（最高 4K）"),0);
    m_quality->addItem(QCoreApplication::translate("CloudClean","最高 1440p"),1440);
    m_quality->addItem(QCoreApplication::translate("CloudClean","最高 1080p"),1080);
    connect(m_quality,&QComboBox::currentIndexChanged,this,&SceneControls::preview);
    layout->addWidget(qualityLabel,3,0);
    layout->addWidget(m_quality,3,1,1,2);
    layout->setColumnStretch(1,1);
    auto *actions=new QHBoxLayout;
    auto *pick=new QPushButton(QCoreApplication::translate("CloudClean","导入图片"));
    pick->setObjectName("pillGhost");
    m_restore=new QPushButton(QCoreApplication::translate("CloudClean","使用内置背景"));
    m_restore->setObjectName("linkButton");
    actions->addWidget(pick);
    actions->addStretch();
    actions->addWidget(m_restore);
    layout->addLayout(actions,4,0,1,3);
    connect(pick,&QPushButton::clicked,this,[this,pick] {
        const auto file=QFileDialog::getOpenFileName(this,pick->text(),{},
            QCoreApplication::translate("CloudClean","图片 (*.png *.jpg *.jpeg *.bmp)"));
        if (file.isEmpty()) return;
        connect(this,&SceneControls::importFinished,this,[this,pick](bool ok) {
            if (ok || !isVisible()) return;
            MessageDialog::info(window(),pick->text(),QCoreApplication::translate("CloudClean",
                "无法读取图片。请选择有效的 PNG、JPEG 或 BMP 文件，最大 32 MB、3200 万像素，单边不超过 16384 像素。"));
        },Qt::SingleShotConnection);
        importPicture(file);
    });
    connect(m_restore,&QPushButton::clicked,this,[this] {
        auto scene=Theme::current().scene;
        scene.picture={};
        scene.storedName.clear();
        Theme::previewScene(scene);
        sync();
    });
}

void SceneControls::importPicture(const QString &path)
{
    if (m_importing) return;
    m_importing=true;
    setEnabled(false);
    emit importStarted();
    auto *job=new QFutureWatcher<QImage>(this);
    const auto draft=Theme::current();
    connect(job,&QFutureWatcherBase::finished,this,[this,job,draft] {
        job->deleteLater();
        m_importing=false;
        setEnabled(true);
        const auto current=Theme::current();
        // 取消对话框或切换草稿后，迟到的导入结果不能修改当前主题。
        const bool valid=isVisible() && current.dark==draft.dark && current.preset==draft.preset
            && current.scene.picture.cacheKey()==draft.scene.picture.cacheKey();
        if (valid && !job->result().isNull()) {
            auto scene=current.scene;
            scene.picture=job->result();
            scene.storedName.clear();
            Theme::previewScene(scene);
            sync();
        }
        emit importFinished(!job->result().isNull());
    });
    job->setFuture(QtConcurrent::run(WorkPools::themes(),SceneStyle::decode,path));
}

void SceneControls::sync()
{
    // 同步数值标签时保留 valueChanged，避免把半同步的值写回草稿。
    const QSignalBlocker block(this);
    const auto opts=Theme::current();
    m_background->setValue(opts.scene.background);
    m_card->setValue(opts.scene.card);
    m_speed->setValue(opts.scene.speed);
    m_quality->setCurrentIndex(m_quality->findData(opts.scene.limit));
    m_speed->setEnabled(opts.motion);
    m_restore->setEnabled(!opts.scene.picture.isNull());
}

void SceneControls::preview()
{
    if (signalsBlocked() || !Theme::dynamic()) return;
    auto scene=Theme::current().scene;
    scene.background=m_background->value();
    scene.card=m_card->value();
    scene.speed=m_speed->value();
    scene.limit=m_quality->currentData().toInt();
    Theme::previewScene(scene);
}
