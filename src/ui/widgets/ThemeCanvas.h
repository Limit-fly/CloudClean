// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ui/widgets/ArtworkMotion.h"
#include <QWidget>
#include <QElapsedTimer>
#include <QTimer>
#include <QPixmap>

// 只负责主题画面，不依赖扫描数据或业务控制器。动效均使用单调时钟。
class ThemeCanvas final : public QWidget {
    Q_OBJECT
public:
    enum Role { Sidebar, Summary, Mascot, Preview };
    explicit ThemeCanvas(Role role, QWidget *parent=nullptr);
    bool previewReady() const { return m_ready; }
    static void motion(QPainter &p,int id,double w,double h,double seconds);
    void celebrate();
protected:
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *e) override;
private:
    void sync();
    void requestPreview();
    void panorama(QPainter &p, const QRectF &rect, int id, double seconds);
    QString m_requested;
    QPixmap m_preview;
    bool m_ready=false;
    Role m_role;
    ArtworkMotion::Player m_player;
    QTimer m_timer;
    QElapsedTimer m_clock, m_jump;
    double m_seconds=0;
    QPixmap m_buddy;
};
