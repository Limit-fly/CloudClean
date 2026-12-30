#pragma once

#include "core/AppConfig.h"
#include "core/CleanHistory.h"

#include <QVector>
#include <QWidget>

#include <QTranslator>
class LargeFilesPage;
class UninstallPage;
class AboutPage;
class UpdatePanel;
class CleanHistory;
class CleanPage;
class HardwarePage;
class HistoryPage;
class QStackedWidget;
class QTimer;
class RegistryPage;
class Sidebar;
class TitleBar;

/**
 * @brief 主窗口：仅负责整体编排。
 *
 * 结构：无边框窗口 = 红色顶栏（TitleBar） + 左侧导航（Sidebar） + 右侧七个页面（QStackedWidget）。
 * 职责：页面导航与前进/后退历史栈、搜索词分发、清理完成后的历史记录与磁盘容量刷新。
 * 各页面的扫描、清理、检测逻辑都在各自页面及其后台线程中，主窗口不参与业务计算。
 */
class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(const AppConfig &config, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void buildUi();
    void changeLanguage(bool english);
    void switchLanguage();
    QWidget *m_content = nullptr;
    LargeFilesPage *m_large = nullptr;
    UninstallPage *m_uninstall = nullptr;
    QTranslator m_translator;
    void navigateTo(int page, bool recordHistory = true);
    void goBack();
    void goForward();
    void updateNavButtons();
    void onSearchChanged(const QString &text);
    void applySearch();
    QString m_search;
    bool m_diskPending=false;
    void refreshDiskUsage();
    void onCleanCompleted(const HistoryRecord &record);
    void onRegistryCompleted(const HistoryRecord &record);

    AppConfig m_config;
    CleanHistory *m_history = nullptr;

    TitleBar *m_titleBar = nullptr;
    Sidebar *m_sidebar = nullptr;
    QStackedWidget *m_pages = nullptr;
    CleanPage *m_cleanPage = nullptr;
    RegistryPage *m_registryPage = nullptr;
    HardwarePage *m_hardwarePage = nullptr;
    HistoryPage *m_historyPage = nullptr;
    UpdatePanel *m_updates = nullptr;

    QVector<int> m_navHistory; ///< 页面访问历史（支持顶栏前进 / 后退）
    int m_navIndex = -1;
    int m_currentPage = 0;
    bool m_registryScanStarted = false;

    QTimer *m_diskTimer = nullptr;
};
