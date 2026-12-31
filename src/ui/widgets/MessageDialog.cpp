#include "ui/widgets/ContextMenus.h"
#include "app/Theme.h"
#include "ui/widgets/MessageDialog.h"
#include "ui/widgets/DialogHeading.h"

#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QScreen>
#include <QVBoxLayout>

MessageDialog::MessageDialog(QWidget *parent, const QString &title, const QString &headline,
                             const QString &details, bool withCancel, const QString &okText,
                             const QString &cancelText)
    : QDialog(parent)
{
    Theme::attach(this);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setWindowTitle(title);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(true);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(18, 18, 18, 18);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("dialogCard"));
    Theme::set(card,QStringLiteral(
        "QFrame#dialogCard { background: #FFFFFF; border-radius: 14px; border: 1px solid #EFEFF1; }"));
    auto *shadow = new QGraphicsDropShadowEffect(card);
    shadow->setBlurRadius(30);
    shadow->setOffset(0, 6);
    shadow->setColor(QColor(0, 0, 0, 55));
    card->setGraphicsEffect(shadow);
    outer->addWidget(card);

    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(28, 26, 28, 22);
    layout->setSpacing(12);

    layout->addLayout(DialogHeading::create(card,title,withCancel ? "alert" : "info"));

    auto addText = [&](const QString &text, const QString &style) {
        auto *label = new QLabel(text, card);
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
        ContextMenus::attach(label);
        Theme::set(label,style + QStringLiteral(" background: transparent;"));
        label->setMaximumWidth(480);
        layout->addWidget(label);
    };

    if (!headline.isEmpty()) {
        addText(headline, QStringLiteral("color: #2B2B2F; font-size: 14px; font-weight: 600;"));
    }
    // 命令行和路径可能没有断词位置。长明细允许滚动、键盘全选和复制，不截断原文。
    const int bodyWidth=490-36-56-2;
    const int maxBody=qBound(112,screen()->availableGeometry().height()/3,260);
    bool longText=details.size()>1200 || details.count('\n')>9;
    if (!longText) {
        const auto bounds=fontMetrics().boundingRect(QRect(0,0,bodyWidth,maxBody),Qt::TextWordWrap,details);
        longText=bounds.width()>bodyWidth || bounds.height()>maxBody;
    }
    if (longText) {
        auto *body=new QPlainTextEdit(card);
        body->setObjectName("dialogDetails");
        body->setReadOnly(true);
        body->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        body->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        body->setPlainText(details);
        body->setFixedHeight(maxBody);
        ContextMenus::attach(body);
        layout->addWidget(body);
    } else if (!details.isEmpty()) {
        addText(details, QStringLiteral("color: #66666B; font-size: 13px;"));
    }

    layout->addSpacing(6);
    auto *buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(10);
    buttonRow->addStretch();

    if (withCancel) {
        auto *cancelButton = new QPushButton(cancelText, card);
        cancelButton->setObjectName(QStringLiteral("dialogGhost"));
        cancelButton->setCursor(Qt::PointingHandCursor);
        connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
        buttonRow->addWidget(cancelButton);
    }
    auto *okButton = new QPushButton(okText, card);
    okButton->setObjectName(QStringLiteral("dialogPrimary"));
    okButton->setCursor(Qt::PointingHandCursor);
    okButton->setDefault(true);
    connect(okButton, &QPushButton::clicked, this, &QDialog::accept);
    buttonRow->addWidget(okButton);
    layout->addLayout(buttonRow);

    setFixedWidth(490);
    adjustSize();
}

void MessageDialog::centerOnParent(QWidget *parent)
{
    adjustSize();
    setFixedWidth(490);
    adjustSize();
    if (parent && parent->window()) {
        const QRect g = parent->window()->frameGeometry();
        const auto bounds=parent->screen()->availableGeometry();
        const auto centered=g.center()-rect().center();
        move(qBound(bounds.left(),centered.x(),qMax(bounds.left(),bounds.right()-width()+1)),
             qBound(bounds.top(),centered.y(),qMax(bounds.top(),bounds.bottom()-height()+1)));
    }
}

bool MessageDialog::confirm(QWidget *parent, const QString &title, const QString &text,
                            const QString &okText, const QString &cancelText)
{
    MessageDialog dialog(parent, title, QString(), text, true, okText, cancelText);
    dialog.centerOnParent(parent);
    return dialog.exec() == QDialog::Accepted;
}

void MessageDialog::info(QWidget *parent, const QString &title, const QString &text,
                         const QString &okText)
{
    MessageDialog dialog(parent, title, QString(), text, false, okText, QString());
    dialog.centerOnParent(parent);
    dialog.exec();
}

void MessageDialog::detailed(QWidget *parent, const QString &title, const QString &headline,
                             const QString &details, const QString &okText)
{
    MessageDialog dialog(parent, title, headline, details, false, okText, QString());
    dialog.centerOnParent(parent);
    dialog.exec();
}
