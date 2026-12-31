#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
生成演示 / 验收用的清理沙盒（不会触碰真实 C 盘）。

用法：
    python scripts/make_demo_sandbox.py [目标目录，默认 ../demo_sandbox]

脚本会在目标目录下构造一个与真实 C 盘同构的目录树（Windows、Users\\Test\\AppData\\Local、
ProgramData、$Recycle.Bin、Windows.old 等），并放入若干"看起来像垃圾"的文件；
随后可用 --sandbox-root 启动云净清理，在完全安全的环境里体验扫描、展开文件夹、
勾选与清理流程。
"""
import os
import sys
import time
import json
import datetime

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_ROOT = os.path.normpath(os.path.join(HERE, "..", "demo_sandbox"))

MB = 1024 * 1024
KB = 1024


def make_file(path, size):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        if size > 0:
            f.truncate(size)  # 只设置文件大小，不实际写入数据，生成速度快
    old = time.time() - 48 * 3600
    os.utime(path, (old, old))


def main():
    root = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_ROOT)
    win = os.path.join(root, "Windows")
    local = os.path.join(root, "Users", "Test", "AppData", "Local")
    roaming = os.path.join(root, "Users", "Test", "AppData", "Roaming")
    program_data = os.path.join(root, "ProgramData")

    files = []

    def add(path, size):
        make_file(path, size)
        files.append((path, size))

    # ---- 系统临时文件 ----
    add(os.path.join(win, "Temp", "WindowsUpdate.log"), 12 * MB + 345 * KB)
    add(os.path.join(win, "Temp", "setup_20261227.log"), 3 * MB + 200 * KB)
    add(os.path.join(win, "Temp", "{9C1F4E2A-7B3D-4E5F-A6B7-C8D9E0F1A2B3}", "tmp001.tmp"), 46 * MB)
    add(os.path.join(win, "Temp", "{9C1F4E2A-7B3D-4E5F-A6B7-C8D9E0F1A2B3}", "sub", "patch.bin"), 128 * MB + 700 * KB)
    add(os.path.join(win, "Temp", "wct1A2B.tmp"), 8 * MB)
    for i in range(1, 9):
        add(os.path.join(win, "Temp", "logs", "install_%02d.log" % i), (i * 180 + 512) * KB)
    make_file(os.path.join(win, "Temp", "empty.tmp"), 0)  # 0 字节文件不会被列出

    add(os.path.join(win, "SoftwareDistribution", "Download", "windows10.0-kb5031234-x64.cab"), 214 * MB)
    add(os.path.join(win, "SoftwareDistribution", "Download", "windows10.0-kb5031234-x64.psf"), 63 * MB)
    add(os.path.join(win, "ServiceProfiles", "NetworkService", "AppData", "Local", "Microsoft", "Windows",
                     "DeliveryOptimization", "Cache", "do_cache_01.dat"), 39 * MB)

    for name, size in [("CHROME.EXE-1A2B3C4D.pf", 486 * KB), ("CODE.EXE-5E6F7A8B.pf", 712 * KB),
                       ("QT5CORE.DLL-9C0D1E2F.pf", 328 * KB), ("WECHAT.EXE-3F4A5B6C.pf", 554 * KB)]:
        add(os.path.join(win, "Prefetch", name), size)

    # ---- 用户临时文件 ----
    add(os.path.join(local, "Temp", "chrome_installer.log"), 3 * MB + 421 * KB)
    add(os.path.join(local, "Temp", "app_cache_01.dat"), 512 * MB)
    add(os.path.join(local, "Temp", "app_cache_02.dat"), 438 * MB + 200 * KB)
    add(os.path.join(local, "Temp", "shader_cache.bin"), 64 * MB)
    add(os.path.join(local, "Temp", "nested", "deep", "debug_trace.log"), 12 * MB + 800 * KB)
    add(os.path.join(local, "Temp", "nested", "deep", "more", "crashpad_metrics.pma"), 6 * MB + 400 * KB)
    add(os.path.join(local, "Temp", "python_build", "temp.o"), 24 * MB)
    add(os.path.join(local, "Temp", "python_build", "temp.exe"), 18 * MB + 128 * KB)
    add(os.path.join(local, "CrashDumps", "MyApp.exe.12345.dmp"), 96 * MB)
    add(os.path.join(local, "CrashDumps", "Helper.exe.6789.dmp"), 41 * MB + 70 * KB)
    make_file(os.path.join(local, "CrashDumps", "readme.txt"), 2 * KB)  # 非 *.dmp，不会被列出

    # ---- 日志与错误报告 ----
    add(os.path.join(win, "Logs", "CBS", "CBS.log"), 28 * MB + 120 * KB)
    add(os.path.join(win, "Logs", "CBS", "CbsPersist_20261201.log"), 9 * MB + 40 * KB)
    add(os.path.join(win, "Logs", "DISM", "dism.log"), 3 * MB + 5 * KB)
    add(os.path.join(program_data, "Microsoft", "Windows", "WER", "ReportArchive", "AppCrash_MyApp_001.zip"), 18 * MB)
    add(os.path.join(program_data, "Microsoft", "Windows", "WER", "ReportArchive", "AppCrash_MyApp_002.zip"), 14 * MB + 200 * KB)
    add(os.path.join(program_data, "Microsoft", "Windows", "WER", "ReportQueue", "PendingReport_01.zip"), 9 * MB)
    add(os.path.join(local, "Microsoft", "Windows", "WER", "ReportArchive", "UserCrash_01.zip"), 7 * MB + 800 * KB)
    add(os.path.join(win, "Minidump", "122626-12345-01.dmp"), 128 * KB * 420)
    add(os.path.join(win, "Minidump", "122726-54321-01.dmp"), 128 * KB * 380)
    add(os.path.join(win, "MEMORY.DMP"), 512 * MB)

    # ---- 浏览器缓存（书签 / Preferences 不会被纳入） ----
    chrome = os.path.join(local, "Google", "Chrome", "User Data")
    for i in range(1, 7):
        add(os.path.join(chrome, "Default", "Cache", "Cache_Data", "f_%06d" % i), (28 - i) * MB + 300 * KB)
    add(os.path.join(chrome, "Default", "Code Cache", "js", "index-dir", "the-real-index"), 6 * MB)
    add(os.path.join(chrome, "Profile 1", "Cache", "Cache_Data", "data_0"), 48 * MB)
    add(os.path.join(chrome, "Profile 1", "GPUCache", "data_1"), 5 * MB + 200 * KB)
    make_file(os.path.join(chrome, "Default", "Bookmarks"), 36 * KB)
    make_file(os.path.join(chrome, "Default", "Preferences"), 8 * KB)

    edge = os.path.join(local, "Microsoft", "Edge", "User Data")
    for i in range(1, 9):
        add(os.path.join(edge, "Default", "Cache", "Cache_Data", "f_%06d" % i), (52 - i * 4) * MB + 222 * KB)
    add(os.path.join(edge, "Default", "Code Cache", "wasm", "data_0"), 9 * MB)

    firefox = os.path.join(local, "Mozilla", "Firefox", "Profiles", "x1y2z3.default-release")
    add(os.path.join(firefox, "cache2", "entries", "A1B2C3D4" * 5), 22 * MB)
    add(os.path.join(firefox, "cache2", "entries", "E5F6A7B8" * 5), 17 * MB + 400 * KB)
    add(os.path.join(firefox, "startupCache", "startupCache.8.little"), 1 * MB + 600 * KB)
    make_file(os.path.join(firefox, "places.sqlite"), 2 * MB)  # 书签数据库，不会被纳入

    # ---- 回收站 ----
    add(os.path.join(root, "$Recycle.Bin", "S-1-5-21-1000", "$RAB12CD34.bin"), 264 * MB)
    add(os.path.join(root, "$Recycle.Bin", "S-1-5-21-1000", "$RDE56FG78.tmp"), 51 * MB)

    # ---- 旧系统残留 ----
    add(os.path.join(root, "Windows.old", "Windows", "System32", "old_kernel.dll"), 38 * MB)
    add(os.path.join(root, "Windows.old", "Windows", "WinSxS", "backup_01.cab"), 246 * MB)
    add(os.path.join(root, "Windows.old", "Users", "Test", "legacy_profile.dat"), 112 * MB)
    add(os.path.join(root, "$WINDOWS.~BT", "Sources", "setup_media.bin"), 156 * MB)

    # ---- 预置两条历史记录，方便查看“清理记录”页的展示效果 ----
    app_data = os.path.join(root, "AppData")
    os.makedirs(app_data, exist_ok=True)
    history = [
        {"time": (datetime.datetime.now() - datetime.timedelta(days=1)).strftime("%Y-%m-%d 20:14:05"),
         "type": "垃圾清理", "summary": "已清理 386 个文件，释放 1.82 GB", "freedBytes": 1954210119,
         "removedFiles": 386, "registryRemoved": 0},
        {"time": (datetime.datetime.now() - datetime.timedelta(days=3)).strftime("%Y-%m-%d 09:32:41"),
         "type": "注册表清理", "summary": "已删除 12 项无效注册表项", "freedBytes": 0,
         "removedFiles": 0, "registryRemoved": 12},
    ]
    with open(os.path.join(app_data, "history.json"), "w", encoding="utf-8") as f:
        json.dump(history, f, ensure_ascii=False, indent=2)

    total = sum(size for _, size in files)
    print("沙盒已生成：%s" % root)
    print("纳入清理规则的演示文件：%d 个，合计 %.2f MB" % (len(files), total / MB))
    print("启动命令：bin\\CloudClean.exe --sandbox-root \"%s\" --auto-expand" % root)


if __name__ == "__main__":
    main()
