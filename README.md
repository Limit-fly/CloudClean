# 云净清理 CloudClean（v1.12.2 · Windows）

Windows 系统盘清理、软件卸载、大文件查找、无效注册表清理和硬件检测工具，使用 **C++17 + Qt 6.12.0（MinGW 64 位）** 开发。

- 清理前先看清：按 **分类 → 文件夹 → 文件** 三级展示将被清理的内容，并给出总大小 / 已选大小，逐项勾选后才执行清理。
- 无效注册表清理：检测五类"指向的文件已不存在"的冗余记录，删除前自动导出 `.reg` 备份与索引。
- 硬件信息：概览页展示整机摘要与实时 CPU / 内存占用，10 个子标签详情字段参考《Windows 超级管理器 9.46》。
- 核心逻辑、后台线程与界面彻底分层，附核心自动化测试与 GUI 鼠标事件冒烟测试。

项目源代码按 [GNU GPL 3.0](LICENSE)（SPDX: GPL-3.0-only）发布。请从 [GitHub Releases](https://github.com/Limit-fly/CloudClean/releases) 获取发布包。仓库不包含本机扫描结果、私有测试数据和生成的二进制文件。

[Code signing policy · 签名策略与配置](docs/code-signing.md) · [GitHub 签名与发布流程](https://github.com/Limit-fly/CloudClean/actions/workflows/signed-release.yml)。v1.12.2 及此前版本未签名，正式签名需获得 SignPath Foundation 批准。默认运行仅在隔离环境中演练。

## v1.12.2 应用缓存保护与提示框

- 修复系统空间管理等处的黑底悬浮提示，统一浅色、深色和动态主题的文字与背景。缓存目录较多时精简提示，文件行可查看完整路径。
- 扩展微信 4、QQ、QQ 浏览器、360 系列及 Chrome、Edge 等软件的网页、代码和图形缓存识别。补充 Teams、Slack、Cursor、Obsidian 和 Notion 等应用的界面缓存。
- 聊天软件缓存默认不勾选。请先退出相关软件，再按需选择。仅检查已知的缓存目录与文件格式，跳过最近 24 小时写入的文件，保留聊天记录、收发文件、登录数据和浏览器离线站点数据。
- 中英文界面同步更新。v1.12.1 用户可在「设置 → 检查更新」中确认升级。

**English**

Tooltips now stay readable across light, dark and animated themes. This update expands cache detection for WeChat 4, QQ, QQ Browser, 360 browsers, Chrome, Edge and other desktop apps.

Chat app caches are unchecked by default. Quit the app before selecting them. CloudClean checks known cache folders and file formats, skips files written in the past 24 hours and leaves message history, transfers, sign-in data and offline site storage alone. To upgrade from v1.12.1, open **Settings → Check for updates**.

## v1.12.1 系统空间管理

在「垃圾清理 → 系统空间管理 → 分析与管理」中按需分析。当前占用、预计可释放空间、操作按钮和复测结果都在云净内。系统维护需要管理员权限，普通权限下点击「管理员分析」打开云净的独立管理视图。UAC 授权只启动视图，不授权删除。后果提示和执行合并为一次确认。

| 项目 | 读数和操作范围 |
| --- | --- |
| Windows 更新、传递优化、Windows.old | 只列出 Windows 内置处理器报告的候选占用。逐项执行，旧系统文件移除后不能回退 |
| WinSxS | DISM 实际组件大小。可回收包为零时预计释放为零。其他情况下仅显示非共享部分的估算上限，可能与更新重叠。复测包数和占用均未下降时撤销估算并提示，不使用 ResetBase |
| 休眠 | 按系统盘休眠文件计量。启用会占用空间，关闭会影响混合睡眠和快速启动 |
| 还原点 | 系统卷共享快照占用只作上限，删除单个点可能不释放空间。只移除最早的一个，保留最新的还原点并复核剩余序号。不会批量删除卷影副本 |
| 回收站 | 限当前用户的系统盘。清空前复核数量和大小，清空后重新查询 |
| 运行记录及资源管理器搜索记录 | 按注册表值数据统计。备份后清理，预计释放量按零计算 |

「—」表示缺少可信读数。不要把各行数字相加。操作后显示复测变化，磁盘可用空间还受系统其他活动影响。

**v1.12.1** · Open **Disk cleanup → Analyze storage**. The view reports usage and estimated savings per item. Only eligible Windows cleanup files are counted. Component cleanup may overlap with update cleanup. Shared snapshot usage cannot predict savings per restore point. CloudClean keeps the newest point and limits Recycle Bin cleanup to the current user's system drive. Each action requires one in-app confirmation. UAC opens CloudClean's administrator view without performing cleanup.

## v1.12.0 八类清理与系统空间管理

清理页覆盖系统临时文件、用户临时文件、浏览器缓存、隐私痕迹、软件缓存、系统深度清理、开发环境缓存和系统空间管理。扫描结果只显示有匹配文件的分类，系统空间管理始终使用独立卡片。

- 默认只勾选推荐项。谨慎、深度项目需要手选。敏感操作列出具体影响，取消「每次清理敏感项前提示后果」后仍有最终确认，可在「清理范围」恢复提醒。
- 系统卡片可打开 Windows 磁盘清理、存储设置、系统保护和回收站。组件清理由 DISM 执行，休眠通过 powercfg 管理。关闭休眠会影响快速启动和混合睡眠，删除旧系统将无法回退。请先备份。
- 运行和资源管理器搜索记录分别确认，删除前在本机生成注册表备份。备份可能含敏感文本，请妥善保管。浏览器历史、下载记录和 Cookie 请在对应浏览器内按 Ctrl+Shift+Delete 自行选择。

Only recommended items are selected by default. Review and deep cleanup require manual selection. The optional impact warning can be restored in **Cleanup scope**. Final confirmation stays enabled. System storage actions are separate from file cleanup. Windows handles component maintenance, hibernation and system storage. Run and Explorer search histories have separate controls and local registry backups that may contain private text. Manage cookies, browsing history and download history in your browser.

## v1.11.2 复选框、滚动条与弹窗

清理、注册表、卸载和设置页共用一套复选框，半选状态显示横线。横纵滚动条、文字编辑和大文件数值框的右键菜单跟随应用语言。长明细可以单独滚动和复制，弹窗底部按钮始终可见。

Checkboxes, scrollbars and menus now follow the active theme. Context menus switch between Chinese and English. Long reports scroll independently so the dialog buttons stay within reach.

| 浅色菜单 | 深色菜单 | 深色确认弹窗 |
| --- | --- | --- |
| ![浅色菜单](docs/themes/edit-light.png) | ![深色菜单](docs/themes/edit-dark.png) | ![确认弹窗](docs/themes/confirm-dark.png) |

## v1.11.1 输入框和下拉菜单

大文件查找支持直接输入最小文件大小，也可以用并排的减号和加号调整。软件卸载的卸载方式与外观设置的背景清晰度采用相同的圆角下拉框。按钮和箭头跟随主题强调色，支持键盘选择和中英文切换。

The file size filter now has separate minus and plus buttons. Uninstall mode and background resolution share the same keyboard-accessible dropdown design across light and dark themes.

![浅色中文与深色英文控件预览](docs/themes/controls.png)

## v1.11.0 新增 11 套内置动态主题

打开 **外观设置 → 动态主题**，向下滚动即可预览全部 19 套动态主题。新增插画随单文件安装版、免安装便携版及在线更新一起提供，无需单独下载。升级保留原有主题和导入图片。若要恢复主题自带的画面，请点击「使用内置背景」。

| 系列 | 新增主题 |
| --- | --- |
| 凡人修仙传 | 云海流岚、月下金叶、霜华回澜 |
| 海贼王 | 逐浪晴空、乘风启航 |
| 火影忍者 | 晴空金羽、木叶晴风、焰光集结 |
| 灵笼 | 暮色微尘、晨光浮影 |
| 犬夜叉 | 绯衣星河 |

In **Appearance → Dynamic themes**, scroll through 19 built-in scenes. The 11 new animated illustrations are included in the Windows installer, portable ZIP and in-app update. Select **Use built-in image** to switch from a custom background to the scene artwork.

## v1.10.1 统一闪电图标

<img src="assets/cloudclean.png" width="96" alt="云净清理闪电电脑图标">

主程序、更新助手、安装程序和软件标题栏统一使用蓝色屏幕、黄色闪电和左下角红色 C 标识。图标覆盖 16 到 256 像素，修复增量构建时 Windows 图标资源未同步更新的问题。

## v1.10.0 主题切换、后台任务与更新重试

- **切换页面和主题**。主线程处理输入、页面显示和 Qt 控件更新。主题线程池负责缩略图、图片导入、全分辨率渲染、样式计算及保存。切换预设时合并连续请求，过期结果不会替换新选择。应用时先刷新可见区域，其他页面下次显示时再同步。
- **后台任务**。页面线程池处理磁盘容量、硬件采样和详情模型。清理记录按队列顺序读写，通过临时文件原子提交，列表仅绘制可见行。扫描、卸载注册信息复核及卸载进程启动在后台执行，逐项确认仍保留。
- **更新重试**。更新检查和 ZIP 下载遇到连接中断、超时、短期限流或临时服务错误时最多请求三次，默认分别等待 1 秒和 3 秒。遇到更长的 Retry-After 会延长等待，超过 15 秒则停止。用户取消、TLS 错误、摘要不符和写入失败不会自动重试。

## v1.9.0 软件卸载、右键菜单和主题预览

- **安装信息**。列表新增可排序的安装时间和安装路径。优先读取软件登记信息，再补充 Windows Installer 元数据。安装程序可能在更新或修复时改写日期。无法确定时显示「—」，不使用文件修改时间代替。
- **右键操作**。右键单击软件可打开本地安装目录、复制路径或复制软件名称，不会改变勾选。缺失或不可用的目录不能打开。将鼠标停在路径上可查看完整内容及推断提示。推断结果只用于显示和打开文件夹，不参与卸载与残留清理。
- **统一菜单**。硬件信息、提示窗口、搜索框和残留明细的文字菜单随深浅色及中英文设置变化。
- **主题响应**。切换预设时立即更新设置窗口和主窗口背景预览。应用后全局换肤，取消则恢复。高清背景解码、图片保存和配置写入移至后台，硬件详情按首次访问加载。

![中文深色菜单](docs/themes/menu-dark.png)　![英文浅色菜单](docs/themes/menu-light.png)

### 列表和扫描

- **手动扫描**。打开软件、切换语言或清理结束后，垃圾清理页都等待你点击「开始扫描」。扫描完成后可点击右上角的「重新扫描」。
- **软件图标**。优先读取 Windows 登记的本地图标。缺失或无效时，依次尝试 Windows Installer 产品图标、开始菜单快捷方式指定的图标与目标、安装目录或 bin 子目录内的主程序，以及可识别的卸载程序。只读取本地资源，不启动目标。没有可用图标时，显示按软件名称生成的彩色首字标记。只有可见行会请求图标，后台分批加载，缓存最多 256 项。
- **批量选择**。全选、反选、取消全选只影响当前筛选结果里能用当前方式卸载的项目。隐藏的勾选保留，清除搜索条件后会重新显示。切换卸载方式会清空勾选。
- **列表加载**。一次打开每个注册表子键，批量插入列表，切换卸载方式时复用已有行。执行前仍会重新核对安装记录。

点击软件所在行的任意一列即可勾选，再次点击取消。也可以用空格键切换当前行。已勾选的项目整行高亮，空框使用白底，便于在深色和动态主题下识别。筛选后，只有当前可见且可用的勾选项会进入卸载队列，卸载前仍会逐一确认。

![卸载列表深色模式示例，使用沙盒测试数据](docs/themes/uninstall-dark.png)

[查看浅色模式示例](docs/themes/uninstall-light.png) · [下载安装版及便携版](https://github.com/Limit-fly/CloudClean/releases/tag/v1.12.2)

## 动态主题与高清背景

![动态主题自定义设置](docs/themes/dynamic.png)

打开 **外观设置 → 动态主题**，拖动滑块即可预览。点击“应用主题”保存，取消或关闭会还原之前的画面。

| 选项 | 设置与效果 |
| --- | --- |
| 背景透明度 | 0% 至 100%。数值越高，插画越淡，动效保持独立。 |
| 卡片透明度 | 0% 至 35%。提高透明度可以看到更多背景，文字、菜单、更新对话框保持清晰。 |
| 动画速度 | 0.25× 至 2.00×。改变时间进度，不增加每秒刷新次数。 |
| 背景清晰度 | 自动按窗口物理像素渲染，最高约 4K。可降低到 1440p 或 1080p 的像素预算。 |
| 导入图片 | PNG、JPEG、BMP，每张最多 32 MB、3200 万像素，单边最多 16384 像素。更换动态主题可以保留图片并切换特效。 |

软件按窗口比例和显示器缩放比例裁切，切换屏幕或调整窗口后异步重建底图。原有八套插画分辨率为 1983×793，新增插画按各自构图保留关键区域。放大时使用双三次插值。希望在 4K 屏上显示原生细节时，可导入 3840×2160 的图片。

导入的图片只在本机处理。应用后，软件会在设置目录保存一份最长边不超过 5120 像素、总像素约 830 万以内的副本。深色和浅色各自保存设置及图片。点击“使用内置背景”并应用会移除相应副本，原文件保留。

### 内置插画动态主题

新增 11 张插画按固定编号列在 `assets/cloudclean.qrc`，与预设和运动区域一一对应。开发者的 `backImage` 目录和用户自行导入的图片不会被构建脚本自动收集。插画来源及使用说明见 [分发说明](THIRD_PARTY.md)。

「乘风启航」保留人物头部、手臂和衣物原貌，仅蓝色发梢、云层和光点运动。「逐浪晴空」仅显示闪烁星光。「木叶晴风」的火红落叶在飞行中逐渐燃烧。更换为自定义图片时停用原构图专用的局部变形。

新增插画在 1× 速度下以 24 秒为一个周期。发梢、衣料、云层和水面的运动范围按画面分别标注。程序使用显示器的物理分辨率计算取景范围，放大时进行轻度锐化和双三次插值。插值无法还原原图缺失的细节。

![全窗口动态主题 · 月下疾影](docs/themes/panorama.jpg)

[查看主题选择器](docs/themes/dynamic.png) · [查看更新设置](docs/themes/settings.png)

- **传统主题**保留云净伙伴（A）、云朵红（B）、薄荷工作台（C）、星夜紫（D）。首次使用时浅色选 A，深色选 D。两种模式独立保存选择和自定义配色，升级保留已有偏好。
- **动态主题**包含原有八套场景和新增的 11 套插画。标题栏、侧栏和八个页面共享同一幅全景。主窗口缓存底图，动效约每秒刷新 12 次，只重绘变化区域。最小化、隐藏或切出窗口时暂停，关闭动效仍保留静态背景。可在左侧「外观设置」预览并选择，在同一窗口关闭动效。内置场景随程序本地分发，不联网加载图片或播放声音。
- **云净伙伴**带有小爪印、漂浮云朵和纸飞机，点击清理汇总卡中的电脑小伙伴试试。程序图标保留「我的电脑」的显示器与主机轮廓，用屏幕表情、金属边框和青蓝高光表现动漫风格，左下角保留红色 C 徽章。

| 系列 | 场景一 | 场景二 |
| --- | --- | --- |
| 海上冒险 | 晴海扬帆 · 海鸟和波光 | 落日灯塔 · 暮色海港 |
| 忍者物语 | 樱风忍里 · 樱花飘落 | 月下疾影 · 红叶飞旋 |
| 废土科幻 | 悬城信标 · 扫描光束 | 赤沙车队 · 沙尘流动 |
| 山海修仙 | 青岚洞府 · 飞鸟流萤 | 月照莲池 · 萤光涟漪 |

## 安装与更新

- [单文件安装版 EXE](https://github.com/Limit-fly/CloudClean/releases/download/v1.12.2/CloudClean-1.12.2-win64-setup.exe) 支持简体中文和英文，可离线安装到当前用户目录，默认创建开始菜单入口，可选桌面快捷方式。可在 Windows 已安装应用中卸载，用户配置和备份保留。
- [便携版 ZIP](https://github.com/Limit-fly/CloudClean/releases/download/v1.12.2/CloudClean-1.12.2-win64.zip) 完整解压后直接运行。在线更新仍使用 ZIP，安装版和便携版的应用程序文件相同。

- **启动检查默认关闭**，从 v1.5.0 或更早版本首次升级后需要重新勾选。左侧 **设置 → 软件更新** 可开启「自动更新（启动时检查）」或直接点击「检查更新」。关于页也保留手动入口。发现新版本时可以选择稍后再说，只有确认“更新并重启”后才开始下载。
- 校验并解压到安装目录下的临时文件夹，退出旧进程后逐项备份、替换并重启。遇到文件占用或新版启动失败时尝试恢复旧版。详见[更新流程和回滚限制](docs/windows-integration.md#在线更新)。
- **如果旧版弹出黑色更新框**，请关闭弹窗并退出旧程序，完整解压 v1.12.2 到可写的新目录，打开新目录中的 CloudClean.exe。v1.3.0 或更早版本也请手动升级。请保留 CloudClean.Update.exe 及所有依赖。建议使用独立目录，避免放在需要提权的位置。
- 在左侧 **外观设置** 预览主题，切换深浅模式，调整强调色、顶栏颜色及圆角。点击“应用主题”保存，取消会恢复原设置。为保证文字可读性，程序会调整过亮的按钮或顶栏颜色。

| 云净伙伴 · 浅色 | 云朵红 · 浅色 |
| --- | --- |
| ![云净伙伴](docs/themes/theme-0.png) | ![云朵红](docs/themes/theme-1.png) |
| **薄荷工作台 · 浅色** | **星夜紫 · 深色** |
| ![薄荷工作台](docs/themes/theme-2.png) | ![星夜紫](docs/themes/theme-3.png) |

[外观设置预览](docs/themes/appearance.png) · 截图使用测试数据，每套主题都支持深浅两种模式。

### 本地预览工具

程序图标源文件为 `assets/cloudclean.png`，可用 `scripts/build-icon.ps1` 生成包含十档尺寸的 ICO。动画由 Qt 绘制。Theme 管理主题参数，AppearanceDialog 负责设置，Artwork 和 ArtworkLayers 定义插画及运动区域。ArtworkMotion 在后台生成帧，由 ThemeCanvas 和 WindowScene 负责预览和全窗口显示。

在已编译的 Windows 开发环境中执行以下命令即可导出离线动态预览页。生成工具需要 Node.js，运行云净清理不需要 Node.js。

```powershell
$env:CLOUDCLEAN_CAPTURE_TESTS = '1'
.\bin\gui_tests.exe --report docs/test_report_gui.md
node scripts/make-gallery.cjs
```

打开 `dist/CloudClean-Motion.html` 浏览原有八套动效，展开查看实际窗口。预览页使用 12 帧每秒的 Qt 透明特效序列，主窗口约每秒刷新 12 次。

## 主要功能

- **卸载残留**。按目标路径检查桌面和开始菜单的快捷方式、程序兼容性标记。快捷方式单独勾选，仅删除链接本身。识别带版本和架构标记的产品，同时保护隐藏组件共用的目录。预览后重新检查安装记录及路径归属。
- **应用图标**。程序文件、任务栏、窗口与关于页使用同一套带 C 徽章的电脑图标。

- **大文件查找 → 磁盘占用与树状图**。默认扫描系统盘，也可以选择本地目录。点击彩色矩形或目录树可下钻，大小与占比按全部已扫描文件的逻辑大小计算，包含小于筛选阈值的文件。硬链接可能重复计入。扫描支持中途停止，停止后保留部分结果。
- **大文件列表**。默认阈值为 100 MB（按 1024² 字节换算）。后台最多使用四个工作线程，单次遍历同时统计目录和最大的 500 个匹配文件。搜索只筛选这份列表。双击文件可在资源管理器定位。
- **软件卸载**。枚举 HKLM 和 HKCU 的 32/64 位桌面程序，支持按名称、版本和发布者搜索、按估计大小排序。普通和静默模式会逐个显示实际命令，确认后启动并等待进程退出。静默模式限已登记静默命令的程序以及能识别产品代码的 MSI。退出码为零且原安装记录确实消失后，可检查残留。
- **强制卸载和残留清理**。非 MSI 桌面程序可跳过原卸载器，检查独立程序目录、同名应用数据、产品专属注册表键和指向安装目录的引用。强制模式还可移除卸载记录。候选项默认不选。逐项核对后再确认，**文件永久删除，注册表备份无法恢复个人文件**。此模式不会终止进程、强拆服务或处理驱动。
- **注册表清理 → 还原备份**。新增 32 位视图相关位置和 MuiCache 公司名记录检查。仅失效 MuiCache 值默认选中。备份按单个值或完整子键分开，选择可信的 .reg 文件，再按 Windows 提示确认导入。
- **语言切换**位于左侧「关于软件」下方。没有后台任务时可直接切换简体中文与英语，保留当前页面并重新加载界面，未执行的勾选和筛选会重置。偏好写入应用数据目录的 `settings.ini`。历史摘要、操作系统和第三方软件提供的文本保留原文。英文翻译源在 `i18n/cloudclean_en.ts`，qmake 构建时调用 lrelease 嵌入程序。
- **清理**新增服务账户、应用包、DirectX 和缩略图规则。诊断日志和崩溃转储需手动勾选。搜索时只清理匹配且勾选的文件。旧系统、回收站和更新缓存由独立的系统空间管理卡片交给 Windows 处理。

参考和验证范围见 [Windows 功能说明](docs/windows-integration.md)。

## 一、获取程序

<img src="assets/cloudclean.png" alt="CloudClean" width="108">

[下载 Windows x64 正式版](https://github.com/Limit-fly/CloudClean/releases/latest) · [查看 Windows 卸载测试](https://github.com/Limit-fly/CloudClean/actions/workflows/removal.yml)

## 二、快速开始

### 1. 使用便携版

可直接运行 `dist/CloudClean/` 内的程序，或完整解压 `dist/CloudClean-1.12.2-win64.zip` 后运行。请保留同目录下的 Qt 运行库与平台插件。

```text
双击  scripts\run.bat        （等价于运行 dist\CloudClean\CloudClean.exe）
```

也可以直接双击 `dist\CloudClean\CloudClean.exe`。

### 2. 先安全体验（沙盒模式）

不想直接动真实 C 盘时，可以生成一个与 C 盘同构的演示沙盒（只在 `E:/.../demo_sandbox` 下创建文件）：

```bash
python scripts/make_demo_sandbox.py                 # 生成 demo_sandbox（约 3.7 GB 演示垃圾，耗时约 1~2 分钟）
scripts\run.bat --sandbox-root "demo_sandbox" --auto-expand
```

> 把 `--sandbox-root` 换成你的实际项目路径；创建好 `demo_sandbox` 后，可直接双击 `scripts\run_demo.bat` 体验（脚本会自动拼出正确路径）。沙盒中的文件清理仅作用于该目录，大文件查找固定在沙盒根目录，注册表清理与软件卸载禁用。硬件检测仍然只读访问本机。

### 3. 从源码构建

更新助手使用 Windows .NET Framework 4.8 的 C# 编译器构建。主程序使用 Qt 6.12.0（`D:/software/Qt_online/6.12.0/mingw_64`）与配套 MinGW 13.1（`D:/software/Qt_online/Tools/mingw1310_64`）。

```powershell
$env:Path = "D:\software\Qt_online\6.12.0\mingw_64\bin;D:\software\Qt_online\Tools\mingw1310_64\bin;" + $env:Path
qmake CloudClean.pro
mingw32-make -j4 release
.\scripts\build-updater.ps1
.\bin\core_tests.exe --report docs/test_report_core.md
.\bin\gui_tests.exe --report docs/test_report_gui.md
```

使用 Qt 6.12.0 + MinGW 13.1 时，可运行 `scripts/package.ps1` 自动制作包含许可说明的发布压缩包。其他环境可使用 Qt 的 <code>windeployqt --release</code> 处理生成的可执行程序及运行库，或在 Git Bash 中运行 <code>bash scripts/deploy.sh</code>。需安装 Qt Concurrent、SVG、Test 和 Linguist 工具。

单文件安装版使用 [Inno Setup](https://jrsoftware.org/) 7.1.1 构建。先执行 scripts/package.ps1，再运行 scripts/build-installer.ps1。若 ISCC.exe 不在 PATH 或 build/inno7 目录中，可用 -Compiler 指定路径。独立测试账户可执行 tests/installer/run.ps1 验证安装、覆盖、启动及卸载，使用 -PreviousSetup 指定旧版安装包以测试跨版本升级。

构建产物：

| 文件 | 说明 |
| --- | --- |
| `bin/CloudClean.exe` | 桌面程序（运行时需要 Qt 运行库在 PATH 中，或使用 `scripts/deploy.sh` 打包） |
| `bin/core_tests.exe` | 核心逻辑自动化测试（控制台） |
| `bin/gui_tests.exe` | GUI 冒烟测试（QtTest 鼠标事件驱动真实主窗口，需桌面会话） |
| `dist/CloudClean/CloudClean.exe` | 独立可分发版本 |

### 4. 命令行参数（测试 / 验收辅助）

| 参数 | 作用 |
| --- | --- |
| `--sandbox-root <dir>` | 把所有清理规则与历史/备份数据映射到沙盒目录，不触碰真实系统 |
| `--open-page <n>` | 启动后直接打开页面：`0` 垃圾清理 / `1` 注册表 / `2` 硬件 / `3` 清理记录 / `4` 关于 / `5` 大文件 / `6` 软件卸载 / `7` 设置 |
| `--hw-tab <n>` | 硬件页启动后选中子标签：`0` 概览 … `9` Systeminfo |
| `--auto-expand` | 扫描完成后自动展开所有文件夹（便于截图 / 验收） |

测试程序辅助参数：`core_tests.exe --scan-real`（真实 C 盘只读扫描耗时统计）、`core_tests.exe --reg-real [输出路径]`（真实注册表只读扫描明细）。

---

## 三、功能说明

### 1. 垃圾清理（`src/ui/CleanPage.*` + `src/core/Clean*` + `src/core/FileScanner.*`）

- **三级树形展示**：`分类 → 清理目标（文件夹）→ 文件`。
  - 分类与文件夹默认展开 / 收起状态：分类展开、文件夹收起；点击文件夹左侧箭头展开，看到其中将被清理的文件（文件名、大小、所在子目录）。
  - 文件夹行同时显示实际清理目录（如 `C:/WINDOWS/Temp`；多目录目标显示"等 N 个目录"）。
- **总大小与实时汇总**：顶部汇总卡片显示"已选可清理大小"、已选文件数、共扫描到的大小 / 文件夹数 / 扫描时间；勾选任意节点后文件夹、分类、总大小实时联动（全选 / 半选 / 未选三态）。
- **全选 / 全不选 / 展开全部（收起全部）** 快捷操作；顶部搜索框可按文件名 / 路径 / 文件夹名 / 分类名实时过滤。
- **一键清理**：仅删除"扫描结果中且被勾选"的文件；确认弹窗列明文件数与预计释放大小；清理页显示进度条与当前文件；完成后弹出结果摘要（已清理数量、释放大小、跳过项与原因），并清空旧结果，等待下次手动扫描。
- **性能与安全**：
  - 文件夹展开时才创建文件行（懒加载）；单文件夹最多单独列出最大的 300 个文件，其余较小文件合并为"其余 N 个较小文件（合计 X）"一行，该行可勾选且清理同样精确覆盖这些文件；
  - 不跟随符号链接 / 目录联接；拒绝删除非普通文件；跳过只读文件和多硬链接文件，删除前检查文件标识、创建时间、修改时间、大小及最终路径；
  - 被占用 / 权限不足的文件跳过并在结果中如实报告；清理后只回收本次涉及目录下的空子目录，不删除清理目标根目录。

**清理规则表**（src/core/CleanRules.cpp、src/core/ExtraCleanRules.cpp、src/core/StorageActions.cpp）

除浏览器缓存外，保留最近 24 小时内修改的文件。普通临时目录只匹配 .tmp、.temp、.log 和 .cache。跳过零字节、只读、系统属性、多硬链接文件和重解析点。删除前再次检查路径、规则、文件标识、大小和时间。临时目录可能有用户自行存放的资料，确认前请检查具体文件。

| 分类 | 清理目标 | 范围 |
| --- | --- | --- |
| 系统临时文件 | Windows、System、LocalService、NetworkService | Windows/Temp 和对应账户的 AppData/Local/Temp |
| 用户临时文件 | 当前用户 | LocalAppData/Temp、指向用户根或本地应用数据根下 Temp 或 Tmp 的 TEMP/TMP |
| 用户临时文件 | 应用包、着色器、缩略图 | Packages/*/TempState、D3DSCache、Microsoft/Windows/Explorer 下的 thumbcache_*.db（仅本层） |
| 用户临时文件 | 应用崩溃转储 | CrashDumps 目录的 .dmp 文件 |
| 系统深度清理 | 归档日志 | CBS 归档、dism.log.bak、7 天前的 WindowsUpdate.*.etl |
| 系统深度清理 | Windows 错误报告 | ProgramData 和 LocalAppData 下 Microsoft/Windows/WER 的报告 |
| 系统深度清理 | 系统崩溃转储 | Windows/Minidump 下的 .dmp 文件和 Windows/MEMORY.DMP |
| 用户临时文件 | 图标缓存 | Explorer 下的 iconcache_*.db |
| 隐私痕迹 | 最近文档 | Recent 本层的 .lnk，保留目标文档 |
| 软件缓存 | 微信、QQ、Teams、Discord、Slack | 已知网页容器的缓存，包括微信 4 Radium 的多标签页、网页视图与游戏界面。默认不勾选 |
| 软件缓存 | Steam、VS Code、Cursor、Obsidian、Notion、Adobe | 已知的界面缓存目录，Adobe 仅处理媒体缓存目录内的 .pek 和 .cfa |
| 开发环境缓存 | npm、Gradle、pip、NuGet、Maven | 日志、HTTP 下载缓存或失败标记，保留项目依赖 |
| 系统空间管理 | Windows 清理、组件维护、休眠、还原与回收站、隐私记录 | 独立操作，沙盒只供预览 |
| 浏览器缓存 | Chrome、Edge、Brave、Vivaldi、Opera 与 Opera GX | 网页、代码、GPU、Dawn 和着色器缓存 |
| 浏览器缓存 | QQ 浏览器、360 安全浏览器、360 极速浏览器及 X 版 | 系统盘常见安装布局中的标准 Chromium 缓存 |
| 浏览器缓存 | Firefox | cache2/entries 的 40 位十六进制条目及 startupCache 指定文件 |

**聊天与浏览器数据保护**。建议先退出软件。仅识别系统盘已知位置和文件名格式，跳过最近 24 小时写入的文件。不会递归搜索名称含有 Cache 的文件夹，也不会按 .bin 或 .cache 批量选中聊天或浏览器文件。保留聊天记录、收发目录、账号数据、站点离线存储。图片、视频、聊天附件即使占用很大，也请在相应软件中自行核对。具体规则见 [AppCacheRules.cpp](src/core/AppCacheRules.cpp)。

不逐文件删除回收站、Windows.old、系统升级目录、更新缓存和传递优化缓存。保留 Prefetch、当前 CBS 和 DISM 日志、浏览器书签、Cookie 和密码。

### 2. 注册表清理（`src/ui/RegistryPage.*` + `src/core/Registry*`）

只检测"指向的文件确认不存在"的冗余记录，采用保守判定：

| 分类 | 检查位置（64 位视图；WOW6432Node 显式列出） | 判定依据 | 删除粒度 |
| --- | --- | --- | --- |
| 无效的卸载项 | `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall`、`HKLM\SOFTWARE\WOW6432Node\...\Uninstall`、`HKCU\Software\...\Uninstall` | `UninstallString` / `QuietUninstallString` 中绝对路径的卸载程序不存在，且 `InstallLocation` 目录不存在、`DisplayIcon` 指向文件也不存在 | 删除整个子键 |
| 失效的启动项 | `HKLM` 与 `HKCU` 的 `...\CurrentVersion\Run`、`RunOnce`（含 WOW6432Node） | 启动命令中绝对路径的可执行文件不存在 | 仅删除该值 |
| 丢失的共享 DLL 注册 | `HKLM\SOFTWARE\...\SharedDLLs`、`HKLM\SOFTWARE\WOW6432Node\...\SharedDLLs` | 值名（DLL 路径）展开环境变量后文件不存在 | 仅删除该值 |
| 失效的应用程序路径 | `HKLM` / `HKCU` 的 `...\CurrentVersion\App Paths\*` | 默认值中的程序路径不存在 | 删除整个子键 |
| 失效的应用缓存记录 | `HKCU\Software\Classes\Local Settings\Software\Microsoft\Windows\Shell\MuiCache` | `*.FriendlyAppName` 或 `*.ApplicationCompany` 对应的程序不存在 | 仅删除该缓存值 |

**保守判定**。拒绝把网络路径、非固定盘、未展开变量、权限不足和相对命令当作文件缺失。系统组件、更新、受 MSI 管理的记录、Package Cache 卸载命令和仍有安装位置或图标文件的卸载记录均受保护。

**备份及还原**。清理前重新核对快照，在应用数据目录的 `backups/reg_<时间戳>/` 下生成 UTF-16LE 格式的 .reg 文件与 index.txt 索引。备份写入、回读或内容复核失败时跳过对应条目。还原时，Windows 注册表导入会合并数据并覆盖同名值。请先查阅索引，只选择自己生成且未被改动的备份。单值恢复不会重写整个父键。沙盒模式禁用真实注册表操作。

### 3. 硬件信息（`src/ui/Hardware*` + `src/core/Hardware*` / `WmiClient` / `EdidParser`）

数据来源：WMI（`ROOT\CIMV2`，自实现轻量 COM 查询）、Win32 API、CPUID 指令、注册表 EDID 解析、注册表 `Enum` 驱动版本；实时占用率通过 `GetSystemTimes` / `GlobalMemoryStatusEx` 采样。检测在后台线程执行，本机约 0.7~1.4 秒。

| 子标签 | 对应参考软件 | 主要字段 |
| --- | --- | --- |
| 概览 | 概览 | 整机型号（如 `Acer Aspire TC-651`）、机箱类型、系统版本行、实时 CPU 占用 / 内存占用（每秒刷新）、信息列表：中央处理器 / 内存 / 显卡 / 主板 / 显示器 / 硬盘 / 网卡 / 声卡 / 电池；点击任意一行跳转到对应详情页；"复制本页" |
| 处理器 | 处理器 | 核心数（4 核心 / 8 线程）、数量、主频、插槽、厂商、Family/Model/Stepping、架构、CPUID、一级/二级/三级缓存、虚拟内存分配粒度、分页大小、最小/最大寻址空间、VT 虚拟化支持状态、Hypervisor 状态、指令集 |
| 内存条 | 内存条 | 标题"内存条（共 N 条）"下按内存条数量**分栏**（每根内存一张竖排卡片：内存条 1 / 内存条 2 …，各含厂商、型号、序列号、频率、代数、容量、形态、插槽位置、插槽编号）；其后为"汇总信息"（数量、总容量、插槽使用、最大支持容量、规格与频率汇总）和"运行状态"（上次启动、运作时长、当前占用、提交内存） |
| 显卡 | 显卡 | 基本信息（显卡数量、像素位、DAC 类型、当前刷新率、当前显示模式）；"显卡列表"下每块显卡一个分组：**"显卡 1：型号"标题 + 下方子项**（显卡厂商、显存、驱动版本、驱动日期、图形处理器、PNP 设备 ID 独占整行），随后"显卡 2：…"依次排列 |
| 声卡 | 声卡 | 逐个设备：声卡名称、厂商、驱动版本（注册表 `Enum` 读取）、设备状态、设备 ID、PNP 设备 ID |
| 网卡 | 网卡 | "网卡列表"下每个适配器一个分组：**"网卡 1：型号"标题 + 下方子项**（厂商、MAC 地址、适配器类型、连接名称、**IP 地址（独占整行，每行 4 个、以 `; ` 分隔，超过 4 个自动换行）**、默认网关、链路速率、适配器属性）；物理网卡优先 |
| 主板 | 主板 | 主板厂商 / 型号 / 版本 / 序列号、固件版本 / 日期 / 厂商 / 标识、OEM 版本、系统制造商 / 型号 / 序列号、UUID、机器类型、系统类型、域 / 工作组 |
| 显示器 | 显示器 | 标题"显示器（共 N 台）"下按显示器数量**分栏**（每台一张竖排卡片：显示器 1（主显示器）/ 显示器 2 …，各含分辨率、刷新率、色深、缩放比例、屏幕尺寸（EDID）、生产日期、EDID 版本、厂商 / 产品 / 序列号）；下方"显示模式及其它信息"列出主显示器当前模式、支持的显示模式（按分辨率降序）与 EDID 数量。逐台显示器的 EDID 通过设备 ID `MONITOR\<厂商><产品码>` 与注册表 EDID 匹配 |
| 硬盘 | 硬盘 | "硬盘列表"下每块硬盘一个分组：**"硬盘 1：型号"标题 + 下方子项**（接口类型、容量、磁头数/盘面数、盘柱面数、盘区数、分区数量、状态、序列号、固件版本、介质类型、每扇区字节数），随后"硬盘 2：…"；"分区信息"逐分区列出容量/可用/已用%，并首行注明**所属硬盘：硬盘 N（型号）**（通过 WMI 关联类 `Win32_DiskDriveToDiskPartition` + `Win32_LogicalDiskToPartition` 解析） |
| Systeminfo | Systeminfo | 操作系统、功能更新版本（22H2）、内部版本（19045.6093）、架构、安装日期、上次启动、运行时长、注册用户、计算机名、域 / 工作组、当前用户、系统盘、Windows 目录、物理内存 |

每个详情页右上角支持"复制本页"（纯文本写入剪贴板），顶部"重新检测"可在后台重新采集并保持当前子标签。

---

## 四、架构与解耦

```text
CloudClean/
├── CloudClean.pro           顶层 subdirs 工程（app / tests / gui_tests）
├── core.pri / ui.pri        核心层 / 界面层源码清单（供桌面程序与测试共用）
├── src/
│   ├── main.cpp             入口：样式、元类型注册、解析命令行
│   ├── core/                纯逻辑层（不依赖界面控件，可被控制台测试直接复用）
│   │   ├── Format.*                 字节 / 数量 / 时长格式化
│   │   ├── CleanModels.*            清理数据模型（JunkFile / CleanTarget / CleanCategory / 报告）
│   │   ├── CleanRules.*             清理规则表与目录环境（真实系统 / 沙盒）
│   │   ├── FileScanner.*            目录扫描（通配展开、符号链接/联接跳过、去重、排序）
│   │   ├── CleanEngine.*            勾选文件删除、快照复核、空目录回收、越界/链接保护
│   │   ├── FileSafety.*             文件句柄、身份及路径校验
│   │   ├── LargeFiles.*             并行磁盘扫描、目录聚合与最大文件排序
│   │   ├── ReleaseClient.*          正式版查询、下载与完整性校验
│   │   ├── ShortcutResidue.*        Windows 快捷方式解析与归属验证
│   │   ├── AppResidue.*             残留归属、预览快照与按选择清理
│   │   ├── Uninstaller.*            桌面程序枚举、卸载命令解析与进程跟踪
│   │   ├── RegistryModels.*         注册表数据模型
│   │   ├── RegistryScanner.*        五类无效项只读扫描与命令行路径解析
│   │   ├── RegistryCleaner.*        原生 .reg 备份导出 + 精确删除
│   │   ├── HardwareModels.*         硬件数据结构
│   │   ├── WmiClient.*              轻量 WMI 只读查询（Pimpl 隔离 COM 头文件）
│   │   ├── EdidParser.*             EDID 解析与注册表读取
│   │   ├── HardwareCollector.*      硬件信息汇总采集
│   │   ├── SystemMetrics.*          CPU / 内存 / 磁盘实时指标
│   │   ├── CleanHistory.*           清理历史 JSON 持久化
│   │   └── AppConfig.*              命令行参数解析
│   ├── workers/             后台 QThread：CleanScanWorker / CleanWorker /
│   │                        RegistryScanWorker / RegistryCleanWorker / HardwareWorker
│   ├── app/                 应用外壳：Theme（网易云配色 + 全局 QSS）、IconProvider（内联 SVG 图标）、
│   │                        TitleBar（红色顶栏/搜索/窗口控制）、Sidebar（导航 + C 盘卡片）、MainWindow（编排）
│   └── ui/                  页面与控件：ToolsPages、DiskUsageView、RemovalDialog、CleanPage、RegistryPage、HardwarePage（编排）、
│                            HardwareContent（字段口径纯函数）、HardwareOverviewWidget、HardwareDetailWidget、
│                            HistoryPage、AboutPage；widgets/ 下为 CheckDelegate、MessageDialog、UsageBar、BusyIndicator
├── tests/
│   ├── tests.pro + test_core.cpp         核心自动化测试
│   └── gui/gui_tests.pro + test_gui.cpp  GUI 自动化冒烟测试
├── scripts/                 run_tests.sh / deploy.sh / run.bat / run_demo.bat / make_demo_sandbox.py
├── docs/                    功能说明及测试方法，本机报告不提交到仓库
├── bin/                     构建产物（CloudClean.exe / core_tests.exe / gui_tests.exe）
└── dist/CloudClean/         windeployqt 独立发布包（约 50 MB）
```

**解耦约定**（遵循"一功能一文件、页面只做编排"）：

- 页面类（`CleanPage` / `RegistryPage` / `HardwarePage` / `MainWindow`）只处理布局、信号连接与状态切换；规则、判定、删除、字段口径分别位于 `CleanRules`、`RegistryScanner`、`CleanEngine`、`HardwareContent` 等独立文件。
- 页面自定义绘制（展开箭头、三态复选框、辅标题、列对齐）全部集中在 `CheckDelegate` 一个委托中，清理树与注册表树共用。
- 硬件 9 个详情页共用 `HardwareDetailWidget` 模板，通过 `HardwareContent::buildDetail(tab, info)` 生成内容，新增字段只改一处。
- 所有耗时操作在独立 Worker 线程中执行，通过 Qt 排队信号回传普通数据结构（不跨线程共享可变状态）。
- 沙盒环境通过 `CleanEnvironment` 注入，核心逻辑与界面在真实目录和沙盒目录下走完全相同的代码路径。

---

## 五、自动化测试与实测结果

### 发布前检查

1. 查看待发布提交的 [Windows release preflight](https://github.com/Limit-fly/CloudClean/actions/workflows/preflight.yml)。每次推送 main、提交拉取请求或手动触发时，在 Windows 虚拟机上构建桌面程序、旧版测试客户端和更新器，运行核心及 GUI 回归测试。网络恢复用本地回环服务模拟 503、断流、超时、退避取消和错误摘要。
2. 同一轮检查用该提交生成临时 ZIP，验证摘要错误、路径越界、文件占用、启动崩溃和成功重启。安装测试覆盖中英文安装、覆盖安装、独立启动、卸载和用户文件保留。CI 使用 Qt 6.8.3 做兼容性验证，临时包不对外分发。正式发布仍需用 Qt 6.12.0 的发布脚本生成含许可文件的便携包和安装包。
3. 更新相关代码变更会触发 [Verify public update](https://github.com/Limit-fly/CloudClean/actions/workflows/verify-update.yml)，验证当前已公开版本的下载与摘要。手动运行或正式发布还会模拟旧客户端完成提示、确认、下载、安装、重启与清理。[正式客户端升级验证](https://github.com/Limit-fly/CloudClean/actions/workflows/published-upgrade.yml) 还会在临时 Windows 虚拟机中启动上一版正式客户端，确认更新后核对新版进程、配置保留、临时文件清理及发布包文件摘要。发布前应核对同一提交的各项检查结果，签名发布工作流会检查同一提交的预检结果，手动创建 Release 不受该门槛约束。
4. 在 Actions 运行摘要查看通过数和失败项。下载同一轮的 <code>logs-运行编号-尝试次数</code>，按 UTC 时间查看 <code>events.log</code>、对应的命令日志和测试报告，保留 14 天。工具及样本下载只对临时网络错误重试，最多三次。编译、测试和文件校验失败会直接报告。

### 测试范围

- [Windows 安装与卸载集成测试](https://github.com/Limit-fly/CloudClean/actions/workflows/removal.yml) 校验官方安装包摘要，逐个安装 Flow Launcher、ScreenToGif、ShareX 和 Greenshot，核对卸载记录、程序文件以及选定残留。仅在 GitHub 托管的临时 Windows 机器运行。

- 核心测试 `tests/test_core.cpp` 覆盖清理路径、文件快照、只读及锁定文件、目录保护、过滤选择、大文件排序与取消、卸载命令解析、临时 HKCU 注册表备份、清理与实际导入还原、硬件信息及历史记录。
- 界面测试 `tests/gui/test_gui.cpp` 覆盖临时沙盒内的清理、统计、搜索、历史、软硬件页面与中英文切换。
- 运行 <code>bin\core_tests.exe --inventory-count</code> 可只读统计本机卸载记录和可解析的命令数量。不会启动卸载进程。
- 使用 `bin/core_tests.exe --disk-bench <目录>` 只读测试扫描速度。详见 [版本对比与测试口径](docs/windows-integration.md#扫描性能)。

## 六、安全边界与已知限制

1. **验证范围**。真实安装卸载在 GitHub 托管的临时 Windows 虚拟机中执行。本地测试仅删除新建的测试文件与测试键，使用 Windows reg.exe 回导测试备份。没有卸载用户已有程序。不同版本的提权提示、重启和自定义子进程行为仍需分别核对。
2. **权限**。清理器不修改文件权限，文件被占用或无法复核时跳过。注册表 HKLM 项可能需要管理员权限。
3. **注册表判定**。即使目标文件确实缺失，相关应用也可能正在升级或待修复。除失效缓存外，请自行核对后勾选。还原 .reg 文件不会重新安装软件或恢复文件、权限及服务。
4. **浏览器缓存**。不跟随自定义数据目录、重定向到其他盘的目录或文件夹联接。便携浏览器或布局有变化的版本可能扫描不到。删除前会复核快照，跳过被占用或已变化的文件。
5. **硬件字段差异**：虚拟显卡的显存、DAC 类型等字段 WMI 不提供，显示为"未报告"或说明文字；参考软件中的"芯片组信息"需要额外读取 PCI 设备，初版仅展示系统与固件识别信息；"处理器类型"采用 Intel 显示型号口径（本机 Family 6 Model 60 Stepping 3，CPUID `0x000306C3`），与 Windows 注册表 `Identifier` 一致。
   - 显示器按 `EnumDisplayMonitors` 逐台展示，并通过设备 ID 中的 `MONITOR\<厂商><产品码>` 匹配注册表 EDID；未能匹配到 EDID 的虚拟/镜像显示器，其尺寸、生产日期等显示为"—"。支持模式列表与"当前显示模式"仍以主显示器为准。
   - 默认字体（Microsoft YaHei UI）缺少乘号 `×` 字形，显示器分辨率、尺寸与模式列表统一使用 ASCII `x`（如 `1920 x 1080`、`48cm x 27cm`、`1920x1080 32位@60Hz`）以免显示空白。
   - 分区归属通过 WMI 关联类解析；WMI 不可用或关联失败的分区显示"未识别所属硬盘"，不会猜测。
6. **实时占用**：CPU 占用率采用 1 秒差值采样（首次进入概览页约 1 秒后显示数值）；内存占用与系统任务管理器口径一致。
7. **界面**：无边框窗口的拖动、双击最大化、八方向缩放与窗口按钮均已实现，但未做系统级亚克力 / 阴影效果；未做托盘常驻与开机自启。
8. **大目录展示**：单文件夹超过 300 个文件时只单独列出最大的 300 个，其余合并为一行（统计与清理仍完整覆盖）；如需逐条查看全部文件可在后续版本增加"查看全部"虚拟列表。

---

## 七、后续可迭代方向（待确认）

- 清理前创建还原点；
- 硬件页补充芯片组 / 内存实时时序 / 温度（需管理员驱动）与可导出的硬件报告（TXT / HTML）；
- 设置页：白名单、忽略列表、开机自启、字号。

---

*文档随代码同步维护；规则改动请同步更新 `src/core/CleanRules.cpp`、`tests/test_core.cpp` 与本 README 的规则表。*
