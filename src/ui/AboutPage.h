#pragma once

#include <QWidget>

/**
 * @brief 关于软件页面：品牌介绍、功能概览、安全机制与技术说明。
 */
class AboutPage : public QWidget {
    Q_OBJECT
public:
    explicit AboutPage(QWidget *parent = nullptr);

signals:
    void checkRequested();

private:
    QWidget *buildFeatureCard(const QString &icon, const QString &title, const QString &description, QWidget *parent);
};
