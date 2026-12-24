# Daste GitHub UI 更新协议 — Alpha 22

> 本文讲界面配置更新。程序本身的稳定版/测试版通道见 [UPDATE_CHANNELS.md](UPDATE_CHANNELS.md)。

## 用户使用

安装一次完整 Alpha 22 后，打开 Daste → 设置 → 系统设置 → 更新。可立即检查、开启/关闭自动 UI 更新、恢复上一配置、打开 GitHub Releases。自动更新默认开启，打开面板时检查，面板保持打开时每 15 分钟检查；关闭面板停止调度，已在途的检查只返回内存结果，不会在后台写文件。短时间重复开关面板不会重复发起自动网络请求。手动检查允许立即重试。网络故障不阻塞剪贴板面板。

固定发布源：

- 指针：`https://raw.githubusercontent.com/davidkane0526/Daste/main/ui/channel-alpha22.json`
- UI 资产：`https://github.com/davidkane0526/Daste/releases/download/v0.1.0-alpha.22-aNNNN/Daste-UI-bundle.json`

公开仓库，无用户令牌；只请求公开配置，不上传剪贴板、设备 ID 或文件路径。使用系统 TLS 校验和 HTTPS，不允许降级 HTTP。版本、revision、字节长度、SHA256、JSON 视觉参数白名单全部校验。SHA256 与受信任 GitHub 发布指针绑定，不是独立数字签名；仓库权限或账号失陷不在此保证内。

## 版本与发布

- 完整程序：`v0.1.0-alpha.22`，本地基线 a0000。
- UI-only：`v0.1.0-alpha.22-a0001` 等，唯一 revision 来自专用手动 workflow 的 run_number，允许空档，不覆盖旧标签。
- 纯视觉配置修改只编辑 `ui/Daste.ui.json`，提交 main，再手动运行 **Publish Daste UI-only revision**，勾选 publish。使用真实 C++ 解析器校验配置及 manifest contract，检查完整 Alpha 21 标签存在，拒绝相对 Alpha 21 的任何非白名单原生代码变更。创建新 release，重新下载核对实际资产，最后以 CAS 更新发布指针。不会运行完整 Windows 编译。
- 新增 C++ 绘制能力、控件行为、数据库和更新器变更须完整发行并升级 native 版本；Alpha 21 不会接受其他 native 版本的 UI 包。未来原生版本可使用各自独立频道。

## 本地恢复

远程配置通过原子替换 `ui/Daste.ui.json` 生效，保留上一个有效配置为 `ui/Daste.previous.json`。下载、解析、文件写入失败均不应替换有效运行配置。恢复上一配置会暂停自动更新，防止立即覆盖回滚。已接受的最大 revision 存入 Ditto.Settings；设置页 aNNNN 表示已接受的远程最高版本，而非回滚后当前配置的身份。手动修改本地视觉配置前建议暂停自动更新，避免随后被远程发布覆盖。恢复不会触碰剪贴板历史或程序二进制。


## Native program update (Alpha 21 and later)

Install Alpha 21 manually once. The update center offers Download and install when the verified published native pointer is higher. The bundled updater downloads the fixed version's ZIP and SHA256SUMS.txt using HTTPS; checks the archive digest, version marker, size and managed paths; asks before closing the original process normally; then replaces only allowed program files and starts the same executable in the same portable directory. Existing database, settings, custom UI config and startup registration are not touched. Previous files are retained in .daste-update-* backups. Failure during file replacement attempts rollback; forced shutdown or power loss during replacement is not automatically recovered. No privilege escalation or unattended installation. The updater refuses nonportable installations, invalid markers, unexpected download hosts, and reparse-point paths. Unknown files in the package are not installed. Program packages remain unsigned; SHA256 is tied to the trusted GitHub repository, not publisher code signing.

PowerShell 5.1 is required and managed execution policies may block the local helper. The download dialog currently uses English. Offline self-tests cover path allowlist and checksum parsing, file preservation and injected rollback; actual download, shutdown and restart across two published versions are not yet tested.


Alpha 24: in-panel native update center and bounded, read-only anonymous-pipe progress channel. An explicit confirmation precedes download and automatic restart. The packaged helper is launched hidden with `-Embedded`, emits numeric phase/byte counts only, preserves existing verification and rollback logic, and displays a recovery error only if installation failed after the original app exited. Legacy clients still show their own updater during the one upgrade to Alpha 24. Embedded download is not cancellable in this revision; actual cross-version verification pending.
