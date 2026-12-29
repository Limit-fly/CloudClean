// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QWidget>
class QPushButton;
class QSlider;
class QComboBox;
class QLabel;

// 仅编辑内存中的预览。保存、撤销、深浅模式切换由外观对话框统一处理。
class SceneControls final : public QWidget {
    Q_OBJECT
public:
    explicit SceneControls(QWidget *parent=nullptr);
    bool importPicture(const QString &path);
    void sync();
private:
    void preview();
    QComboBox *m_quality;
    QSlider *m_background, *m_card, *m_speed;
    QPushButton *m_restore;
};
