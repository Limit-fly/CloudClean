#include <QCoreApplication>
#include "ui/HardwareOverviewWidget.h"
#include "app/WorkPools.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

#include "app/IconProvider.h"
#include "app/Theme.h"
#include "core/Format.h"
#include "ui/HardwareContent.h"
#include "ui/widgets/UsageBar.h"

#include <QClipboard>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>

namespace {

/// 概览页可点击的硬件摘要行：悬停高亮，点击后跳转到对应子标签。
class OverviewRowFrame : public QFrame {
public:
    explicit OverviewRowFrame(QWidget *parent = nullptr)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("overviewRow"));
        setCursor(Qt::PointingHandCursor);
        Theme::set(this,QStringLiteral(
            "QFrame#overviewRow { background: transparent; border: none; border-bottom: 1px solid #F4F4F5; }"
            "QFrame#overviewRow:hover { background: #FAFAFB; }"
            "QLabel { background: transparent; border: none; }"));
    }
    std::function<void()> onClick;

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) && onClick) {
            onClick();
        }
        QFrame::mouseReleaseEvent(event);
    }
};

QLabel *makeHeroIconTile(QWidget *parent)
{
    auto *tile = new QLabel(parent);
    tile->setFixedSize(54, 54);
    tile->setAlignment(Qt::AlignCenter);
    tile->setPixmap(IconProvider::pixmap(QStringLiteral("computer"), 28, Qt::white));
    Theme::set(tile,QStringLiteral("background: rgba(255,255,255,0.18); border-radius: 14px;"));
    return tile;
}

} // namespace

HardwareOverviewWidget::HardwareOverviewWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    root->addWidget(scroll);

    auto *content = new QWidget();
    Theme::set(content,QStringLiteral("background: transparent;"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(32, 16, 24, 24);
    layout->setSpacing(0);

    // ---------------- 红色渐变主卡片 ----------------
    auto *hero = new QFrame(content);
    hero->setObjectName(QStringLiteral("heroCard"));
    hero->setFixedHeight(190);
    Theme::set(hero,QStringLiteral(
        "QFrame#heroCard { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #E0343C, stop:0.52 #EC4141, stop:1 #F46A6E);"
        " border-radius: 16px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *heroLayout = new QVBoxLayout(hero);
    heroLayout->setContentsMargins(24, 20, 22, 18);
    heroLayout->setSpacing(0);

    auto *topRow = new QHBoxLayout();
    topRow->setSpacing(14);
    topRow->addWidget(makeHeroIconTile(hero), 0, Qt::AlignTop);

    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(4);
    auto *titleRow = new QHBoxLayout();
    titleRow->setSpacing(10);
    m_titleLabel = new QLabel(QCoreApplication::translate("CloudClean", "正在检测…"), hero);
    Theme::set(m_titleLabel,QStringLiteral("color: #FFFFFF; font-size: 22px; font-weight: 700;"));
    m_chipLabel = new QLabel(QCoreApplication::translate("CloudClean", "计算机"), hero);
    Theme::set(m_chipLabel,QStringLiteral(
        "background: rgba(255,255,255,0.20); color: #FFFFFF; border-radius: 9px; padding: 2px 10px; font-size: 11px;"));
    titleRow->addWidget(m_titleLabel);
    titleRow->addWidget(m_chipLabel, 0, Qt::AlignVCenter);
    titleRow->addStretch(1);
    m_osLabel = new QLabel(QCoreApplication::translate("CloudClean", "正在读取操作系统与硬件配置…"), hero);
    Theme::set(m_osLabel,QStringLiteral("color: rgba(255,255,255,0.88); font-size: 13px;"));
    titleBox->addLayout(titleRow);
    titleBox->addWidget(m_osLabel);
    topRow->addLayout(titleBox, 1);

    m_copyButton = new QPushButton(QCoreApplication::translate("CloudClean", " 复制本页"), hero);
    m_copyButton->setIcon(IconProvider::icon(QStringLiteral("copy"), 14, Qt::white));
    m_copyButton->setIconSize(QSize(14, 14));
    m_copyButton->setCursor(Qt::PointingHandCursor);
    m_copyButton->setFocusPolicy(Qt::NoFocus);
    Theme::set(m_copyButton,QStringLiteral(
        "QPushButton { background: rgba(255,255,255,0.16); color: #FFFFFF; border: 1px solid rgba(255,255,255,0.40);"
        " border-radius: 16px; padding: 0 14px; min-height: 32px; max-height: 32px; font-size: 13px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.28); }"));
    connect(m_copyButton, &QPushButton::clicked, this, &HardwareOverviewWidget::copyToClipboard);
    topRow->addWidget(m_copyButton, 0, Qt::AlignTop);
    heroLayout->addLayout(topRow);
    heroLayout->addStretch(1);

    // 实时指标：CPU 占用 / 内存占用
    auto *metricsRow = new QHBoxLayout();
    metricsRow->setSpacing(34);
    auto makeMetricBlock = [hero, metricsRow](const QString &caption, QLabel *&valueLabel, QLabel *&subLabel, UsageBar *&bar) {
        auto *block = new QWidget(hero);
        Theme::set(block,QStringLiteral("background: transparent;"));
        auto *box = new QVBoxLayout(block);
        box->setContentsMargins(0, 0, 0, 0);
        box->setSpacing(6);
        auto *head = new QHBoxLayout();
        head->setSpacing(6);
        auto *cap = new QLabel(caption, block);
        Theme::set(cap,QStringLiteral("color: rgba(255,255,255,0.86); font-size: 12px;"));
        valueLabel = new QLabel(QStringLiteral("—"), block);
        Theme::set(valueLabel,QStringLiteral("color: #FFFFFF; font-size: 22px; font-weight: 700;"));
        head->addWidget(cap);
        head->addStretch(1);
        head->addWidget(valueLabel);
        box->addLayout(head);
        bar = new UsageBar(block);
        bar->setBarHeight(5);
        bar->setTrackColor(QColor(255, 255, 255, 64));
        bar->setBarColor(Qt::white);
        box->addWidget(bar);
        subLabel = new QLabel(QCoreApplication::translate("CloudClean", "实时采样中…"), block);
        Theme::set(subLabel,QStringLiteral("color: rgba(255,255,255,0.82); font-size: 11px;"));
        box->addWidget(subLabel);
        metricsRow->addWidget(block, 1);
    };
    makeMetricBlock(QCoreApplication::translate("CloudClean", "CPU 占用"), m_cpuValue, m_cpuSub, m_cpuBar);
    makeMetricBlock(QCoreApplication::translate("CloudClean", "内存占用"), m_memValue, m_memSub, m_memBar);
    heroLayout->addLayout(metricsRow);

    layout->addWidget(hero);
    layout->addSpacing(14);

    // ---------------- 硬件摘要列表卡片 ----------------
    auto *infoCard = new QFrame(content);
    infoCard->setObjectName(QStringLiteral("infoCard"));
    Theme::set(infoCard,QStringLiteral(
        "QFrame#infoCard { background: #FFFFFF; border: 1px solid #ECECEF; border-radius: 14px; }"));
    auto *infoLayout = new QVBoxLayout(infoCard);
    infoLayout->setContentsMargins(8, 6, 8, 6);
    infoLayout->setSpacing(0);
    m_rowsLayout = new QVBoxLayout();
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(0);
    infoLayout->addLayout(m_rowsLayout);
    layout->addWidget(infoCard);

    m_footerLabel = new QLabel(content);
    m_footerLabel->setWordWrap(true);
    Theme::set(m_footerLabel,QStringLiteral("color: #A4A4A8; font-size: 11px; padding: 10px 4px 0 4px; background: transparent;"));
    layout->addWidget(m_footerLabel);
    layout->addStretch(1);

    scroll->setWidget(content);

    // ---------------- 定时器 ----------------
    m_liveTimer = new QTimer(this);
    m_liveTimer->setInterval(1000);
    connect(m_liveTimer, &QTimer::timeout, this, &HardwareOverviewWidget::refreshLive);

    m_copyResetTimer = new QTimer(this);
    m_copyResetTimer->setSingleShot(true);
    m_copyResetTimer->setInterval(1600);
    connect(m_copyResetTimer, &QTimer::timeout, this, [this]() {
        m_copyButton->setText(QCoreApplication::translate("CloudClean", " 复制本页"));
    });

    updateFooter();
}

void HardwareOverviewWidget::setInfo(const HardwareInfo &info, qint64 elapsedMs)
{
    m_info = info;
    m_hasInfo = true;
    m_elapsedMs = elapsedMs;
    ++m_generation;
    m_sampling=false;
    m_cpuBaseline = false;
    m_cpuMeter = SystemMetrics();

    m_titleLabel->setText(info.computerTitle());
    m_titleLabel->setToolTip(info.computerTitle());
    m_chipLabel->setText(info.board.chassisType.isEmpty() ? QCoreApplication::translate("CloudClean", "计算机") : info.board.chassisType);
    m_osLabel->setText(info.osShortLine());
    m_cpuSub->setText(info.cpu.logicalThreads > 0
                          ? QCoreApplication::translate("CloudClean", "%1 个逻辑处理器 · 每秒刷新").arg(info.cpu.logicalThreads)
                          : QCoreApplication::translate("CloudClean", "每秒刷新"));
    m_cpuValue->setText(QStringLiteral("—"));
    m_cpuBar->setValue(0);

    rebuildRows();
    updateFooter();
    refreshLive(); // 记录 CPU 基线并刷新一次内存占用
    if (isVisible()) {
        m_liveTimer->start();
    }
}

void HardwareOverviewWidget::rebuildRows()
{
    while (QLayoutItem *item = m_rowsLayout->takeAt(0)) {
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    const QVector<OverviewRow> rows = HardwareContent::buildOverviewRows(m_info);
    for (int i = 0; i < rows.size(); ++i) {
        const OverviewRow &data = rows.at(i);
        auto *row = new OverviewRowFrame();
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(12, 10, 10, 10);
        rowLayout->setSpacing(12);

        auto *tile = new QLabel(row);
        tile->setFixedSize(36, 36);
        tile->setAlignment(Qt::AlignCenter);
        Theme::labelIcon(tile, data.icon, 19, Theme::kPrimary);
        Theme::set(tile,QStringLiteral("background: #FFF1F1; border-radius: 10px;"));
        rowLayout->addWidget(tile, 0, Qt::AlignVCenter);

        auto *label = new QLabel(data.label, row);
        label->setFixedWidth(78);
        Theme::set(label,QStringLiteral("color: #55555A; font-size: 13px;"));
        rowLayout->addWidget(label, 0, Qt::AlignVCenter);

        auto *value = new QLabel(data.value, row);
        value->setWordWrap(true);
        value->setTextFormat(Qt::PlainText);
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        Theme::set(value,QStringLiteral("color: #26262A; font-size: 13px;"));
        rowLayout->addWidget(value, 1, Qt::AlignVCenter);

        auto *chevron = new QLabel(row);
        chevron->setPixmap(IconProvider::pixmap(QStringLiteral("chevronRight"), 14, QColor(0xC2, 0xC2, 0xC6)));
        rowLayout->addWidget(chevron, 0, Qt::AlignVCenter);

        if (data.targetTab >= 0) {
            const int target = data.targetTab;
            row->onClick = [this, target]() { emit jumpRequested(target); };
            row->setToolTip(QCoreApplication::translate("CloudClean", "点击查看「%1」详情").arg(HardwareContent::tabNames().value(target)));
        } else {
            row->setCursor(Qt::ArrowCursor);
        }
        m_rowsLayout->addWidget(row);
    }
}

void HardwareOverviewWidget::refreshLive()
{
    if (!m_hasInfo || m_sampling) return;
    m_sampling=true;
    struct Sample {
        SystemMetrics meter;
        double cpu=0, memory=0;
        quint64 total=0, available=0;
    };
    auto *job=new QFutureWatcher<Sample>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job,generation=m_generation] {
        job->deleteLater();
        if (generation!=m_generation) return;
        m_sampling=false;
        const auto sample=job->result();
        m_cpuMeter=sample.meter;
        if (m_cpuBaseline) {
            m_cpuValue->setText(QStringLiteral("%1%").arg(qRound(sample.cpu)));
            m_cpuBar->setValue(sample.cpu);
        }
        m_cpuBaseline=true;
        const auto used=sample.total>=sample.available ? sample.total-sample.available : 0;
        m_memValue->setText(QStringLiteral("%1%").arg(qRound(sample.memory)));
        m_memBar->setValue(sample.memory);
        m_memSub->setText(QCoreApplication::translate("CloudClean", "已用 %1 / 共 %2").arg(Format::bytes(used),Format::bytes(sample.total)));
    });
    // 基线按值往返，不与 UI 线程共享采样器。旧检测的结果不能覆盖新的基线。
    job->setFuture(QtConcurrent::run(WorkPools::pages(),[meter=m_cpuMeter] {
        Sample result{meter};
        result.cpu=result.meter.cpuPercent();
        SystemMetrics::memoryBytes(&result.total,&result.available);
        result.memory=result.total ? 100.*(1.-double(result.available)/result.total) : 0.;
        return result;
    }));
}

void HardwareOverviewWidget::updateFooter()
{
    if (!m_footerLabel) {
        return;
    }
    QString text = QCoreApplication::translate("CloudClean", "硬件信息由 WMI、Win32 API、CPUID 与 EDID 实时采集，受驱动与权限影响，个别字段可能与厂商工具略有差异");
    if (m_elapsedMs > 0) {
        text += QCoreApplication::translate("CloudClean", " · 本次检测耗时 %1 秒").arg(m_elapsedMs / 1000.0, 0, 'f', 1);
    }
    m_footerLabel->setText(text);
}

void HardwareOverviewWidget::copyToClipboard()
{
    if (!m_hasInfo) {
        return;
    }
    QGuiApplication::clipboard()->setText(HardwareContent::overviewToPlainText(m_info));
    m_copyButton->setText(QCoreApplication::translate("CloudClean", " 已复制到剪贴板"));
    m_copyResetTimer->start();
}

void HardwareOverviewWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_hasInfo && !m_liveTimer->isActive()) {
        m_liveTimer->start();
    }
}

void HardwareOverviewWidget::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    m_liveTimer->stop();
}
