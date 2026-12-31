# Code signing policy

云净清理的 v1.11.2 和此前版本没有公开受信任的 Windows 数字签名。只有发布说明明确标注已签名，且三个 EXE 均通过 Windows 验签的版本才适用以下正式签名策略。测试证书仅在临时 GitHub Windows 虚拟机中使用，不发布测试包。

## 签名范围与责任

- 计划申请的服务为 Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/)。此处说明计划，尚未取得项目授权。
- 计划由仓库所有者 [Limit-fly](https://github.com/Limit-fly) 负责维护、提交、外部贡献审查及签名审批。外部更改须经过审查。审批人需核对代码、工作流、来源提交、产品版本、申请文件和预检结果。GitHub 和 SignPath 账户均须启用多因素认证。
- 仅请求签署仓库源码构建的 CloudClean.exe、CloudClean.Update.exe 和单文件安装程序。Qt、MinGW 和其他第三方组件保留原状。便携 ZIP 内含两个已签名的 EXE，ZIP 自身使用 SHA-256 核验。
- Windows 文件属性的“数字签名”页可查看发布者和时间戳。公开签名服务的预期发布者为 SignPath Foundation。首次下载或发布新版本时仍可能出现 [SmartScreen 提示](https://learn.microsoft.com/windows/apps/package-and-deploy/smartscreen-reputation)。请勿为运行本项目安装自签名根证书。

## 隐私

清理、注册表、已安装软件和硬件扫描在本机执行。应用不向开发者上传扫描结果。手动检查更新、开启启动检查、确认下载或访问发布页时，应用或浏览器将访问 GitHub 及其下载服务。服务端会接收 IP 地址和请求头等网络请求信息，参见 [GitHub 隐私声明](https://docs.github.com/site-policy/privacy-policies/github-general-privacy-statement)。启动检查默认关闭，可在设置中更改。用户启动的第三方卸载程序另有各自的网络行为。

## 维护者配置

1. 阅读 [基金会条款](https://signpath.org/terms)，核对许可证、项目声誉、审批角色和多因素认证状态，通过 [官方表单](https://signpath.org/apply) 申请。可提供[代码库](https://github.com/Limit-fly/CloudClean)、[现有发行记录](https://github.com/Limit-fly/CloudClean/releases)、本页和[发布流程](../.github/workflows/signed-release.yml)。获批后再将本页的服务状态改为已启用。
2. 按 [SignPath GitHub 集成文档](https://docs.signpath.io/trusted-build-systems/github) 将项目关联到此公开仓库。限制生产策略到 main 和该发布流程，仅允许经验证的托管构建，并要求人工审批及可信时间戳。按审核要求配置 GitHub App。创建两个 Artifact Configuration，slug 分别为 `programs` 和 `installer`，导入 [程序规则](../scripts/signing/programs.xml) 和 [安装包规则](../scripts/signing/installer.xml)。两者都接收四段版本参数 `version`。请在 SignPath 中核对产品名、版本限制和证书的实际发布者。
3. 打开 [Actions secrets and variables](https://github.com/Limit-fly/CloudClean/settings/secrets/actions)，按下表配置。仅使用可提交签名请求的服务账号，审批权限留给维护者。不要在聊天、日志或仓库中公开令牌、私钥或 PFX。

| GitHub 设置 | 名称 | 内容 |
| --- | --- | --- |
| Secret | `SIGNPATH_API_TOKEN` | 提交者的 API 令牌 |
| Variable | `SIGNPATH_ORGANIZATION_ID` | SignPath 组织 ID |
| Variable | `SIGNPATH_PROJECT_SLUG` | 项目标识 |
| Variable | `SIGNPATH_SIGNING_POLICY_SLUG` | 生产签名策略标识 |

## 运行

[查看 GitHub Windows 演练记录](https://github.com/Limit-fly/CloudClean/actions/runs/52677186540)。日志中的测试签名显示为 `UnknownError`，临时证书未加入受信任根。演练确认三个文件均嵌入对应的测试证书，正式发布检查仍要求签名状态为 `Valid`、受信任的发布者和时间戳。

在 [Signed Windows release](https://github.com/Limit-fly/CloudClean/actions/workflows/signed-release.yml) 选择 **Run workflow → main**。

- **默认演练**。不勾选发布。临时虚拟机使用不可导出的测试密钥试签三个 EXE，检查签名嵌入、便携包和安装后的文件一致性、启动、回滚及卸载，同时确认正式验签拒绝测试签名。演练不请求 SignPath，不创建标签或发行版。
- **正式发布**。更新 app/app.pro 和 src/core/ReleaseClient.h 的版本号，等待同一提交的 Windows release preflight 通过。选择发布后，维护者在 SignPath 先审批两个程序，再审批基于它们构建的安装包。每次最多等待一小时。缺配置、审批超时或验证失败时停止，请勿改用测试证书发布。
- 通过后独立任务重新解压并验签，核对 GitHub 草稿中两份文件的 SHA-256 和大小后再公开发布。若上传中断，请检查草稿再重试。自动发布会显式运行公开更新检查和上一正式版本的升级测试。发布后的升级验证若失败，需查看 Actions 日志并评估已发布版本，流程不会自行删除正式版本。

## English

Public releases through v1.11.2 are unsigned. The proposed SignPath Foundation service requires acceptance and manual approval. [Limit-fly](https://github.com/Limit-fly) maintains the repository, reviews external contributions and approves signing requests. Only the two project executables and the offline installer are in scope. Disposable rehearsal keys are never trusted or distributed. The app processes scan data locally. Checking for updates or downloading releases contacts GitHub, subject to its [privacy statement](https://docs.github.com/site-policy/privacy-policies/github-general-privacy-statement). Startup checks are opt-in.
