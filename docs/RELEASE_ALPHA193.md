# Daste Alpha 193 · Windows x64

## 本次变化

- 新增 **托盘 → MCP 诊断** 和 **设置 → 所有设置分类（F6）→ MCP 诊断**。可查看共享范围、当前通道状态以及供本机客户端使用的配置，不必通过命令行重新启动。
- 仅打开页面不会授权。点击 **MCP 共享** 后需明确确认，默认选项是「否」。再次点击可立即撤销，已连接的客户端也不再能读取新指标。正常重启后恢复关闭。
- MCP 仍然只读，仅返回监听、同步和进程的汇总指标。不提供剪贴板内容、历史记录、任意命令或设置写入。命令行入口保持兼容。[配置示例与限制](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.193/docs/MCP_DIAGNOSTICS.md)

## 升级与回退

- 安装版使用原来的程序更新通道。先备份历史和配置，关闭正在使用的 MCP 客户端；在「检查更新」中确认目标为 **Alpha 193**，选择「下载并安装」。更新仍需确认，不会强制安装。
- 便携版请将 **Daste-alpha193-win-x64.zip** 解压到新目录。程序目录与历史存储不是同一回事。首次从 Ditto 或 Alpha 185 及更早版本迁移，请先看[迁移说明](https://github.com/davidkane0526/Daste/blob/v0.1.0-alpha.193/docs/RELEASE_ALPHA186.md)。
- [Alpha 192](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.192) 和 [Alpha 191](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.191) 保留。请勿用旧版安装器直接覆盖新版；需要回退时请先退出新版，并在独立目录使用旧版和备份副本。

这是 Windows x64 预发布版。真实用户环境中的 Office、跨网络同步、HDR 屏幕及长时间运行仍需另行验证。
