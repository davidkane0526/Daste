# Daste Alpha 196 · Windows x64

**预发布版。** 如果「检查更新」仍显示 Alpha 195，说明新版本尚未开放自动更新，请等升级验收通过后再更新。

## 来源软件名

- 卡片上的来源软件改为显示 Windows 登记的程序名，例如 Google Chrome、Microsoft Word；中文软件显示其中文名称。取不到登记名时，显示首字母大写的文件名，例如 Snipaste。
- 程序名在复制时记录到本机历史库，不随同步发送。旧卡片在你下次从该软件复制后显示新名称。

## MCP 访问 Token 有效期

- 在「AI 连接 (MCP) → 访问 Token」中，HTTP 关闭时可选择有效期：仅本次运行、1 天、7 天、30 天或不限（默认）。
- 有效期内重新启动 HTTP 或重启 Daste 会沿用同一个 Token，客户端无需重新配置。Token 用 Windows DPAPI 加密后保存在本机，只有当前 Windows 用户能解开。到期后服务端拒绝该 Token，下次启动会生成新的。
- 要立即作废，在服务运行时点「访问 Token → 更换」。HTTP 服务仍需每次运行手动启动；读取选中内容仍需逐次确认。

## 更新与回退

先退出连接中的 MCP 客户端，备份历史和配置。安装版在「检查更新」确认目标为 **Alpha 196** 后选择「下载并安装」。便携版将 **Daste-alpha196-win-x64.zip** 解压到新目录。已配对的同步设备在更新后保留；经服务器同步需要两台电脑都是 Alpha 195 或更新。首次从 Ditto 或 Alpha 185 及更早版迁移，请先看[迁移说明](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.196/docs/RELEASE_ALPHA186.md)。

保留 [Alpha 195](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.195) 与 [Alpha 194](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.194)。如需回退，请退出新版，在独立目录使用旧版和备份副本，不要直接降级覆盖。

来源软件名尚未在装有万兴PDF 等中文软件的用户桌面上验收。经服务器同步尚未在两台真实电脑经真实服务器的环境中验收；本次也未在真实局域网或 Tailscale 双机环境、安装了 Word 和 Excel 的用户桌面、物理 HDR 屏幕上完成验收。此说明不代表上述场景已通过。
