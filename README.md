# Daste

轻量级 Windows 原生剪贴板管理器（规划阶段）。

Daste 计划复用 [Ditto](https://github.com/sabrogden/Ditto) 的成熟 C++ 剪贴板引擎，以 [Paste](https://pasteapp.io/) 的卡片式交互为设计参考，使用 Direct2D 重构 UI，并支持多台 Windows 设备之间的安全剪贴板同步。

## 项目目标

- Windows 10/11 x64；优先验证 Windows 11。
- C++20（新增模块）、Win32/MFC、Direct2D、DirectWrite、D3D11/DXGI、WIC。
- 本地 SQLite 历史记录，多格式无损粘贴，快速搜索、收藏、预览。
- LAN / Tailscale 双向增量同步；离线可用；自建中继为后续可选项。
- 不引入 Electron、WebView2、Qt 或 .NET UI 运行时。
- 目标后台常驻 Private Working Set ≤30 MB，常规展开 ≤60 MB；须真实测试。

## 开发文档

- [总体架构](docs/ARCHITECTURE.md)
- [UI 与交互规范](docs/UI_SPEC.md)
- [多设备同步协议](docs/SYNC_PROTOCOL.md)
- [数据库设计](docs/DATABASE_SCHEMA.md)
- [开发路线](docs/ROADMAP.md)
- [验收测试](docs/ACCEPTANCE_TEST.md)
- [开发代理规范](AGENTS.md)

## 当前状态

仅架构与设计规划，尚未导入 Ditto 源码、实现功能或编译测试。首项任务是固定 Ditto 上游版本并验证原版构建。计划基于 GPL-3.0 进行派生开发，导入上游时保留许可证、版权声明及历史；不复制 Paste 的专有代码、品牌或素材。

## Upstream / reference

- Ditto: https://github.com/sabrogden/Ditto
- Paste: https://pasteapp.io/
