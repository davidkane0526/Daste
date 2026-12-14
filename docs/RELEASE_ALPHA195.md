# Daste Alpha 195 · Windows x64

**预发布版。** 如果「检查更新」仍显示 Alpha 194，说明新版本尚未开放自动更新，请等升级验收通过后再更新。

## 经自己的服务器同步

- 两台电脑不在同一局域网、也不用 Tailscale 时，可以都连到你自己的服务器，由服务器把两条连接接在一起。服务器只做盲转发：原有的双向证书 TLS 在两台电脑之间端到端运行，服务器看不到剪贴板内容，也不保存任何数据。
- 服务器端程序在源码的 `server/relay` 目录，Ubuntu 上运行 `sudo sh install.sh` 即可安装为系统服务（默认端口 7443），并生成访问密钥。云服务商的防火墙需放行该端口。
- 在 Daste 的「同步设置 → 添加设备」中先打开「中转服务器设置」，填服务器地址、端口和访问密钥；再选「创建经服务器的邀请」，把以 `DASTE3|` 开头的邀请码私下发给另一台电脑。邀请码含访问密钥，请当作密码保管。详见[部署与使用](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.195/docs/RELAY_SERVER.md)。
- 局域网和 Tailscale 同步方式不变。

## 更新与回退

先退出连接中的 MCP 客户端，备份历史和配置。安装版在「检查更新」确认目标为 **Alpha 195** 后选择「下载并安装」。便携版将 **Daste-alpha195-win-x64.zip** 解压到新目录。经服务器同步需要两台电脑都更新到 Alpha 195。首次从 Ditto 或 Alpha 185 及更早版迁移，请先看[迁移说明](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.195/docs/RELEASE_ALPHA186.md)。

保留 [Alpha 194](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.194) 与 [Alpha 193](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.193)。如需回退，请退出新版，在独立目录使用旧版和备份副本，不要直接降级覆盖。

经服务器同步已在自动测试中用本机中转程序验证配对和同步，但尚未在两台真实电脑经真实服务器的环境中验收。本次也未在真实局域网或 Tailscale 双机环境、安装了 Word 和 Excel 的用户桌面、物理 HDR 屏幕上完成验收。此说明不代表上述场景已通过。
