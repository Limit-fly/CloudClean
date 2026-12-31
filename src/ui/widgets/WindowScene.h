// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ui/widgets/ArtworkMotion.h"
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QPixmap>
#include <QTimer>
#include <QWidget>

// 主窗口唯一的背景层。导航和所有业务页共享一条时间线，切页不重置。
class WindowScene final : public QWidget {
    Q_OBJECT
public:
    explicit WindowScene(QWidget *parent);
    QSize backdropSize() const { return m_ready==m_request ? m_backdrop.size() : QSize(); }
    bool running() const { return m_timer.isActive(); }
protected:
    bool event(QEvent *) override;
    bool eventFilter(QObject *,QEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    void sync();
    void tick();
    void rebuild();
    QTimer m_settle;
    QFutureWatcher<QPair<QImage,QRectF>> m_render;
    quint64 m_request=0, m_pending=0, m_ready=0;
    ArtworkMotion::Player m_player;
    QTimer m_timer;
    QElapsedTimer m_elapsed;
    double m_time = 0;
    QImage m_backdrop;
    QImage m_effects, m_next;
};
