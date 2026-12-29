#include <QCoreApplication>
#include "app/TitleBar.h"
#include "ui/widgets/ThemeCanvas.h"

#include "app/IconProvider.h"
#include "app/Theme.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QWindow>

namespace {

QPushButton *makeCircleButton(const QString &iconName, const QString &tooltip, QWidget *parent)
{
    auto *button = new QPushButton(parent);
    button->setFixedSize(30, 30);
    button->setIcon(IconProvider::icon(iconName, 16, Qt::white));
    button->setIconSize(QSize(16, 16));
    button->setCursor(Qt::PointingHandCursor);
    button->setToolTip(tooltip);
    Theme::set(button,QStringLiteral(
        "QPushButton { background: rgba(255,255,255,0.14); border: none; border-radius: 15px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.28); }"
        "QPushButton:pressed { background: rgba(255,255,255,0.38); }"
        "QPushButton:disabled { background: rgba(255,255,255,0.06); }"));
    return button;
}

QPushButton *makeWindowButton(const QString &iconName, const QString &objectName, QWidget *parent)
{
    auto *button = new QPushButton(parent);
    button->setObjectName(objectName);
    button->setFixedSize(44, 64);
    button->setIcon(IconProvider::icon(iconName, 15, Qt::white));
    button->setIconSize(QSize(15, 15));
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

} // namespace

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(64);
    setAttribute(Qt::WA_StyledBackground, false);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(20, 0, 0, 0);
    layout->setSpacing(0);

    // ---------------- 品牌区 ----------------
    auto *logo = new QLabel(this);
    logo->setFixedSize(48,48);
    logo->setPixmap(QIcon(":/brand/cloudclean.ico").pixmap(48,48));
    layout->addWidget(logo);
    layout->addSpacing(10);

    auto *brandBox = new QVBoxLayout();
    brandBox->setContentsMargins(0, 0, 0, 0);
    brandBox->setSpacing(1);
    auto *brandTitle = new QLabel(QCoreApplication::translate("CloudClean", "云净清理"), this);
    Theme::set(brandTitle,QStringLiteral("color: #FFFFFF; font-size: 19px; font-weight: 700; background: transparent;"));
    auto *brandSub = new QLabel(QCoreApplication::translate("CloudClean", "CloudClean · C 盘清理与硬件检测"), this);
    Theme::set(brandSub,QStringLiteral("color: rgba(255,255,255,0.78); font-size: 10px; background: transparent;"));
    brandBox->addWidget(brandTitle);
    brandBox->addWidget(brandSub);
    layout->addLayout(brandBox);
    layout->addSpacing(26);

    // ---------------- 前进 / 后退 ----------------
    m_backButton = makeCircleButton(QStringLiteral("back"), QCoreApplication::translate("CloudClean", "后退"), this);
    m_forwardButton = makeCircleButton(QStringLiteral("forward"), QCoreApplication::translate("CloudClean", "前进"), this);
    layout->addWidget(m_backButton);
    layout->addSpacing(8);
    layout->addWidget(m_forwardButton);
    connect(m_backButton, &QPushButton::clicked, this, &TitleBar::backClicked);
    connect(m_forwardButton, &QPushButton::clicked, this, &TitleBar::forwardClicked);

    layout->addStretch(1);

    // ---------------- 搜索框 ----------------
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setObjectName(QStringLiteral("searchEdit"));
    m_searchEdit->setPlaceholderText(QCoreApplication::translate("CloudClean", "搜索文件、软件或注册表项"));
    m_searchEdit->setFixedSize(360, 34);
    m_searchEdit->setClearButtonEnabled(false);
    QPalette searchPalette = m_searchEdit->palette();
    searchPalette.setColor(QPalette::PlaceholderText, QColor(255, 255, 255, 190));
    m_searchEdit->setPalette(searchPalette);
    m_searchEdit->addAction(IconProvider::icon(QStringLiteral("search"), 16, QColor(255, 255, 255, 215)),
                            QLineEdit::LeadingPosition);
    auto *clearAction = m_searchEdit->addAction(IconProvider::icon(QStringLiteral("close"), 13, QColor(255, 255, 255, 190)),
                                                QLineEdit::TrailingPosition);
    clearAction->setToolTip(QCoreApplication::translate("CloudClean", "清空搜索"));
    connect(clearAction, &QAction::triggered, m_searchEdit, &QLineEdit::clear);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &TitleBar::searchChanged);
    layout->addWidget(m_searchEdit);

    layout->addStretch(1);

    // ---------------- 用户信息 ----------------
    m_avatarLabel = new QLabel(QCoreApplication::translate("CloudClean", "云"), this);
    m_avatarLabel->setAlignment(Qt::AlignCenter);
    m_avatarLabel->setFixedSize(28, 28);
    Theme::set(m_avatarLabel,QStringLiteral(
        "background: rgba(255,255,255,0.94); color: %BUTTON%; border-radius: 13px; font-size: 13px; font-weight: 700;"));
    layout->addWidget(m_avatarLabel);
    layout->addSpacing(8);

    m_userLabel = new QLabel(QCoreApplication::translate("CloudClean", "本地用户"), this);
    Theme::set(m_userLabel,QStringLiteral("color: #FFFFFF; font-size: 13px; background: transparent;"));
    layout->addWidget(m_userLabel);
    layout->addSpacing(4);
    auto *userChevron = new QLabel(this);
    userChevron->setPixmap(IconProvider::pixmap(QStringLiteral("chevronDown"), 12, QColor(255, 255, 255, 200)));
    Theme::set(userChevron,QStringLiteral("background: transparent;"));
    layout->addWidget(userChevron);
    layout->addSpacing(22);

    // ---------------- 窗口控制 ----------------
    m_minButton = makeWindowButton(QStringLiteral("min"), QStringLiteral("winBtn"), this);
    m_maxButton = makeWindowButton(QStringLiteral("max"), QStringLiteral("winBtn"), this);
    m_closeButton = makeWindowButton(QStringLiteral("close"), QStringLiteral("winClose"), this);
    const QString winButtonStyle = QStringLiteral(
        "QPushButton#winBtn, QPushButton#winClose { background: transparent; border: none; }"
        "QPushButton#winBtn:hover { background: rgba(255,255,255,0.18); }"
        "QPushButton#winBtn:pressed { background: rgba(255,255,255,0.28); }"
        "QPushButton#winClose:hover { background: #C93038; }"
        "QPushButton#winClose:pressed { background: #B0262E; }");
    Theme::set(m_minButton,winButtonStyle);
    Theme::set(m_maxButton,winButtonStyle);
    Theme::set(m_closeButton,winButtonStyle);
    m_minButton->setToolTip(QCoreApplication::translate("CloudClean", "最小化"));
    m_maxButton->setToolTip(QCoreApplication::translate("CloudClean", "最大化 / 还原"));
    m_closeButton->setToolTip(QCoreApplication::translate("CloudClean", "关闭"));
    layout->addWidget(m_minButton);
    layout->addWidget(m_maxButton);
    layout->addWidget(m_closeButton);

    connect(m_minButton, &QPushButton::clicked, this, [this]() {
        if (window())
            window()->showMinimized();
    });
    connect(m_maxButton, &QPushButton::clicked, this, &TitleBar::toggleMaximize);
    connect(m_closeButton, &QPushButton::clicked, this, [this]() {
        if (window())
            window()->close();
    });
}

void TitleBar::setBackEnabled(bool enabled)
{
    m_backButton->setEnabled(enabled);
}

void TitleBar::setForwardEnabled(bool enabled)
{
    m_forwardButton->setEnabled(enabled);
}

void TitleBar::setUserName(const QString &name)
{
    m_userLabel->setText(name);
    m_avatarLabel->setText(name.isEmpty() ? QCoreApplication::translate("CloudClean", "云") : name.left(1));
}

void TitleBar::clearSearch()
{
    m_searchEdit->clear();
}

void TitleBar::toggleMaximize()
{
    QWidget *w = window();
    if (!w) {
        return;
    }
    if (w->isMaximized()) {
        w->showNormal();
    } else {
        w->showMaximized();
    }
}

void TitleBar::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    QLinearGradient gradient(0, 0, width(), 0);
    gradient.setColorAt(0.0,Theme::header());
    gradient.setColorAt(1.0,Theme::header(true));
    painter.fillRect(rect(), gradient);
    if (Theme::dynamic()) {
        // 边缘着色，搜索、用户信息和窗口按钮保持高对比度。
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto art=ThemeCanvas::background(Theme::current().preset);
        if (!art.isNull()) {
            painter.setOpacity(.17);
            painter.drawPixmap(rect(),art,QRect(0,art.height()/2-28,art.width(),56));
            painter.setOpacity(1);
        }
    }
    if (Theme::current().preset==0 || Theme::current().preset==3) {
        // 细小光点呼应显示器和星夜主题，避开主标题。
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        for (int i=0; i<64; ++i) {
            painter.setBrush(QColor(240,255,255,22+(i*29)%54));
            const int r = i%4==0 ? 2 : 1;
            painter.drawEllipse(QPoint(260+i*97%qMax(1,width()-380),i*41%height()),r,r);
        }
    }
    if (Theme::current().preset==0) {
        // 顶栏两侧的云层与侧栏小伙伴呼应。
        painter.setPen(Qt::NoPen);
        for(int group:{0,1}) {
            int x=group ? width()-445 : 300;
            for(int i=0;i<6;++i) {
                int r=16+(i*13)%18;
                painter.setBrush(QColor(182,233,255,31));
                painter.drawEllipse(QPoint(x+i*31,76),r,r);
            }
            painter.setBrush(QColor("#FFDF8A"));
            painter.drawPolygon(QPolygon({{x+84,9},{x+87,16},{x+92,18},{x+87,20},
                         {x+84,27},{x+82,20},{x+76,18},{x+82,16}}));
        }
    }
    painter.setPen(QColor(0, 0, 0, 18));
    painter.drawLine(0, height() - 1, width(), height() - 1);
}

void TitleBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        QWidget *w = window();
        if (w && w->windowHandle() && w->windowHandle()->startSystemMove()) {
            m_manualDrag = false;
            event->accept();
            return;
        }
        // 某些窗口系统不支持 startSystemMove 时退化为手动拖动。
        m_manualDrag = true;
        m_dragOffset = event->globalPosition().toPoint() - w->frameGeometry().topLeft();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TitleBar::mouseMoveEvent(QMouseEvent *event)
{
    if (m_manualDrag && (event->buttons() & Qt::LeftButton)) {
        QWidget *w = window();
        if (w) {
            w->move(event->globalPosition().toPoint() - m_dragOffset);
        }
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void TitleBar::mouseReleaseEvent(QMouseEvent *event)
{
    m_manualDrag = false;
    QWidget::mouseReleaseEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        toggleMaximize();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
