#pragma once

#include "ui/HardwareContent.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;

/**
 * @brief 通用硬件详情模板：头部（图标 + 标题 + 副标题 + 复制本页）+ 若干键值分组卡片。
 *
 * 处理器、内存、显卡、声卡、网卡、主板、显示器、硬盘、Systeminfo 共 9 个详情页
 * 复用同一个控件，仅传入不同的 HardwareDetail 内容，避免重复的排版代码。
 */
class HardwareDetailWidget : public QWidget {
    Q_OBJECT
public:
    explicit HardwareDetailWidget(QWidget *parent = nullptr);

    void setDetail(const HardwareDetail &detail);

private:
    void copyToClipboard();
    QWidget *buildHeader(const HardwareDetail &detail);
    QWidget *buildSection(const KvSection &section);
    /// 普通键值卡片（1 列或 2 列键值行）；wideRows 中的行独占整行。
    QWidget *buildKvCard(const QVector<QPair<QString, QString>> &rows, int columns, QWidget *parent,
                         const QVector<int> &wideRows = {});
    /// 带子标题的设备分组（显卡 / 网卡 / 硬盘）。
    QWidget *buildGroupBlock(const KvGroup &group, QWidget *parent);
    /// 并排分栏卡片容器（内存条 / 显示器）。
    QWidget *buildCardsRow(const QVector<InfoCard> &cards, int maxColumns, QWidget *parent);
    /// 单张竖排信息卡片。
    QWidget *buildInfoCard(const InfoCard &card, QWidget *parent);

    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QString m_plainText;
    QPushButton *m_copyButton = nullptr;
    QTimer *m_copyResetTimer = nullptr;
};
