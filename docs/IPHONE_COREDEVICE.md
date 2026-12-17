# iPhone CoreDevice 无线同步架构与验证状态

Daste 采用**纯 C++20** 原生协议栈实现免快捷指令的 iPhone <-> Windows 同一局域网双向剪贴板自动同步：
- USB 一次性建信阶段仍复用同目录的 `idevice_ffi.dll`（`lockdownd` 开启 Wi-Fi 连接并通过 `core_device_proxy` 转发隧道 TCP 流），在其上由 Daste 原生 `UserspaceTcpStack` + `RemoteXpcSession` + `AppleRemotePairingClient` 完成 Pair-Setup M6 签名验证与公钥固定。
- 无线重连、身份校验、TLS-PSK 隧道与剪贴板服务 **完全使用纯 C++20 + Windows 原生 API（`bcrypt.dll`、`crypt32.dll`、`ws2_32.dll`、`dnsapi.dll`）**，不依赖 OpenSSL 或额外 Rust 运行时。

## 配对记录与无线身份校验

1. `--iphone-pair-usb` 将 USB 配对所得数据保存为 DPAPI v2 记录（`%LOCALAPPDATA%\Daste\iPhonePairing.dpapi`）：
   - `hostIdentifier` / `hostPublicKey` / `hostPrivateKey`
   - `deviceIdentifier` / 固定的 **设备 Ed25519 长期公钥 (`devicePublicKey`)**
   - 无线发现密钥 `altIRK`（用于 mDNS `_remotepairing._tcp.local.` `authTag` 校验）
2. 无线建连执行严格的 Pair-Verify 校验：
   - 仅当 Pair-Verify M2 解密后的 `peerId == deviceIdentifier` 且 Ed25519 签名对 `(yPub || peerId || xPub)` 验签通过时，才发送 M3 并建立 TLS 1.2 PSK (`0x00AF`) CDTunnel。
   - 若检测到旧版 v1 配对记录（缺少设备公钥）或签名/身份不匹配，立即中止并提示通过 `--iphone-forget` 与 `--iphone-pair-usb` 重新 USB 配对，绝不静默降级或自动重配对。

## 常用 CLI 命令

- `Daste.exe --iphone-probe`：检查本机 Apple 连接服务、USB 信任状态及 CoreDevice/Pasteboard 可用性。
- `Daste.exe --iphone-pair-usb`：通过 USB 完成 v2 配对并固定设备 Ed25519 公钥。
- `Daste.exe --iphone-discover`：基于 `altIRK` 进行同局域网 mDNS `_remotepairing._tcp.local.` 发现。
- `Daste.exe --iphone-wifi-verify [<ip[:port]>]`：在不开启面板的情况下验证无线 Pair-Verify、TLS-PSK CDTunnel、RSD 握手及 `pasteboardservice` / `notification_proxy` 服务可达性。
- `Daste.exe --iphone-sync [<ip[:port]>] [--iphone-allow <exe;exe|*>]`：启动 Daste 独立面板并开启同一 Wi-Fi 免快捷指令双向剪贴板同步（默认允许本机所有应用 `*`；含 120 秒 SHA-256 防回环窗口与系统剪贴板防上传/防重采标记，自动跳过 Universal Clipboard 错误码 `26006`）。
- `Daste.exe --iphone-forget`：清除已保存的 iPhone DPAPI 配对记录。

## 验证状态

- 纯 C++20 密码学（ChaCha20-Poly1305、X25519、Ed25519、HKDF-SHA512、AES-CBC、SRP-3072）、TLV8/OPACK/XPC/HTTP2、RemotePairing（含 M6 验签与 M2 恶意公钥拦截）、TLS-PSK CDTunnel 及 Userspace IPv6/TCP 协议栈单元/离线测试：已由本机 CTest 覆盖。
- 物理 iPhone 真机（2026-12-18，拔掉 USB、手机解锁、同一 Wi-Fi）：
  - `--iphone-discover`：**通过**（找到与配对记录 `altIRK` 匹配的 mDNS 广播）。
  - `--iphone-wifi-verify` 首次运行：Pair-Verify 身份校验、TLS-PSK CDTunnel、RSD 握手**通过**，但 RSD 服务列表中**没有任何 `com.apple.coredevice.*` 服务**（含 `pasteboardservice`），结果为 `pasteboardUnavailable`。插回 USB 后 `--iphone-probe` 同样未公布剪贴板服务。原因：手机（iOS 27.0.1，开发者模式已开）**未安装开发者磁盘映像（DDI）**。
  - 用 idevice 参考工具 `idevice-tools cryptexd install-ddi` 安装 cryptex 格式 DDI（`com.apple.MobileAsset.DDI 27.2.52.0`）后：`--iphone-probe` **通过**；`--iphone-wifi-verify` **全部通过**（RSD 公布 85 个服务，含 `com.apple.coredevice.pasteboardservice`）。iOS 27 不接受旧的 Personalized 格式 DDI（`mobile_image_mounter` 返回 `BadBuildManifest`）。
  - **前提条件**：剪贴板服务依赖 DDI，手机每次重启后 DDI 会被卸载，需要重新安装。Daste 目前**没有**检测/安装 DDI 的逻辑，只会报告 `pasteboardUnavailable`。
  - 设置环境变量 `DASTE_IPHONE_RSD_TRACE=<文件路径>` 后运行 `--iphone-wifi-verify`，会把 RSD 公布的服务名（不含密钥或剪贴板内容）写入该文件，用于诊断。
- 同一 Wi-Fi `--iphone-sync` 双向剪贴板同步（2026-12-18，拔线，iOS 27.0.1，已装 DDI）：
  - iPhone → Windows：**通过**（手机复制后 Daste 收到剪贴板变化通知，读取文本并写入 Windows 剪贴板）。
  - Windows → iPhone：**通过**（记事本复制中文、换行、表情，约 80 ms 内 `SET` 成功，iPhone 可直接粘贴）。
  - 为此修复的问题：
    1. `AppleTlsPskTunnel::recvIpv6Packet` 原先不可续读：协议栈 50 ms 轮询时若只收到半条 TLS 记录/半个 IPv6 包，会被当作隧道错误并重置全部连接（Wi-Fi 下频繁发生，USB 下几乎不出现）。现改为把未完成的记录和包保留在缓冲区。
    2. 毫秒取整导致 `readSome` 正常超时被误判为 socket 错误，同样会关闭隧道。
    3. Win11 记事本附带的私有格式读不全时，整条记录被标记为部分捕获/仅本地，连纯文本也不发。现在纯文本同步只受隐私标记、来源不明和手动保存约束（见 `NativeCapturePipeline.h` 与 `ClipboardCaptureCoordinatorTest`）。
  - 已知问题：手机约每 30 秒关闭一次 `notification_proxy` 连接（隧道本身不断），Daste 约 2 秒内自动重连；重连空档内手机端的复制要等到下一次通知才会同步。未查明原因。
  - 诊断：`DASTE_IPHONE_SYNC_TRACE=<文件>` 记录同步各阶段名称与字节数；`DASTE_CI_CAPTURE_TRACE=1` 把捕获结果和手机同步准入原因写到 stderr。两者均不记录剪贴板内容、密钥或配对数据。
- 公网 Tailscale/DERP 中转：**NOT RUN**。
