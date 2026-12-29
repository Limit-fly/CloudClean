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

构建与测试命令见 [README](../README.md)。本地测试使用临时文件、独立 HKCU 键和测试程序自身。界面测试覆盖磁盘树图、图标及中英文切换。

## 1.3.0 真实卸载验证

新规则参考了 BCU 的 [快捷方式查找](https://github.com/BCUninstaller/Bulk-Crap-Uninstaller/blob/30da609384c98ba6e35c6530129541ea4ff3970a/source/UninstallTools/Junk/Finders/Misc/ShortcutJunk.cs) 和 [兼容性标记查找](https://github.com/BCUninstaller/Bulk-Crap-Uninstaller/blob/30da609384c98ba6e35c6530129541ea4ff3970a/source/UninstallTools/Junk/Finders/Registry/AppCompatFlagScanner.cs)。桌面只检查第一层，开始菜单递归检查。仅列出目标可执行文件位于已确认产品目录下的快捷方式，删除前再读链接目标。兼容性记录按完整目标路径匹配并逐值备份。隐藏组件也参与目录占用判断。

在 [Windows Server 2022 临时虚拟机](https://github.com/Limit-fly/CloudClean/actions/runs/52467341752) 上运行生产核心代码，先排除已有安装，再核对 [安装包来源及 SHA-256](../tests/integration/run.ps1)。下表是本次运行结果，文件数量随软件首次启动行为可能变化。

| 测试程序 | 方式 | 核查结果 |
| --- | --- | --- |
| Flow Launcher 1.19.5 | 普通卸载 | 原生 Update.exe 退出码为 0，清理 LocalAppData 下两个遗留文件，更新器已消失 |
| ScreenToGif 2.41.1 | MSI 静默卸载 | 退出码为 0，主程序和注册记录已消失，未检测到额外残留 |
| ShareX 17.1.0 | Inno Setup 静默卸载 | 检测到运行中保护，退出软件后卸载器返回 0，主程序和注册记录已消失 |
| Greenshot 1.3.290 | 强制卸载 | 检测到运行中保护，退出软件后移除 99 个文件，含两条快捷方式。备份并移除 HKCU 卸载键及 HKLM 启动值 |

[前一轮测试](https://github.com/Limit-fly/CloudClean/actions/runs/52466451468) 暴露了自更新器残留和软件启动后占用文件的问题。修复后，Squirrel 的 LocalAppData 目录需同时匹配 Update.exe、卸载参数和独立产品目录。静默或强制卸载遇到已识别的运行中程序时提示先退出。测试脚本只在临时虚拟机中关闭本次新安装且路径已核对的应用，产品代码不会结束其他进程。此测试覆盖真实安装器和卸载核心，不模拟点击第三方安装向导。

## 在线更新

[GitHub Releases](https://github.com/Limit-fly/CloudClean/releases) 使用标签 vX.Y.Z 和附件 CloudClean-X.Y.Z-win64.zip。ReleaseClient 只接受正式版、项目固定地址、指定附件名和 GitHub 提供的 SHA-256。单个附件上限为 256 MiB。校验只保证附件与仓库发布信息一致，不提供独立的代码签名。

### 检查与确认

从 v1.6.0 开始，首次安装及从旧版升级均默认关闭启动检查。设置页将主动选择写入 settings.ini 的 updates/optIn，忽略旧版 updates/startup。勾选后下次启动约 1.8 秒检查一次，取消勾选后不再自动检查。设置页和关于页可以手动检查，不会改变开关。

只有在确认「更新并重启」后，UpdatePanel 才会创建带有下载百分比和取消按钮的进度窗口。校验与解压阶段有独立提示，禁止中途取消。沙盒不自动联网，也不能安装更新。UpdatePanel 等待任务空闲后提示，下载前需要用户确认。UpdateJob 负责协调下载、暂存和退出，安装目录必须可写。更新会访问 GitHub，不上传扫描结果。旧版 v1.3.0 只有下载功能，首次升级请手动解压完整包到新目录。

### 交接与恢复

1. Qt 侧校验文件长度和摘要，将更新助手复制到安装目录的独立暂存区。助手核对原进程路径、压缩包摘要、允许的文件名、解压大小和主程序文件版本，拦截越界路径、重复项及重解析点。
2. 助手准备就绪后，界面再检查一次是否有正在运行的任务。只有收到确认标记且旧进程已退出，助手才开始替换文件。原文件逐个备份，主程序最后替换。用户文件和本地配置不随更新包覆盖。
3. 新版主窗口可见并进入事件循环后发送确认信号。助手最多等待约 45 秒，收到信号后再观察 1.5 秒。替换出错、启动失败、超时或在观察期退出，都会触发逆序还原并尝试重新启动旧程序。重启后跳过一次自动检查。
4. Windows 拒绝还原时助手会提示备份位置。请保留 .cc-update- 开头的暂存目录，尤其是 backup 子目录。此机制不能保证在突然断电、磁盘损坏、助手被强行结束或观察期之后的异常情况下自动恢复。

### 验证

完成打包后运行 `./tests/upgrade/run.ps1`。它在项目 build 下创建独立目录，用测试旧版本和实际发布包验证摘要错误、路径越界、文件锁定、启动崩溃和正常重启，检查还原后的文件和无关数据。

[公开更新验证](https://github.com/Limit-fly/CloudClean/actions/workflows/verify-update.yml) 在发布时于 GitHub 托管的 Windows 环境运行。独立的 1.3.99 测试窗口复用生产版 UpdatePanel、ReleaseClient、UpdateJob 及更新助手，验证默认关闭及主动开启后的检查，点击实际提示框，检查进度说明，下载正式版并验证新进程、版本号、响应状态和临时目录清理。此测试窗口仅供 CI 使用，不随软件分发。

## 单文件安装版

安装包由 scripts/build-installer.ps1 从已打包的 ZIP 构建。Inno Setup 使用稳定的 AppId，默认安装到当前账户的 LocalAppData/Programs/CloudClean。所有运行库和插件均内置，下载安装程序后可以离线安装。签名证书未配置，Windows 可能提示发布者未知。

在没有安装 CloudClean 的测试账户中，tests/installer/run.ps1 会验证安装项、含中文和空格的安装路径、覆盖安装、主程序哈希、无开发环境的启动以及卸载。传入 -PreviousSetup 可从旧版安装包开始。脚本使用隔离目录，若检测到已有安装项则拒绝运行。卸载仅按清单移除安装文件，保留用户设置和注册表备份。

## 自定义背景与缩放

SceneControls 负责滑块和导入入口。SceneStyle 校验源图并在应用设置时写入本地副本。配置文件只引用应用生成的文件名，加载失败时使用内置背景。选择其他主题可以更换粒子效果，切换“使用内置背景”后再应用可移除副本。

SceneRaster 按当前窗口的逻辑尺寸和设备像素比计算缓存像素量，先居中裁切，再进行缩放。WindowScene 合并连续的调整事件，在工作线程中串行生成高清背景，丢弃过时结果。动态图层有独立分辨率上限和计时器，调速不提高帧率。

在 Qt 离屏测试中，1920×1080 逻辑像素的窗口分别在 100%、125%、150%、200% 缩放下生成了 1920×1080、2400×1350、2880×1620、3840×2160 的背景。GUI 测试还覆盖原生 4K 图片保存和重载、撤销、源文件移动、透明度预览、内置图回退和中英文切换。
