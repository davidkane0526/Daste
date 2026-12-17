# Daste

Daste 是一款面向 Windows 的剪贴板管理器。支持本地历史、搜索、置顶、收藏、分组、图片与富文本预览，以及授权设备间的加密同步。程序使用 C++20、Win32、Direct2D 和 SQLite。

[下载与校验](docs/RELEASES.md) · [升级说明](docs/RELEASE_ALPHA186.md) · [Windows 验收清单](docs/WINDOWS_BACKEND_ACCEPTANCE.md) · [构建状态](https://github.com/davidkane0526/Daste/actions/workflows/windows-build-on-demand.yml)

## 安装与更新

Windows x64 提供安装包和便携 ZIP。安装版支持应用内更新，便携版请解压到新目录后运行 **Daste.exe**。首次从 Alpha 185 或更早版本升级需要手动下载。请先退出旧程序并备份历史和配置。

新用户的历史保存在 %LOCALAPPDATA%\Daste\History.db。已有独立版历史会继续从原位置读取。旧版 Ditto 数据库请通过导入功能从备份副本迁移。不要同时运行两个剪贴板管理器。

[iPhone 与 Windows 纯文本同步](docs/MOBILE_CLIPBOARD.md)说明如何配置 HTTPS 配对和 iPhone 快捷指令自动化，并列出真机验收步骤。

[iPhone 原生配对与诊断](docs/IPHONE_COREDEVICE.md)说明如何检查 Apple USB 信任、完成 Daste 的 USB 配对，以及诊断同一 Wi-Fi 内的设备发现。

## 开发

默认构建 Daste，无需检出 Ditto 子模块。使用 Visual Studio C++ 工具链、CMake、Python 3 和 SQLite。打包步骤见 [Windows 构建流程](.github/workflows/windows-build-on-demand.yml)。

- [DK/Core](DK/Core) 和 [DK/Services](DK/Services) 包含核心算法和服务接口。
- [DK/Storage](DK/Storage) 负责持久化、历史查询和数据迁移。
- [DK/Adapters](DK/Adapters) 封装平台接口。[DK/App](DK/App) 负责应用装配，[DK/UI](DK/UI) 负责界面。
- [tests](tests) 包含单元和集成测试。Ubuntu、macOS 运行独立核心测试，桌面应用目前仅支持 Windows。

## 历史与许可

依赖 [Ditto](https://github.com/sabrogden/Ditto) 的实现已冻结，仅用于历史行为对照、迁移验证和回退。相关源码、上游版权和历史发布保留。Daste 使用 [GPLv3](LICENSE)。[历史开发记录](docs/archive/README-before-186.md)
