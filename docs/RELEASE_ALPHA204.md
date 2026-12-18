# Daste Alpha 204 — 原生材质引擎减包与 iPhone 无线剪贴板同步

Windows x64 预发布版，基于 Alpha 203。

- **原生 `DKMaterial` 材质引擎与极致减包**：移除 Windows App SDK / WinAppSDK 私有运行时（`AcrylicRuntime/`），统一原生 DirectComposition / Direct2D / Acrylic / Mica 材质管线。便携版压缩包缩减至约 1.92 MiB（减包约 95%）；内置更新器 `DasteUpdate.ps1` 支持从旧版平滑迁移清理历史运行时文件，同时保留用户文件与完整事务回滚能力。
- **iPhone 无线剪贴板同步（CoreDevice / RemoteXPC）**：合并 CoreDevice / RemoteXPC 无线同步能力并移除旧版 Shortcuts HTTPS 方案；加固用户态 TCP 栈（RFC 9293/5961、保活与乱序包/重传处理）、新增 2 秒元数据轮询与智能断线重连、支持纯 C++20 Cryptex1 开发者磁盘镜像（DDI）自动下载、校验、Apple TSS 签名与安装。
- **原生 iPhone 同步设置页、4 步配对向导与安全边界**：新增「iPhone 同步」原生设置页与 4 步配对向导（环境检查、配对与 DDI 准备、局域网/USB 连接验证、同步偏好），支持启动自动连接、系统睡眠唤醒/网络切换自动重连与托盘菜单实时状态联动；新增密码管理器纯文本仅投影至 iPhone 开关（默认开启，绝不写入本地 SQLite 历史或跨 PC 同步）。

本版本已通过本地及 CI 自动化构建、单元测试、独立包与 PE 依赖门禁验证；真机 iPhone 实时 CoreDevice 同步与 DDI 安装、真实 HDR 显示器视觉效果及实机在线更新覆盖升级需在实体设备环境中进一步验收。
