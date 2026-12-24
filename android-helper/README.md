# 安卓剪贴板同步：第一步验证（免装 app）

在电脑和安卓手机之间双向传文字，手机上不装 app。这是验证用的小工具，**还没有接进 Daste**，也没有真机结果。

做法：手机打开系统自带的“无线调试”，电脑把一个小程序放进手机的临时目录并启动，它以系统 shell 身份读写剪贴板。停止时会删掉。

## 需要什么

- 安卓 11 或更新的手机，和电脑在同一个 Wi-Fi。HarmonyOS NEXT（鸿蒙 5 起）不能用。
- 电脑上有 Python 3.9 或更新版本，和 Google 官方的 [platform-tools](https://developer.android.com/tools/releases/platform-tools)（里面有 adb）。`sync` 只能在 Windows 上运行。

## 第一次连接

1. 手机：设置 → 关于手机，连点“版本号”7 次，打开开发者选项。
2. 开发者选项里打开“无线调试”，点进去，选“使用配对码配对设备”。
3. 电脑：`adb pair 手机显示的IP:配对端口`，输入配对码。
4. 电脑：`adb connect IP:端口`。这里用“无线调试”主页面上的端口，和配对端口不同。
5. `adb devices` 里显示 `device` 就好了。

读写失败时，先看开发者选项里有没有这些开关：

- 小米 / 红米：打开“USB 调试（安全设置）”。
- OPPO / 一加 / realme：打开“禁止权限监控”。

## 运行

在仓库根目录：

```
python android-helper/probe/clip_probe.py check      看这台手机允许什么
python android-helper/probe/clip_probe.py sync       双向同步文字，Ctrl+C 停止
python android-helper/probe/clip_probe.py stress     连发 50 条到手机并逐条核对，会改掉手机剪贴板
python android-helper/probe/clip_probe.py reenable   测试无线调试被关后能否自动打开
python android-helper/probe/clip_probe.py clean      意外中断后清理手机
```

`adb` 不在 PATH 里时加 `--adb 路径`；连了多台设备时加 `--serial 设备名`。

正常退出会自动停掉并删除手机上的小程序。不再使用时，请关闭“无线调试”，并在“已配对的设备”里删除这台电脑。

`check` 里最要紧的几行：

- `read_in_background`：系统是否允许在后台读剪贴板。
- `suppress_read_toast`：是否能不弹“已粘贴”提示。
- `write_secure_settings`：是否可能自动重新打开无线调试。

## 范围与安全

- 只传纯文字，每条最多 64 KiB。图片和文件只提示类型，不传。
- 手机上的剪贴板内容如果标了“敏感”，照样同步，屏幕上会注明。
- Windows 上带有“不要记录”标记的复制（比如密码管理器）不会发到手机。
- 从手机收到的文字也带这个标记，所以不会进入 Daste 历史。
- 屏幕和日志只显示长度和状态，不显示内容。
- 无线调试由系统加密。小工具另外每次生成一个随机密钥，双方互相核对后才传内容；密钥不出现在命令行里。
- 无线调试权限很大：配对过的电脑能控制手机。不要在公共 Wi-Fi 上开。

## 测试状态

| 项目 | 状态 |
| --- | --- |
| 编译手机端小程序（安卓 17 类库，最低安卓 11） | 通过 |
| 协议测试：双向、大小限制、断线重连、防回环、身份核对 | 通过（电脑上，剪贴板和手机是模拟的） |
| 启动、停止、清理流程 | 通过（模拟的 adb） |
| Windows 剪贴板读写 | NOT RUN（调用参数只用模拟库查过） |
| 任何真手机或模拟器 | NOT RUN |
| 息屏、换 Wi-Fi、重启后的恢复 | NOT RUN |
| `reenable` 自动重开 | NOT RUN |

## 真机要看什么

1. `check`：三项权限各是什么。
2. `stress`：50 条是否全部存入，变化通知（change events）是不是 0。
3. `sync`：两边各复制几次，包括中文、换行、表情；手机息屏 10 分钟后再试。
4. 记下手机弹了什么提示。
5. `reenable`：结果是 `worked` 还是 `refused`。

## 开发

```
python android-helper/build.py             需要 Android SDK 和 JDK，生成 dist/daste-clip.jar
python android-helper/test/test_probe.py   需要 JDK 9 或更新版本
```

接进 Daste 时，还要改 `docs/PLATFORM_SYNC_CONTRACT.md`：它现在写着安卓不走特权后台读取、收到内容不写系统剪贴板，和这条路线冲突。

`ShellContext.java` 的做法来自 [scrcpy](https://github.com/Genymobile/scrcpy)（Apache-2.0，许可证在 `LICENSES/`），文件头有说明。其余代码按仓库的 GPL-3.0 发布。
