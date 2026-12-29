#pragma once
#include "core/AppResidue.h"
#include <QDialog>
#include <QFutureWatcher>

class QLabel;
class QPushButton;
class QTreeWidget;
class QPlainTextEdit;

// 文件夹与注册表项均需单独确认。扫描可关闭，执行删除时保持对话框直到取得结果。
class RemovalDialog : public QDialog {
    Q_OBJECT
public:
    RemovalDialog(const InstalledApp &app, bool force, const QString &backupRoot, QWidget *parent);
    void reject() override;
private:
    void showPlan();
    void apply();
    void finish();
    QString m_backupRoot;
    RemovalPlan m_plan;
    QFutureWatcher<RemovalPlan> m_scan;
    QFutureWatcher<RemovalResult> m_clean;
    QLabel *m_hint;
    QTreeWidget *m_tree;
    QPlainTextEdit *m_detail;
    QPushButton *m_apply, *m_close;
};
