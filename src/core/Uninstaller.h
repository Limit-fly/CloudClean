#pragma once
#include <QString>
#include <QVector>
#include <atomic>

struct InstalledApp {
    QString name, publisher, version, command, key;
    QString quietCommand, location, displayIcon;
    bool windowsInstaller = false;
    quint64 bytes = 0;
    bool user = false;
    int view = 0;
    QString installDate; // 展示字段，不参与卸载及残留归属判定
};
struct UninstallCommand {
    QString program, arguments;
    bool valid() const { return !program.isEmpty(); }
};
namespace Uninstaller {
QVector<InstalledApp> inventory(bool sandbox, bool includeProtected = false);
UninstallCommand parse(const QString &command);
UninstallCommand commandFor(const InstalledApp &app, bool quiet);
bool sameRegistration(const InstalledApp &a, const InstalledApp &b);

// 只跟踪当前卸载程序。关闭窗口仅释放本进程句柄，不终止第三方安装程序。
class Session {
public:
    explicit Session(bool sandbox) : m_sandbox(sandbox) {}
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    ~Session();
    bool start(const InstalledApp &app, bool quiet = false);
    bool finished(quint32 &exitCode);
    void cancelPending() { m_cancelled=true; }
private:
    std::atomic_bool m_cancelled{false};
    bool m_sandbox;
    void *m_handle = nullptr;
};
}
