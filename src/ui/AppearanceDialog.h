#pragma once
#include <QDialog>
#include "app/Theme.h"

class AppearanceDialog final : public QDialog {
public:
    AppearanceDialog(const QString &settings,QWidget *parent);
    void accept() override;
    void reject() override;
private:
    bool m_saving=false;
    QPushButton *m_save=nullptr;
    QString m_settings, m_original[2];
    Theme::Options m_modes[2];
    Theme::Options m_tabs[2][2];
};
