// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/StorageSpace.h"
#include <QFrame>

class QLabel;
class QPushButton;
class QProgressBar;

/// 独立空间管理视图，在清理页内切换。加载和执行都使用后台线程。
class StoragePanel final : public QFrame {
    Q_OBJECT
public:
    explicit StoragePanel(const AppConfig &config,QWidget *parent=nullptr);
    void refresh();
signals:
    void activityChanged(bool running);
    void back();
private:
    using Action=StorageActions::Action;
    struct Row {
        Action action;
        QString name;
        QString impact;
        QLabel *used,*estimate,*note;
        QPushButton *button;
        StorageSpace::Reading reading;
    };
    void render(int index,const StorageSpace::Reading &reading);
    void run(int index);
    void busy(bool value);
    void readNext(int position);
    void openAdmin();
    AppConfig m_config;
    QList<Row> m_rows;
    QList<int> m_order;
    QLabel *m_result;
    QProgressBar *m_progress;
    QPushButton *m_back,*m_reload,*m_admin;
    bool m_running=false;
    bool m_analyzing=false;
    bool m_hasResult=false;
};
