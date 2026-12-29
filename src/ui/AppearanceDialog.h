#pragma once
#include <QDialog>

class AppearanceDialog final : public QDialog {
public:
    AppearanceDialog(const QString &settings,QWidget *parent);
};
