# iPhone CoreDevice 无线同步架构与验证状态

Daste 通过 CoreDevice 协议栈实现免快捷指令的 iPhone <-> Windows 同一局域网双向纯文本剪贴板同步（Daste 原生 Win32 / Direct2D 面板与四步配对向导直接管理，亦支持命令行工具）：
- **USB 一次性建信与探测**：完全内置基于 Winsock2 + Windows 原生 CNG/Schannel (`crypt32.dll`、`ncrypt.dll`、`secur32.dll`) 的 `AppleUsbCoreDevice` 客户端（实现 `usbmuxd`、`lockdownd` TLS 互认与 `CoreDeviceProxy` CDTunnel），并由原生 C++20 `UserspaceTcpStack` + `RemoteXpcSession` + `AppleRemotePairingClient` 完成 Pair-Setup M6 签名验证与设备公钥固定，**无需任何第三方 `idevice_ffi.dll` 文件**。
- **无线重连、Cryptex1 DDI 准备与剪贴板服务**：完全使用**纯 C++20 + Windows 原生 API（`bcrypt.dll`、`crypt32.dll`、`ncrypt.dll`、`secur32.dll`、`ws2_32.dll`、`dnsapi.dll`、`iphlpapi.dll`、`winhttp.dll`）**，不依赖 OpenSSL、Python、Qt、Electron 或 WebView2。

---

## 日常使用与原生 UI 引导

- **设置页面（设置 > `iPhone 同步`）**：
  - 总开关与实时连接状态展示（开机或正常启动独立版 Daste 时，如已配置并完成 v2 配对，将在后台自动连接）。
  - **四步设置向导**：
    1. **环境检查**：非侵入式检测内置原生 USB CoreDevice 协议栈、Apple Mobile Device Service 运行状态、本地 `27015` 端口监听及已保存的 DPAPI 配对元数据；提供微软商店 Apple Devices 入口及管理员启动服务入口。
    2. **USB 信任与配对**：引导插线、解锁、信任、开启开发者模式（需 iOS 17.4+），完成 Pair-Setup 并固定设备 Ed25519 公钥。
    3. **开发者服务（Cryptex1 DDI）**：检测 RSD 是否公布 `com.apple.coredevice.*`。首次下载前会明确征得用户同意：从 GitHub 镜像下载固定版本（`doronz88/DeveloperDiskImage@dcec53989fa57695c2b3d3e11c2585f4735b2fef`）5 个文件并通过内置 SHA-256 严格校验，缓存在 `%LOCALAPPDATA%\Daste\iPhoneDdi\cryptex-dcec5398\`，再向 Apple 签名服务器（`gs.apple.com`）申请个性化票据并通过 `cryptexd` 安装。支持开启「手机重启后自动恢复 DDI」。
    4. **拔线无线验证**：验证无线隧道、RSD 握手及 `pasteboardservice` 可用性，通过后自动开启后台无线同步。
  - **双向独立开关**：分别控制「发送到 iPhone」与「从 iPhone 接收」。
  - **包括密码管理器复制的内容（默认开启）**：允许将系统剪贴板带隐私标记或已知密码管理器复制的**纯文本**单向投影至 iPhone；同时严格保持原有隔离边界——**绝不写入 Daste 本地历史数据库，也不进入其他多电脑端到端同步**；来源进程不明（`uncertainOwner`）与手动保存仍始终阻止。可在设置页随时关闭。
  - **应用白/黑名单与手动 IP**：默认 `*`，可配置排除列表及可选手动端点；提供脱敏诊断信息复制与「遗忘此 iPhone」。
- **托盘菜单集成**：显示防抖实时状态（抑制 < 3 秒的短暂重连闪烁），失连时提供「立即重连 iPhone」快捷项，并响应电源唤醒（`WM_POWERBROADCAST`）及网络接口变化（`NotifyIpInterfaceChange`）。

---

## 配对记录、连接稳定性与并发保护

1. **DPAPI v2 配对记录**（`%LOCALAPPDATA%\Daste\iPhonePairing.dpapi`）：
   - 严格校验 `peerId == deviceIdentifier` 与 Ed25519 `(yPub || peerId || xPub)` 签名，签名或标识不匹配时立即停止并提示用户重新 USB 配对，绝不静默降级。
2. **协议栈与长连接稳定性**：
   - `UserspaceTcpStack` 实现 RFC 9293 对 `seq != rcvNxt`（含无载荷 TCP 保活探测与乱序段）的 ACK 响应、RFC 5961 RST 序号校验及 `FinWait2`/`TimeWait` 优雅关闭，避免误发 RST。
   - 会话主循环除监听 `notification_proxy` 外，每 2 秒执行一次轻量级 `allPromised` 元数据轮询（连续 3 次失败才判定隧道失活），`notifyStream` 单独断开且隧道存活时仅重建通知流。
   - 连续 6 次未找到设备进入 30 秒可唤醒休眠等待（`phoneAway`），区分「未发现手机」与「发现但连不上（隔离/VPN）」。
   - 读（`pullRpcMutex_`）与写（`pushRpcMutex_`）通道分离，并通过推送代数计数器防止在途 `PULL` 覆盖电脑刚复制的新文本。
3. **脱敏诊断**：诊断环缓冲与 `DASTE_IPHONE_SYNC_TRACE` 仅记录阶段名与状态码，绝不记录剪贴板正文、密钥、配对记录、设备标识或手机原始响应；如曾使用早期本地快捷指令调试产物 `%LOCALAPPDATA%\Daste\MobileSync.key`，可自行手动删除。

---

## 常用 CLI 命令

- `Daste.exe --iphone-probe`：诊断本机 Apple 服务、USB 信任状态及 CoreDevice/DDI 可用性。
- `Daste.exe --iphone-pair-usb`：通过 USB 完成 v2 配对并固定设备 Ed25519 公钥。
- `Daste.exe --iphone-discover`：基于 `altIRK` 进行同局域网 mDNS `_remotepairing._tcp.local.` 发现。
  - 无 mDNS 回退（同步协调器与 `daste_iphone_probe`）：mDNS 未匹配时依次尝试 DPAPI 记录中的 `lastEndpoint`（每次会话成功后更新）、物理 Wi-Fi/以太网卡真实链路前缀内的 ARP 邻居（最多 256 个）的 TCP 49152；仅当判定 `multicastBlockedSuspected` 时，才额外扫描本机所在 /24，且同步协调器每 5 分钟最多一次。扫描得到的候选标记为 `speculative`，只有通过固定公钥的 PairVerify 才会被接受；PairVerify 被拒时跳到下一个候选，不判为身份不匹配。
- `Daste.exe --iphone-wifi-verify [<ip[:port]>]`：验证无线 Pair-Verify、TLS-PSK 隧道、RSD 与剪贴板服务。
- `Daste.exe --iphone-install-ddi [<ip[:port]>]`：经确认后下载/校验 Cryptex1 DDI、向 Apple TSS 签名并安装到 iPhone。
- `Daste.exe --iphone-sync [<ip[:port]>] [--iphone-allow <exe;exe|*>]`：启动面板并强制启用 iPhone 无线同步。
- `Daste.exe --iphone-forget`：移除已保存的 iPhone DPAPI 配对记录。

---

## 构建与验证状态

- **构建路径建议**：请将仓库放在纯 ASCII 路径下（避免中文目录名导致部分构建工具头文件依赖 tracking 异常）。
- **离线单元测试与打包验收（已运行，全部通过）**：
  - `apple_cryptex_ddi`（资产哈希表、XML plist 编解码、`BuildManifest` 筛选、Nonce 解包、`Cryptex1,UDID` 与 TSS 请求/响应解析）
  - `apple_userspace_tcp`（多流大包转发、RFC 9293 保活探测 ACK、RFC 5961 RST 校验、优雅四次挥手）
  - `apple_iphone_clipboard`（通知 plist 解析、PULL/SET XPC 编码、Universal Clipboard 26006 跳过、P1-2 重连决策状态机、P1-3 推送代数保护、脱敏诊断、DDI RSD 检测、本地环境检测）
  - `apple_crypto`、`apple_protocol_codec`（含 `sendFileTransfer`）、`apple_remote_pairing`、`apple_pairing_discovery_tag`
  - `clipboard_capture_coordinator`、`auto_capture_mailbox`（验证密码管理器标记文本在开启/关闭选项时的行为及 `localOnly` 隔离）
  - `native_application_lifecycle`、`native_backend_composition`、`dk_material_engine`、`hdr_policy`、`popup_material_policy`、`standalone_native_package`（含全设置页遍历与托盘菜单自检）
- **物理 iPhone 真机基准验证（2026-12-18 合并前原分支记录，iOS 27.0.1，手动 DDI）**：
  - `--iphone-discover`、`--iphone-wifi-verify`、Wi-Fi 双向剪贴板同步（约 80 ms `SET`）已实测通过。
- **本轮新增能力的物理真机实测（尚未在实体设备运行）**：
  - 四步向导 UI 实体真机交互走通：**NOT RUN**
  - 纯 C++20 `cryptexd` 自动下载、Apple TSS 签名与无线自动重装 DDI 真机实测：**NOT RUN**
  - 10 分钟以上无线稳定性与保活防断连真机压测（P0-2/P1-1）：**NOT RUN**
  - 睡眠唤醒、Wi-Fi 切换、校园网隔离及密码管理器真机实测：**NOT RUN**
  - 公网 Tailscale/DERP 中转：**NOT RUN**
