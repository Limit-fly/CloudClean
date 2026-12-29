#pragma once
#include <QFrame>

// 页面只负责编排交互，版本判定、网络和文件校验均在 ReleaseClient。
class UpdatePanel : public QFrame {
public:
    explicit UpdatePanel(QWidget *parent);
};
