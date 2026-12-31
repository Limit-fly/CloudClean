#pragma once

#include <QCoreApplication>
#include <QDialog>
#include <QString>

/**
 * @brief 跟随主题的确认和结果弹窗。长明细单独滚动，底部操作始终可见。
 *
 * 提供三个静态便捷方法：
 *   confirm()  —— 确认/取消，返回用户是否点击主按钮；
 *   info()     —— 单按钮提示；
 *   detailed() —— 带多行明细的结果展示（清理完成报告等）。
 */
class MessageDialog : public QDialog {
    Q_OBJECT
public:
    static bool confirm(QWidget *parent, const QString &title, const QString &text,
                        const QString &okText = QCoreApplication::translate("CloudClean", "确定"),
                        const QString &cancelText = QCoreApplication::translate("CloudClean", "取消"));

    static void info(QWidget *parent, const QString &title, const QString &text,
                     const QString &okText = QCoreApplication::translate("CloudClean", "知道了"));

    static void detailed(QWidget *parent, const QString &title, const QString &headline,
                         const QString &details, const QString &okText = QCoreApplication::translate("CloudClean", "知道了"));

private:
    MessageDialog(QWidget *parent, const QString &title, const QString &headline,
                  const QString &details, bool withCancel, const QString &okText,
                  const QString &cancelText);

    void centerOnParent(QWidget *parent);
};
