// SPDX-License-Identifier: GPL-3.0-only
#include "app/SceneStyle.h"
#include <QDir>
#include <QPainter>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QUuid>
#include <cmath>

namespace {
// 配置只允许引用应用创建的副本，不能借配置路径读取或删除用户原图。
QString localFile(const QString &settings,const QString &name)
{
    static const QRegularExpression valid("^scene-[0-9a-f]{32}[.]png$");
    if (!valid.match(name).hasMatch()) return {};
    return QFileInfo(settings).dir().filePath(name);
}
}

void SceneStyle::normalize()
{
    if (limit!=1080 && limit!=1440) limit=0;
    background=qBound(0,background,100);
    card=qBound(0,card,maxCard);
    speed=qBound(minSpeed,speed,maxSpeed);
}

QImage SceneStyle::decode(const QString &path)
{
    QFileInfo info(path);
    if (!info.isFile() || info.size()>32*1024*1024 || info.size()<=0) return {};
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    const auto type=reader.format();
    if (type!="jpeg" && type!="png" && type!="bmp") return {};
    const auto original=reader.size();
    if (original.isEmpty() || original.width()>16384 || original.height()>16384 ||
        qint64(original.width())*original.height()>32000000) return {};
    // 在解码阶段请求缩放，限制常驻内存。按 EXIF 方向读入后只保留像素。
    reader.setAutoTransform(true);
    // 预留 4K 源图，窗口变大、换屏时可直接从原始像素重建缓存。
    const double factor=qMin(5120./qMax(original.width(),original.height()),
        std::sqrt(8294400./(double(original.width())*original.height())));
    if (factor<1.) reader.setScaledSize((original*factor).expandedTo({1,1}));
    const auto loaded=reader.read();
    if (loaded.isNull()) return {};
    QImage pixels(loaded.size(),QImage::Format_ARGB32_Premultiplied);
    pixels.fill(Qt::transparent);
    QPainter painter(&pixels);
    painter.drawImage(pixels.rect(),loaded);
    painter.end();
    return pixels;
}

SceneStyle SceneStyle::read(QSettings &prefs,bool decodeImage)
{
    SceneStyle s;
    s.background=prefs.value("backgroundTransparency",s.background).toInt();
    s.card=prefs.value("cardTransparency",s.card).toInt();
    s.speed=prefs.value("motionSpeed",s.speed).toInt();
    s.limit=prefs.value("resolutionLimit",0).toInt();
    s.normalize();
    s.storedName=prefs.value("picture").toString();
    const auto path=localFile(prefs.fileName(),s.storedName);
    if (!decodeImage && !path.isEmpty()) return s;
    if (!path.isEmpty()) s.picture=decode(path);
    if (s.picture.isNull()) s.storedName.clear(); // 副本缺失时回退至内置插画
    return s;
}

void SceneStyle::write(QSettings &prefs) const
{
    prefs.setValue("backgroundTransparency",background);
    prefs.setValue("cardTransparency",card);
    prefs.setValue("motionSpeed",speed);
    prefs.setValue("resolutionLimit",limit);
    prefs.setValue("picture",storedName);
}

bool SceneStyle::stage(const QString &settings)
{
    if (picture.isNull() || !storedName.isEmpty()) return true;
    const auto name="scene-"+QUuid::createUuid().toString(QUuid::Id128)+".png";
    if (!QFileInfo(settings).dir().mkpath(".")) return false;
    QSaveFile copy(localFile(settings,name));
    if (!copy.open(QIODevice::WriteOnly) || !picture.save(&copy,"PNG") || !copy.commit()) return false;
    storedName=name;
    return true;
}

void SceneStyle::discard(const QString &settings,const QString &name)
{
    const auto file=localFile(settings,name);
    if (!file.isEmpty()) QFile::remove(file);
}
