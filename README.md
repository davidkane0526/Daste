# Daste

Daste 是一款面向 Windows 的剪贴板管理器。支持本地历史、搜索、置顶、收藏、分组、图片与富文本预览，以及授权设备间的加密同步。程序使用 C++20、Win32、Direct2D 和 SQLite。

[下载与校验](docs/RELEASES.md) · [升级说明](docs/RELEASE_ALPHA198.md) · [Windows 验收清单](docs/WINDOWS_BACKEND_ACCEPTANCE.md) · [构建状态](https://github.com/davidkane0526/Daste/actions/workflows/windows-build-on-demand.yml)

## 安装与更新

Windows x64 提供安装包和便携 ZIP。安装版支持应用内更新，便携版请解压到新目录后运行 **Daste.exe**。首次从 Alpha 185 或更早版本升级需要手动下载。请先退出旧程序并备份历史和配置。

更新页可以选择“稳定版”或“测试版”通道，默认稳定版。测试版更新更早，但可能不稳定；切回稳定版不会降级，会等到更新的稳定版发布。规则和发版步骤见[更新通道](docs/UPDATE_CHANNELS.md)。

新用户的历史保存在 %LOCALAPPDATA%\Daste\History.db。已有独立版历史会继续从原位置读取。旧版 Ditto 数据库请通过导入功能从备份副本迁移。不要同时运行两个剪贴板管理器。

[iPhone 原生配对、四步向导与无线同步](docs/IPHONE_COREDEVICE.md)说明如何通过设置页中的 `iPhone 同步` 与四步向导检查本机环境、完成 USB 配对、下载校验 Cryptex1 DDI（含 Apple TSS 签名）、以及同一 Wi-Fi 免快捷指令双向同步（含密码管理器纯文本仅投影至手机的开关与说明）。

[安卓手机剪贴板同步](docs/ANDROID_WIRELESS.md)说明如何用手机自带的“无线调试”扫码连接安卓 11 及以上的手机，双向同步文字，手机上不装 app。

## 开发

[AI 连接 (MCP)](docs/MCP_CLIENT_SETUP.md)：Alpha 194 支持 Streamable HTTP 与本机 STDIO。默认关闭，仅本次运行有效；读取一条选中文本或一张图片预览还需逐次确认。Alpha 193 只提供本机 STDIO 诊断。

[经自己的服务器同步](docs/RELAY_SERVER.md)：Alpha 195 起，两台不在同一网络的电脑可以都连到你自己的中转服务器完成配对和同步。服务器只盲转发，同步内容仍在两台电脑之间端到端加密。

默认构建 Daste，无需检出 Ditto 子模块。使用 Visual Studio C++ 工具链、CMake、Python 3 和 SQLite（建议将源码置于纯 ASCII 路径以获得完整增量头文件依赖支持）。打包步骤见 [Windows 构建流程](.github/workflows/windows-build-on-demand.yml)。

MSVC 默认从 [SQLite 官方源](https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip) 获取 SQLite 3.55.0，核对 SHA3-256 后静态编译。应用和 Windows 测试使用同一份源码。离线构建可用 `-DFETCHCONTENT_SOURCE_DIR_DASTE_SQLITE_SRC=<已校验的解压目录>` 指定本地源码。使用外部静态开发包时可设置 `-DDASTE_BUNDLED_SQLITE=OFF`。

独立版 MSVC Release 默认启用 `DASTE_COMPACT_RELEASE`，按体积优化编译并单独保存调试符号。在构建目录运行 `ctest -C Release -R standalone_native_package` 会检查安装目录中的 `Daste.exe` 小于 5,000,000 字节，并检查是否意外依赖 SQLite DLL。

- [DK/Core](DK/Core) 和 [DK/Services](DK/Services) 包含核心算法和服务接口。
- [DK/Storage](DK/Storage) 负责持久化、历史查询和数据迁移。
- [DK/Adapters](DK/Adapters) 封装平台接口。[DK/App](DK/App) 负责应用装配，[DK/UI](DK/UI) 负责界面。
- [tests](tests) 包含单元和集成测试。Ubuntu、macOS 运行独立核心测试，桌面应用目前仅支持 Windows。

## 历史与许可

Daste 最初基于 [Ditto](https://github.com/sabrogden/Ditto)（GPLv3）开发。依赖 Ditto 的兼容构建和 vendor/Ditto 子模块已经退役，Ditto 的历史发布和迁移旧数据库的导入功能保留，见[许可证审计](docs/LICENSE_AUDIT.md)。Daste 使用 [GPLv3](LICENSE)。[历史开发记录](docs/archive/README-before-186.md)
