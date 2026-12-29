#pragma once
#include <QFrame>
#include <functional>

class UpdateJob;
class QLabel;
class DownloadDialog;
class QPushButton;

class UpdatePanel : public QFrame {
    Q_OBJECT
public:
    explicit UpdatePanel(QWidget *parent);
    void configure(const QString &settings, bool sandbox, std::function<bool()> busy);
    void startup();
    bool busy() const;
    void check();
private:
    void closeProgress();
    void offer();
    void status(const QString &text);
    UpdateJob *m_job;
    QLabel *m_status;
    QPushButton *m_check;
    DownloadDialog *m_progress=nullptr;
    bool m_optedIn=false, m_automatic=false;
    std::function<bool()> m_busy;
    bool m_sandbox = false;
};
