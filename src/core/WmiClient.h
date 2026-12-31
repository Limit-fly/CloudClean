#pragma once

#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <QVector>

/**
 * @brief 轻量级 WMI 只读查询客户端（ROOT\CIMV2）。
 *
 * 通过 COM 直接调用 IWbemLocator / IWbemServices，不依赖 PowerShell 或 wmic，
 * 把每一行结果转换为 QVariantMap（属性名 → 值）。
 * 每个线程应使用独立的 WmiClient 实例（COM 按线程初始化）。
 */
class WmiClient {
public:
    WmiClient();
    ~WmiClient();
    WmiClient(const WmiClient &) = delete;
    WmiClient &operator=(const WmiClient &) = delete;

    /// 建立与 ROOT\CIMV2 的连接（失败时通过 error 返回原因）。
    bool connect(QString *error = nullptr, bool systemRestore = false);

    /// 断开连接并释放 COM 资源；析构时会自动调用。
    void disconnect();

    bool isConnected() const;

    /// 执行 WQL 查询（如 "SELECT * FROM Win32_Processor"），返回所有结果行。
    QVector<QVariantMap> query(const QString &wql, QString *error = nullptr);

private:
    struct Private;
    Private *d = nullptr;
};
