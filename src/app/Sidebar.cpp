#include <QCoreApplication>
#include "core/ReleaseClient.h"
#include "app/Sidebar.h"
#include "ui/widgets/ThemeCanvas.h"

#include "app/AppPages.h"
#include "app/IconProvider.h"
#include "app/Theme.h"
#include "core/Format.h"
#include "ui/widgets/UsageBar.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <QVariantAnimation>

namespace {
// A 方案的选中标记短暂弹入。使用独立绘制层，不改变按钮布局和可点击范围。
class NavButton final : public QPushButton {
    QVariantAnimation m_pop;
public:
    explicit NavButton(QWidget *parent) : QPushButton(parent)
    {
        m_pop.setDuration(360);
        m_pop.setStartValue(0.);
        m_pop.setEndValue(1.);
        m_pop.setEasingCurve(QEasingCurve::OutBack);
        connect(&m_pop,&QVariantAnimation::valueChanged,this,[this]{ update(); });
        connect(this,&QPushButton::toggled,this,[this](bool on){
            if (on && Theme::current().preset==0 && Theme::current().motion) m_pop.start();
        });
    }
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPushButton::paintEvent(event);
        const auto o=Theme::current();
        if (o.preset!=0 || !isChecked() || fontMetrics().horizontalAdvance(text())>width()-67) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const double k=o.motion && m_pop.state()==QAbstractAnimation::Running ? m_pop.currentValue().toDouble():1.;
        p.translate(width()-21,height()/2);
        p.scale(k,k);
        p.rotate(15+55*(1-k));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FFDB83"));
        p.drawEllipse(QRectF(-5,0,10,7));
        p.drawEllipse(QRectF(-7,-4,3.6,4.6));
        p.drawEllipse(QRectF(-2,-7,4,5));
        p.drawEllipse(QRectF(3.4,-4,3.6,4.6));
    }
};
}

Sidebar::Sidebar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("sidebar"));
    setFixedWidth(212);
    setAttribute(Qt::WA_StyledBackground, true);

    m_group = new QButtonGroup(this);
    m_group->setExclusive(true);
    m_buttons.resize(PageCount, nullptr);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 14, 12, 14);
    layout->setSpacing(2);

    addSectionLabel(QCoreApplication::translate("CloudClean", "常用功能"));
    addNavItem(QCoreApplication::translate("CloudClean", "垃圾清理"), QStringLiteral("clean"), PageClean);
    addNavItem(QCoreApplication::translate("CloudClean", "注册表清理"), QStringLiteral("registry"), PageRegistry);
    addNavItem(QCoreApplication::translate("CloudClean", "大文件查找"), QStringLiteral("folder"), PageLargeFiles);
    addNavItem(QCoreApplication::translate("CloudClean", "软件卸载"), QStringLiteral("apps"), PageUninstall);
    addNavItem(QCoreApplication::translate("CloudClean", "硬件信息"), QStringLiteral("chip"), PageHardware);

    addSectionLabel(QCoreApplication::translate("CloudClean", "记录"));
    addNavItem(QCoreApplication::translate("CloudClean", "清理记录"), QStringLiteral("history"), PageHistory);

    addSectionLabel(QCoreApplication::translate("CloudClean", "其他"));
    addNavItem(QCoreApplication::translate("CloudClean", "设置"), QStringLiteral("settings"), PageSettings);
    addNavItem(QCoreApplication::translate("CloudClean", "关于软件"), QStringLiteral("info"), PageAbout);

    auto *language = new QPushButton(QCoreApplication::translate("CloudClean", "English / 中文"), this);
    language->setObjectName("linkButton");
    language->setProperty("actionId", "language");
    language->setCursor(Qt::PointingHandCursor);
    connect(language, &QPushButton::clicked, this, &Sidebar::languageRequested);
    auto *appearance = new QPushButton(QCoreApplication::translate("CloudClean","外观设置"),this);
    appearance->setObjectName("themeToggle");
    appearance->setCursor(Qt::PointingHandCursor);
    connect(appearance,&QPushButton::clicked,this,&Sidebar::appearanceRequested);
    layout->addSpacing(4);
    layout->addWidget(appearance);
    layout->addWidget(language);
    auto *scene = new ThemeCanvas(ThemeCanvas::Sidebar,this);
    scene->setObjectName("sidebarView");
    layout->addSpacing(5);
    layout->addWidget(scene,1);
    layout->addSpacing(6);
    // 传统 B/C/D 保留弹性空白，容量卡始终贴近底部。
    auto *gap = new QWidget(this);
    gap->setProperty("themeGap",true);
    gap->setVisible(Theme::current().preset!=0);
    layout->addWidget(gap,1);

    // ---------------- 底部 C 盘容量卡片 ----------------
    auto *diskCard = new QFrame(this);
    diskCard->setObjectName(QStringLiteral("diskCard"));
    Theme::set(diskCard,QStringLiteral(
        "QFrame#diskCard { background: #FFFFFF; border: 1px solid #ECECEF; border-radius: 12px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *cardLayout = new QVBoxLayout(diskCard);
    cardLayout->setContentsMargins(14, 12, 14, 13);
    cardLayout->setSpacing(6);

    auto *titleRow = new QHBoxLayout();
    titleRow->setSpacing(6);
    auto *diskIcon = new QLabel(diskCard);
    Theme::labelIcon(diskIcon, QStringLiteral("disk"), 16, Theme::kPrimary);
    auto *diskTitle = new QLabel(QCoreApplication::translate("CloudClean", "C 盘空间"), diskCard);
    Theme::set(diskTitle,QStringLiteral("color: #1F1F1F; font-size: 12px; font-weight: 700;"));
    m_diskPercentLabel = new QLabel(QStringLiteral("--%"), diskCard);
    Theme::set(m_diskPercentLabel,QStringLiteral("color: #EC4141; font-size: 12px; font-weight: 700;"));
    titleRow->addWidget(diskIcon);
    titleRow->addWidget(diskTitle);
    titleRow->addStretch();
    titleRow->addWidget(m_diskPercentLabel);
    cardLayout->addLayout(titleRow);

    m_diskFreeLabel = new QLabel(QCoreApplication::translate("CloudClean", "剩余 -- GB"), diskCard);
    Theme::set(m_diskFreeLabel,QStringLiteral("color: #1F1F1F; font-size: 17px; font-weight: 700;"));
    cardLayout->addWidget(m_diskFreeLabel);

    m_diskBar = new UsageBar(diskCard);
    m_diskBar->setBarHeight(6);
    cardLayout->addWidget(m_diskBar);

    m_diskDetailLabel = new QLabel(QCoreApplication::translate("CloudClean", "正在读取磁盘信息…"), diskCard);
    Theme::set(m_diskDetailLabel,QStringLiteral("color: #8A8A8E; font-size: 11px;"));
    cardLayout->addWidget(m_diskDetailLabel);

    layout->addWidget(diskCard);
    layout->addSpacing(6);
    auto *versionLabel = new QLabel(QCoreApplication::translate("CloudClean", "云净清理 v%1 · Qt 6").arg(ReleaseClient::version()), this);
    versionLabel->setAlignment(Qt::AlignCenter);
    Theme::set(versionLabel,QStringLiteral("color: #B4B4B8; font-size: 10px; background: transparent;"));
    layout->addWidget(versionLabel);
}

void Sidebar::addSectionLabel(const QString &text)
{
    auto *label = new QLabel(text, this);
    Theme::set(label,QStringLiteral("color: #A4A4A8; font-size: 11px; font-weight: 600; padding-left: 10px; background: transparent;"));
    if (auto *box = qobject_cast<QVBoxLayout *>(layout())) {
        if (box->count() > 0) {
            box->addSpacing(6);
        }
        box->addWidget(label);
        box->addSpacing(2);
    }
}

QPushButton *Sidebar::addNavItem(const QString &text, const QString &iconName, int page)
{
    auto *button = new NavButton(this);
    button->setProperty("navButton", true);
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    button->setProperty("navIcon",iconName);
    button->setIcon(IconProvider::dualIcon(iconName, 18, Theme::color("#5A5A5F"), Theme::current().preset==0 ? QColor(Qt::white) : Theme::primary()));
    button->setIconSize(QSize(18, 18));
    button->setText(QStringLiteral("  ") + text);
    m_group->addButton(button, page);
    m_buttons[page] = button;
    connect(button, &QPushButton::clicked, this, [this, page]() {
        emit pageRequested(page);
    });
    if (auto *box = qobject_cast<QVBoxLayout *>(layout())) {
        box->addWidget(button);
    }
    return button;
}

void Sidebar::setCurrentPage(int page)
{
    m_currentPage = page;
    if (page >= 0 && page < m_buttons.size() && m_buttons[page]) {
        m_buttons[page]->setChecked(true);
    }
}

void Sidebar::setDiskUsage(const DiskUsage &usage)
{
    m_diskPercentLabel->setText(QStringLiteral("%1%").arg(usage.usedPercent, 0, 'f', 0));
    m_diskFreeLabel->setText(QCoreApplication::translate("CloudClean", "剩余 %1").arg(Format::bytes(usage.freeBytes)));
    m_diskDetailLabel->setText(QCoreApplication::translate("CloudClean", "已用 %1 / 共 %2").arg(Format::bytes(usage.usedBytes), Format::bytes(usage.totalBytes)));
    m_diskBar->setValue(usage.usedPercent);
    // 使用率超过 90% 时数字加粗提示，但保持品牌红不变。
    Theme::set(m_diskPercentLabel,QStringLiteral("color: #EC4141; font-size: 12px; font-weight: 700;"));
}

QString Sidebar::pageTitle(int page)
{
    switch (page) {
    case PageClean: return QCoreApplication::translate("CloudClean", "垃圾清理");
    case PageRegistry: return QCoreApplication::translate("CloudClean", "注册表清理");
    case PageLargeFiles: return QCoreApplication::translate("CloudClean", "大文件查找");
    case PageUninstall: return QCoreApplication::translate("CloudClean", "软件卸载");
    case PageHardware: return QCoreApplication::translate("CloudClean", "硬件信息");
    case PageHistory: return QCoreApplication::translate("CloudClean", "清理记录");
    case PageSettings: return QCoreApplication::translate("CloudClean","设置");
    case PageAbout: return QCoreApplication::translate("CloudClean", "关于软件");
    default: return QString();
    }
}

void Sidebar::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    auto tint=Theme::color(Theme::kSidebar);
    if (Theme::dynamic()) {
        QLinearGradient shade(0,0,0,height());
        tint.setAlpha(197); shade.setColorAt(0,tint);
        tint.setAlpha(186); shade.setColorAt(.64,tint);
        tint.setAlpha(94); shade.setColorAt(.82,tint);
        tint.setAlpha(180); shade.setColorAt(1,tint);
        painter.fillRect(rect(),shade);
    } else painter.fillRect(rect(),tint);
    painter.setPen(Theme::color("#ECECEE"));
    painter.drawLine(width() - 1, 0, width() - 1, height());
}
