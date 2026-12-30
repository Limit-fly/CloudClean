#include "ui/widgets/ContextMenus.h"
#include "app/Theme.h"
#include "ui/widgets/MessageDialog.h"

#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

MessageDialog::MessageDialog(QWidget *parent, const QString &title, const QString &headline,
                             const QString &details, bool withCancel, const QString &okText,
                             const QString &cancelText)
    : QDialog(parent)
{
    Theme::attach(this);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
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

    auto *titleLabel = new QLabel(title, card);
    titleLabel->setWordWrap(true);
    titleLabel->setTextFormat(Qt::PlainText);
    Theme::set(titleLabel,QStringLiteral("color: #1F1F1F; font-size: 18px; font-weight: 700; background: transparent;"));
    layout->addWidget(titleLabel);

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
    if (!details.isEmpty()) {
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
        move(g.center().x() - width() / 2, g.center().y() - height() / 2);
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
