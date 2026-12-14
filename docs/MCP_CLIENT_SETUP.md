# 让 AI 连接正在运行的 Daste / Connect an MCP client

本文对应含双传输功能的源码。旧版 Alpha 193 只有本机 STDIO 诊断，不会因阅读本文而获得 HTTP。**默认关闭，普通重启后仍关闭。** 不需要单独启动另一份 Daste 主程序。

## 推荐：同一台电脑使用 Streamable HTTP

1. 右键 Daste 托盘图标 → **AI 连接 (MCP)** → **MCP 服务 (HTTP) → 启动**。确认仅本次运行开启。默认监听 `127.0.0.1:38473`，同时启用本机 STDIO。
2. 进入 **客户端配置 → Streamable HTTP**。支持手动填写的客户端：名称填 `daste`，地址点「复制地址」，选择 Bearer 认证，在 Token 字段只粘贴「复制 Token」的内容。若客户端只接受 HTTP 标头，名称是 `Authorization`，值是 `Bearer ` 加 Token。不要把 Token 放进 URL。
3. 也可以点「复制 JSON 配置」或「复制 Codex TOML」，确认后只粘贴到**本机私密用户设置**。JSON 仅适用于使用 `mcpServers` 的客户端；已有配置时合并 `daste` 这一项，不要覆盖其他服务。Codex 使用用户 `~/.codex/config.toml` 的 `[mcp_servers.daste]`；已有同名表时替换而非重复添加。保存并重启客户端。
4. 在客户端中发出「**请调用 Daste 的 daste_status，只告诉我 bridge 的实际值。**」应为 `live`。能列出工具或显示“就绪”不等于客户端已经成功调用。状态页显示 HTTP 会话/在途请求数和近 30 秒内是否成功回复过诊断工具，不是人数、身份或永久连接证明。

本机地址默认是 `http://127.0.0.1:38473/mcp`。这里是 Streamable HTTP，不用在末尾添加 `/sse`。如果端口被占用，先停服务，修改「本机端口」（1024–65535）再启动，重新复制配置。

**不要把含 Token 的配置粘到 AI 对话、终端命令、共享仓库或云文档。** 其他本机应用有可能读取系统剪贴板。Daste 在复制前写入隐私标记，防止自己的自动收录与同步；若剪贴板仍是这一次复制的私密内容，约 60 秒后尝试清除。停止、更换 Token 或退出会撤销授权，不能撤回已经发给客户端的数据。点「访问 Token」可设有效期：仅本次运行、1 天、7 天、30 天或不限（默认）。有效期内重新启动 HTTP 或重启 Daste 会沿用同一个 Token，客户端无需改配置；Token 用 Windows DPAPI 加密后保存在本机历史库，只有当前 Windows 用户能解开。到期后下次启动会换新 Token；要立即作废，在运行时点「访问 Token → 更换」。HTTP 服务仍需每次运行手动启动。其他用户若共用同一 Token，就具有同样的访问权限。

## 备用：本机 STDIO

同一台 Windows、同一登录与权限级别、同一路径的 Daste.exe。只用 STDIO 时单独打开「本机 STDIO」，不需要 HTTP、端口或 Token。打开「客户端配置 → STDIO」，分别复制「命令」和「参数」到客户端，或使用同页生成的 JSON / TOML。命令是当前进程的完整路径（无需再加外层引号），唯一参数是 `--mcp-stdio`；移动程序后重新复制。

```json
{"mcpServers":{"daste":{"type":"stdio","command":"C:\\Apps\\Daste\\Daste.exe","args":["--mcp-stdio"]}}}
```

示例路径必须替换。客户端会拉起 STDIO 适配进程，连接已有主窗口，不再创建历史库或第二个业务实例。已有的 `--mcp-diagnostics` 仍只开启当前进程的本机共享，不启动 HTTP。关闭 HTTP 主开关会同时关闭 STDIO；若只需本机通道，可再单独启用。

## 已有局域网或 Tailscale HTTPS 代理

在关闭 HTTP 时点「监听地址」，选择局域网或 Tailscale，输入 HTTPS 主机名和可选的外部端口，不要填协议、路径或凭证。例如 `pc.local:443` 或 `pc.tailnet.ts.net`。启动时核对本机端口与对外地址并单独确认。复制界面生成的是所选模式的地址与 Token；本机也需使用该 HTTPS 地址，或者用 STDIO。

- Daste 本身**始终只监听 IPv4 回环**。远程模式需要你在同一台电脑上已有可信 HTTPS 反向代理、受信任证书及访问限制。它不会安装代理、修改防火墙或检测远程可达性，不是裸局域网 HTTP 监听。仅安装 Tailscale 不等于已配置代理。
- 代理仅转发精确的 `/mcp` 到 `http://127.0.0.1:<本机端口>/mcp`，保留 Authorization 与 MCP 标头。不要记录请求头或正文。转发前剥离外部传入的代理标头；用已验证的 TLS 请求信息覆盖 `Host` 和 `X-Forwarded-Host`（与配置的 HTTPS 主机及非默认端口一致）、`X-Forwarded-Proto: https`、`X-Forwarded-For`（单个真实客户端 IP 地址）。不接收转发地址链、Via、Forwarded 或 URL 改写标头。
- 局域网模式要求私网 IPv4 或 `.lan`、`.local`、`.home.arpa`、`.internal` 主机名，来源为 RFC 1918 私网 IPv4 或非 Tailscale 的 IPv6 ULA。Tailscale 模式要求设备与尾网名称组成的 `.ts.net` 地址，来源为 `100.64.0.0/10` 或 `fd7a:115c:a1e0::/48`。不是任意公网、Funnel、免认证或跨域浏览器入口。
- 托管网页访问不了你电脑的 `127.0.0.1`，也不能直接启动本机 STDIO。请选择明确支持该传输方式、私有网络可达、支持所需认证头的客户端。遇到 401 请更新 Token；403 检查主机、来源、HTTPS 与代理；405 确认客户端使用 Streamable HTTP 而非旧的 SSE 端点。

## 分享单条内容：短文本或图片预览

先让客户端调用 `daste_status`，再调用 `daste_read_selected_text`（参数均为 `{}`）。在最多 20 秒内，右键一条自己刚复制的短纯文本卡片，点「仅向 AI 分享这条文本」，核对来源后确认。测试可复制 `Daste MCP selected sample`。不需要分享时拒绝、等它过期，或在设置中取消待处理请求。不要批准不是你主动发起的请求。

图片或手动复制的截图：先让它调用 `daste_status`，再调用 `daste_read_selected_image`。右键本人已有的图片卡片 →「仅向 AI 分享图片预览」。只发送界面中这张图的白底 SDR 预览，最长边 256 像素，不取原图、文件路径、透明隐藏颜色或图像元数据。**不会读取正在显示的屏幕**。仅限可验证为本机、格式完整且可分享的 PNG/DIB 卡片；混入其他格式、来源无法验证或带隐私限制时会拒绝。

默认拒绝，不会自动发送最近内容或整段历史。每次重试先重新调用状态工具。限制、工具参数、返回结构及资源见 [MCP 工具和资源](MCP_DIAGNOSTICS.md)。

## English quick start

Tray → **AI connection (MCP)** → **MCP over HTTP → Start**, then **Client setup**. Copy the URL and Bearer token into a trusted client, or use the generated private JSON / Codex TOML. Never paste credentials into a chat. Save, restart the client and call `daste_status` with `{}`: check for `bridge: "live"`. A ready service is not proof of a connection. Multiple clients share the same running app. Stop to disconnect; rotate to revoke the token. Click **Access token** while HTTP is off to choose its lifetime: this run only, 1, 7 or 30 days, or no limit (default). Within that lifetime a restart reuses the same token, stored DPAPI-protected for the current Windows user, so clients keep working. HTTP still has to be started each run.

For same-machine STDIO use **Local STDIO** and the displayed executable with one argument, `--mcp-stdio`. No URL or token is needed. LAN/Tailscale requires a separately configured, restricted HTTPS proxy on the same machine. Daste never binds to all interfaces or enables a public service.

Client configuration references: [OpenAI MCP and TOML](https://learn.chatgpt.com/docs/extend/mcp), [VS Code / Copilot configuration formats](https://code.visualstudio.com/docs/agents/reference/mcp-configuration). These are format references, not claims that each product or web account has been tested.
