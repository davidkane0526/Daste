# Daste MCP：本机只读诊断

**发布版从 Alpha 192 起支持。已发布的 Alpha 191 不含此入口。** 不要仅凭文件名或版本号判断。安装版和便携版都用同一个 `Daste.exe`，无需另装服务、Python 或插件。

## 启用一次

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

**关闭**：在托盘退出主程序，再不带 `--mcp-diagnostics` 正常启动。授权不写入设置，不随登录恢复。关闭 MCP 客户端连接会结束对应的管道进程，但不会替你关掉正在运行的主程序共享。更新或替换程序文件前，请先关闭 MCP 连接和主程序。

## 工具与边界

所有工具只接受空对象 `{}`，成功时同时提供 JSON 文本和 `structuredContent`，结构版本为 `schemaVersion: 1`。客户端能读取聚合指标，仍可能把这些指标交给模型；只授权可信客户端。

| 工具 | 结果 |
| --- | --- |
| `daste_capabilities` | 本进程的静态只读能力和快照时效限制。不是主程序在线证明。 |
| `daste_status` | 诊断通道状态；仅在实时连接时提供主程序版本、运行状态、托盘是否可用和快照年龄。 |
| `daste_health` | 监听器状态和本次会话成功恢复次数。若 `syncKnown`，还报告工作者总数、在线数、是否活动及异常标记。活动不是已保存的同步偏好，在线不证明条目已送达。 |
| `daste_performance` | 本次宿主运行时长（秒）、状态快照年龄（毫秒）。若 `processKnown`，还报告进程句柄数和工作集（MiB，向下取整）。不是私有内存、CPU 或端到端延迟，单次值不能证明内存泄漏。 |

适合对比同一会话中操作前后几次样本。未知字段会省略，不用零冒充观测。同步异常可能来自启动恢复失败、工作者故障或传输问题，不包含设备、地址或条目详情。服务不提供命令执行、任意读文件、日志/转储、剪贴板内容、历史条目、搜索、监听事件、设置写入、自动修复、网络监听或远程控制。

### 无法连接时

- `unavailable`：未能读到共享。可能没有启动带授权的主程序，也可能连接短暂忙碌。先检查托盘和启动命令，再稍后重试，不能据此判定进程已崩溃。
- `denied`：检查两端是否为同一份可执行文件、同一 Windows 登录会话和同一权限级别。不要提升权限或关闭检查。
- `stale`：宿主状态样本已超过 2,500 ms；等待界面恢复再查。`invalid`：帧版本或字段校验不符，确认两端用同一个构建。上述情况下，健康及性能工具返回工具错误，不提供缓存旧值。
- 客户端连接后马上退出：检查版本、管道支持、完整路径和唯一参数 `--mcp-stdio`。旧版不认识此开关，不要把旧版当成服务器。

## 开发与验证

协议层不引用窗口、数据库或剪贴板 API。主程序沿用现有 500 ms 监控周期发布固定大小的状态副本；独立工作线程只向通过校验的本地连接单向发送数值帧，不接收命令。双方校验进程、可执行文件路径、账户、登录标识、会话和完整性级别；拒绝远程客户端。此设计不能防御已经控制当前账户或可替换程序文件的恶意软件。

- [2026-07-28 stdio](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio)：每个请求在 `params._meta` 中提供 `io.modelcontextprotocol/protocolVersion` 和 `io.modelcontextprotocol/clientCapabilities`。支持 `server/discover`，无需先握手。也支持 [2025-11-25](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle) 和 [2025-06-18](https://modelcontextprotocol.io/specification/2025-06-18/server/tools) 的 `initialize` → `notifications/initialized`。仅声明工具能力，支持 `ping`、`tools/list`、`tools/call`。
- 一行一个 UTF-8 JSON-RPC 对象，最大 65,536 字节，最多 24 层、2,048 个值，字符串或整数 ID 的内容最多 256 字节。串行处理，EOF 退出，不接受批处理。无请求内容回显（协议 ID 除外），不支持后台长任务。主程序不存在、未授权或连接失败时，不会读取历史库替代数据。
- 非精简 CMake 构建执行 `ctest --test-dir build -C Release -R "native_diagnostic_snapshot|mcp_stdio_protocol" --output-on-failure`。协议模拟夹具仅用于测试，不进入安装包。完整 Windows 验收另测安装目录中的真实 EXE、宿主之前启动管道进程、显式授权后的连接和普通重启后的拒绝。
- 如果开发环境已装官方 Python MCP SDK，可在仓库目录执行 `python -B tests/integration/McpSdkTest.py C:\Apps\Daste\Daste.exe`。这是可选的客户端互通验证，不是运行依赖，也不代表已连接某个 AI 产品。
