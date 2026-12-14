# Daste Alpha 194 · Windows x64

**预发布版。** 如果「检查更新」仍显示 Alpha 193，说明新版本尚未开放自动更新，请等升级验收通过后再更新。

## 连接 AI 客户端

- 在托盘的 **AI 连接 (MCP)** 中，首选「MCP 服务 (HTTP) → 启动」，再打开「客户端配置」。默认仅在本机提供 Streamable HTTP，地址为 http://127.0.0.1:38473/mcp。启动后，本机 STDIO 也可用；只需 STDIO 时可单独启动。普通重启后两者都关闭。
- 地址和令牌分开填写。只向可信客户端提供令牌；勿贴到聊天、日志或网址。停止两项服务会撤销当前访问。局域网或 Tailscale 连接需要另行配置受信任的 HTTPS 代理与访问控制，不能直接把本机端口暴露到网络。详见[接入与停用](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.194/docs/MCP_CLIENT_SETUP.md)。
- 服务开启不等于授权读取内容。客户端提出请求后，你须自行选择一张卡片并逐次批准。每次只交付一段选中的纯文本或一张最长边不超过 256 像素的 PNG 预览。默认拒绝，不自动读取历史列表、不截屏、不写入剪贴板或修改设置。收到内容后，客户端如何处理由客户端决定。[工具及限制](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.194/docs/MCP_DIAGNOSTICS.md)

## 更新与回退

先退出连接中的 MCP 客户端，备份历史和配置。安装版在「检查更新」确认目标为 **Alpha 194** 后选择「下载并安装」。便携版将 **Daste-alpha194-win-x64.zip** 解压到新目录。首次从 Ditto 或 Alpha 185 及更早版迁移，请先看[迁移说明](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.194/docs/RELEASE_ALPHA186.md)。

保留 [Alpha 193](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.193) 与 [Alpha 192](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.192)。如需回退，请退出新版，在独立目录使用旧版和备份副本，不要直接降级覆盖。

本次未在真实局域网或 Tailscale 双机环境、安装了 Word 和 Excel 的用户桌面、物理 HDR 屏幕上完成验收。此说明不代表上述场景已通过。
