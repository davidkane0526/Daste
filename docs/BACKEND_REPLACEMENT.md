# 后端替换交接与验收

功能对照固定在 Daste `27e85df` 和 Ditto `a80fd353`。历史范围见[两遍审计](DITTO_TWO_PASS_AUDIT.md)。下表追踪后续实现，发布版本单独查[发布记录](RELEASES.md)。验收结果只适用于对应提交。实际构建见 [GitHub Actions](https://github.com/davidkane0526/Daste/actions/workflows/windows-build-on-demand.yml)。

## 2026-12-12 退出旧版后的复测

[8febdee 的 GitHub 作业](https://github.com/davidkane0526/Daste/actions/runs/48966129897) 已成功，包含 Windows 原生测试及 Ubuntu、macOS 独立核心。发布及 Ditto 独立对照未运行。旧版退出后本机重跑 Windows 79/79，独立包启动自测通过。

后续回填修改在本机使用三个静止数据库副本验证。每份副本单独首次导入并逐项核对，差异均为零。原件和旧库副本在测试前后校验值一致。样本可能重叠，不能将三行相加作为独立记录数。

| 旧库副本 | 记录 | 归档格式行 | 可创建 OLE 对象的记录（修复前 → 后） | 回填格式行 |
|---|---:|---:|---:|---:|
| Ditto | 20 | 88 | 20 → 20 | 88 |
| 早期导入库 | 182 | 781 | 176 → 182 | 775 |
| 已关闭的旧版主库 | 477 | 1990 | 433 → 477 | 1942 |

差额来自旧式图形句柄与虚拟文件描述符。回填使用同条记录中可用的原始表示，保留归档和部分格式提示。详见[回填规则](DATABASE_SCHEMA.md)。仅构造 OLE 对象，没有向系统剪贴板发布用户记录，也未验证旧版打开独立备份后的实际粘贴。

### 桌面 Office 16.0 build 20625

经用户授权，在当前桌面使用合成样本和临时本机探针。通过 `Win32LocalNamedClipboardReader` 读取系统剪贴板，写入内存版 `NativeHistoryStore` 并逐格式比较。写入无关文本后处理 OLE 消息，核对剪贴板所有者和序号，再由 `PayloadClipboardLoader` 以原格式回填。通过 COM 在另一空白文档内粘贴并运行 `NativeOfficeFixtures.ps1` 的检查。没有设置 CI 标志或启动日常应用。

- Word 保存 15 份格式。Unicode 排首位时发生格式丢失。保留所有格式并优先提供 RTF 后，中文、粗体边界、链接、两级编号和缩进均通过。
- Excel 保存 27 份格式。标记、粗体、乘法公式及结果 34 均通过。加法公式保留，修改输入后结果从 12 变为 13。
- 两条记录均为部分捕获。Office 嵌入对象可编辑性、面板自动聚焦和快捷键派发仍为 NOT RUN。保留现有回退路径。

## 2026-12-12 首次本机验证（基于 f4fbca5 的工作区修改）

Windows 10.0.26300 x64，MSVC 19.52，SQLite 3.50.4，Release，未打包 Acrylic。以下结果不覆盖其他提交。

| 项目 | 结果与范围 |
|---|---|
| Windows | 78/79。真实 TLS 回环、离线同步和 GPU 读回通过。独立包自测返回 20，同一会话已有 Daste 运行，未绕过互斥保护。独立核心 33/33，与完整测试有重叠 |
| 真实旧库 | 两份静止 UTF-16LE 副本分别通过 C++ 首次导入和 Python 只读核对。第一份 20 条、88 份有效格式，另有 117 份待删除格式。第二份 182 条、781 份格式。两份均无字段或格式字节差异，源文件及副本校验值未变化 |
| 覆盖边界 | 两份样本均无分组、快捷键和非空别名，相关字段另有合成回归。分别有 36 和 338 份格式未被标准映射识别，原始字节已保存。旧版打开副本实际粘贴、在用主库迁移和回退未验收 |
| Office 16.0 build 20625 | Word、Excel 真实 COM 源文档样本通过，去掉粗体或把公式改成静态值后检查能检出差异。未使用个人桌面的系统剪贴板，历史回填及嵌入对象编辑为 NOT RUN |

暂不切换日常后端。旧库延迟删除处理见[数据库与迁移](DATABASE_SCHEMA.md)，Office 与回退步骤见[Windows 验收单](WINDOWS_BACKEND_ACCEPTANCE.md)。

## 2026-12-12 CI 验收

代码 [20577cf](https://github.com/davidkane0526/Daste/commit/20577cf70aaeb589beab20a62431374039d15b5f) 的 [Windows 原生作业](https://github.com/davidkane0526/Daste/actions/runs/48957416015/job/150578545749) 已通过。[Windows x64 测试包](https://github.com/davidkane0526/Daste/actions/runs/48957416015/artifacts/16610042186) 是该次运行的临时产物，未发布版本。

| 项目 | 结论 |
|---|---|
| 本地与可移植性 | Linux 61/61，独立核心 Release 33/33，覆盖有重叠。历史存储用例在 ASan 和 UBSan 下重复 8 次通过。Ubuntu 和 macOS 的可移植核心作业成功 |
| Windows | 79/79，独立打包、历史版本回放、五组缓冲区、13 项托盘命令和安装验证均通过 |
| 捕获与图片 | 三轮 OLE 测试每轮均捕获三条记录，第二条为延迟渲染。每轮从系统剪贴板回读两种拼接方向的 CF_DIB，字节一致。尚需从面板实际粘贴到画图和 Office |
| 浏览器 | Edge、Chrome 的仅复制与自动粘贴四项均通过，Unicode 和 HTML 三阶段哈希一致，中文、表格、链接和列表保留。两个自动用例均验证排除样本未入库及 Shift+Insert 到达目标 |
| [Ditto 独立对照](https://github.com/davidkane0526/Daste/actions/runs/48957416015/job/150582261510) | 固定上游 11 种格式逐字节相同。连续三条顺序一致，每条的五种格式均一致。完整工作流成功，旧集成构建及发布跳过 |
| Office | BLOCKED。运行机未安装或未注册 Word 和 Excel，不能据此认定 Office 格式保真 |

## 2026-12-12 后续修复记录

| 提交及运行 | 证据和跟进 |
|---|---|
| [43ab384](https://github.com/davidkane0526/Daste/actions/runs/48934847168) | 内容排除、部分捕获提示、按应用派发按键。缓冲区复制回放失败，原始数据仍在但所有者和序号没有变化。后续测试先等所有者和序号改变，再锁定剪贴板逐项检查 |
| [1741bf8](https://github.com/davidkane0526/Daste/actions/runs/48935391729) | 搜索和组合筛选。Windows 原生作业及 Ditto 独立对照通过。Edge、Chrome 的仅复制和自动粘贴四项均通过 |
| [d698239](https://github.com/davidkane0526/Daste/actions/runs/48935742823) | 三轮拼图字节回读和五组缓冲区通过。Edge 自动粘贴出现空事件内容。调整取证时机，避免浏览器粘贴时测试程序同时打开剪贴板 |
| [a922049](https://github.com/davidkane0526/Daste/actions/runs/48956315193) | Windows 注册测试 78/78，浏览器四项均通过。两个自动用例核对排除、Shift+Insert 和 DOM，各自的 Unicode 与 HTML 三阶段哈希一致。Word、Excel 缺失 |
| [50360c8](https://github.com/davidkane0526/Daste/actions/runs/48956526291) | 新增离线导入核对工具。Windows 真实连续复制漏掉第二条，独立对照也失败。保留三条、250 毫秒间隔、第二条延迟渲染及三轮要求，改进捕获与写入的并行处理 |

新版仍需用用户环境验证后再切换。既有导入不会自动补齐过去没有保存的元数据。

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
| 切换后端 | `DK/Services/ApplicationBackend.h`、`PanelBackendAccess.h` | `DK/App/NativeBackend.h`（DittoBackend.h 已随 Ditto 兼容构建删除） | `BackendReplacementTest.cpp` |
| 连续复制 | `DK/Services/NativeCapturePipeline.h`、`CaptureWriter.h` | `DK/Adapters/Win32NativeCaptureSession.h`、`DK/App/Win32NativeRuntime.h` | `NativeHistoryStoreTest.cpp` 慢写入和 Windows 连续三条 |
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
