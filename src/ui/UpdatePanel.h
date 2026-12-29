#pragma once
#include <QFrame>
#include <functional>

class UpdateJob;
class QLabel;
class QProgressDialog;
class QPushButton;

class UpdatePanel : public QFrame {
    Q_OBJECT
public:
    explicit UpdatePanel(QWidget *parent);
    void configure(const QString &settings, bool sandbox, std::function<bool()> busy);
    void startup();
    bool busy() const;
private:
    void check();
    void offer();
    void status(const QString &text);
    UpdateJob *m_job;
    QLabel *m_status;
    QPushButton *m_check;
    QProgressDialog *m_progress;
    std::function<bool()> m_busy;
    bool m_sandbox = false;
};
