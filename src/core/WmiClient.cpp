#include <QCoreApplication>
#include "core/WmiClient.h"

#include <QElapsedTimer>
#include <QStringList>
#include <QTextStream>

#ifdef Q_OS_WIN
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <wbemidl.h>

// 显式声明 GUID，避免不同 MinGW 版本对 wbemuuid 链接库的依赖差异。
static const CLSID kClsidWbemLocator = {0x4590f811, 0x1d3a, 0x11d0,
                                        {0x89, 0x1f, 0x00, 0xaa, 0x00, 0x4b, 0x2e, 0x24}};
static const IID kIidIWbemLocator = {0xdc12a687, 0x737f, 0x11cf,
                                     {0x88, 0x4d, 0x00, 0xaa, 0x00, 0x4b, 0x2e, 0x24}};

namespace {

/// 把 VARIANT 转换为 Qt 可用的值（字符串 / 整数 / 浮点 / 布尔 / 字符串列表 / 列表）。
QVariant variantToValue(const VARIANT &v)
{
    switch (v.vt) {
    case VT_EMPTY:
    case VT_NULL:
        return QVariant();
    case VT_BSTR:
        if (!v.bstrVal) {
            return QString();
        }
        return QString::fromWCharArray(v.bstrVal, static_cast<int>(SysStringLen(v.bstrVal)));
    case VT_BOOL:
        return v.boolVal != VARIANT_FALSE;
    case VT_UI1:
        return static_cast<uint>(v.bVal);
    case VT_I1:
        return static_cast<int>(v.cVal);
    case VT_I2:
        return static_cast<int>(v.iVal);
    case VT_UI2:
        return static_cast<uint>(v.uiVal);
    case VT_I4:
        return static_cast<qlonglong>(v.lVal);
    case VT_UI4:
        return static_cast<qulonglong>(v.ulVal);
    case VT_I8:
        return static_cast<qlonglong>(v.llVal);
    case VT_UI8:
        return static_cast<qulonglong>(v.ullVal);
    case VT_R4:
        return static_cast<double>(v.fltVal);
    case VT_R8:
        return v.dblVal;
    case VT_DATE:
        return static_cast<double>(v.date);

    // 字符串数组（例如 IPAddress、IPSubnet、DefaultIPGateway）
    case VT_ARRAY | VT_BSTR: {
        QStringList list;
        SAFEARRAY *sa = v.parray;
        if (!sa) {
            return list;
        }
        LONG lo = 0, hi = -1;
        SafeArrayGetLBound(sa, 1, &lo);
        SafeArrayGetUBound(sa, 1, &hi);
        BSTR *items = nullptr;
        if (SUCCEEDED(SafeArrayAccessData(sa, reinterpret_cast<void **>(&items)))) {
            for (LONG i = lo; i <= hi; ++i) {
                if (items[i - lo]) {
                    list.append(QString::fromWCharArray(items[i - lo], static_cast<int>(SysStringLen(items[i - lo]))));
                }
            }
            SafeArrayUnaccessData(sa);
        }
        return list;
    }
    // 整数数组（例如 ChassisTypes）
    case VT_ARRAY | VT_UI2:
    case VT_ARRAY | VT_I2:
    case VT_ARRAY | VT_UI4:
    case VT_ARRAY | VT_I4: {
        QVariantList list;
        SAFEARRAY *sa = v.parray;
        if (!sa) {
            return list;
        }
        VARTYPE elemType = VT_EMPTY;
        SafeArrayGetVartype(sa, &elemType);
        LONG lo = 0, hi = -1;
        SafeArrayGetLBound(sa, 1, &lo);
        SafeArrayGetUBound(sa, 1, &hi);
        void *raw = nullptr;
        if (SUCCEEDED(SafeArrayAccessData(sa, &raw))) {
            for (LONG i = lo; i <= hi; ++i) {
                if (elemType == VT_UI2) {
                    list.append(static_cast<int>(static_cast<USHORT *>(raw)[i - lo]));
                } else if (elemType == VT_I2) {
                    list.append(static_cast<int>(static_cast<SHORT *>(raw)[i - lo]));
                } else if (elemType == VT_UI4) {
                    list.append(static_cast<qlonglong>(static_cast<ULONG *>(raw)[i - lo]));
                } else if (elemType == VT_I4) {
                    list.append(static_cast<qlonglong>(static_cast<LONG *>(raw)[i - lo]));
                } else if (elemType == VT_UI1) {
                    list.append(static_cast<int>(static_cast<BYTE *>(raw)[i - lo]));
                }
            }
            SafeArrayUnaccessData(sa);
        }
        return list;
    }
    case VT_ARRAY | VT_VARIANT: {
        QVariantList list;
        SAFEARRAY *sa = v.parray;
        if (!sa) {
            return list;
        }
        LONG lo = 0, hi = -1;
        SafeArrayGetLBound(sa, 1, &lo);
        SafeArrayGetUBound(sa, 1, &hi);
        VARIANT *items = nullptr;
        if (SUCCEEDED(SafeArrayAccessData(sa, reinterpret_cast<void **>(&items)))) {
            for (LONG i = lo; i <= hi; ++i) {
                list.append(variantToValue(items[i - lo]));
            }
            SafeArrayUnaccessData(sa);
        }
        return list;
    }
    default:
        return QVariant();
    }
}

} // namespace

struct WmiClient::Private {
    IWbemServices *services = nullptr;
    bool comInitialized = false;
};

WmiClient::WmiClient()
    : d(new Private)
{
}

WmiClient::~WmiClient()
{
    disconnect();
    delete d;
}

bool WmiClient::isConnected() const
{
    return d->services != nullptr;
}

bool WmiClient::connect(QString *error, bool systemRestore)
{
    if (d->services) {
        return true;
    }

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) {
        d->comInitialized = true;
        // 进程内首次调用时设置默认安全级别；若已被其他代码设置（RPC_E_TOO_LATE）则忽略。
        CoInitializeSecurity(nullptr, -1, nullptr, nullptr, RPC_C_AUTHN_LEVEL_DEFAULT,
                             RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);
    } else if (hr != RPC_E_CHANGED_MODE) {
        if (error) {
            *error = QCoreApplication::translate("CloudClean", "COM 初始化失败（0x%1）").arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
        }
        return false;
    }

    IWbemLocator *locator = nullptr;
    hr = CoCreateInstance(kClsidWbemLocator, nullptr, CLSCTX_INPROC_SERVER, kIidIWbemLocator,
                          reinterpret_cast<void **>(&locator));
    if (FAILED(hr) || !locator) {
        if (error) {
            *error = QCoreApplication::translate("CloudClean", "无法创建 WMI 定位器（0x%1）").arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
        }
        return false;
    }

    BSTR ns = SysAllocString(systemRestore ? L"ROOT\\DEFAULT" : L"ROOT\\CIMV2");
    IWbemServices *services = nullptr;
    hr = locator->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services);
    SysFreeString(ns);
    locator->Release();
    if (FAILED(hr) || !services) {
        if (error) {
            *error = QCoreApplication::translate("CloudClean", "连接 WMI 命名空间 ROOT\\CIMV2 失败（0x%1）")
                         .arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
            if (systemRestore) error->replace("CIMV2","DEFAULT");
        }
        return false;
    }

    // 设置代理安全级别，否则远程过程调用会返回 E_ACCESSDENIED。
    hr = CoSetProxyBlanket(services, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                           RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
    if (FAILED(hr)) {
        services->Release();
        if (error) {
            *error = QCoreApplication::translate("CloudClean", "设置 WMI 代理安全级别失败（0x%1）").arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
        }
        return false;
    }

    d->services = services;
    return true;
}

void WmiClient::disconnect()
{
    if (d->services) {
        d->services->Release();
        d->services = nullptr;
    }
    if (d->comInitialized) {
        CoUninitialize();
        d->comInitialized = false;
    }
}

QVector<QVariantMap> WmiClient::query(const QString &wql, QString *error)
{
    QVector<QVariantMap> rows;
    QElapsedTimer profileTimer;
    profileTimer.start();
    if (!d->services && !connect(error)) {
        return rows;
    }

    BSTR language = SysAllocString(L"WQL");
    BSTR queryText = SysAllocString(reinterpret_cast<const wchar_t *>(wql.utf16()));
    IEnumWbemClassObject *enumerator = nullptr;
    HRESULT hr = d->services->ExecQuery(language, queryText,
                                        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                                        nullptr, &enumerator);
    SysFreeString(language);
    SysFreeString(queryText);
    if (FAILED(hr) || !enumerator) {
        if (error) {
            *error = QCoreApplication::translate("CloudClean", "WMI 查询失败（0x%1）：%2")
                         .arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'))
                         .arg(wql);
        }
        return rows;
    }

    while (true) {
        IWbemClassObject *object = nullptr;
        ULONG returned = 0;
        hr = enumerator->Next(static_cast<LONG>(WBEM_INFINITE), 1, &object, &returned);
        if (FAILED(hr)) {
            // 还原点清单不完整时不得把部分结果当作可删除列表。
            if (error) *error=QStringLiteral("WMI 0x%1").arg(quint32(hr),8,16,QLatin1Char('0'));
            rows.clear();
        }
        if (FAILED(hr) || returned == 0 || !object) {
            break;
        }

        QVariantMap row;
        SAFEARRAY *names = nullptr;
        if (SUCCEEDED(object->GetNames(nullptr, 0, nullptr, &names)) && names) {
            LONG lo = 0, hi = -1;
            SafeArrayGetLBound(names, 1, &lo);
            SafeArrayGetUBound(names, 1, &hi);
            BSTR *nameArray = nullptr;
            if (SUCCEEDED(SafeArrayAccessData(names, reinterpret_cast<void **>(&nameArray)))) {
                for (LONG i = lo; i <= hi; ++i) {
                    const BSTR name = nameArray[i - lo];
                    if (!name) {
                        continue;
                    }
                    VARIANT value;
                    VariantInit(&value);
                    if (SUCCEEDED(object->Get(name, 0, &value, nullptr, nullptr))) {
                        const QVariant converted = variantToValue(value);
                        if (converted.isValid()) {
                            row.insert(QString::fromWCharArray(name, static_cast<int>(SysStringLen(name))), converted);
                        }
                    }
                    VariantClear(&value);
                }
                SafeArrayUnaccessData(names);
            }
            SafeArrayDestroy(names);
        }
        rows.append(row);
        object->Release();
    }
    enumerator->Release();
    // 设置环境变量 CLOUDCLEAN_WMI_PROFILE=1 可在控制台输出每条 WQL 的耗时，便于定位慢查询。
    if (qEnvironmentVariableIsSet("CLOUDCLEAN_WMI_PROFILE")) {
        QTextStream(stdout) << "[WMI] " << profileTimer.elapsed() << " ms, rows=" << rows.size()
                            << ", " << wql.left(48).toLatin1().constData() << "\n";
    }
    return rows;
}

#else // 非 Windows 平台：提供空实现，保证代码可编译

struct WmiClient::Private {
};

WmiClient::WmiClient() : d(new Private) {}
WmiClient::~WmiClient() { delete d; }
bool WmiClient::isConnected() const { return false; }
bool WmiClient::connect(QString *error, bool)
{
    if (error) {
        *error = QCoreApplication::translate("CloudClean", "WMI 仅在 Windows 平台可用");
    }
    return false;
}
void WmiClient::disconnect() {}
QVector<QVariantMap> WmiClient::query(const QString &, QString *error)
{
    if (error) {
        *error = QCoreApplication::translate("CloudClean", "WMI 仅在 Windows 平台可用");
    }
    return {};
}

#endif
