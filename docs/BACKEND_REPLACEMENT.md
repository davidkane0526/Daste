# 后端替换交接与验收

功能对照固定在 Daste `27e85df` 和 Ditto `a80fd353`。历史范围见[两遍审计](DITTO_TWO_PASS_AUDIT.md)。下表追踪后续实现，发布版本单独查[发布记录](RELEASES.md)。验收结果只适用于对应提交。实际构建见 [GitHub Actions](https://github.com/davidkane0526/Daste/actions/workflows/windows-build-on-demand.yml)。

## 2026-12-12 首轮验收记录

业务提交 [a49f30b](https://github.com/davidkane0526/Daste/commit/a49f30b5f7526b46772f03cbf47af7b0207cb262) 的 [Run 48930099464](https://github.com/davidkane0526/Daste/actions/runs/48930099464) 已完成，结论为成功。未执行发布。

| 验收 | 结果与范围 |
|---|---|
| Linux 本地 | 完整测试 60/60，独立核心 Release 33/33，两组有重叠 |
| Ubuntu、macOS | 两个独立核心作业均成功 |
| [Windows 原生作业](https://github.com/davidkane0526/Daste/actions/runs/48930099464/job/150489985476) | 注册测试 78/78，真实 OLE 连续三轮、独立包、已发布版本回放、13 项托盘命令和安装验证通过 |
| 混合媒介 | 合成提供者通过真实系统剪贴板发布 Unicode 和 IStorage。有效文本可在本地捕获，同步资格关闭，严格快照被拒绝 |
| Edge、Chrome | 两款浏览器的 Unicode 和 HTML 原始、入库、回填 SHA-256 各自一致。目标页面保留中文、表格、链接和列表 |
| Word、Excel | BLOCKED。运行机未安装或未注册 Office，需另行实测 |
| [独立 Ditto 对照作业](https://github.com/davidkane0526/Daste/actions/runs/48930099464/job/150493921777) | 11 种格式逐字节相同。连续复制 3 条的顺序、格式和内容一致。单独的旧集成构建作业跳过 |

仍需实测真实用户旧库、管理员窗口与自动焦点恢复、长时间多设备同步。当前验证不足以移除回退路径。

## 按任务定位代码

| 用户操作 | 入口与边界 | 具体实现 | 验证入口 |
|---|---|---|---|
| 切换后端 | `DK/Services/ApplicationBackend.h`、`PanelBackendAccess.h` | `DK/App/NativeBackend.h`、`DittoBackend.h` | `BackendReplacementTest.cpp` |
| 复制入库 | `DK/Services/NativeCapturePipeline.h` | `DK/Adapters/Win32NativeCaptureAdmission.h`、`Win32LocalNamedClipboardReader.h` | `WindowsClipboardDataObjectTest.cpp` |
| 导入、合并、清理 | `DK/Storage/NativeHistoryStore.h` | `HistoryUsage.h`、`NativeSettingsStore.h` | `NativeHistoryStoreTest.cpp` |
| 内容过滤与部分捕获 | `DK/Services/ApplicationRules.h`、`ContentExclusions.h` | `DK/Core/ContentPattern.h`、`DK/Storage/PartialCapture.h` | `NativeHistoryStoreTest.cpp`、浏览器自动回填 |
| 高级搜索 | `DK/Services/SearchSyntax.h` | `DK/Storage/HistorySearch.h` | `NativeHistoryStoreTest.cpp` |
| 预览与编辑 | `DK/Storage/HistoryViewRepository.h` | `NativeHistoryRepository.h` | `NativeHistoryStoreTest.cpp` |
| 文件列表和来源图标 | `DK/Core/FileDrop.h`、`OwnerIconPixels.h` | 解析字节和验证像素，不读取路径、不依赖渲染器 | `PreviewContentTest.cpp`、`OwnerIconTest.cpp` |
| 图片拼接 | `DK/App/NativeBackend.h` | `DK/Core/ImageComposition.h`、`DibPixels.h`、`DK/Adapters/Win32PngPixels.h` | `BackendReplacementTest.cpp`、`WindowsClipboardDataObjectTest.cpp` |
| 多条粘贴 | `DK/Services/PayloadClipboardLoader.h` | `RichClipboardCompose.h`、`MultiFileDrop.h` | `BackendReplacementTest.cpp` |
| 焦点和最终派发 | `DK/App/NativePanelMain.cpp`、`EmbeddedHistory.h` | `DK/Adapters/Win32PasteTarget.h` | `FocusPastePolicyTest.cpp` 和 Windows 目标窗口实测 |
| 实际应用回填 | `scripts/test-native-application-clipboard.py` | `scripts/test-native-office-worker.ps1` | CI 中逐应用读取 `application-clipboard.json` |

## 功能差异与验收条件

| 优先级 | 能力 | 已有行为 | 仍需验证或实现 |
|---|---|---|---|
| P0 | 自动清理 | `a50c4eb` 保护快捷键并记录最近粘贴 | 真实大库升级和回退。旧版本的清理器不会读取新使用记录 |
| P0 | 数据迁移 | 读取可选时间和别名，合并时映射新 ID | 已迁移旧库没有足够信息自动补全。不可直接重复导入制造重复条目 |
| P0 | 混合 OLE | 严格快照拒绝不完整数据，部分记录标记并限制在本机 | 未提供 IStorage、FILE 原样回填，需检查 Office 可编辑对象 |
| P0 | 敏感内容过滤 | 进程规则、隐私标记及按应用的受限正则 | 旧正则需手工重建。规则只检查 Unicode 表示，不分析图片或嵌入对象 |
| P0 | 焦点与按键 | 按程序配置有限复制、剪切和粘贴组合键，验证目标身份 | 跨权限、失焦取消和真实应用自定义键测试 |
| P0 | 同步 | 独立授权与传输路径 | 多设备撤销、断网重连、重复和循环转发实测。保持旧协议隔离 |
| P1 | 搜索 | 标题、别名、Unicode 正文、受限正则、通配符、组合筛选 | 完整 Unicode 大小写、编辑别名、大库响应和输入法验收 |
| P1 | 图片拼接 | `DK/App/NativeBackend.h` | `DK/Core/ImageComposition.h`、`DibPixels.h`、`DK/Adapters/Win32PngPixels.h` | `BackendReplacementTest.cpp`、`WindowsClipboardDataObjectTest.cpp` |
| 多条粘贴 | 文本、文件、HTML、受限 RTF、横纵拼接 PNG 和未压缩 DIB | 复杂 RTF 资源、更多位图编码、目标应用保真及拼图另存 |
| P1 | 编辑与交换 | 有限文本和 RTF 编辑，整库导入 | 未知格式无损保护及单条 .dto 交换 |
| P1 | 面板命令 | 已有动作分派和快捷键注册 | 逐项对照 Ditto ActionEnums，包括纯文本位置动作和特殊转换 |
| P2 | 脚本和插件 | 能力声明控制粘贴脚本菜单，原生拒绝脚本 | 按需求决定兼容方式，迁移不得自动执行代码 |

## 验证与回退

需要本地交互式桌面、Office 和旧库副本的项目见 [Windows 验收单](WINDOWS_BACKEND_ACCEPTANCE.md)。

在仓库根目录可分别运行独立核心及完整本机测试。两组用例有重叠。Windows 上运行完整本机测试需要配置 SQLite、MSVC 和对应 SDK。

```sh
cmake -S DK/Core -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release --parallel 4
ctest --test-dir build/core -C Release --output-on-failure --no-tests=error
cmake -S . -B build/contracts -DDASTE_NATIVE_ONLY=OFF -DBUILD_TESTING=ON
cmake --build build/contracts --config Release --parallel 4
ctest --test-dir build/contracts -C Release --output-on-failure --no-tests=error
```

应用测试使用隔离的 Windows CI 桌面，分别比较 Unicode 和 HTML，其他格式的枚举不能证明字节相同。首轮位置快捷键使用仅复制配置，后续浏览器自动用例另测 Daste 发送 Shift+Insert。两种路径都不能代替跨应用失焦测试。未安装应用记为 BLOCKED，跳过记为 NOT RUN。

迁移前保留原始数据库和备份。用副本验证行数、格式、分组、快捷键、最近粘贴时间和快速粘贴名称。切回旧版前单独备份新增数据，停用旧版自动清理。新旧数据库之间没有自动双向合并。
