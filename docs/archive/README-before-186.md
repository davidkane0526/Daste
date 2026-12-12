# Daste

**[版本下载（按数字版本排序）](docs/RELEASES.md)** · [所有 GitHub Releases](https://github.com/davidkane0526/Daste/releases)

轻量级 Windows 原生剪贴板管理器（初期开发）。

Daste 最初参考 [Ditto](https://github.com/sabrogden/Ditto)，目前 Windows 默认构建入口已切换到独立原生核心（Alpha 166 兼容性预览）。界面使用 Direct2D，支持独立 SQLite 历史与授权设备间的安全同步。旧版源码与历史迁移格式保留用于回退和兼容验证，不是默认产品构建依赖。

## 项目目标

- Windows 10/11 x64；优先验证 Windows 11。
- C++20、Win32、Direct2D、DirectWrite、D3D11/DXGI、WIC；独立程序不需要 MFC。
- 本地 SQLite 历史记录，多格式无损粘贴，快速搜索、收藏、预览。
- LAN / Tailscale 双向增量同步；离线可用；自建中继为后续可选项。
- 不引入 Electron、WebView2、Qt 或 .NET UI 运行时。
- 目标后台常驻 Private Working Set ≤30 MB，常规展开 ≤60 MB；须真实测试。

## 开发文档

- [后端替换进度、代码入口和验收清单](docs/BACKEND_REPLACEMENT.md)
- [总体架构](docs/ARCHITECTURE.md)
- [UI 与交互规范](docs/UI_SPEC.md)
- [多设备同步协议](docs/SYNC_PROTOCOL.md)
- [数据库设计](docs/DATABASE_SCHEMA.md)
- [开发路线](docs/ROADMAP.md)
- [验收测试](docs/ACCEPTANCE_TEST.md)
- [开发代理规范](AGENTS.md)

## 当前状态

Alpha 185 兼容性候选：本地通配符过滤、11 种格式实际对照、HTML/基础 RTF 合并、原生备份恢复、五个独立缓冲区。完整脚本及部分旧版功能尚待移植。见 [Alpha 185](docs/RELEASE_ALPHA185_NATIVE.md)。最终 CI 与发布待确认。

Alpha 180 等价移植候选：捕获快照稳定性、格式顺序无关去重、共同文本及文件多选粘贴、Explorer 重启托盘恢复。新增固定版本 Ditto 实际执行的六种格式对照门禁；并非完整功能对照通过。见 [Alpha 180](docs/RELEASE_ALPHA180_NATIVE.md)。

Alpha 174 回归修复候选：剪贴板读取重试、Win32 回退、真实应用图标、重复复制刷新及材质托盘菜单。见 [Alpha 174](docs/RELEASE_ALPHA174_NATIVE.md)。最终 CI 未确认前不宣称发布成功。

Alpha 173 功能恢复候选：原生格式管理、重复策略、容量与过期清理、数据库备份、批量纯文本粘贴、统计、位置及纯文本快捷键。保留独立 Acrylic 和更新发布门禁。部分旧高级功能仍待移植，不能视为 Ditto 完整功能对照通过。见 [Alpha 173](docs/RELEASE_ALPHA173_NATIVE.md)。

Alpha 168 紧急修复 Alpha 167 默认捕获范围与设置回归：本地全应用多格式捕获（明确授权）、跨进程监听回归测试、独立启动与更新入口、真实暂停和应用过滤。保留 Acrylic 私有运行库及隐私/同步授权边界。候选 CI 和发布门禁待确认。见 [Alpha 168](docs/RELEASE_ALPHA168_NATIVE.md)。

Alpha 167 独立安装候选：默认随包提供私有 Desktop Acrylic SDK，独立更新通道和安装版更新脚本，旧历史导入入口，固定 Alpha 166→167 升级验证及失败恢复测试。候选构建与发布门禁正在验证；正式发行以 GitHub Releases 实际状态为准。详见 [Alpha 167 独立说明](docs/RELEASE_ALPHA167_NATIVE.md)。

Alpha 166 独立预览：CI #400 已通过。Windows 默认 CMake 入口为原生程序，完整历史比较测试可显式指定 `-DDASTE_NATIVE_ONLY=OFF`。常规推送不再编译 Ditto/MFC，历史对照构建仅按需运行。最新候选尚需 CI 与真实 Office/Explorer 及双机验收；旧版远程文件抓取协议不属于原生同步。见 [Alpha 166 独立说明](docs/RELEASE_ALPHA166_NATIVE.md)。

以下是早期开发记录（非当前功能状态）：

最新已发布版本为 Alpha 122（剪贴板捕获边界）。Alpha 123 正在开发：已完成离线 outbox、DPAPI 保护、独立 sidecar、持久化设备身份和默认关闭授权；Secure Sync 设置页正在接入本地身份。设备配对、自动捕获和真实网络传输尚未启用。

- Windows 原生测试 59/59；Linux/macOS portable-core 测试通过。
- Ditto 上游及 Daste Windows Release x64 编译通过。
- 原生面板启动、真实剪贴板捕获、历史记录、Pinboards 和真实粘贴验收通过。
- 统一多格式 payload 目前只作为内存快照附加到 CClip；原有 Ditto 数据库、原始格式及粘贴链路仍是权威路径。
- 尚未将 DCP1 payload 持久化或接入生产同步传输；没有数据库迁移，也没有启用同步网络。

[Alpha 122 发布说明](docs/RELEASE_ALPHA122.md) · [版本下载索引](docs/RELEASES.md)

## Upstream / reference

- Ditto: https://github.com/sabrogden/Ditto
- Paste: https://pasteapp.io/

第三轮新增 LatestQuery 有界异步查询、非破坏性快照迁移、独立只读 HistoryProbe（Windows NOT RUN）。如 CMake 找到 SQLite3，Windows 可尝试构建 `DasteHistoryProbe`，以显式数据库路径启动；仅摘要浏览/检索，不执行粘贴或修改数据库。详见 [第三轮记录](docs/ROADMAP.md)。

第四轮新增独立元数据 outbox（原子入队、去重、重试、逐事件 ACK 与信任筛选，SQLite fixture PASS）及只读 HistoryProbe 游标分页源码（每页 100 条，PgUp/PgDn，Windows NOT RUN）。仍无真实同步或粘贴功能。

第五轮新增 Ditto 同进程原生面板（实验性，默认关闭）及上游 worktree 集成构建脚本、剪贴板格式载荷编解码单测。Windows 尚未编译。操作见 [嵌入式面板](docs/EMBEDDED_PANEL.md)。

第六轮新增保守的 Unicode 文本读取和隔离接收模块（显式授权、信任记录/指纹匹配、幂等、1 MiB、独立 SQLite fixture PASS），仍未接入主程序或网络。详细状态见路线图。

第七轮新增信任设备登记/撤销及单设备授权文本快照事务（INT-05 PASS）；实际证书、配对和 TLS 尚未接入，不开放同步网络。

第七轮补充文本发送调度、冻结载荷重试与最终确认后的清理（INT-06 PASS）；网络层仍关闭。

第八轮新增文本消息 wire 编解码与最终 ACK 匹配（UNIT-06 PASS）；新增 CNG/DPAPI/Schannel 握手候选源码（Windows NOT RUN）。未启用网络或应用数据传输。

第九轮新增文本流增量重组（UNIT-07 ASan/UBSan PASS）、Windows TCP 与 Schannel 记录层候选源码（NOT RUN）。仍未建立实际 TLS 数据通道或开放网络。

第十轮新增会话驱动（UNIT-08 合成 fixture PASS）、WindowsTextSession、显式测试证书生成与本机 TLS 测试入口（Windows NOT RUN）。仍未开启生产同步网络。

第十一轮新增离线文本历史导入候选（INT-07 PASS，非真实 Ditto DB）和 GitHub Actions Windows x64 按需构建验证。Actions 页面选择 Windows build validation → Run workflow → main，首次配置提交也会请求运行；日常代码变更不会触发。运行成功后构建输出通过 Actions artifact 获取，非正式 Release；未确认运行或编译结果。

首次 Windows Actions #1：原版 Ditto Release x64 PASS，Windows 注册测试 16/16 PASS；Daste 集成版 FAIL。已修正 staging 工程的 C++20 强制升级（保留 Ditto C++17），请求一次重编译；集成版结果待确认。详见验收记录。

首个 Alpha 发行版发布请求：`v0.1.0-alpha.1`。Windows build validation 仅在明确标记的发行提交或手动勾选 publish_alpha1 时发布；原版与集成版 MSBuild、当前提交的 CTest 全部成功后才打包实际集成版，附源码与 SHA256SUMS，标记 GitHub prerelease。不覆盖旧版本。发布前状态见 Actions 与 Releases；配置提交不等于已发布。

Alpha 2 优先修复 UI：新卡片面板默认开启，启动脚本自动请求显示，热键、托盘、命令行 open 统一入口；新增彩色格式卡、时间与筛选。无有效外部粘贴目标时仍可浏览/复制。图片真实缩略图及完整 Paste 交互未完成。Alpha 2 发布需 Windows 构建和注册测试通过。

Alpha 2 追加支持真实未压缩 DIB 缩略图，worker 有界解码，其他图像类型明示不可预览。DIB 独立边界测试 PASS，Windows UI/发行仍待确认。

Alpha 2 已发布。Alpha 3 增加 WIC PNG、Space 较大预览、右键菜单、现有分组 Pinboards 浏览，使用独立 portable profile；新增实际集成进程可见窗口 smoke 发布门禁。Alpha 3 源码及发布请求已提交，结果待确认。

Alpha 3 first Windows build and registered tests passed but visible native panel gate failed; no Alpha 3 issued. UI retry adds actual favorites and pinboard creation/move, appearance settings, card hover/page navigation and startup diagnostics. Publication still requires actual visible native window.

Alpha 4 UI: responsive toolbar, 150 ms horizontal card scroll, consistent animated hit testing, bounded Direct2D bitmap cache. Local geometry fixture PASS; actual Windows UI and release pending. All prior release gates remain.

Alpha 3 已实际发布：Windows 19/19 CTest PASS，实际集成程序可见窗口 smoke PASS。Alpha 4 编译/发布请求 #46464025620 已启动，尚未确认结果。

Alpha 4 已发布（20/20 CTest、真实窗口启动通过）。Alpha 5 新增设置页、开关动画、卡片类型标签和成功绘制门禁；本地动画控制器测试通过，Windows 发布待确认。

Alpha 5 已发行（21/21 CTest、真实 Direct2D 绘制 PASS）。Alpha 4 真实截图 artifact 已取得。Alpha 6 新增当前页多选、批量复制/收藏/移动、编号快捷粘贴；独立选择测试通过，实际 Windows 操作待验证。

Alpha 6 已发行。Alpha 7 增加真实 clipboard owner 进程名（仅本地 basename）和内部拖拽到收藏/分组；尚未验证真实捕获及交互，Windows 发布待确认。

Alpha 8: actual owner-window icons for new clips, Windows 11 Desktop Acrylic composition and solid fallback, gradient card styling and material toggle. Windows verification/visual review pending.

Alpha 7 已通过发布门禁，Alpha 8 图标字节验证与 SQLite 独立测试 PASS，实际 Windows 构建 #46578215560 已启动，Acrylic 效果仍需人工视觉验证。

Alpha 9 UI: native edit/properties, code cards, stored metadata, core order and guarded drag exchange, direct search, original Daste icon resources and branded launcher. User acceptance consolidated after UI completion; no sync expansion.

Alpha 10 adds rename/delete empty pinboards, original panel icon and initial native MSAA accessibility support. Actual UIA/screen-reader and complete UI acceptance still open.

UI completion: Alpha 10 published; insertion reorder and cross-page picked-card insertion added in source, Windows verification pending. Intermediate build validation only, no new release requested.

Pinboards now has a dedicated native browser in development: responsive tiles, group management and keyboard navigation. New code awaits the next consolidated Windows validation.

Development: three-section native settings center, persisted Chinese/English UI, cache and width controls, guarded retention and Daste startup, richer file/code/link/image previews. Advanced core settings and legacy dialog translation remain incomplete; current Windows verification pending.

Layout settings: 386/440/500 DIP height and 184/220/268 DIP card width, independent preferences and default reset; responsive board/preview/history rendering, DPI font refresh and dark card palette. Local layout fixtures passed; current Windows layout and visual acceptance pending.


UI live reload (Alpha 13 candidate): `ui/Daste.ui.json` external visual tokens; edit while Daste panel is open or use Ctrl+Shift+F5. See [UI hot reload](docs/UI_HOT_RELOAD.md). The release will include the default config and guide; source implementation does not imply successful Windows publication.


GitHub UI update client (Alpha 14 candidate): fixed public Daste release channel, checked on panel open/15 min while open, SHA-256 and strict JSON verification, automatic UI application and manual rollback. See [remote update contract](docs/UI_REMOTE_UPDATE.md). Full binary upgrades remain manual; no auto-install of unsigned executable archives.

## Beta 4 preview / native version 100
Alpha 99 Windows and native CI passed (47778382952). Alpha 100 published successfully (run 47780856547). See [Beta 4 preview scope and real-machine acceptance](docs/RELEASE_ALPHA100.md). Experimental HDR remains off by default, with SDR fallback. Secure sync remains an offline/test foundation, not a deployed cross-device service.

## V1.0 RC1 / native version 105
Alpha 101–104 required CI passed. RC1 requests immutable Windows x64 prerelease `v0.1.0-alpha.105`, through the existing gated publication workflow. Do not treat it as a stable V1.0 or as published until the actual release succeeds. [Release scope and acceptance](docs/RELEASE_ALPHA105.md) · [Update recovery](docs/UPDATE_RECOVERY.md). Hardware acceptance, production sync, real upgrades and 72-hour endurance remain open.
