// SPDX-License-Identifier: GPL-3.0-only
#include "core/VolumeCleanup.h"
#ifdef Q_OS_WIN
#include <windows.h>
#include <objbase.h>
#include <emptyvc.h>
#include <QDir>

namespace {
using StorageActions::Action;
struct Handler {
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    HKEY key=nullptr;
    IEmptyVolumeCache *cache=nullptr;
    bool active=false;
    ~Handler() {
        if (cache) {
            DWORD flags=0;
            if (active) cache->Deactivate(&flags);
            cache->Release();
        }
        if (key) RegCloseKey(key);
        if (SUCCEEDED(init)) CoUninitialize();
    }
};

// 某些处理器需要回调对象，即使调用者只需要最终字节数。
class Progress final : public IEmptyVolumeCacheCallBack {
    LONG refs=1;
public:
    HRESULT WINAPI QueryInterface(REFIID iid,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (iid!=IID_IUnknown && iid!=IID_IEmptyVolumeCacheCallBack) return E_NOINTERFACE;
        *out=static_cast<IEmptyVolumeCacheCallBack *>(this);
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override {return InterlockedIncrement(&refs);}
    ULONG WINAPI Release() override {
        const auto n=InterlockedDecrement(&refs);
        if (!n) delete this;
        return n;
    }
    HRESULT WINAPI ScanProgress(DWORDLONG,DWORD,LPCWSTR) override {return S_OK;}
    HRESULT WINAPI PurgeProgress(DWORDLONG,DWORDLONG,DWORD,LPCWSTR) override {return S_OK;}
};

VolumeCleanup::Result run(Action action,qint64 expected)
{
    // 仅激活三个内置 CLSID，不加载任意注册的第三方缓存清理器。
    const wchar_t *name=nullptr,*id=nullptr;
    switch (action) {
    case Action::Disk: name=L"Update Cleanup";id=L"{606B3777-3051-401F-974A-E66ACA82A3A3}"; break;
    case Action::Delivery: name=L"Delivery Optimization Files";id=L"{4057C1AD-A51F-40BB-B960-22888CEB9812}"; break;
    case Action::Storage: name=L"Previous Installations";id=L"{84E04A55-2D42-4909-86E3-62FD11483E8B}"; break;
    default:return {-1,ERROR_INVALID_PARAMETER};
    }
    Handler h;
    if (FAILED(h.init) && h.init!=RPC_E_CHANGED_MODE) return {-1,quint32(h.init)};
    const std::wstring key=std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VolumeCaches\\")+name;
    LONG rc=RegOpenKeyExW(HKEY_LOCAL_MACHINE,key.c_str(),0,KEY_READ|KEY_WOW64_64KEY,&h.key);
    if (rc!=ERROR_SUCCESS) return {-1,quint32(rc)};
    wchar_t actual[64]={};
    DWORD size=sizeof(actual);
    rc=RegGetValueW(h.key,nullptr,nullptr,RRF_RT_REG_SZ,nullptr,actual,&size);
    if (rc || _wcsicmp(actual,id)) return {-1,ERROR_NOT_SUPPORTED};
    CLSID clsid{};
    if (FAILED(CLSIDFromString(id,&clsid))) return {-1,ERROR_INVALID_DATA};
    HRESULT hr=CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,IID_IEmptyVolumeCache,
                                reinterpret_cast<void **>(&h.cache));
    if (FAILED(hr)) return {-1,quint32(hr)};
    const auto root=QDir::toNativeSeparators(CleanEnvironment::system().root).toStdWString();
    if (root.size()!=3) return {-1,ERROR_INVALID_DRIVE};
    LPWSTR title=nullptr,desc=nullptr,button=nullptr;
    DWORD flags=0;
    IEmptyVolumeCache2 *ext=nullptr;
    if (SUCCEEDED(h.cache->QueryInterface(IID_IEmptyVolumeCache2,reinterpret_cast<void **>(&ext)))) {
        hr=ext->InitializeEx(h.key,root.c_str(),name,&title,&desc,&button,&flags);
        ext->Release();
    } else {
        hr=h.cache->Initialize(h.key,root.c_str(),&title,&desc,&flags);
    }
    CoTaskMemFree(title); CoTaskMemFree(desc); CoTaskMemFree(button);
    if (FAILED(hr)) return {-1,quint32(hr)};
    h.active=true;
    if (hr==S_FALSE || (flags&EVCF_REMOVEFROMLIST)) return {0};
    auto *progress=new Progress;
    DWORDLONG bytes=0;
    hr=h.cache->GetSpaceUsed(&bytes,progress);
    const bool changed=expected>=0 && bytes!=quint64(expected);
    if (hr==S_OK && expected>0 && !changed)
        hr=h.cache->Purge(bytes,progress);
    progress->Release();
    if (hr!=S_OK || bytes>quint64(INT64_MAX)) return {-1,hr==S_OK ? ERROR_INVALID_DATA : quint32(hr)};
    return {qint64(bytes),0,changed};
}
}
#endif
VolumeCleanup::Result VolumeCleanup::query(StorageActions::Action action)
{
#ifdef Q_OS_WIN
    return run(action,-1);
#else
    Q_UNUSED(action)
    return {};
#endif
}
VolumeCleanup::Result VolumeCleanup::purge(StorageActions::Action action,qint64 expected)
{
#ifdef Q_OS_WIN
    if (expected>0) return run(action,expected);
#endif
    return {};
}
