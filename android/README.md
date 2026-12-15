# Daste 安卓客户端（实验分支）

和 Windows 版 Daste 互相同步剪贴板的安卓应用。Windows 端代码不需要任何改动：手机加入电脑生成的邀请码后，作为“连接方”接入现有的 LIVE 同步。

## 能做什么

- **收：** 电脑上复制的文字、图片自动进手机历史，点一下复制到手机。可在设置里打开“收到时直接放进手机剪贴板”（默认关闭）。
- **发：** 安卓 10 起后台应用读不到剪贴板，所以手机端用三种方式发送：应用里的“发送剪贴板”按钮、系统分享菜单里的“发送到电脑”、通知栏和快捷设置里的“发送剪贴板”。
- **连接：** 先试中转服务器（DASTE3 邀请码），再试 Tailscale/局域网直连（DASTE2 邀请码）。断线后自动重连。
- 一次只配对一台电脑。

## 和 Windows 的协议对应

协议层在 `protocol/`，是纯 Kotlin/JVM 模块，按下列头文件逐项实现：

| Kotlin | Windows 头文件 |
| --- | --- |
| `Invite.kt` | `DK/Services/PairingInvite.h` |
| `Pairing.kt` | `DK/Services/WindowsPairingInvite.h`（连接方） |
| `Relay.kt` | `DK/Sync/WindowsRelay.h`、`server/relay/daste_relay.py` |
| `Tls.kt`、`CertBuilder.kt` | `DK/Sync/SchannelHandshake.h`、`WindowsLocalCertificateStore.h` |
| `Wire.kt`、`Clip.kt`、`Channel.kt` | `DK/Sync/TextWire.h`、`ClipPayload.h`、`Frame.h` |
| `Live.kt` | `DK/Services/LiveSessionEngine.h`、`AutomaticSyncEngine.h`、`AutoPayloadPolicy.h` |

要点：TLS 1.2 双向认证，按整张证书 DER 的 SHA-256 固定对方；每条消息单独写一次，因为 Windows 每个 TLS 记录只读一条消息；含 `DASTE2|`/`DASTE3|` 的文字不会自动发送；收到的内容只进历史，不会再被自动发回。

PLATFORM_SYNC_CONTRACT.md 设想过安卓通过 NDK 复用 C++ 核心。这里改用 Kotlin 重写协议，并用 Windows 头文件编译出的字节样本（`WireCompatibilityTest`）锁定格式，避免引入 NDK 工具链。

## 测试

```
cd android
DASTE_PROTOCOL_ONLY=1 gradle :protocol:test
```

`EndToEndTest` 会启动仓库里的真实中转服务器 `server/relay/daste_relay.py`（需要 python3），跑通配对、文字和图片同步、证书不符和密钥错误等情况。两端都是这里的 Kotlin 实现，**不等于和真实 Windows 版联调**。

尚未验证（NOT RUN）：与真实 Windows Daste（Schannel）配对和同步、安卓真机或模拟器运行、Doze 省电模式下的长时间连接。

## 构建 APK

需要 JDK 17、Android SDK 35 和 Gradle 8.11 以上：

```
cd android
gradle :app:assembleDebug
```
