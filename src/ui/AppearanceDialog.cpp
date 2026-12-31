// SPDX-License-Identifier: GPL-3.0-only
#include "ui/AppearanceDialog.h"
#include "ui/SceneControls.h"
#include "ui/widgets/MessageDialog.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <optional>
#include "app/Theme.h"
#include "ui/widgets/ThemeCanvas.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QCoreApplication>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>
#include "app/WorkPools.h"
#include "ui/widgets/SceneRaster.h"
#include <QPixmapCache>

namespace {
QIcon sample(const QColor &color)
{
    QPixmap swatch(20,20);
    swatch.fill(color);
    return QIcon(swatch);
}

// 卡片独立绘制预设色，避免当前预览主题覆盖其他选项的颜色。
class PresetButton final : public QPushButton {
    int id;
    QPixmap scene;
public:
    explicit PresetButton(int index) : QPushButton(Theme::presetName(index)),id(index)
    {
        const auto cacheKey="scene-thumb-"+QString::number(id);
        if (id>=Theme::traditionalCount && !QPixmapCache::find(cacheKey,&scene)) {
            auto *job=new QFutureWatcher<QImage>(this);
            connect(job,&QFutureWatcherBase::finished,this,[this,job,cacheKey] {
                scene=QPixmap::fromImage(job->result());
                job->deleteLater();
                if (!scene.isNull()) QPixmapCache::insert(cacheKey,scene);
                update();
            });
            job->setFuture(QtConcurrent::run(WorkPools::themes(),SceneRaster::preview,id,QImage(),QSize(360,180)));
        }
        setObjectName("preset"+QString::number(id));
        setCheckable(true);
        setMinimumSize(153,id<Theme::traditionalCount?100:72);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(Theme::series(id)+" "+text());
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
        QRectF box=QRectF(rect()).adjusted(3,3,-3,-3);
        QPainterPath clip;
        clip.addRoundedRect(box,11,11);
        p.setClipPath(clip);
        QLinearGradient g(0,0,width(),height());
        g.setColorAt(0,Theme::swatch(id,true));
        g.setColorAt(1,Theme::swatch(id,false));
        p.fillRect(box,g);
        if(!scene.isNull()) {
            const auto crop=box.size().scaled(scene.size(),Qt::KeepAspectRatio);
            const QRectF src((scene.width()-crop.width())*.5,
                             (scene.height()-crop.height())*Artwork::verticalFocus(id),crop.width(),crop.height());
            p.drawPixmap(box,scene,src);
            QLinearGradient dim(0,0,0,height());
            dim.setColorAt(0,QColor(12,21,49,3));
            dim.setColorAt(1,QColor(10,14,35,229));
            p.fillRect(box,dim);
        }
        const auto content=box.adjusted(10,0,-6,-8);
        p.setPen(Qt::white);
        QFont font=p.font(); font.setPixelSize(11); p.setFont(font);
        if (id<Theme::traditionalCount) {
            p.setPen(QColor(255,255,255,72));
            font.setBold(true); font.setPixelSize(52); p.setFont(font);
            p.drawText(content,Qt::AlignRight|Qt::AlignVCenter,QString(QChar('A'+id)));
        } else {
            p.drawText(content.adjusted(0,0,0,-19),Qt::AlignLeft|Qt::AlignBottom,Theme::series(id));
        }
        p.setPen(Qt::white);
        font.setPixelSize(14); font.setBold(true); p.setFont(font);
        p.drawText(content,Qt::AlignLeft|Qt::AlignBottom,text());
        if (isChecked()) {
            p.setPen(Qt::NoPen); p.setBrush(QColor("#FFCF63"));
            p.drawEllipse(QPointF(width()-20,19),10,10);
            p.setPen(QPen(QColor("#202846"),2.1,Qt::SolidLine,Qt::RoundCap));
            p.drawPolyline(QPolygonF{{width()-24.,19},{width()-21.,22},{width()-16.,16}});
        }
        if (isChecked() || underMouse() || hasFocus()) {
            p.setClipping(false);
            p.setPen(QPen(isChecked()?QColor("#FFBD46"):Theme::primary(),isChecked()?3:1.5));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(box,11,11);
        }
    }
};
}

AppearanceDialog::AppearanceDialog(const QString &settings,QWidget *parent) : QDialog(parent)
{
    Theme::attach(this);
    setWindowTitle(QCoreApplication::translate("CloudClean","外观设置"));
    setMinimumWidth(788);
    const auto initial = Theme::current();
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22,18,22,18);
    layout->setSpacing(14);
    auto *top = new QHBoxLayout;
    auto *title = new QLabel(QCoreApplication::translate("CloudClean","选择界面主题"));
    Theme::set(title,"font-size:21px;font-weight:700;");
    top->addWidget(title);
    top->addStretch();
    auto *motion = new QCheckBox(QCoreApplication::translate("CloudClean","开启动效"));
    motion->setObjectName("motionEnabled");
    motion->setChecked(initial.motion);
    top->addWidget(motion);
    top->addSpacing(16);
    auto *dark = new QCheckBox(QCoreApplication::translate("CloudClean","深色模式"));
    dark->setObjectName("darkMode");
    dark->setChecked(initial.dark);
    top->addWidget(dark);
    layout->addLayout(top);
    auto *tabs=new QTabWidget;
    tabs->setObjectName("themeTabs");
    auto *classic=new QWidget;
    auto *live=new QWidget;
    tabs->addTab(classic,QCoreApplication::translate("CloudClean","传统主题"));
    tabs->addTab(live,QCoreApplication::translate("CloudClean","动态主题"));
    tabs->setCurrentIndex(Theme::dynamic()?1:0);
    layout->addWidget(tabs);
    auto *standard=new QVBoxLayout(classic);
    auto *tiles=new QHBoxLayout;
    auto *animation=new QVBoxLayout(live);
    auto *preview=new ThemeCanvas(ThemeCanvas::Preview,live);
    preview->setObjectName("scenePreview");
    preview->setFixedHeight(185);
    auto *studio=new QHBoxLayout;
    auto *controls=new SceneControls(live);
    studio->addWidget(preview,5);
    studio->addWidget(controls,4);
    animation->addLayout(studio);
    // 只滚动画廊，预览和滑块始终可见，最小窗口也可以访问所有主题。
    auto *scroll=new QScrollArea(live);
    scroll->setObjectName("themeGallery");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMinimumHeight(154);
    scroll->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Ignored);
    auto *choices=new QWidget;
    auto *grid=new QGridLayout(choices);
    grid->setContentsMargins(0,0,0,0);
    grid->setVerticalSpacing(6);
    grid->setAlignment(Qt::AlignTop);
    scroll->setWidget(choices);
    animation->addWidget(scroll,1);
    int slot=0;
    auto *group = new QButtonGroup(this);
    for (int i=0;i<Theme::presetCount;++i) {
        auto *tile=new PresetButton(i);
        group->addButton(tile,i);
        tile->setChecked(initial.preset==i);
        if(i<Theme::traditionalCount) tiles->addWidget(tile,1);
        else {
            grid->addWidget(tile,slot/4,slot%4);
            ++slot;
        }
    }
    auto reveal=[scroll,group] {
        QTimer::singleShot(0,scroll,[scroll,group] {
            if (scroll->isVisible() && group->checkedId()>=Theme::traditionalCount)
                scroll->ensureWidgetVisible(group->checkedButton(),0,3);
        });
    };
    reveal();
    standard->addLayout(tiles);
    auto *helper=new QLabel(QCoreApplication::translate("CloudClean","浅色和深色分别记住上次选择。首次使用浅色为云净伙伴，深色为星夜紫。"));
    helper->setWordWrap(true);
    helper->setAlignment(Qt::AlignCenter);
    Theme::set(helper,"color: #7A7A7E; padding: 8px;");
    standard->addWidget(helper);
    auto *sky=new ThemeCanvas(ThemeCanvas::Preview,classic);
    sky->setObjectName("classicPreview");
    sky->setMinimumHeight(110);
    sky->setMaximumHeight(158);
    standard->setStretch(2,1);
    standard->addWidget(sky);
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
        controls->sync();
        accent->setIcon(sample(o.accent.isValid()?o.accent:Theme::swatch(o.preset,false)));
        header->setIcon(sample(o.header.isValid()?o.header:Theme::swatch(o.preset,true)));
        const QSignalBlocker block(radius);
        radius->setValue(Theme::corners());
        value->setText(QString::number(radius->value())+" px");
    };
    sync();
    // 深浅各自维护草稿。只在点“应用主题”时写入，切换标签和预览均可撤销。
    m_modes[!initial.dark]=Theme::profile(settings,!initial.dark,false);
    m_modes[initial.dark]=initial;
    for (int i=0;i<2;++i) {
        m_tabs[i][0].dark=m_tabs[i][1].dark=bool(i);
        m_tabs[i][0].scene=m_tabs[i][1].scene=m_modes[i].scene;
        m_tabs[i][0].preset=i?3:0;
        m_tabs[i][1].preset=i?7:4;
        m_tabs[i][m_modes[i].preset>=Theme::traditionalCount]=m_modes[i];
    }
    auto syncUi=[=] {
        const auto o=Theme::current();
        if (auto *button=group->button(o.preset)) button->setChecked(true);
        reveal();
        QSignalBlocker block(tabs);
        tabs->setCurrentIndex(Theme::dynamic()?1:0);
        sync();
    };
    auto select = [=](int i,bool defaults) {
        Theme::Options o;
        if (!defaults) o.scene=Theme::current().scene;
        o.preset=i;
        o.dark=dark->isChecked();
        o.motion=motion->isChecked();
        m_tabs[o.dark][i>=Theme::traditionalCount]=o;
        Theme::preview(this,o);
        syncUi();
    };
    connect(group,&QButtonGroup::idClicked,this,[=](int id){ select(id,false); });
    connect(tabs,&QTabWidget::currentChanged,this,[=](int tab){
        const auto old=Theme::current();
        m_tabs[old.dark][Theme::dynamic()]=old;
        auto next=m_tabs[old.dark][tab];
        next.motion=motion->isChecked();
        next.scene=old.scene;
        Theme::preview(this,next);
        syncUi();
    });
    connect(reset,&QPushButton::clicked,this,[=]{ select(group->checkedId(),true); });
    connect(dark,&QCheckBox::toggled,this,[=](bool checked) {
        m_modes[!checked]=Theme::current();
        m_tabs[!checked][Theme::dynamic()]=m_modes[!checked];
        auto o=m_modes[checked];
        o.motion=motion->isChecked();
        Theme::preview(this,o);
        syncUi();
    });
    connect(motion,&QCheckBox::toggled,this,[this,controls](bool enabled) {
        auto o=Theme::current(); o.motion=enabled; Theme::preview(this,o); controls->sync();
    });
    connect(radius,&QSlider::valueChanged,this,[=](int r) {
        auto o=Theme::current(); o.radius=r; Theme::preview(this,o); sync();
    });
    for (auto *button : {accent,header}) connect(button,&QPushButton::clicked,this,[=] {
        auto o=Theme::current();
        auto &field = button == header ? o.header : o.accent;
        const auto picked = QColorDialog::getColor(field.isValid()?field:Theme::swatch(o.preset,button==header),this,button->text());
        if (picked.isValid()) { field=picked; Theme::preview(this,o); sync(); }
    });
    // 关闭窗口或取消时还原完整配色，只有明确点击应用才保存。
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    m_save=save;
    connect(controls,&SceneControls::importStarted,this,[=] {
        for (auto *widget:QList<QWidget *>{save,dark,tabs,reset}) widget->setEnabled(false);
    });
    connect(controls,&SceneControls::importFinished,this,[=] {
        for (auto *widget:QList<QWidget *>{save,dark,tabs,reset}) widget->setEnabled(true);
    });
    connect(save,&QPushButton::clicked,this,&AppearanceDialog::accept);
    m_settings=settings;
    m_original[0]=m_modes[0].scene.storedName;
    m_original[1]=m_modes[1].scene.storedName;
    // 另一种模式可能保存了 4K 图片。立即显示其配色，后台解码后仅补齐仍引用同一副本的草稿。
    const bool alternate=!initial.dark;
    const auto name=m_original[alternate];
    if (!name.isEmpty()) {
        auto *job=new QFutureWatcher<Theme::Options>(this);
        connect(job,&QFutureWatcherBase::finished,this,[=] {
            job->deleteLater();
            if (m_saving || !isVisible()) return;
            const auto scene=job->result().scene;
            auto merge=[&](Theme::Options &o) {
                if (o.scene.storedName!=name) return;
                o.scene.picture=scene.picture;
                o.scene.storedName=scene.storedName;
            };
            merge(m_modes[alternate]);
            for (auto &tab:m_tabs[alternate]) merge(tab);
            auto draft=Theme::current();
            if (draft.dark==alternate && draft.scene.storedName==name) {
                merge(draft);
                Theme::previewScene(draft.scene);
                controls->sync();
            }
        });
        job->setFuture(QtConcurrent::run(WorkPools::themes(),Theme::profile,settings,alternate,true));
    }
    connect(this,&QDialog::rejected,this,[=]{ Theme::apply(initial); });
}

void AppearanceDialog::reject()
{
    if (!m_saving) QDialog::reject();
}

void AppearanceDialog::accept()
{
    if (m_saving || !m_save->isEnabled()) return;
    m_saving=true;
    setEnabled(false);
    m_save->setText(QCoreApplication::translate("CloudClean","正在保存…"));
    const auto current=Theme::current();
    const auto alternate=m_modes[!current.dark];
    using Saved=std::optional<QPair<Theme::Options,QString>>;
    auto *job=new QFutureWatcher<Saved>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job] {
        const auto saved=job->result();
        job->deleteLater();
        m_saving=false;
        if (!saved) {
            setEnabled(true);
            m_save->setText(QCoreApplication::translate("CloudClean","应用主题"));
            MessageDialog::info(this,windowTitle(),QCoreApplication::translate("CloudClean",
                "无法保存主题，请检查配置目录的写入权限和磁盘空间。"));
            return;
        }
        // 图片写入成功后关闭预览，整个程序只在最终确认时换肤一次。
        hide();
        Theme::apply(saved->first,saved->second);
        QDialog::accept();
    });
    // 图像编码和配置落盘均在后台。仅在配置提交后删除不再使用的副本。
    job->setFuture(QtConcurrent::run(WorkPools::themes(),[selected=current, other=alternate, file=m_settings,
                                      oldDay=m_original[0],oldNight=m_original[1]]() mutable -> Saved {
        // 快速确认时，备用模式的后台预读可能还未完成。
        if (!selected.scene.storedName.isEmpty() && selected.scene.picture.isNull()) {
            const auto saved=Theme::profile(file,selected.dark).scene;
            if (selected.scene.storedName!=saved.storedName || saved.picture.isNull()) return {};
            selected.scene.picture=saved.picture;
        }
        const bool newImage=selected.scene.storedName.isEmpty();
        if (!selected.scene.stage(file) || !other.scene.stage(file)) {
            if (newImage) SceneStyle::discard(file,selected.scene.storedName);
            return {};
        }
        if (!Theme::writeProfiles(file,selected,other)) return {};
        for (const auto &old:{oldDay,oldNight})
            if (old!=selected.scene.storedName && old!=other.scene.storedName) SceneStyle::discard(file,old);
        return qMakePair(selected,Theme::compile(selected));
    }));
}
