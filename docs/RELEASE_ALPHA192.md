# Daste Alpha 192 · Windows x64

## 升级与回退

- 安装版可通过程序更新通道获取新版。打开“检查更新”，确认目标为 Alpha 192 后选择“下载并安装”。更新需要你的确认，不会在后台强制替换。更新前先备份历史和配置；有 MCP 连接时先断开。
- 便携版请将 **Daste-alpha192-win-x64.zip** 解压到新目录。更换程序目录并不会隔离历史。首次从 Ditto 或 Alpha 185 及更早版本迁移，请先看[迁移说明](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.192/docs/RELEASE_ALPHA186.md)。
- [Alpha 191](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.191) 和 [Alpha 190](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.190) 的安装包、便携包和校验文件保留。不要用旧版安装器覆盖新版目录。需要回退时，先退出新版，在独立目录使用旧版和备份副本，保留原库。

## 与 Alpha 191 相比

- **同步**：区分连接成功、等待确认和已送达，显示队列、排除原因及重试入口。首次联机可用一段新复制的普通文本检查对端历史。隐藏面板不会停止已授权的同步；开机启动和设备重连分别设置。[操作说明](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.192/docs/DEVICE_SYNC_WORKFLOW.md)
- **后台运行**：修复重复启动对现有进程的干扰，改进开机启动命令以及资源管理器重启后的托盘恢复。未确认原先所有偶发退出都已解决。
- **图像**：改进 SDR、广色域及 HDR 输出能力判断。仅在系统解码器提供兼容的原生像素时使用新增的 HDR AVIF 读取路径。
- **本地 MCP 诊断**：默认关闭。通过 `Daste.exe --fresh --mcp-diagnostics` 临时启用，客户端以同一份 `Daste.exe --mcp-stdio` 连接。只读监听、同步与进程聚合指标，不开放剪贴板内容、历史、任意命令或设置写入。[配置与关闭方法](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.192/docs/MCP_DIAGNOSTICS.md)

真实跨网络双机、桌面 Word/Excel、物理 HDR 显示和长时间稳定性仍需独立验证。

Daste 使用 GPLv3，源自 [Ditto](https://github.com/sabrogden/Ditto/tree/a80fd3536bc407cac8cce43b5682022282ace983)。[源码与构建脚本](https://github.com/davidkane0526/Daste/tree/v0.1.0-alpha.192)见对应标签。包内 source-commit.txt 标明本次构建提交。
