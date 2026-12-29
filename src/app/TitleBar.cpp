#include <QCoreApplication>
#include "app/TitleBar.h"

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

/// 顶栏左侧的圆形 Logo：白色圆底 + 红色清理图标。
class LogoMark : public QWidget {
public:
    explicit LogoMark(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(36, 36);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.drawEllipse(QRectF(1, 1, 34, 34));
        const QPixmap pm = IconProvider::pixmap(QStringLiteral("clean"), 20, Theme::color(Theme::kPrimary));
        painter.drawPixmap((width() - 20) / 2, (height() - 20) / 2, pm);
    }
};

QPushButton *makeCircleButton(const QString &iconName, const QString &tooltip, QWidget *parent)
{
    auto *button = new QPushButton(parent);
    button->setFixedSize(30, 30);
    button->setIcon(IconProvider::icon(iconName, 16, Qt::white));
    button->setIconSize(QSize(16, 16));
    button->setCursor(Qt::PointingHandCursor);
    button->setToolTip(tooltip);
    button->setStyleSheet(QStringLiteral(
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
    layout->addWidget(new LogoMark(this));
    layout->addSpacing(10);

    auto *brandBox = new QVBoxLayout();
    brandBox->setContentsMargins(0, 0, 0, 0);
    brandBox->setSpacing(1);
    auto *brandTitle = new QLabel(QCoreApplication::translate("CloudClean", "云净清理"), this);
    brandTitle->setStyleSheet(QStringLiteral("color: #FFFFFF; font-size: 19px; font-weight: 700; background: transparent;"));
    auto *brandSub = new QLabel(QCoreApplication::translate("CloudClean", "CloudClean · C 盘清理与硬件检测"), this);
    brandSub->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.78); font-size: 10px; background: transparent;"));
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
    m_avatarLabel->setStyleSheet(QStringLiteral(
        "background: rgba(255,255,255,0.94); color: #EC4141; border-radius: 14px; font-size: 13px; font-weight: 700;"));
    layout->addWidget(m_avatarLabel);
    layout->addSpacing(8);

    m_userLabel = new QLabel(QCoreApplication::translate("CloudClean", "本地用户"), this);
    m_userLabel->setStyleSheet(QStringLiteral("color: #FFFFFF; font-size: 13px; background: transparent;"));
    layout->addWidget(m_userLabel);
    layout->addSpacing(4);
    auto *userChevron = new QLabel(this);
    userChevron->setPixmap(IconProvider::pixmap(QStringLiteral("chevronDown"), 12, QColor(255, 255, 255, 200)));
    userChevron->setStyleSheet(QStringLiteral("background: transparent;"));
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
    m_minButton->setStyleSheet(winButtonStyle);
    m_maxButton->setStyleSheet(winButtonStyle);
    m_closeButton->setStyleSheet(winButtonStyle);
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
    // 网易云标志性的红色渐变顶栏，右侧略亮，增加层次感。
    QLinearGradient gradient(0, 0, width(), 0);
    gradient.setColorAt(0.0, QColor(0xE2, 0x35, 0x3D));
    gradient.setColorAt(0.55, QColor(0xEC, 0x41, 0x41));
    gradient.setColorAt(1.0, QColor(0xF0, 0x52, 0x55));
    painter.fillRect(rect(), gradient);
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
