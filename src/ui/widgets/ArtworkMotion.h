// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QFutureWatcher>
#include <QImage>
#include <QRegion>
#include <memory>
class QWidget;

namespace ArtworkMotion {
struct Frame {
    QImage image;
    QRegion dirty;
};

// source 是已裁切至输出分辨率的高清底图，region 是原图可见范围（0..1）。
// 不持有界面对象，单张图的采样网格可跨帧复用。
class Field {
public:
    Field(int id,QImage source,QRectF region={0,0,1,1});
    Frame render(double seconds) const;
private:
    struct Data;
    std::shared_ptr<const Data> data;
};

// 同一画布最多一个运算任务，慢帧直接跳过，切换后废弃过期结果。
class Player {
public:
    explicit Player(QWidget *view,bool fullWindow=false);
    void reset(int id=-1,const QImage &image={},QRectF region={0,0,1,1});
    void advance(double seconds);
    const QImage &frame() const { return shown.image; }
    bool enabled() const { return preset>=0; }
private:
    struct Result { std::shared_ptr<const Field> field; Frame frame; };
    QFutureWatcher<Result> job;
    std::shared_ptr<const Field> field;
    Frame shown;
    QImage base;
    QRectF crop;
    quint64 revision=0, pending=0;
    int preset=-1;
    bool busy=false;
};
}
