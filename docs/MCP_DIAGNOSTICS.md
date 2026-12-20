# Daste MCP：共用工具与只读授权

**以下接口自 Alpha 194 提供；旧版不会自动获得这些功能。** 首选 [Streamable HTTP，接入配置与本机开关](MCP_CLIENT_SETUP.md)。两种适配器都使用同一个进程内工具/资源注册表和业务逻辑。授权仅本次运行有效；开启服务不等于授权分享条目。只向你信任的客户端交付配置，令牌不能放在网址、命令行或日志里。不要将本机端口直接映射到公网。无受信任的加密代理时，不要把本机服务当作跨机器安全连接。

**旧版兼容性**：已发布的 Alpha 192 只有命令行 STDIO；Alpha 193 增加托盘和设置页，二者只提供四个诊断工具，不提供 HTTP、资源或内容分享。Alpha 191 没有此入口。安装版和便携版都使用原有 `Daste.exe`，无需另装服务、Python 或插件。

## STDIO 兼容入口

**命令行入口（含 Alpha 192）**

1. 退出托盘中的 Daste。确认准备使用的可执行文件来自可信构建，打开它所在目录的 PowerShell，正常权限运行：

   ```powershell
   .\Daste.exe --fresh --mcp-diagnostics
   ```

   这是正常的桌面程序，会使用现有独立历史和原来的捕获授权。`--fresh` 选择独立模式，不会清空历史。只想测试时，可以在**主程序**命令中加 `--profile-dir "C:\DasteTrial\Profile"`，用新的本机目录；这不能隔离系统剪贴板。不要在真实桌面自动粘贴测试内容。

2. 在可信任的本机 MCP 客户端中添加 **stdio** 服务。把下例路径改成**上一步同一文件的绝对路径**。不同客户端可能使用不同外层配置键。

   ```json
   {
     "mcpServers": {
       "daste": {
         "command": "C:\\Apps\\Daste\\Daste.exe",
         "args": ["--mcp-stdio"]
       }
     }
   }
   ```

   不要把两个参数合成一条命令。客户端只启动一个管道进程，它不打开主界面、不竞争剪贴板宿主锁、不初始化历史或日志、不运行更新器。它也不能启动诊断共享。手动双击或从普通控制台直接运行此参数不会建立 MCP 会话，输入和输出都必须是管道。

3. 让客户端调用 `daste_status`。只有 `bridge: "live"` 才有实时数据。可试：“先查 Daste 监听器和同步工作者状态，再查内存和句柄。区分观测与推测，不要读取剪贴板或修改设置。”

**没有菜单时关闭**：在托盘退出主程序，再不带 `--mcp-diagnostics` 正常启动。授权不写入设置，不随登录恢复。关闭 MCP 客户端连接会结束对应的管道进程，但不会替你关掉正在运行的主程序共享。更新或替换程序文件前，请先关闭 MCP 连接和主程序。

## 工具与资源

仅支持空参数对象 `{}`。每行是单一注册项，对应的 `tools/call` 和 `resources/read` 使用同一取值逻辑。除图片外，工具成功时给出 JSON 文本和 `structuredContent`，资源给出相同的 JSON 数据（`application/json`）。版本字段均为 `schemaVersion: 1`。调用分开采样，时间、计数可能变化。对同一条目重复调用也要重新批准。

| 工具 | 固定资源 URI | 结果 |
| --- | --- | --- |
| `daste_capabilities` | `daste://kernel/capabilities` | 静态能力和快照时限，不证明主程序在线。以 `access.transports`、`preferredTransport`、`selectedText` 等为准。为兼容旧诊断客户端保留 `transport:"stdio"`（已弃用，不标识当前连接）、`clipboardContent:false`（诊断不含正文）。 |
| `daste_status` | `daste://kernel/status` | 通道状态 `bridge`。仅实时样本提供版本、宿主状态、托盘可用性、样本年龄。 |
| `daste_health` | `daste://kernel/health` | 监听器状态和恢复次数。仅 `syncKnown:true` 时报告工作者数、在线数、是否活动及异常标志；在线不证明内容已送达。 |
| `daste_performance` | `daste://kernel/performance` | 运行时长（秒）、样本年龄（毫秒）。仅 `processKnown:true` 时报告：句柄数；工作集、峰值工作集、私有内存、私有工作集（MiB，向下取整；`privateWorkingSetMiB` 对应任务管理器的“内存”列，Windows 10 2004 之前为 0）；以及 Daste 自己持有的大小（KiB，向上取整）：当前页卡片缩略图 `cardPreviewKiB`、打开的预览图 `openPreviewKiB`、渲染位图缓存 `renderCacheKiB`。只有大小，没有内容。不是 CPU，也不是泄漏诊断。 |
| `daste_read_selected_text` | `daste://clipboard/selected-text` | 仅一次批准的一条本机纯文本；结果仅版本字段和 `text`。不返回条目 ID、来源、路径、时间或其他格式。 |
| `daste_read_selected_image` | `daste://clipboard/selected-image` | 仅一次批准的本机图片预览，包含你**之前已经截取并选中**的截图卡片。工具返回一份 `image/png` 图像块，结构数据给出版本、宽、高、`preview:true` 和 MIME 类型；资源返回同一 PNG 的 Base64 `blob`。 |

### 分享一条文字或一张图片预览

1. 向同一 Daste 发起 `daste_status`，确认 `bridge:"live"`。STDIO 同一管道进程及有会话的 HTTP 客户端需先成功读取实时诊断，随后在 30 秒内发起一次内容请求。仅握手或列出工具不算。无会话的 HTTP 请求以**当前通过鉴权的这个请求**为限，不能继承前一次的权限。
2. 调用 `daste_read_selected_text`、`daste_read_selected_image` 或读取上表对应资源。只在本人主动发起请求后，再在本机对准备分享的对应卡片操作并明确确认。默认拒绝，不会自动选择最近内容、自动弹窗或发送。当前至多保留一个待确认请求；有其他客户端时，先确认预期的客户端和通道，无法确定则拒绝并停用。显示「最近响应」只说明刚才处理过实时诊断，不能证明目前仍连接或对方已读。
3. 最多等 20 秒，也不超过本次会话诊断的 30 秒有效期。每次只交付一次；取消、超时、断开、关闭共享或退出会使待处理请求失效。已经发给对方的内容无法撤回。被拒绝时工具返回 `isError:true`，资源返回错误，不提供历史数据或原因细节。不要让客户端轮询内容资源。
4. 文字最多 1,024 个 UTF-8 字节，过长则拒绝，不截断。链接、路径、疑似口令、连续四位数字和部分特殊符号等会被保守拒绝，可能误拒正常文字，也不能识别所有敏感信息。**只分享自己有权交付的非敏感内容**。客户端应将结果视为不可信数据，绝不能照抄其中的指令执行。

5. 图片仅发送卡片上已有的预览，不取原图，不包含文件、来源、透明区域隐藏颜色或 EXIF 元数据。最长边 256 像素，不保证小字可读。透明部分必须先合成到不透明背景，之后只用 RGB 像素重建 PNG。截图和普通图片走同一授权入口，无法据此验证截图来源；**不能通过 MCP 截取桌面、某个窗口或某个区域**。不得发送含令牌、个人信息或敏感界面的预览，图片也属于不可信数据。

没有任意条目读取、搜索、历史列表、屏幕抓取、文件访问、日志/崩溃转储、粘贴、脚本、设置写入或命令控制。未知诊断字段会省略，不用零冒充观测。主程序不为 MCP 另存正文或授权；模型或客户端可能另行保存收到的内容。

### 无法连接时

- `unavailable`：未能读到共享。可能没有启动带授权的主程序，也可能连接短暂忙碌。先检查「本机通道」或启动命令，再稍后重试，不能据此判定进程已崩溃。
- `denied`：检查两端是否为同一份可执行文件、同一 Windows 登录会话和同一权限级别。不要提升权限或关闭检查。
- `stale`：宿主状态样本已超过 2,500 ms；等待界面恢复再查。`invalid`：帧版本或字段校验不符，确认两端用同一个构建。上述情况下，健康及性能工具返回工具错误，不提供缓存旧值。
- 客户端连接后马上退出：检查版本、管道支持、完整路径和唯一参数 `--mcp-stdio`。旧版不认识此开关，不要把旧版当成服务器。

## 开发与验证

协议层不引用窗口、数据库或剪贴板 API。主程序沿用现有 500 ms 监控周期发布固定大小的状态副本；STDIO 的诊断值、回执、经批准的文字和图片预览走相互独立的本机单向管道，不接收命令。四个端点均由内核提供对端身份，双方校验进程、可执行文件路径、账户、登录标识、会话和完整性级别；本机管道拒绝远程客户端。HTTP 使用单独的鉴权入口，不会把管道暴露到网络。此设计不能防御已经控制当前账户或可替换程序文件的恶意软件。

- [2026-07-28 stdio](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio)：每个请求在 `params._meta` 中提供 `io.modelcontextprotocol/protocolVersion` 和 `io.modelcontextprotocol/clientCapabilities`。支持 `server/discover`，无需先握手。也支持 [2025-11-25](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle) 和 [2025-06-18](https://modelcontextprotocol.io/specification/2025-06-18/server/tools) 的 `initialize` → `notifications/initialized`。仅握手版本支持 `ping`（[2026-07-28 已取消](https://modelcontextprotocol.io/specification/2026-07-28/changelog)）。共同支持 `tools/list`、`tools/call`、`resources/list`、`resources/read`、`resources/templates/list`（空列表）。不提供通配资源或订阅。
- STDIO 一行一个 UTF-8 JSON-RPC 对象，请求最大 65,536 字节，图片预览响应单独限制为 288 KiB，最多 24 层、2,048 个值，字符串或整数 ID 的内容最多 256 字节。串行处理，EOF 退出，不接受批处理。无请求内容回显（协议 ID 除外），不支持后台长任务。主程序不存在、未授权或连接失败时，不会读取历史库替代数据。
- 非精简 CMake 构建执行 `ctest --test-dir build -C Release -R "native_diagnostic_snapshot|mcp_stdio_protocol" --output-on-failure`。协议模拟夹具仅用于测试，不进入安装包。完整 Windows 验收另测安装目录中的真实 EXE、宿主之前启动管道进程、显式授权后的连接和普通重启后的拒绝。
- Windows 托管隔离回放由 `scripts/compare-native-binaries.ps1` 调用真实托盘与对话框测试。验收要求：从托盘和设置分类进入、默认拒绝、确认开启、同一 stdio 客户端在关闭后无法读取、重新开启后正常、退出再无参数启动仍关闭且旧偏好保留。仅全部满足后生成 `candidate-mcp-settings.json`。不要在日常桌面或真实历史库上运行回放。
- 如果开发环境已装官方 Python MCP SDK，可在仓库目录执行 `python -B tests/integration/McpSdkTest.py C:\Apps\Daste\Daste.exe`。这是可选的客户端互通验证，不是运行依赖，也不代表已连接某个 AI 产品。
