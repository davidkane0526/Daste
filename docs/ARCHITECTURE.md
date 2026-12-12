# Daste 总体架构 v0.1

状态：设计基线，部分独立模块已实现；真实 Ditto 集成尚未完成。实际状态以 ROADMAP.md 为准。Daste 是 Windows-only、local-first 剪贴板管理器。参考 Paste 的交互，不复制其专有素材。底层复用 Ditto（GPL-3.0），新增 C++20 原生 UI 与多设备同步。Windows 10/11 x64，优先 Windows 11；最低 OS build 在基线构建后确定。安装版和便携版，中英双语，不依赖浏览器或大型 UI runtime。

## 分层架构

```mermaid
flowchart TD
  UI[Win32 Direct2D UI] --> S[Application Services]
  S --> A[Ditto Adapters]
  S --> Y[Sync Engine]
  A --> C[Ditto clipboard core]
  C --> DB[(SQLite)]
  Y --> DB
  Y --> N[Winsock Schannel LAN Tailscale]
  UI --> R[DirectWrite WIC D3D11 DXGI DWM]
```

单进程、多线程、事件驱动。初期保留 MFC 的 App、消息循环和高级设置，新增无边框 HistoryWindow。界面层禁止直接操作 SQLite 或剪贴板。Ditto 不是独立 SDK，不假设可直接链接；采用渐进式 adapter，减少上游 diff。保留旧面板作为调试和故障回退，待回归通过后再移除。

## 模块和依赖

| 模块 | 职责 |
| --- | --- |
| App | 生命周期、窗口注册、托盘、全局快捷键、设置 |
| UI | HistoryWindow / PreviewWindow / SettingsWindow / DeviceWindow |
| Renderer | D2D 1.1、DWrite、WIC、D3D11、DXGI、设备丢失恢复 |
| Services | ClipService、PasteService、SearchService、GroupService、PreviewService、SettingsService |
| Adapters | DittoCoreAdapter、DittoPasteAdapter、DittoEventAdapter |
| Sync | SyncEngine、Protocol、Queue、ConflictResolver、Discovery、DeviceManager、SecureTransport |
| Storage | ClipRepository、SearchIndex、Migration、ThumbnailCache |
| Platform/Security | Win32、COM、DPI、权限、Schannel、CNG、DPAPI |
| Models/EventBus | 不可变 DTO、错误结果、跨线程事件 |

## Ditto 原有模块处置

| 文件 | 策略 |
| --- | --- |
| ClipboardViewer.cpp / CopyThread.cpp | 保留捕获、去重；增加来源元数据和同步事件钩子 |
| Clip.cpp / OleClipSource.cpp | 保留原格式、OLE 序列化及还原 |
| ProcessPaste.cpp | 包装为 PasteService，复用 CProcessPaste |
| ExternalWindowTracker.cpp / HotKeys.cpp | 保留，适配新窗口焦点及热键 |
| MainFrm.cpp / QuickPaste.cpp | 接入 HistoryWindow，旧入口可回退 |
| QPasteWnd.cpp / QPasteWndThread.cpp | 抽取 FillList、OpenID、OpenSelection 及分组/搜索逻辑；不可直接删除 |
| QListCtrl.cpp | 不用于新历史面板，暂保留旧面板 |
| DatabaseUtilities.cpp | 保留 Main/Data/Types，新增可版本化迁移 |
| Server.cpp / Client.cpp / AutoSendToClientThread.cpp | 审查原网络协议；保留旧模式兼容，独立新同步引擎，避免重复发送 |
| Options*.cpp / Theme.cpp | 初期保留高级设置，逐步接入新主题 |
| CP_Main.cpp/.h | 管理现有 theApp 全局对象依赖，逐步缩小耦合 |

上游参考：https://github.com/sabrogden/Ditto/tree/master/src 。先锁定具体 commit SHA，记录构建环境和许可证，不以浮动 master 作为发布基线。

## 服务契约（示意，待实现）

```cpp
class IClipboardService {
public:
    virtual ~IClipboardService() = default;
    virtual ClipPage Query(const QueryOptions&) = 0;
    virtual ClipDetails GetClip(ClipId) = 0;
    virtual Result Paste(ClipId, PasteMode) = 0;
    virtual Result CopyToClipboard(ClipId) = 0;
    virtual Result Delete(ClipId) = 0;
    virtual Result Pin(ClipId, GroupId) = 0;
    virtual Result Edit(ClipId, const ClipContent&) = 0;
};
```

DTO 包含稳定 ID、类型、摘要、时间、来源设备/应用、收藏状态、格式摘要；二进制原文按需读取。接口实现可异步，UI 通过任务队列和 HWND 消息接收完成通知，取消过期搜索。UI/粘贴保持正确 COM apartment，OLE 调用通过拥有它的线程；DB 专用写队列或遵循现有锁与连接模型，不跨线程裸共享连接；缩略图、网络在工作线程，关闭时取消和 join。异步命令有错误、超时与取消结果。EventBus 发布 ClipAdded/Updated/Deleted、GroupChanged、SyncStateChanged 等事件。

## 目录规划（仅部分已存在）

上游现固定为 `vendor/Ditto` Git 子模块，以下示意中的上游目录和解决方案均位于该子模块内。

```text
Daste/
  src/ Shared/ Addins/         # Ditto 上游
  CP_Main.vcxproj CP_Main_10.sln
  DK/
    App/                       # Application, AppContext, AppController
    UI/
      Renderer/                # D2DRenderer, TextRenderer, ImageRenderer
      Controls/ Layout/ Animation/ Theme/
      Windows/                 # HistoryWindow, PreviewWindow, SettingsWindow, DeviceWindow
    Services/                  # ClipboardService, PasteService, SearchService, GroupService, PreviewService
    Adapters/                  # DittoCoreAdapter, DittoPasteAdapter, DittoEventAdapter
    Sync/                      # SyncEngine, SyncProtocol, SyncQueue, ConflictResolver, DeviceDiscovery, DeviceManager, SecureTransport
    Storage/                   # ClipRepository, SearchIndex, Migration, ThumbnailCache
    Platform/ Security/ Models/ Utils/
  assets/ icons/ themes/ locales/  # 具体放置在 assets 下
  tests/ unit/ integration/ clipboard/ sync/ performance/ # 具体放置在 tests 下
  docs/
  AGENTS.md
  LICENSE
  README.md
```

构建：Visual Studio/MSVC + MSBuild，沿用现有解决方案和依赖，新增模块可独立测试；先确认原版支持的工具集/SDK、NuGet 与 MFC 组件再固定。Release x64；最终按需生成安装版与便携版，不创建常驻 Web 服务。保留上游版权和 GPL-3.0 义务。文档中的性能及阶段估算仅为目标。

## Beta 3: incremental portable boundary

`DK/Core/TextModel.h` is a C++20 standard-library-only DTO and validation boundary, consumed by the existing SQLite inbox and wire codec. It does not own storage, network, UI or OS clipboard access. Preserve v1 wire compatibility and existing Ditto tables. Future storage, authenticated transport, identity and clipboard adapters must remain outside the portable core; macOS/Android frontends and platform permissions require separate implementations. No cross-platform app or network feature is implied by this extraction.

The portable `DK/Core/PairingSession.h` defines device identity and the one-shot local confirmation state machine. Persistent trust enrollment remains in the worker SQLite PeerStore; native identity provisioning, certificate possession proof and UI stay outside the portable core. The first pairing approach uses independent full-fingerprint verification, not an unauthenticated short numeric code.


## Alpha 116: production clipboard load boundary

The earlier IClipboardService is a design sketch and is not a production implementation. Alpha 116 introduces the narrower IClipboardLoadPort in DK/Services/ClipboardLoadPort.h. It carries local 64-bit repository IDs in selection order, Original/PlainText mode and explicit load outcomes. The port checks invalid IDs, duplicates, batch size and mode before dispatch. A successful load is NOT confirmation of paste delivery. Clipboard permission, unavailable and unsupported outcomes are distinct in the shared contract; Ditto cannot reliably distinguish every native failure and reports generic failure rather than guessing.

DK/Adapters/DittoClipboardLoadPort.h binds the port to the current native UI/OLE thread and existing CProcessPaste copy-only path. EmbeddedHistory uses it for single-copy, multi-copy and staging before focused paste. Native script GUID remains an adapter extension. Existing target validation, clipboard sequence, focus delay and input delivery are unchanged. The Windows adapter is not a macOS or Android implementation; capture, target binding, hotkeys and platform permission adapters are subsequent work. No clipboard payload codec or synchronization protocol is changed.

## Alpha 118: capture validation and committed-history notification

CaptureStamp is an opaque, standard-library-only identity check for a native clipboard snapshot. Staged Ditto CopyThread keeps native sequence/owner acquisition, exclusion rules and format loading. HistoryCommitSignal coalesces persistence notifications, uses a receiver epoch to reject stale queued messages after panel rebinding, and allows retry after a failed post. The Win32 wrapper uses PostMessageW, never a synchronous cross-thread call. The UI consumes only matching notifications and keeps its existing deferred refresh. A notification is not a clipboard payload or a sync event. No macOS/Android native capture or permission implementation is implied.

## Alpha 119: shortcut binding and observed access

ShortcutPolicy.h provides a standard-library-only rebind transaction over opaque native binding codes, typed ShortcutReport and PlatformAccess (unknown/available/denied/unsupported). The Windows manager still owns HWND, RegisterHotKey, low-level physical-grave compatibility hook, timer, and existing packed profile values. It maps only explicit access-denied/privilege errors to denied; conflict does not imply a permission denial. A successful binding is observed availability, not global authorization for clipboard capture or other features. Failed proposed bindings retain the previous desired configuration; reacquisition can fail and remains retryable. No macOS accessibility prompts or Android permission requests are implemented.

## Alpha 120: public history repository service

DK/Storage/HistoryRepository.h defines a standard-library-only IHistoryRepository, bounded query and mutation requests, stable local IDs, and explicit result status. DK/Adapters/DittoHistoryRepository.h implements it over the existing Ditto Main/Data schema: each query owns a read-only HistoryReader connection, and each write delegates to the existing isolated SQLite BEGIN IMMEDIATE mutation transaction. The embedded panel routes its worker-owned queryLayers/detail calls and favorite, pin, clip delete, board create/rename/move/empty-delete and ordering jobs through this adapter. Preview overwrite remains on its dedicated revision-checked adapter. Rich preview, image and board DTOs remain adapter extensions because they currently contain renderer-specific data; no raw SQLite handle crosses the boundary. The generic query/mutation interface is testable without Windows. No schema migration, UUID backfill, payload change, or database replacement is performed.

Alpha 120 follow-up: empty pinboard deletion is also routed through the repository mutation transaction. The empty-only predicate is checked under BEGIN IMMEDIATE; UI-protected active/default groups are rejected before dispatch, and the database adapter rechecks that no child clips remain. The legacy synchronous delete path is no longer used by the embedded panel.

## Alpha 121: independent portable build

Configure `cmake -S DK/Core -B build/portable-core -DCMAKE_BUILD_TYPE=Release`, build and run CTest. The interface target exposes standard-library-only API/worker and protocol headers; two separate fixture targets use system SQLite for transaction adapters. Neither the vendor submodule nor MFC/Win32 is required on Linux or macOS. Existing Windows tests remain in the root build. The CI matrix is a compilation/fixture gate, not evidence of macOS/Android UI, native clipboard access or real network security on those platforms.


## Alpha 122: owned multi-format clipboard payload model

`DK/Core/ClipboardPayload.h` defines stable format IDs and media-type descriptors for Unicode text, legacy ANSI text, RTF, HTML, PNG, DIB and DIBV5. Each owned item records its byte encoding; ANSI data can retain a known Windows code page, while UTF-8 and UTF-16LE text representations are both expressible. The payload owns byte vectors by value and exposes no HGLOBAL, COM/OLE object, raw OS handle or source file path.

Insertion rejects unsupported IDs, empty buffers, incompatible encoding metadata, duplicate formats and payloads above 16 MiB. It supports bounded copy-in and move-in, removal, lookup, and invariant validation. The C++17 unit test covers ownership isolation, move rejection behavior, code-page metadata, format descriptors, all supported format IDs, duplicate/invalid inputs and aggregate-size limits.

This increment is a platform-neutral data contract only. It does not yet replace Ditto's `CClipFormat`, enumerate or read OLE formats, change the existing sync wire codec, or claim a macOS/Android capture implementation. The next increment maps native Windows format IDs into this contract and adds bounded, cancellation-aware format reads while retaining Ditto's original database and paste path.


## Alpha 122: versioned portable clipboard wire envelope

The prototype sync codec now consumes `dk::ClipboardPayload` directly. The `DCP1` envelope carries a stable format ID, explicit data-encoding tag, optional ANSI code page and bounded byte length for each item. It does not transmit Windows `CLIPFORMAT` values or registered-format names. The decoder validates the magic/version, format count, supported ID/encoding pairs, code-page metadata, per-item and aggregate lengths, duplicates, truncation and trailing bytes before returning an owned payload. The former string-name-only codec existed only in its isolated fixture; no live synchronization path has been switched or released. The next step is the native Win32/OLE adapter, not a claim of cross-platform clipboard capture.


## Alpha 122: atomic clipboard capture coordinator

`DK/Services/ClipboardCaptureCoordinator.h` combines the observation port, an injectable payload reader and a cancellation flag. The reader receives the capture port and opaque token so a long-running native reader can revalidate while streaming. The coordinator validates the token again after the read and publishes the owned payload only if the entire operation succeeds. Cancellation, stale generation, permission denial, unsupported/no-format, oversized payload and invalid requests produce typed outcomes with no partial payload returned. The coordinator is platform-neutral; it does not itself enumerate OLE formats or replace Ditto persistence.


## Alpha 122: Win32 clipboard format and medium adapter

`Win32ClipboardFormatMap.h` maps CF_UNICODETEXT, CF_TEXT, CF_DIB, DIBV5 and the registered RTF, HTML and PNG formats to stable payload IDs, recording UTF-16LE, the active ANSI code page or the corresponding binary encoding. `Win32ClipboardMediumReader.h` copies HGLOBAL data and streams IStream data in 64 KiB chunks into the owned portable payload. Each stream chunk is bounded by the remaining aggregate budget and guarded by cancellation plus capture-token revalidation. The caller retains and releases the original STGMEDIUM. Windows tests exercise format mapping, both medium types, multi-chunk streams, stale/cancelled/denied outcomes, unsupported media and size limits. This helper does not yet enumerate IDataObject formats or replace Ditto's CopyThread/CClip path.

## Alpha 122: IDataObject reader

Win32ClipboardPayloadReader accepts an injectable IDataObject opener (production candidate: OleGetClipboard on an OLE-initialized capture thread after privacy checks). It bounds enumeration to 256 entries, filters supported content media, deduplicates, owns COM interface references and releases each successful STGMEDIUM, rewinds streams and rejects incomplete payloads. ANSI uses CF_LOCALE when available, otherwise code page 0 (unknown). This adapter is not yet wired to CopyThread or live sync; no local clipboard size limit or privacy behavior is changed. Cancellation is cooperative between COM calls, not an interruption of a blocked provider. The fixture uses a synthetic IDataObject, not the user's clipboard.


## Alpha 122: production capture bridge

Production CopyThread continues to call Ditto's existing `CClip::LoadFromClipboard` once. After a successful load, `Win32LoadedClipFormatsReader` builds an optional portable snapshot from the HGLOBAL formats already owned by `CClipFormats`, using the same previously observed clipboard token through `ClipboardCaptureCoordinator::captureObserved`. This avoids a second OLE read and does not replace or filter original CClip formats: custom formats, large payloads and legacy paste data remain in the original Ditto object. The snapshot is owned by the in-memory CClip and is not yet persisted or transmitted. CF_TEXT uses CF_LOCALE when available; otherwise its code page is explicitly unknown (0), never guessed from the host ACP.

## 后端能力与本地使用记录

`IApplicationBackend::capabilities()` 声明可选能力，默认关闭。粘贴脚本菜单由 `pasteScripts` 控制，Ditto 提供实现，Native 继续拒绝脚本请求。试用会话使用独立加载器，保持脚本关闭。新增能力应同时验证声明、调用行为和拒绝路径。

`DK/Storage/HistoryUsage.h` 集中管理本地使用记录的表定义、导入和查询条件。应用通过成功派发回调记录粘贴时间。前端无需读取表结构。Win32 本地捕获对照 OLE 提供者声明与原生格式列表，遇到不支持的独占存储媒介时只允许部分本地捕获，严格快照必须拒绝。未实现 IStorage 回填。

## 应用规则与捕获完整性

`IApplicationBackend::applicationRules()` 返回可选的 `rules::Book`，由 UI 线程在配置和绑定目标时使用。原生捕获线程通过自身 SQLite 连接读取已提交的规则，先检查排除项，再筛选格式、保存和交付同步。未经识别的来源保守应用全部内容规则。正则编译为最多 128 个原子，迭代执行，单条捕获共享 16 Mi 次状态预算。每次绑定目标只选择固定按键组合，派发前再次确认目标、焦点、剪贴板代次和修饰键。

`partial` 从读取器经协调器传到本地记录，强制禁用同步。快照或格式筛选发生损失时独立保存标记，面板仓库查询后交给 UI 展示。

原生搜索通过 BackendCapabilities.searchModes 启用。Services/SearchSyntax.h 负责模式与筛选组合，Storage/HistorySearch.h 用绑定参数和只在该连接可用的 SQLite 函数执行筛选。分页和置顶排序前过滤。默认搜索不读取正文，显式正文搜索在只读工作线程按需解码，不新增明文索引。新请求可取消旧查询和模式匹配。

图片拼接通过 IApplicationBackend 的 composeImages 和 stageImage 分离。后台只读连接取得本地格式，Windows WIC 负责 PNG，Core/DibPixels.h 读取 RGB24/32 的未压缩 DIB，Core/ImageComposition.h 输出 32 位 CF_DIB。单边上限 8192 像素，含白边及头部不超过 16 MiB，PNG 输入不超过 8 MiB。面板校验前台窗口、目标代次、查询代次、选中 ID、数据库和剪贴板序号后，由 OLE 所属线程写入并复用焦点恢复流程。

独立原生的自动捕获在 OLE 线程完成来源、隐私和快照校验。CaptureWriter 在专用线程打开独立 SQLite 连接，用条件变量等待保存请求，最多一笔待完成写入。新一代剪贴板可先读取到自有内存，再等待上一笔提交后执行格式筛选和入队。超过 16 MiB 的命名格式、手动保存与分组快捷键保留顺序同步写入。queued 只表示交给写线程，提交结果回到捕获线程后才能发布通知或提交同步。关闭时等待在途写入，保留 SQLite FULL 持久化。此机制不保证能捕获任意速度的连续覆盖。
