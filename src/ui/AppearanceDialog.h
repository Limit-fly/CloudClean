#pragma once
#include <QDialog>
#include "app/Theme.h"

class AppearanceDialog final : public QDialog {
public:
    AppearanceDialog(const QString &settings,QWidget *parent);
private:
    Theme::Options m_modes[2];
    Theme::Options m_tabs[2][2];
};
