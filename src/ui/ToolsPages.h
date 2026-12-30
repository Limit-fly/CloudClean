#pragma once

#include "core/AppConfig.h"
#include "core/LargeFiles.h"
#include "core/Uninstaller.h"
#include "ui/InstallDetails.h"
#include <QFutureWatcher>
#include <QWidget>

class DiskUsageView;
class QComboBox;
class QCheckBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QTimer;

class LargeFilesPage : public QWidget {
    Q_OBJECT
public:
    explicit LargeFilesPage(const AppConfig &config, QWidget *parent = nullptr);
    ~LargeFilesPage() override;
    bool busy() const { return m_running; }
    void filter(const QString &text);
private:
    void scan();
    void display();
    void locate();
    QString m_path, m_filter;
    QFutureWatcher<DiskScan> m_worker;
    std::atomic_bool m_cancel{false};
    bool m_running = false;
    QTreeWidget *m_table;
    DiskUsageView *m_usage;
    QSpinBox *m_threshold;
    QPushButton *m_pick, *m_start, *m_locate;
    QLabel *m_summary;
};

class UninstallPage : public QWidget {
    Q_OBJECT
public:
    explicit UninstallPage(const AppConfig &config, QWidget *parent = nullptr);
    void ensureLoaded();
    bool busy() const { return m_running; }
    void filter(const QString &text);
private:
    void refresh();
    void display();
    void begin();
    void next();
    enum class Selection { All, Invert, Clear };
    enum { ModesRole = Qt::UserRole + 2 };
    void showContextMenu(const QPoint &position);
    void loadDetails();
    void applyMode();
    void selectVisible(Selection selection);
    void setSelectionActions(int available, int checked);
    void updateSelection();
    QVector<InstalledApp> m_apps, m_queue;
    QFutureWatcher<QVector<InstalledApp>> m_worker;
    QFutureWatcher<QVector<InstallDetails>> m_details;
    bool m_waitingDetails = false;
    Uninstaller::Session m_session;
    QString m_filter, m_outcome, m_backupRoot;
    QComboBox *m_mode;
    QCheckBox *m_residue;
    bool m_sandbox, m_running = false, m_loaded = false;
    int m_index = 0;
    QTimer *m_timer;
    QTreeWidget *m_table;
    QPushButton *m_refresh, *m_start, *m_all, *m_invert, *m_clear;
    QLabel *m_summary;
};
