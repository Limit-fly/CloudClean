// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QImage>
#include <QString>

class QSettings;

// 透明度表示透出底色的百分比。限制文字卡片的透明度，避免极端底图淹没内容。
struct SceneStyle {
    static constexpr int maxCard=35, minSpeed=25, maxSpeed=200;
    int background=0, card=25, speed=100, limit=0;
    QImage picture;
    QString storedName;
    int alpha() const { return qRound(255*(100-card)/100.); }
    double rate() const { return speed/100.; }
    void normalize();
    static QImage decode(const QString &path);
    static SceneStyle read(QSettings &prefs,bool decodeImage=true);
    void write(QSettings &prefs) const;
    bool stage(const QString &settings);
    static void discard(const QString &settings,const QString &name);
};
