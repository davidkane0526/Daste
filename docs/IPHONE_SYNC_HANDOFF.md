# iPhone 无线剪贴板同步：问题、方案与交接任务

> 写给接手的开发者或 AI。日期：2026-12-18。
> 先读仓库根目录 `AGENTS.md`（项目硬性规则），再读 `docs/IPHONE_COREDEVICE.md`（架构与真机验证记录）。
> 本文中的「CopiaGo」指 <https://github.com/xgod1862/CopiaGo>（GPL-3.0，与 Daste 相同），1.4.1 版本（2026-12-17）。可以参考或借用其代码，借用时保留署名与许可证说明。

---

## 0. 一句话现状

在一台 iOS 27.0.1 的真机上，**拔掉 USB、同一 Wi-Fi 下，iPhone ↔ Windows 双向纯文本同步已经实测打通**。前提是手机上已手动装好开发者磁盘映像（DDI）。离「普通用户能用」还差：DDI 自动准备、连接稳定性、首次配对引导和日常操作的简化。

---

## 1. 当前状态

### 1.1 真机实测结果（2026-12-18）

| 项目 | 命令 | 结果 |
|---|---|---|
| 无线发现 | `Daste.exe --iphone-discover` | 通过 |
| 拔线后身份校验 + TLS-PSK 隧道 + RSD | `Daste.exe --iphone-wifi-verify` | 通过（装 DDI 之后） |
| iPhone → Windows 文本 | `Daste.exe --iphone-sync` | 通过 |
| Windows → iPhone 文本（记事本，中文/换行/表情） | 同上 | 通过，约 80 ms 完成 `SET` |
| 公网 Tailscale/DERP 中转 | — | NOT RUN |
| 图片、文件 | — | 未实现 |

### 1.2 本轮已修复（未提交）

| 问题 | 位置 | 修复 |
|---|---|---|
| 隧道读取不可续读：协议栈 50 ms 轮询收到半条 TLS 记录/半个 IPv6 包时，被当成隧道错误，重置全部连接（Wi-Fi 下频繁，USB 下几乎不出现） | `DK/Sync/AppleTlsPskTunnel.cpp` `recvIpv6Packet` / 新增 `pumpOneRecord` | 未完成的原始记录和已解密数据都留在缓冲区 |
| 毫秒取整导致 `readSome` 正常超时被误判为 socket 错误，同样会关掉隧道 | 同上 | 判断时留 5 ms 余量 |
| Win11 记事本附带的私有格式读不全 → 整条记录被标为部分捕获/仅本地 → 纯文本也不发 | `DK/Services/NativeCapturePipeline.h` | 纯文本同步只受隐私标记、来源不明、手动保存约束；测试见 `tests/unit/ClipboardCaptureCoordinatorTest.cpp` |
| 无诊断手段 | `WindowsIPhoneClipboard.cpp`、`WindowsIPhoneProbe.cpp`、`NativeCapturePipeline.h` | 新增环境变量开关，见 1.4 |

相关 10 个单元测试（`ctest -R "capture|coordinator|apple"`）全部通过。

### 1.3 工作区状态

- Gemini 新写的 iPhone 相关代码（`DK/Sync/Apple*`、`DK/Services/WindowsIPhone*`、`tests/unit/Apple*` 等）和本轮修复**全部未提交**。`git status` 可以看到完整清单。
- 已下载、已校验但**不入库**的文件：
  - `build/ddi-cryptex/`：iOS 17.4+/26+/27 用的 cryptex 格式 DDI，5 个文件。
  - `build/ddi/`：旧 Personalized 格式，iOS 27 不接受。
  - 两者的 SHA-256 与 CopiaGo `copiago-ddi/src/download/pinned.rs` 中写死的值全部一致。
- `build/idevice-reference/`：Rust idevice 参考实现。已用 Rust 1.89.0 编出 `target/debug/idevice-tools.exe`，本轮用它手动安装了 DDI：

  ```powershell
  build\idevice-reference\target\debug\idevice-tools.exe cryptexd install-ddi build\ddi-cryptex
  ```

### 1.4 诊断开关（只记录阶段名和字节数，不记录剪贴板内容、密钥或配对数据）

| 环境变量 | 作用 |
|---|---|
| `DASTE_IPHONE_RSD_TRACE=<文件>` | `--iphone-wifi-verify` 时写出 RSD 公布的全部服务名 |
| `DASTE_IPHONE_SYNC_TRACE=<文件>` | `--iphone-sync` 时记录会话、拉取、推送、通知各阶段，例如 `session.active`、`push.ok`、`notify.eof.streamOnly` |
| `DASTE_CI_CAPTURE_TRACE=1` | 把每次捕获结果和「是否交给手机同步」的原因写到 stderr，需要启动时重定向 stderr |

Daste 是 GUI 程序，CLI 结果都用 MessageBox 显示。自动化测试可以用 Win32 `EnumWindows` + `GetDlgItemText(hwnd, 0xFFFF)` 读取弹窗文字，再发送 `WM_CLOSE` 关掉。

### 1.5 构建注意（重要）

1. **仓库路径含中文（`D:\文稿\...`），Ninja 拿不到头文件依赖。** 只改 `.h` 时，包含它的 `.cpp` **不会重编**，结果是对象布局不一致、内存错乱、出现假的测试失败（本轮踩过）。改完头文件后，要手动更新所有直接或间接包含它的 `.cpp` 的修改时间，再构建。
2. 构建环境：先运行 `"G:\Visual Studio\VC\Auxiliary\Build\vcvars64.bat"`，然后 `cmake --build build\fix --target Daste <测试目标>`。
3. 全量构建会在 `native_backend_composition_test` 失败：`DK/Adapters/Win32NativeShell.h(154)` 报 C2001（字符串字面量中的换行符），像是编码问题。这个失败与 iPhone 无关、早就存在，但会挡住 `cmake --build` 全量构建。

---

## 2. 问题与方案（按优先级）

每项都写了：现象/证据 → 根因 → 方案 → 验收。真机步骤没跑就标 **NOT RUN**，不得写成通过（AGENTS.md）。

### P0-1 DDI 没有自动检测和安装

- **现象**：没装 DDI 时，RSD 里没有任何 `com.apple.coredevice.*` 服务，`--iphone-probe` / `--iphone-wifi-verify` 只报「未公布剪贴板服务」。手机**每次重启都会卸载 DDI**，同步随之失效。
- **根因**：Daste 完全没有 DDI 逻辑。iOS 27 只接受 cryptex 格式（经 `cryptexd` 服务安装）；Personalized 格式经 `mobile_image_mounter` 会返回 `BadBuildManifest`。
- **方案**（参考 CopiaGo `copiago-ddi`）：
  1. 检测：RSD 服务列表里没有 `com.apple.coredevice.*`，就判定为「未准备开发者服务」，给出专门提示，不要和其他错误混在一起。
  2. 下载：按 CopiaGo 的做法固定镜像提交（`doronz88/DeveloperDiskImage@dcec53989fa57695c2b3d3e11c2585f4735b2fef`），每个文件写死大小和 SHA-256，依次尝试 raw.githubusercontent.com → ghfast.top → fastly.jsdelivr.net。存到 `%LOCALAPPDATA%\Daste\` 下，只下载一次。**首次下载前必须征得用户同意**，并说明会连接 GitHub 和 Apple 签名服务器。
  3. 签名与安装：走已认证的 RSD 隧道连 `cryptexd`，读取个性化标识，向 Apple TSS 请求签名，再安装。参考 idevice 的 `services/cryptexd.rs`、`cryptexd/assets.rs`、`tss`，以及 CopiaGo 的 `setup.rs`、`setup/mount/cryptex.rs`、`setup/signing.rs`。CopiaGo 的超时设置：签名 45 s，安装 240 s。
  4. 安装后**重建 RSD 会话**，再连剪贴板服务。
  5. 日志不得包含个性化标识或签名票据字节（CopiaGo 只记录步骤名）。
- **验收**：手机重启后，Daste 能自动或一键恢复同步；SHA-256 不匹配时拒绝安装；离线或镜像不可用时有明确提示。
- 已在 Claude 中另开任务卡片「Daste: auto-detect and install iPhone DDI」，brief 里有完整的固定哈希值。

### P0-2 通知连接每约 30 秒被手机关闭

- **证据**：`DASTE_IPHONE_SYNC_TRACE` 显示 `session.active` 约 31 s 后出现 `notify.eof.streamOnly`。隧道本身没断，只有通知流（`com.apple.mobile.notification_proxy.shim.remote`）结束。Daste 约 2 s 后重连，空档内手机上的复制会漏掉。CopiaGo 的实测记录里，恢复连接后观察 30 秒以上没有再断。
- **根因假设（待验证）**：`DK/Sync/AppleUserspaceTcp.cpp` 的 `handleIncomingPacket` 只在收到**带数据**的段时才回 ACK（约第 429–442 行）。TCP 保活探测（`seq = rcvNxt - 1`、不带数据）得不到任何回应。通知流是唯一长时间空闲的连接，手机发几次保活探测收不到回应，就关闭连接。
- **方案**：
  1. 按 RFC 9293：凡是序号不等于 `rcvNxt` 的段（包括不带数据的保活探测和窗口外的段），都要回一个 ACK。
  2. **兜底轮询**（CopiaGo 的做法）：除了订阅通知，每 2 s 用 `PULL` + `allPromised`（只取元数据，不取正文）检查 `changeCount`，变了再取正文。连续 3 次轮询失败，才判定隧道失去响应并重连。这样即使通知流断开也不会漏掉变化，还能及早发现隧道已死。
  3. 通知流断开时，只重建通知流，不要拆掉整条隧道（目前是整个会话重建）。
- **验收**：会话连续保持 10 分钟以上；`DASTE_IPHONE_SYNC_TRACE` 中不再周期性出现 `notify.eof`；手机空闲 5 分钟后复制，电脑 3 s 内收到。

### P0-3 工程卫生

1. 按 1.5 节修复或规避构建依赖问题。可选做法：把仓库移到纯 ASCII 路径，或在 CMake 里为 MSVC 设置 `/showIncludes` 的输出编码。至少要在 `README` 或 `AGENTS.md` 里写明。
2. 修复 `Win32NativeShell.h(154)` 的 C2001，让全量构建和 `ctest` 能跑通。
3. 文档宣称 iPhone 同步是「纯 C++20」，但 USB 配对仍依赖同目录下的 Rust `idevice_ffi.dll`（`WindowsIPhoneProbe.cpp`）。要么在文档里如实说明，要么用 C++ 实现 USB 配对这一步。还要确认安装包里带上了这个 DLL，并注明它的许可证。
4. 大量新代码未提交：请用户确认后，按功能拆成几个提交（协议栈、配对、同步服务、捕获规则修改、诊断开关、文档）。

### P0-4 移除快捷指令（HTTPS）方案

**用户决定（2026-12-18）：只做 CoreDevice 方案，快捷指令方案不做了。** 这套代码从未提交过，git 中没有，所以直接在提交前删除，不涉及已发布版本或用户数据迁移。

- 删除：`DK/Services/WindowsMobileClipboard.cpp`、`DK/Services/WindowsMobileClipboard.h`、`docs/MOBILE_CLIPBOARD.md`。其中末尾的「Android 调研」一节如需保留，先移到 `docs/ROADMAP.md`。
- `DK/App/NativePanelMain.cpp`：去掉 `--mobile-sync`、`--mobile-allow`、`--mobile-pair` 参数，以及 `WindowsMobileClipboard` 的创建、`mobileAuthority`、`mobilePolicy` 相关分支和用法提示文字。`launchStandalone` 只保留 iPhone 这一种同步出口。
- `cmake/NativeApplication.cmake`：去掉 `WindowsMobileClipboard.cpp`。
- `docs/SYNC_PROTOCOL.md`、`README.md`：删除快捷指令方案的描述（`git diff` 可以看到 Gemini 新加的段落）。
- 保留 `ILocalTextSyncSink` 接口，iPhone 同步在用。`NativeCapturePipeline.h` 中「Text sinks (iPhone / phone HTTPS)」的注释改为只写 iPhone。
- 删除后全文搜索 `mobile-sync|mobile-pair|MobileSync.key|daste-mobile`，确认没有残留；构建和相关测试通过。
- 已在本机运行过 `--mobile-pair` 的用户，`%LOCALAPPDATA%\Daste\MobileSync.key` 可能还在：不要自动删除，在文档里写明可以手动删。

### P1-1 用户态 TCP 协议栈加固（`DK/Sync/AppleUserspaceTcp.cpp`）

Daste 自己写的协议栈功能很少。CopiaGo 用的是 jktcp 并打了一长串补丁（`copiago-rs/vendor/jktcp/PATCHES.md`），可以逐条对照：

| 问题 | Daste 现状 | 建议 |
|---|---|---|
| 保活探测 / 乱序段不回 ACK | 只对带数据的段回 ACK | 见 P0-2 |
| 连接关闭 | `close()` 发出 FIN 后立刻把连接从表里删掉，手机随后发来的 FIN/ACK 会被当作未知连接，回 RST | 保留 FIN_WAIT/TIME_WAIT 状态直到对方确认，或至少不对刚关闭的四元组回 RST |
| RST 处理 | 收到 RST 直接重置，不检查序号 | 按 RFC 5961：序号恰好等于 `rcvNxt` 才重置，窗口内其他序号回 challenge ACK，窗口外忽略 |
| 重传 | 没有重传和超时（外层是可靠的 TLS/TCP，正常情况下不会丢包） | 至少给 SYN 和 FIN 加超时与重试；长期可以参考 CopiaGo 补丁中的 RTO |
| 窗口 | 16 位窗口，不支持窗口缩放；接收缓冲满时直接丢弃多出的数据 | 大文本/图片场景需要窗口缩放和正确的窗口更新 |
| `connect()` 阻塞 | 握手是同步等待的 | CopiaGo 补丁把握手改为非阻塞，避免一条慢握手卡住其他连接 |
| MSS | 已发送 MSS 选项 | 注意 CopiaGo 的结论：Wi-Fi 隧道保留上游行为，仅 USB 通告本地 MSS |

验收：`apple_userspace_tcp_test` 补充保活探测、乱序段、RST 序号、关闭握手的用例；真机上 10 分钟稳定性测试通过。

### P1-2 断线重连调度（`WindowsIPhoneClipboard::runCoordinator` / `runOneSession`）

- **现状**：每次重连都先做 4 s mDNS 发现，失败后再用 `lastEndpoint` 缓存；退避从 1 s 翻倍到 10 s；会话持续 5 s 以上才把退避重置为 1 s。**身份校验失败（`deviceIdentityMismatch`）后也只是退避 10 s，然后一直重试**，既不停下也不提醒用户。
- **CopiaGo 的做法**（`connection.rs`、`wifi_connect.rs`）：
  - 曾经成功过的无线会话断开后，约 1 s 快速重试一次；之后普通重试间隔 4 s。
  - 连续 6 次找不到设备后，判定手机已离开，停止盲目重试，改为**等手机的 mDNS 广播**，再加 30 s 的保底定时器。
  - 发现和拨号同时进行；多个地址每隔 250 ms 错开拨号，每个地址 4 s 超时，总超时 10 s；只有一个连接可以占用配对记录做握手。
  - 监听 Windows 的电源恢复（`Resumed`，会话必定已断，立即重连）和网络变化（`NetworkChanged`，会话可能还在，先检查）。
  - 区分并提示两种网络问题：「当前 Wi-Fi 中未发现这台 iPhone」，和「发现了 iPhone 但连不上」（常见于开启了客户端隔离的校园网、公司网和公共 Wi-Fi，建议改用热点或数据线）。另外提示电脑上的 VPN 或代理 TUN 模式可能拦截局域网连接。
- **方案**：按上面实现；身份校验失败时**停止重试**，提示用户重新配对（这是安全要求，绝不能静默降级）。
- **验收**：关闭再打开手机 Wi-Fi、电脑睡眠后唤醒、手机离开再回来，这几种情况都能自动恢复，并记录恢复耗时。CopiaGo 的参考数据：短断线约 3 s 恢复，关开 Wi-Fi 约 21 s（含手机关闭 Wi-Fi 的时间）。

### P1-3 剪贴板读写的并发与正确性

- **现状**：每次 `PULL`/`SET` 都新建一条内部 TCP 连接并重新做 XPC 握手，且共用一把互斥锁（`pasteboardRpcMutex_`）。读和写串行执行，一次慢的读取会拖慢推送。
- **CopiaGo 的做法**（`pasteboard.rs`）：分成四条互不等待的通道：读（轮询和通知，按顺序）、写（推送，按顺序）、下载、上传。用一个计数器记录推送次数：如果一次读取开始后，期间有推送完成，这次读到的内容就作废，避免把用户刚从电脑发过去的内容又写回电脑。
- **方案**：至少把读和写分开；补上「读取期间发生了写入就丢弃读取结果」的规则。现有 120 s 哈希防回环可以保留。
- **验收**：两边快速交替复制 20 次，不出现回环、旧内容覆盖新内容、丢失。

### P1-4 常驻诊断

- 现在只有临时的环境变量开关。参考 CopiaGo：常驻、脱敏、分类的诊断日志，记录会话结束原因（socket / TLS / 握手阶段 / 通知流关闭 / 手机响应异常）、各阶段耗时、重连次数。界面上提供「复制诊断信息」。
- 不得记录剪贴板正文、密钥、配对数据、设备标识、手机响应原文（AGENTS.md 同步安全要求）。

### P2-1 首次配对流程（目前全靠命令行）

现在的流程：用户要自己知道依次执行 `--iphone-pair-usb` → 开启开发者模式 → （手动装 DDI）→ `--iphone-sync`，每一步只弹一个 MessageBox。

参考 CopiaGo 的「连接 iPhone」四步引导，建议做成一个原生向导窗口（Win32/Direct2D，遵守 AGENTS.md 的 UI 约束）：

1. **环境检查**：Windows 版本；Apple 设备连接组件（Apple Mobile Device Service，或 Microsoft Store 版 Apple Devices）。缺少或异常时给出可点击的修复：
   - 安装组件（winget，或打开 Microsoft Store / Apple 下载页）；
   - 修复服务（需要管理员授权：启动或重启服务，恢复为自动启动）；
   - 修复驱动（`pnputil` 重新安装 `appleusb.inf`）；
   - Store 版 Apple Devices 未运行时，提示打开它；
   - 端口 27015 被占用时，指出是哪个程序；
   - 电脑完全检测不到 iPhone 时，提示更换数据线或接口。
2. **连接与信任**：提示插线、解锁、点「信任」。只信任目标设备（按序列号选择），旁边充电的 iPad 等不影响。
3. **系统与开发者模式**：读取 iOS 版本，**低于 17.4 直接提示先升级**（RemotePairing 从 iOS 17 起才有，CopiaGo 要求 17.4）。设置里还没有「开发者模式」开关时，通过 USB 让开关出现（CopiaGo 的 `connection.rs` / `connection/native.rs` 中 `reveal_developer_menu`；底层一般是 AMFI 服务，实现前请先核实），再引导用户在手机上开启并重启。
4. **配对**：Pair-Setup，固定设备 Ed25519 公钥，打开 `EnableWifiConnections`，**不要**请求 `createRemoteUnlockKey`（CopiaGo 的结论：用不到，存着只会增加风险）。并发配对要串行化。
5. **准备开发者服务**：见 P0-1，显示下载和签名进度。
6. **完成**：提示拔线，等状态变成「已连接（无线）」，引导用户在手机上复制一次做验证。

每一步失败都要说明**原因**和**下一步该做什么**，不要只给错误码。

### P2-2 日常使用的简化

| 现在 | 建议 |
|---|---|
| 必须用 `--iphone-sync` 参数启动独立面板 | 配对后保存设置，Daste 正常启动（含开机自启）时自动在后台连接 |
| 结果只有 MessageBox | 托盘状态：已连接（无线/USB）、正在重连（3 s 内不提示，避免闪烁）、未发现手机、发现但连不上，并附带下一步建议；提供「继续连接」按钮 |
| `--iphone-allow` 默认 `*` | 在设置页做开关：双向同步各自开关、来源应用白名单/黑名单、「包括密码管理器复制的内容」（**用户已决定：默认开启，同步到手机**，见下方说明） |
| `--iphone-forget` | 设置页「忘记此 iPhone」 |
| 升级后要不要重配 | 保证配对记录格式向前兼容，升级后无需插线（CopiaGo 的承诺） |
| 两套方案并存：快捷指令 HTTPS（`docs/MOBILE_CLIPBOARD.md`）和 CoreDevice | **用户已决定：只做 CoreDevice，快捷指令方案不做了**，清理见 P0-4 |

**用户决定（2026-12-18）：密码管理器复制的内容要同步到手机。**

- 现状：`NativeCapturePipeline.h` 中，带 Windows 剪贴板隐私标记（`CanIncludeInClipboardHistory`、`CanUploadToCloudClipboard`、`ExcludeClipboardContentFromMonitorProcessing`，判断在 `Win32AutoCaptureHandoff.h` 的 `autoClipboardPrivacyExcluded()`）的内容，不会交给手机同步。密码管理器通常会设置这些标记，所以目前不发。
- 要改成：对**纯文本手机同步**这一路，隐私标记不再阻止发送。新增设置项「包括密码管理器复制的内容」，默认开启，可以关闭（与 CopiaGo 一致）。
- 保持不变：
  - 带隐私标记的内容仍然**不写入 Daste 本地历史**，也不进其他多设备同步。
  - 来源程序不明（`uncertainOwner`）和手动保存的规则不变。
- 测试：在 `ClipboardCaptureCoordinatorTest` 中，把「隐私标记优先于部分捕获」那条断言改成按设置项分两种情况断言；真机用常用的密码管理器复制一次验证（没测就写 NOT RUN）。
- 文档：更新 `docs/IPHONE_COREDEVICE.md`，并在设置页说明里写清楚这个默认行为。

### P2-3 功能范围（之后再做）

- 图片（PNG/JPEG/HEIC）、文件（CopiaGo：手机 → 电脑自动，单文件最大约 4 GB；电脑 → 手机通过快捷指令保存）。
- 历史记录中区分来自手机的条目。
- USB 连接时也走同一套同步（CopiaGo 支持 USB 回退）。

---

## 3. CopiaGo 对照速查

| 主题 | CopiaGo 文件 |
|---|---|
| DDI 固定哈希与镜像 | `copiago-rs/crates/copiago-ddi/src/download/pinned.rs`、`download.rs` |
| DDI 签名与安装 | `copiago-ddi/src/setup.rs`、`setup/mount/cryptex.rs`、`setup/signing.rs` |
| USB 配对、iOS 版本检查、EnableWifiConnections | `copiago-device/src/usb/pairing.rs`、`usb.rs` |
| 无线握手 | `copiago-device/src/wifi.rs`、`wifi/record.rs`、`wifi/record/identity.rs` |
| 多地址错峰拨号 | `copiago-device/src/wifi_connect.rs` |
| 重连调度、电源/网络信号、用户提示文案 | `copiago-device/src/connection.rs` |
| 剪贴板读写分道、2 s 轮询、通知订阅 | `copiago-device/src/pasteboard.rs`、`pasteboard/rsd.rs` |
| mDNS 发现（Windows） | `copiago-device/src/discovery/windows.rs` |
| 用户态 TCP 补丁清单 | `copiago-rs/vendor/jktcp/PATCHES.md` |
| 无线重连实测方法与数据 | `copiago-rs/docs/qa/windows-20261217-reconnect.md` |
| 安装、修复组件的用户文案 | `README.zh-CN.md`「连接遇到问题」 |

---

## 4. 建议的执行顺序

1. P0-3（构建能跑通 + 依赖问题写进文档），否则后面每一步都可能踩到假失败。同时做 P0-4（删除快捷指令方案），在第一次提交前完成，免得把要删的代码提交进历史。
2. P0-2（保活 ACK + 2 s 兜底轮询）：改动小、收益大，单元测试加真机 10 分钟测试即可验证。
3. P0-1（DDI 自动准备）。
4. P1-2、P1-1、P1-3、P1-4。
5. P2-1、P2-2：先出交互设计草图，和用户确认后再实现。

每完成一项：更新 `docs/IPHONE_COREDEVICE.md` 的验证状态，补单元测试，真机部分没测就写 NOT RUN。

## 5. 不要做的事

- 不要把 DDI 文件、配对记录、诊断原文提交到 git。
- 不要在日志里写剪贴板内容、密钥、配对数据、设备标识或手机响应原文。
- 身份校验失败时不要静默降级或自动重新配对。
- 不要引入 Electron、WebView2、Qt、.NET 等大型 UI 运行时（AGENTS.md）。
- 借用 CopiaGo 代码时保留署名和 GPL-3.0 许可证说明；`idevice`、`jktcp` 是 MIT 许可证，也要保留各自的许可证文本。
