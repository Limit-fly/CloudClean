// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core/StorageActions.h"
#include <QFrame>

/// 空间管理走独立入口，不参与扫描或批量勾选。
class StoragePanel final : public QFrame {
    Q_OBJECT
public:
    explicit StoragePanel(const AppConfig &config,QWidget *parent);
signals:
    void activityChanged(bool running);
private:
    struct Option {
        StorageActions::Action action;
        QString label;
        QString impact;
    };
    void choose(const QString &title,const QList<Option> &options);
    void execute(const Option &option);
    AppConfig m_config;
};
