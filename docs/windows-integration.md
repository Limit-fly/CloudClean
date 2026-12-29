# Windows 功能与上游参考

本版本沿用 C++17、Qt Widgets 与 Win32。以下链接固定到查阅时的提交，便于维护者核查。项目独立实现了选定的工作流程，未复制上游源码或打包其可执行程序。

## 软件卸载

参考 [BCUninstaller 注册表枚举](https://github.com/BCUninstaller/Bulk-Crap-Uninstaller/blob/30da609384c98ba6e35c6530129541ea4ff3970a/source/UninstallTools/Factory/RegistryFactory.cs)、[卸载任务](https://github.com/BCUninstaller/Bulk-Crap-Uninstaller/blob/30da609384c98ba6e35c6530129541ea4ff3970a/source/UninstallTools/Uninstaller/BulkUninstallTask.cs) 和 [MSI 处理](https://github.com/BCUninstaller/Bulk-Crap-Uninstaller/blob/30da609384c98ba6e35c6530129541ea4ff3970a/source/UninstallTools/Uninstaller/UninstallManager.cs)。上游标注 Apache-2.0。

另参考 [BCU 残留管理](https://github.com/BCUninstaller/Bulk-Crap-Uninstaller/blob/30da609384c98ba6e35c6530129541ea4ff3970a/source/UninstallTools/Junk/JunkManager.cs)、[卸载键查找](https://github.com/BCUninstaller/Bulk-Crap-Uninstaller/blob/30da609384c98ba6e35c6530129541ea4ff3970a/source/UninstallTools/Junk/Finders/Registry/UninstallerKeySearcher.cs) 和 [Inno Setup 静默命令处理](https://github.com/BCUninstaller/Bulk-Crap-Uninstaller/blob/30da609384c98ba6e35c6530129541ea4ff3970a/source/UninstallTools/Factory/InfoAdders/InnoSetupQuietUninstallStringGenerator.cs)。

- `Uninstaller` 读取 Windows 桌面软件卸载记录，过滤系统组件、受保护项目、从属项和标记为更新的记录。估计大小、发布者和命令由软件登记，未校验数字签名。只运行可信软件的卸载程序。
- **静默模式**采用 QuietUninstallString 或凭已解析的 MSI 产品 GUID 生成 [msiexec](https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/msiexec) 命令 `/x {GUID} /norestart /qn`。不根据 EXE 名称猜测参数。含空格的程序路径需要引号。不调用命令解释器。静默模式保留本软件的确认步骤，第三方程序仍可能要求提权。
- **普通与静默卸载后**，`ToolsPages` 只等待启动的进程。退出码为零且勾选检查残留时，`AppResidue` 在原注册表视图中复核卸载键。仍存在、无权读取或仅从可见列表消失的项目均阻止清理。若安装器把工作交给子进程，请等它结束后刷新核对。
- **强制模式**跳过原卸载器，额外列出原卸载键。仅限可枚举且不受 MSI 管理的桌面记录。不会停止服务、终止进程、清理驱动、处理商店应用或绕过权限。优先使用原卸载程序。单独删除卸载键只会移除软件列表记录。
- `AppResidue` 检查标准安装根下独立的产品目录、LocalAppData、Roaming、ProgramData 下的产品目录，以及精确的厂商和产品子键。遇到与其他可见软件安装目录重叠等情况时排除目录。对独立安装路径，另检查启动项、App Paths、SharedDLLs、MuiCache 中的直接引用。名称和路径是判断线索，不能证明每个文件的用途。
- `RemovalDialog` 异步显示候选项，默认全部不选。选中一行可查看文件清单或注册表位置。手动勾选并确认后，先处理注册表，遇到失败时停止后续文件清理。已处理的条目不会自动回滚。文件按预览快照逐个复核，跳过变化项和链接，只回收清单内的空目录。**文件永久删除，清理应用数据前请备份个人文件。**

## 大文件查找和磁盘占用

参考 [WinDirStat 的 FileTopControl](https://github.com/windirstat/windirstat/blob/e7ab3ba7a3e8285abf054610e02113606b4bf5f0/windirstat/Controls/FileTopControl.cpp) 和 [TreeMapLayout](https://github.com/windirstat/windirstat/blob/e7ab3ba7a3e8285abf054610e02113606b4bf5f0/windirstat/Controls/TreeMapLayout.cpp)。上游标注 GPL-3.0。

`LargeFiles` 将待扫描目录分配给最多四个工作线程，按线程维护容量有限的最小堆。扫描结束合并出最大的 500 个匹配文件，按大小降序、同大小按路径排序。跳过重解析点和无法枚举的目录。搜索仅筛选这份列表，定位操作只请求资源管理器选中文件。

同一次遍历按目录汇总所有可见文件，包括小于阈值的文件。`DiskUsageView` 延迟加载子目录。点击彩色矩形可进入对应目录，灰色表示文件或合并项。为控制内存与显示密度，每个目录单独保留至多八个直属大文件用于树图，其余文件合并统计。矩形面积表示逻辑字节占比，硬链接可能重复计入，压缩和稀疏文件的实际磁盘分配量可能更小。取消后仅显示已扫描部分。

## 扫描性能

本机 Windows 64 位 Release 构建，测试命令为 `bin/core_tests.exe --disk-bench <目录>`。旧版和新版使用相同的 1 MiB 阈值和 500 项上限。以下只比较缓存预热后的交替运行。

| 范围 | 已访问文件 / 命中 / 跳过 | 1.1.0 | 1.2.0 |
| --- | --- | --- | --- |
| `C:\Windows`，两轮 | 209608 / 3620 / 43 | 12.899、18.422 秒 | 4.047、4.012 秒 |
| `D:\software\Qt_online\6.12.0\mingw_64`，三轮 | 19701 / 136 / 0 | 277、254、221 毫秒 | 73、170、74 毫秒 |

两版计数一致。结果受操作系统文件缓存、储存设备和后台程序影响，不能直接外推至首次全盘扫描。

## 注册表复核和还原

- `RegistryScanner` 检查卸载记录、Run 和 RunOnce、SharedDLLs、App Paths 和 MuiCache。补齐当前用户下显式 WOW6432Node 的相关位置，以及 .ApplicationCompany 缓存记录。仅明确失效的 MuiCache 值默认勾选。跳过 Package Cache 卸载命令、MSI、受保护项目和无法确定的路径。只有固定盘路径明确返回文件或路径不存在时才作为缺失候选。
- `RegistryCleaner` 用单值或完整子树快照生成 UTF-16LE 的 .reg 文件。无法完整读取、内容变化、写入失败或回读不一致时跳过。还原时在「注册表清理 → 还原备份」选择本应用备份目录下的可信文件，按 Windows 提示确认导入。导入合并同名键并覆盖同名值，不恢复文件、注册表权限或整机状态。
- 本机当前用户上下文只读复核共检查 1495 条记录，列出 29 个 MuiCache 候选值。无卸载项、启动项、SharedDLLs 或 App Paths 入选。未删除本机现有记录。该结果只反映本次扫描，不代表其他系统的无效项数量。
- 写入和还原测试仅操作独立的 HKCU 临时键。实际调用 [reg import](https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/reg-import) 导入五份备份，逐字节比对子键、默认值、Unicode、DWORD、QWORD、二进制、多字符串和可展开字符串，核对还原单值时不会覆盖其他值的新内容。另验证预览后变化的值不会被删除或导出旧快照。

## 临时文件和保护范围

参考 [BleachBit 的系统清理器](https://github.com/bleachbit/bleachbit/blob/61c139c570f1716c53f775f931fbc77076824b0c/bleachbit/Cleaner.py) 及 [Windows 文件夹处理](https://github.com/bleachbit/bleachbit/blob/61c139c570f1716c53f775f931fbc77076824b0c/bleachbit/Windows.py)。上游标注 GPL-3.0。

- CleanRules 定义范围、文件名、递归、最短修改间隔和默认勾选状态。系统临时目录、用户临时目录和应用缓存使用独立规则。24 小时是本项目采取的保护间隔。自定义 TEMP/TMP 被限制在用户目录或 LocalAppData 的 Temp/Tmp 子目录，不接受任意环境变量指定的递归删除根。
- FileScanner 去重并记录快照。CleanEngine 按规则 ID 重新解析目录和文件名，不把界面传入的目录作为删除授权。FileSafety 检查祖先路径，按同一 Windows 文件句柄复核最终路径、文件标识、时间和大小，再申请删除。拒绝重解析点、只读、多硬链接和锁定文件。仅尝试回收本次成功删除文件的空父目录，保留规则根及 Temp/Low。
- 原规则会逐文件删除回收站内部记录、上一版系统和正在准备的更新。新版本改用 Windows 存储设置入口，保留 Prefetch，不清理仍在写入的 CBS.log、dism.log。错误报告限于 ReportArchive 和 ReportQueue，诊断数据默认不选。
- 释放量按删除成功文件的逻辑大小累计，压缩、稀疏文件和并发写入可能使实际剩余空间变化不同。

## 验证

构建与测试命令见 [README](../README.md)。[核心测试](test_report_core.md) 使用临时卸载键和测试程序自身模拟静默卸载，验证强制移除记录、备份、保留未选目录与后来新增的文件。[界面测试](test_report_gui.md) 覆盖树图下钻和中英文切换。现有软件和系统盘只读核对，没有执行真实第三方软件卸载。第三方卸载器的交互、子进程、提权和重启行为需在可还原的环境中另行验收。
