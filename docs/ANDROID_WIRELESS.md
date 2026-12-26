# 安卓手机剪贴板同步（免装 app）

电脑和一台安卓手机之间自动双向同步文字。手机上不装 app，用系统自带的“无线调试”连接。需要安卓 11 或更高版本；HarmonyOS NEXT（鸿蒙 5 起）不能用。

## 使用

1. 手机和电脑连同一个 Wi-Fi。
2. 手机：设置 > 关于手机，连点 7 次“版本号”，再到开发者选项里打开“无线调试”，点它的名字进去。
3. Daste：托盘菜单的“安卓同步”，或 设置 > 设备同步 > 手机剪贴板同步 > 安卓手机，点“连接安卓手机”。
4. 手机点“使用二维码配对设备”，扫 Daste 窗口里的码。

扫不了码时，手机改点“使用配对码配对设备”，把 6 位配对码填进窗口。网络把设备互相隔开（校园网、访客网络常见）时，还要填两个地址：配对画面上的地址，和“无线调试”主页面上的地址。

- 手机重启或换了 Wi-Fi 后，多半要重新打开“无线调试”，不用重新配对。
- 小米、红米要另外打开“USB 调试（安全设置）”；OPPO、一加、realme 要打开“禁止权限监控”。
- 从安卓 12 起，手机可能每次复制都提示“已粘贴”，可以在手机的隐私设置里关掉剪贴板访问提示。
- “断开这台手机”会停掉并删除手机上的小程序，前提是手机当时连着。

不能做的：图片和文件；同时连多台手机；手机关掉无线调试时自动打开它。从 iPhone 收到的内容不会再转发到安卓手机，反过来也一样。

## 工作方式

| 部分 | 文件 |
| --- | --- |
| 配对密钥（RSA-2048）与自签证书 | `DK/Sync/AdbKey` |
| 加密连接（TLS 1.3 客户端，只用 Windows 自带的加密函数） | `DK/Sync/AdbTls` |
| 配对（SPAKE2，绑定到加密连接） | `DK/Sync/AdbPairing` |
| ADB 连接：固定的 shell 命令和一条手机内部连接 | `DK/Sync/AdbConnection` |
| 启动手机端小程序、双向核对身份、传文字 | `DK/Sync/AndroidClipSession`、`android-helper/` |
| 在局域网找手机 | `DK/Services/WindowsAndroidDiscovery` |
| 重连、防回环、写剪贴板和历史、配对流程 | `DK/Services/WindowsAndroidClipboard`、`PhoneEchoGuard.h` |
| 同一次复制分别交给 iPhone 和安卓 | `DK/Services/PhoneTextSinks.h` |
| 设置页和连接窗口 | `DK/App/EmbeddedHistory/AndroidSettings`、`DK/UI/Renderer/AndroidSetupDialog.h` |

Daste 不带也不调用 adb.exe，不读取已安装的 adb 的密钥。小程序 `android-helper/dist/daste-clip.jar` 作为资源放进 Daste，连接后放到手机的 `/data/local/tmp/daste-<编号>`，以系统 shell 身份运行。它不安装，手机重启后就不再运行。

没有用 Windows 的 Schannel，因为配对要从加密连接里导出一把带结尾 0 字节标签的密钥，Schannel 会去掉那个字节。

## 安全

- 手机的证书每次启动都会变，不能证明身份。配对靠二维码或配对码里的密码；之后靠配对时交给手机的 32 字节随机密钥，双方互相核对后才传内容。
- 配对记录在 `%LOCALAPPDATA%\Daste\AndroidPairing.dpapi`，用当前 Windows 用户的 DPAPI 加密。
- 只接受加密的无线调试；旧的 5555 端口方式会被拒绝。
- 日志和诊断只有步骤名称和数量，没有剪贴板内容、密钥和配对码。
- 手机标为“敏感”的内容会写进 Windows 剪贴板，不写进历史。
- 电脑上密码管理器复制的内容是否发送由设置决定，发送时在手机上标为敏感。没设置过时跟随 iPhone 同步的选择。
- 配对过的电脑可以通过无线调试控制手机。不用时关掉“无线调试”，并在手机的“已配对的设备”里移除这台电脑。

## 测试

| 项目 | 状态 |
| --- | --- |
| 协议、密钥、加密连接，对照 OpenSSL | @PROTO@ |
| 安卓 11 到 17 模拟器：配对、错误密码、连接、双向传文字、断线补传、身份核对、清理 | @EMU@ |
| 防回环规则、二维码内容（用 ZXing 读回） | 通过 |
| Windows 上编译 | @WINB@ |
| Windows 上的加密、网络连接、配对记录、查找的启动和停止（手机由 Python 扮演） | @WINT@ |
| Windows 上打开设置页 | @WINU@ |
| 真手机：扫码、配对码、局域网查找、各品牌系统、息屏、换 Wi-Fi、重启 | NOT RUN |
| 连接窗口在真机屏幕上的显示、Windows 10 | NOT RUN |
