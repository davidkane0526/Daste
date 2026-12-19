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

---

## 内容同步、连接调度与历史来源（2026-12-19）

参考 CopiaGo 1.4.1/1.4.2（<https://github.com/xgod1862/CopiaGo>，GPL-3.0，与 Daste 相同）的做法，用 C++ 重写，没有复制其 Rust 代码。

### 无线连接（`WindowsIPhoneProbe` `StaggeredTcpDialer`、`IPhoneAnnouncementWatcher`）

- 发现和拨号同时进行：上次成功的地址立即拨（标记为推测地址，PairVerify 失败只换下一个，不判为身份不符），mDNS 发现的地址陆续加入。
- 每 250 ms 多开一个地址，单地址 4 s、整次 10 s（从第一个地址算起）。连上的连接按完成顺序逐个交给 PairVerify，同一时间只有一个连接使用配对记录。
- 重连：会话断开后约 1 s 重试一次，之后每 4 s；连续 6 次找不到手机后等 30 s。等待期间只监听（不发送）手机自己的 `_remotepairing._tcp` mDNS 广播，带固定发现标签的广播会立即唤醒重连，最多每 8 s 一次。

### 手机 → 电脑（`IPhonePasteboardContent`、`WindowsIPhoneClipboard::pullAndApply`）

每次变化先用 `allPromised` 只取类型、大小和变化号，再按内容取数据：

| 内容 | 规则 |
|---|---|
| 文本 | `thresholdData` 256 KiB 取全部表示，选 `public.utf8-plain-text` 等纯文本（Safari、快捷指令的纯文本排在网页格式之后，也能取到）。只回大小的超阈值文本按其大小 +1 再取一次，上限 1 MiB。首个类型是文本的（备忘录）按文本处理，即使带图片。 |
| 图片 | `promiseSecondary` 取每项首个表示；没有图片数据再 `allResolved`。HEIC 先用 `RESOLVE` 向手机要 JPEG/PNG 版本（核对文件头，再确认变化号未变），再用 WIC 解码。写入电脑剪贴板 `CF_DIB` + `PNG`。没装 HEIF 扩展时 HEIC 无法解码会记诊断，不写剪贴板。 |
| 文件 | “文件”App 复制的文件（`FPItem`/`FINode` 描述符）。单个 ≤ 60 MB，按大小 +1 的阈值一次取回，名称取自描述符，存到 `%LOCALAPPDATA%\Daste\iPhone\Received\`（同名加序号，从不覆盖），剪贴板放 `CF_HDROP`。更大的文件跳过并记诊断。 |

写入电脑剪贴板时仍带 `ExcludeClipboardContentFromMonitorProcessing` 等标记，Daste 自己的捕获和 Windows 剪贴板历史不会再记一次。

### 电脑 → 手机

- 文本：同以前。
- 图片：普通来源复制的图片（有 PNG 用 PNG，否则把 DIB 在发送线程转成 PNG）以 `public.png` 发给手机，≤ 32 MB。带隐私标记或来源不确定的图片不发，密码管理器例外只对纯文本。
- 文件：不自动发送。文件卡片右键“发送到 iPhone”，单个 ≤ 32 MB，按扩展名映射 UTI（未知为 `public.data`），之后在手机“文件”App 里粘贴。多个文件、文件夹、快捷指令自动保存：未实现。

### 历史与来源筛选

- 以前收到的内容只写 Windows 剪贴板（带 `Clipboard Viewer Ignore`、`ExcludeClipboardContentFromMonitorProcessing`，Daste 捕获会跳过），所以从不进历史。现在写剪贴板后显式入库：从 iPhone 收到的文本、图片（PNG ≤ 16 MB）、文件经 `iphoneClipInbox` 交给捕获工作线程，先过 `prepareLocal`（大小上限、内容排除规则、所选格式）再 `saveLocal`（去重），同一手机变化（nonce + changeCount）重复送达只存一次。剪贴板和历史分开记诊断：`pull_applied` / `pull_clipboard_write_failed`，`history_queued` / `history_skipped_*`，`iphone_history_inserted` / `_duplicate` / `_skipped_rules` / `_skipped_paused` / `_failed`。来源为 `iphone:` 的条目不会再发回手机。写入本地历史，来源记为 `iphone:` + 百分号编码的设备名，卡片显示“iPhone · 设备名”。不进入多电脑同步，避免手机在电脑之间中转。暂停捕获、仅文本策略时不记录。
- 高级搜索新增 `from:local`、`from:iphone`、`from:sync`、`from:sync:<设备 ID 前缀>`；筛选菜单有“同步来源”子菜单，列出本机、iPhone、所有其他电脑和每台已配对电脑。其他电脑的条目按 `sync:` 来源或接收回执识别（关闭“附加发送方”时也能识别）。旧版 Ditto 历史不支持来源筛选，返回空。

### 会话关闭（Alpha 210 崩溃修复）

- 崩溃链：`runPusher` 发送失败 → `closeActiveSession` → `UserspaceTcpStack::stop()` → `pumpThread_.join()` 抛出 `std::system_error("no such process")`，从 `noexcept` 函数里出来就终止了进程。原因是发送线程、coordinator、服务停止和析构可以同时进入 `stop()`，旧代码只有 `closeCarrier()` 受 `stopped_` 保护，每个调用者都会 `join()` 同一个线程。
- `UserspaceTcpStack::stop()` 现在整段在独立的生命周期锁下执行：只有第一个调用者关闭 carrier 并 join pump，其他调用者等它做完。等待 join 时不持有 pump 退出时要拿的 `mutex_`。`stopped_` 只表示 pump 该停或已自己停（carrier 出错），关 carrier 和 join 线程另外记状态，所以 pump 自己退出后再调用 `stop()` 仍会 join。不会在 pump 线程上 join 自己；析构时若仍可 join 则 detach，避免 `std::terminate`。
- `ActiveSession::shutdown()` 是唯一的关闭入口，pusher、coordinator、服务停止和析构都用它，通知流、TCP 栈、隧道和控制流只各关一次。重建通知流走 `replaceNotifyStream()`。
- `pasteboardRpc` 按阶段记诊断（`rpc_connect_failed`、`rpc_xpc_init_failed`、`rpc_send_failed`、`rpc_no_reply`、`rpc_no_reply_tunnel_down`），下次发送失败能看出断在哪一步。
- 回归测试（`apple_userspace_tcp`）：6 个线程并发 `stop()` 40 轮，carrier 只关一次；carrier 出错让 pump 自己退出后两个线程再 `stop()`；`stop()` 与流关闭并发 20 轮。旧版 `stop()` 在第一个测试下复现了同样的 `No such process` 崩溃，新版连跑 5 次通过。

### 验证状态

- 离线单元测试（MinGW 交叉编译 + Wine 运行，2026-12-19）：`apple_iphone_clipboard`（错峰拨号、退避、Safari/快捷指令/备忘录/照片/文件分类、文件名、请求编码、WIC PNG↔DIB 往返）通过；`native_history_store`（来源筛选）、`history_reader`（`from:` 语法）、`clipboard_capture_coordinator`（图片只从普通来源发往手机）在 Linux 本机编译运行通过。
- MSVC 编译和 Windows CI：以推送后的 CI 结果为准。
- 会话层“发送失败与会话断开同时发生”和“断线重连后双向同步”需要真机或模拟手机，当前 **NOT RUN**；TCP 栈层的并发关闭测试已通过。
- 真机：错峰拨号和广播唤醒的实际重连耗时、Safari/快捷指令文本、照片 HEIC→JPEG、文件双向、历史来源显示：**NOT RUN**。
