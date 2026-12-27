# 原生 UI / 交互规范

## 主面板

参考 Paste 的体验，原创视觉资产。快捷键触发屏幕底部横向卡片面板，顶部 History / Pinboards / 添加分组，右侧设备在线状态、搜索、设置；中部卡片横向滚动；底部快捷键提示、记录数及同步状态；右键菜单含粘贴、复制、收藏、编辑、删除、发送设备。扩展面板提供大图、文本详情、属性和编辑。单击选择，双击或 Enter 粘贴，Esc 关闭。

```text
┌──────────────────────────────────────────────────────────────────┐
│ History   Research   Code   +        3 devices  [Search]  Settings│
│ ┌─────────┐ ┌─────────┐ ┌─────────┐ ┌─────────┐ ┌─────────┐        │
│ │ Text    │ │ Code    │ │ Image   │ │ Link    │ │ File    │  ...   │
│ │ preview │ │ preview │ │ preview │ │ preview │ │ preview │        │
│ │ app time│ │ app time│ │ app time│ │ app time│ │ app time│        │
│ └─────────┘ └─────────┘ └─────────┘ └─────────┘ └─────────┘        │
│ ← → Navigate    Enter Paste    Space Preview    Esc Close        │
└──────────────────────────────────────────────────────────────────┘
```

默认工作区宽度 98%，高度 300 DIP（可调整），卡片 220×220 DIP，间距 12 DIP，圆角 10 DIP。弹出/收起约 160/120 ms；支持关闭动画、浅色/深色/高对比度、系统主题。卡片类型为纯文本、图片、代码、URL、文件、富文本 HTML/RTF。显示摘要、复制时间、来源应用和设备、尺寸/字数；代码与链接是表现层分类，不替代原始格式。来源未知时明确显示未知；网页预览不默认联网。提供收藏、多选、排序拖拽、分组、筛选。文件路径跨设备不可直接粘贴为有效文件。

## 纵向侧边面板

默认仍是底部横向面板。在“设置 › 布局 › 面板位置”可改为左侧或右侧停靠，立即生效，可随时切回；底部布局的尺寸和行为不变。

- 窗口：占满工作区高度，四周留 8 DIP；默认宽 380 DIP，范围 320–480，可拖动内侧边缘或在设置中调整。从停靠的一侧滑入滑出，时长沿用底部面板。
- 顶部：第一行为常驻搜索框和设置按钮，第二行为历史、分组、收藏、筛选。
- 置顶：收在一张卡片内，每条一行，行高 40 DIP，不随历史滚动。最多显示 4 条，且始终给历史留出至少两张卡片的空间；其余从页脚的“+N”打开。
- 历史卡片：舒适 112 DIP（两行正文、图片缩略图）、紧凑 56 DIP（单行正文），间距 8 DIP。收藏和置顶按钮在悬停、选中或已启用时显示。
- 预览：在内侧展开 520 DIP，列表保持原位并可继续点选，点选另一条即切换预览；编辑中不响应列表点击。预览打开时不能拖边调宽。
- 设置和分组为单列；设置目录为两列。
- 键盘：↑/↓ 移动选择，←/→ 仍可用；Ctrl+1–9 按卡片上的编号粘贴。设置页中 ↑/↓ 逐项移动。
- 配置键：`DastePanelDock`（0 底部、1 左侧、2 右侧）、`DasteSideWidth`、`DasteCardDensity`（0 舒适、1 紧凑）。原有配置键含义不变。

布局复用同一套一维 `CardLayout` 与 `ScrollMotion`，侧边模式只是把主轴换成竖直方向；几何在 `PanelGeometry::side` 与 `sidePanelBounds`，绘制和命中在 `DK/App/EmbeddedHistory/SidePanel.h`。

## 键盘

| 操作 | 默认 |
| --- | --- |
| 呼出 | Ctrl + 反引号（可自定义、检测冲突） |
| 导航 | 左/右（侧边面板为上/下），Home/End |
| 搜索 | 直接输入 / Ctrl+F |
| 粘贴 | Enter |
| 纯文本粘贴 | Shift+Enter |
| 仅复制 | Ctrl+C（搜索框有焦点时遵循编辑操作） |
| 预览 | Space |
| 多选 | Ctrl+点击 / Shift+点击 |
| 快速粘贴 | Ctrl+1–9 |
| 编辑 | F2 |
| 收藏 | Ctrl+D |
| 删除 | Delete |
| 分类 | Ctrl+Tab |
| 关闭 | Esc |

输入法组合态优先处理，避免 Enter/Esc 被截获。默认记录呼出前目标 HWND/焦点，再激活面板；选择粘贴后隐藏、恢复焦点、调用 Ditto 原生粘贴，失败时提示而非误粘贴到其他应用。仅复制不主动发送 Ctrl+V。双击始终粘贴第一击按下的条目，动画或刷新期间也不丢弃。原输入控件已重建，或应用在 250 ms 内一直拒绝它时，接受同一顶层窗口内由应用自行选择的焦点，不会转向其他窗口。面板隐藏后系统误激活其他窗口时，500 ms 内可重新激活目标；目标到过前台后用户再切换窗口则不抢回。兼容高权限程序，不能绕过 UIPI；沿用已有合法提权机制或提示限制。

## 渲染技术

Win32 HWND + Direct2D 1.1 + D3D11/DXGI swap chain（验证合成窗口策略后启用），DirectWrite 排版，WIC 图片解码，DWM 支持的系统 Acrylic 背景；低版本 Windows、远程桌面和禁用透明时回退实色。必要时使用 DirectComposition，动画按需逐帧刷新，不自行屏幕采样模糊。支持 WARP 软件回退与 D3D device lost 重建。Per-Monitor DPI Awareness V2，跟随当前目标显示器工作区，处理 WM_DPICHANGED、任务栏位置、分辨率切换、全屏、睡眠恢复。UI Automation 为控件提供可访问名称、选中状态、键盘操作。搜索采用原生 EDIT 或验证过的 TSF/IME 实现。

## 轻量控件系统

UIElement / Container / StackPanel / FlexPanel / ScrollPanel / TextBlock / Icon / Button / SearchBox / TabBar / ContextMenu / Tooltip / VirtualCardList / ClipboardCard / PreviewPanel / AnimationController。优先复用 Win32 输入和菜单，不造通用 GUI 框架。统一布局、命中测试、焦点路由、主题令牌和状态。

仅绘制可视卡片及少量预加载范围；分页、取消过期查询、LRU 缩略图缓存（可配置预算）、复用画刷和字形布局，原始图片按需读取。窗口隐藏时停止帧刷新，长期隐藏可释放 GPU 缓存；唤醒成本需测量。禁用后台持续轮询和动画。HTML/RTF 预览使用安全文本或受限渲染，禁止执行脚本、加载远程资源或自动打开链接。

## UI 验收

真实 Windows 环境检查焦点与粘贴、IME、键盘全流程、鼠标拖拽、可访问性、主题、100/125/150/200% DPI、双屏跨 DPI、任务栏各位置、休眠/锁屏及 RDP。示意图非实际截图；优先做原生可运行版本，而非网页 Demo。

### Alpha 2 实施

默认卡片面板（热键、托盘 Show、命令行 open，启动脚本请求打开），浏览与粘贴目标解耦，无有效外部焦点时不发送粘贴。实色深底/浅色内容卡、彩色格式标题、复制时间、实际格式分类筛选、搜索框、选择高亮、底部快捷键。图片仅类型占位（尚未解码），应用来源/Pinboards/动画/Acrylic/多选等未完成。新 UI 必须实际验收，不以 CTest 代替。

追加：真实 DIB 缩略图从 Data 读取（单图 8 MiB 上限、尺寸 ≤8192、24/32 位 BI_RGB、缩略图最长边 160），worker 解码，每页最多 48 条；不支持的格式显示不可预览。新增 DIB 边界 fixture 本地 C++17 ASan/UBSan PASS；Windows 实际渲染和分类查询新 fixture 待验证。

### Alpha 3

新增 Windows WIC PNG 缩略图（8 MiB / 16 MP / 8192 边界，内存流）、Space 原始 Unicode 文本/较大图片预览（64 KiB/640 边界，native readonly EDIT）、卡片右键真实操作菜单、Pinboards 已有 Ditto 分组浏览（只读，最多 100）、滚轮跨页、搜索框 Escape/Tab/Down 路由及 IME 组合检查。发布包 portable marker 将设置/历史隔离，需新目录。新增真实集成进程可见 HWND 冒烟测试作为发布门禁，不是完整交互/截图验收。分组创建移动、来源图标、动画、Acrylic 等未完成。

### Alpha 3 UI retry

可见窗口门禁初次实际失败（run 46459215142），所有编译与 CTest PASS。修正候选：从进程顶级窗口枚举按 PID/窗口类定位（不依赖 PowerShell null title 封送）、增加失败诊断（仅类名/可见性/尺寸/阶段，不含剪贴板内容）、面板改为无隐藏 owner 的顶级工具窗、显式显示与打开请求、启动时序和重复启动路由。不能断言实际根因已解决。新增收藏保护/筛选（Ditto lDontAutoDelete）、真实新建分组（NewGroupID/GroupName）、移动分组（CClipIDs::MoveTo 后验证）、系统/浅色/深色主题及持久化、原有设置入口、卡片 hover、页按钮和 DWM 圆角提示。未实现真实 Acrylic，未修改同步。

### Alpha 4 responsive layout and motion

PanelGeometry shares render and input geometry; below 930 DIP the toolbar wraps to two rows, keeping search and all navigation visible. Horizontal navigation uses a 150 ms cubic easing controller, matching hit tests to the animated card positions; jumps >4 cards or disabled Windows client-area animations snap, timer runs only while active. Cache Direct2D thumbnails per page by clip ID (separate detail key), LRU ≤32 bitmaps / 4 MiB BGRA estimate, invalidated on page/detail change or device loss; no GPU-memory performance claims. Independent layout/motion test PASS Linux C++17 ASan/UBSan. Windows rendering and actual UI interactions pending. No change to sync or source tracking; source app identity not yet captured reliably. No Acrylic or open/close animation claimed.

### Alpha 5 UI

原生面板内独立设置页（主题、动画持久化、核心设置入口）；160/120 ms 打开/关闭位移动画，遵循 Windows 动画/高对比设置；粘贴立即关闭以保护目标焦点。类型图形标签、单行省略，来源未知时明确标示。真实可见窗口门禁新增 Direct2D 成功结束绘制且完成加载的状态检查；不等于完整视觉验收。PanelTransitionTest 本地 C++17 ASan/UBSan PASS；Windows 新交互未执行。

### Alpha 6 多选与快捷操作

当前页最多48条，Ctrl+点击、Shift+点击、Ctrl+A 与 Shift+方向键，查询变化/跨页清空。统一 selection 与焦点，卡片高亮与数量反馈。Ctrl+C 复用 Ditto CProcessPaste 多ID、禁止自动发送；批量收藏/移动复用单条原生操作并报告成功数（非原子）。多选禁止自动粘贴、预览及删除，避免歧义；Ctrl+1–9 仅编号完整可见卡片，滚动静止、原有目标检查通过才粘贴。PageSelectionTest C++17 ASan/UBSan PASS；真实 Windows 操作待验收。拖拽与来源应用/Acrylic 仍未完成。

### Alpha 7

真实剪贴板 owner 来源标签：复制前后序列、owner HWND/PID 一致时，仅本地保存进程 basename，非前台猜测，无标题/完整路径。新记录成功写入后可选写独立 daste_ui_source 表，Main 删除触发清理，旧库无表正常读取，重复记录不覆盖来源；尚未记录应用图标。内部拖拽采用 8 DIP 阈值、捕获取消、共享 toolbar hit test，拖至 Favorites 单向收藏，拖至 Pinboards 打开目标菜单；无外部拖放/自动粘贴/排序修改。新增 CardDrag fixture，Windows 构建及实际捕获、拖拽验收尚待验证。

### Alpha 8 visual iteration

Actual owner-window HICON capture uses bounded WM_GETICON (25 ms) / class icon, same owner HWND/PID/clipboard sequence rechecked; no arbitrary file lookup. DrawIconEx into 32×32 BGRA white tile, alpha forced opaque, bounded 4096-byte local icon table with delete trigger, older DB optional. Distinct bitmap cache channel for icons. DWM transient system backdrop (Windows 11 22H2+) with D3D11 BGRA hardware, DXGI premultiplied composition swapchain and DirectComposition visual, transparent Direct2D background; fallback opaque target when OS preference/capability or rendering fails. Material toggle persisted, high contrast respected; actual OS blur must be visually verified. New gradient cards, refreshed palette, larger radii. Windows tests/build not yet confirmed; no sync changes.

### Alpha 9 UI completion pass

Native editor (F2 / context menu) via existing WM_EDIT_CLIP, native properties, type heuristic Code, payload bytes/summary length, direct printable text to search, search Enter handoff, selected Pinboard name and truthful local/offline status. Query honors core sticky/clipOrder or group order with ID tie-break; cursor resolves existing row order, concurrent changes can affect pages. Single-card unfiltered drag exchanges two non-sticky positions using guarded materialized eligible CTE and one atomic UPDATE, not full insert/reflow. Original resource icon variants generated deterministically in staging; VERSIONINFO ProductName/FileDescription Daste; preserve executable filename and legacy UI. No sync change. Actual Windows acceptance, accessible custom controls, arbitrary reorder, full DPI/RDP and settings breadth remain open.

### Alpha 10 UI

Rename current pinboard via native GroupName dialog; guarded atomic delete only empty inactive board, no child deletion. Original icon used for panel class. MSAA IAccessible snapshot provides accessible names/roles/states/locations, basic child navigation and select/open actions through token-validated UI message; card accessibility action selects only, never pastes. Snapshot invalidates when data/view changes. Native EDIT remains standard accessibility. Multiple selection reporting limited to first selected child; full UIA tree, screen reader and animation position correctness require acceptance. No simulated online device state.

### UI completion iteration: insertion ordering

Single non-sticky card can be inserted before/after another card in unfiltered history or one pinboard. Drag shows an insertion marker, and context menu pick-up / insert before/after supports changing pages without keeping mouse capture. One guarded SQL update changes only the source rank, comparing source and target expected orders; rank ties or exhausted floating-point precision fail closed without renumbering unrelated records. Picked state is cleared on filter/search/board changes and Escape. No batch deletion or new sync behavior.

Baseline QA uses real integrated Windows executable and disposable 60-entry seeded history, tests rendered row counts, native EDIT search, original Unicode preview, Favorites and settings transitions. Captures only window pixels, refuses blank capture. Disables Acrylic specifically for deterministic solid-path screenshot; separate material validation required.

### Pinboards native browser

Replaces the group-selection popup with a native responsive two-row tile grid, actual saved group names, all-history tile, New/Open/Rename/Delete, paging, mouse double-click and keyboard navigation. Delete remains empty/inactive only. Reuses existing board mutations and shared palette; adds accessible tile and toolbar snapshots. Move-to-board menu stays available for card drops. 100 existing groups max (reader limit). No invented thumbnails or counts. Windows build/interaction acceptance pending.

### Settings and localization
Native three-page settings grid: appearance, retention, system. Theme, bilingual UI, animation, Acrylic, width and bounded bitmap cache are persisted. History cap and expiry use core settings; destructive retention changes require confirmation. Daste-specific startup entry refuses another installation; advanced hotkeys/capture/database still open the existing core dialog. English/Chinese dictionary covers primary UI; legacy dialogs and some status strings remain English. Source only; Windows testing pending.

### Rich preview and visual polish
DIB/PNG decoder retains original dimensions after successful validation. CF_HDROP bounded UTF-16 file list is decoded only from stored data; no file access, shell or network resolution. HTML/RTF plain text is preferred, otherwise raw stored markup displayed literally in native EDIT. Code cards use monospace and bounded keyword/comment coloring; links and file cards have distinct treatment. Original clip data remains intact. ANSI DROPFILES, full styled rich text, comprehensive syntax parsing and unknown dimensions remain fallback/limited.

System settings now exposes the existing primary hotkey (four presets; advanced legacy dialog remains), verifies conflicts and attempts to restore the previous registration on failure. Capture pause/resume uses the existing core with confirmation and shows requested vs actual connection. Current database path is displayed; switching remains delegated to core. Additional native statuses/properties localized. Actual Windows tests pending.

Current verification adds language/cache/width preference writes to the isolated portable profile and CF_HDROP preview test using two synthetic path strings; no actual path access. Original baseline workflows remain compatible. Does not verify language glyph appearance or actual registered shortcut/capture state changes.

### Responsive layout and DPI
Fourth settings page controls panel height and card width independently, restores default dimensions and shows actual DPI/visible card capacity. Panel bottom anchored in monitor work area; shared dynamic height/width in drawing, hit testing, pagination, board grid, preview, selection and quick paste. DPI changes recreate fonts and renderer and reposition using suggested monitor. Dark card palette and preview edit colors updated; high-contrast headers use system colors, code highlighting disabled in high contrast. Extreme work areas below baseline and actual cross-monitor/RDP tests not yet accepted.

Visual refinement from user screenshots: restrained acrylic tint, neutral cards with compact owner/type header and fine line icons, subtle layered shadow and thin selection border, image dimension footer, icon toolbar and rounded search shell containing native EDIT, explicit themed placeholder, clear-query hit region, centered empty state and aligned footer. Pinboards and settings use matching surfaces. Real screenshot visual acceptance still required. No sync changes.

Fine polish: display observed owner basename without .exe (properties preserve raw owner); additional bounded WM_GETICON/class fallback, no executable lookup. 224px bounded card thumbnails, aspect-fit frames avoid large colored letterbox, 21 DIP line spacing, concise size labels, monochrome file icons and keycap footer. Capture real solid-path light/dark/empty evidence from disposable history. New C++ portable visual-metrics test. No sync changes.

Polish pass: toolbar icon/text vertically centered; hover entry interpolates border/fill for 120ms, timers stop when settled and honor system animation preference. Settings cards have consistent compact title, value, real toggle indicators and action chevrons; read-only tiles are visually distinguished by lack of chevron. Layout's last setting adjusts background tint 40/58/72/86% without changing Acrylic enable flag, solid fallback remains opaque; settings reset restores 72%. Real tint is background coverage, not direct control of system blur strength. Native menu/dialog restyling and actual material visual review remain pending.

### Native menu and prompt refinement
Card, filter, board destination and shortcut menus retain TrackPopupMenu command handling, owner-drawn light/dark surfaces, 34 DIP rows, checked indicator, subtle selected pill, separators, disabled state and bounded text. Original string menu fallback on preparation failure or high contrast. Native TaskDialogIndirect uses translated explicit buttons and negative default for confirmation; MessageBox fallback retained. Dialog appearance follows Windows, no guaranteed dark Task Dialog. Existing legacy board-name editor remains; database identity rechecked after modal confirmation. Actual menu paint/cancel gate added. Screen-reader behavior, actual selection, prompt appearance and legacy modal styling still require testing.

Native naming dialog replaces the legacy CGroupName entry for create/rename only. Actual native EDIT/Button controls, modal keyboard handling, 128-character input cap, blank-name validation and bilingual labels; Windows title/buttons remain OS managed. Preview removes thick legacy client edge, adds matching rounded surface and inset text margins. Menu compilation fixes LONG/int and shadowed prompt identifier. Current build/test pending.

Typography switches to Microsoft YaHei UI if available for Chinese DirectWrite labels/body, with zh-CN locale and adjusted line spacing; native search and preview fonts refreshed on language/DPI changes. Code preview uses Consolas; stored line endings only normalized in display. HTML-only records with supported simple fragments project headings/paragraphs/list and named entities into plain text; unknown or malformed tags and truncated payloads fall back to literal markup. No browser, link navigation, external resource retrieval or data writes. RTF remains literal fallback if no plain text. Current test and screenshot validation pending.


Native RTF preview uses the OS RichEdit 4.1 control, a white document surface in both themes, and original text/font/color/paragraph control words within a bounded 64 KiB allowlist. It remains read-only and does not activate URLs, OLE, images, fields or unknown destinations. High contrast, unsupported RTF and control failures use the existing text fallback. Actual font/color fidelity and styled HTML are not yet accepted.


### Motion and Acrylic refinement
Wheel input retains sub-notch deltas independently for vertical/horizontal devices, consumes multi-notch input with bounded steps, and preserves page boundaries. Scroll retargeting carries same-direction velocity with monotone cubic easing (150 ms), selection rings and incoming card surfaces settle in 160 ms, and opening/closing travel is 32 DIP over 200/150 ms. Reduced motion and high contrast disable visual transitions. Acrylic retains the actual DWM transient backdrop path and solid fallback; only successful composition receives a restrained edge highlight. Windows motion and backdrop appearance require real validation.


Screenshot polish: full work-area width is available (100%, new/default reset); existing stored widths remain valid. Settings uses centered 1100 DIP content maximum and compact two-column rows, with right-aligned values on wider tiles. Small popup menus use a rounded native Win32 window, mouse/keyboard handling and cancellation; long menus, high contrast, screen-reader use or creation failure retain the OS menu. Resizing reuses the existing composition swap chain when possible. Actual Windows visual, focus and screen-reader regression still required.


### Live visual tokens
Executable-adjacent `ui/Daste.ui.json` supplies bounded visual tokens (flat JSON, integer DIP/ms, RGB hex strings). The panel watches only that directory while open, debounces notifications, preserves last valid values for rejected snapshots, and repaints without querying or modifying clipboard history. Missing keys use compiled defaults; `{}` resets. Configuration is local and cannot execute code. High contrast and system reduced-motion remain authoritative. Existing panel/card width preferences remain in Ditto.Settings. Native settings and menu geometry use the same loaded token values for drawing and hit testing. Active menu, drag, resize, IME and window transition defer reload. Not a C++ logic hot swap.


Alpha 15 screenshot feedback: equal navigation button widths, measured centered icon/text groups, common footer baselines, localized group footer and centered labels, responsive settings (2 columns below 1200 usable DIP, 3 above; max width 1800 DIP), native popup Acrylic composition using actual DWM path or solid fallback. PrintWindow menu image remains an opaque diagnostic capture, not proof of live backdrop blur. Windows acceptance pending.


Alpha 16: core Options follows Daste's Simplified Chinese/English preference, includes the pinned upstream language resources and supplements uncovered static/dynamic labels. History footer uses one shared geometry row for text, target status and pagination; keyboard hints are removed visually but shortcuts stay functional. Cards gain 24 DIP of vertical space. Actual all-tab Windows localization and screenshot verification pending.


Alpha 19: search is outline-only; Direct2D draws the placeholder, actual Unicode text, selection, caret and IME preedit. Native EDIT retains input/undo/IME and search notifications but has an empty window region and cannot paint a rectangular child background. Settings, boards and preview hide the input window. Fixture checks the actual empty native window region and existing search interactions. Real Windows IME, selection and composition screenshot verification pending.


Alpha 20: Card headers use rounded top corners only and a continuous straight lower seam. Icon and two centered 19-DIP text lines share a 28-DIP center. Sticky records use Ditto's native sticky fields (not favorite/retention), are read separately from the 48-record ordinary page, and paint in a fixed left clip layer. Ordinary motion, hit-testing, keyboard shortcuts and pagination exclude hidden pins. On small windows at least one ordinary card slot remains; overflow pins are accessible via a separate footer menu (up to 200 matching pins per query, refine search beyond that). Footer uses the midpoint between the separator and window bottom for all controls. Windows visual and interaction acceptance pending.


Alpha 22: visible text is Direct2D-only in search and Space preview; input/RTF parsing controls remain offscreen and region-empty, selection uses underline, and no distinct background surface is drawn. RTF preview currently renders extracted text (not original rich formatting); stored RTF is unchanged. Navigation reads the actual executable icon, DWM owns the outer corner contour, separator strokes removed in favor of whitespace/tonal transitions. Windows live visual, IME and focus acceptance pending.


Alpha 23: selected/hovered cards expose two independent quick buttons; inactive buttons are hidden on other cards while active pin/star badges remain visible. Clicks are handled before drag or double-click paste. Dark search/footer text uses white; window close is capped at 90 ms with a 22 DIP slide; short hover reveal and button micro-motion respect OS animation settings. Shell display uses Daste tray title and AppUserModelID; Ditto.exe name remains for legacy in-app updater compatibility. Focus paste waits for stable target focus and mouse/key release, validates the actual focus thread and never sends to a different foreground target. Real-device focus and visual timing remain unverified.


Alpha 24: settings uses a bounded two-column grouped list and left sidebar for wide panels, compact tabs for narrow ones, shared hit geometry, selection/hover transitions, and semantic switches. Native Daste open errors no longer silently route to legacy history; F12 legacy toggle removed, explicit diagnostic environment remains. Visible core captions and localized strings rebranded without changing DB/profile names or attribution. Actual Windows acceptance pending.


Alpha 25: left settings inset 16 DIP, UI scale 80–125% relative to system DPI, fresh profile Glassmorphism/20% opacity, auto height one third of active monitor physical height clamped to work area and a 240-DIP usability minimum; explicit 360 DIP preset and drag resizing. Existing saved settings preserved; reset layout selects automatic height and 100% application scale. Search expands leftward from 92 DIP; ordinary history defaults to first nonpinned record. Ordinary dismiss/paste hides and retains native HWND/renderer/worker; reopen recaptures external target and reloads dirty data. Actual destruction still occurs on exit, DB changes or legacy modal operations. Main-window timer retries failed configured activation hotkey registration without overriding another app. DirectWrite and native custom UI use Microsoft YaHei at weight 600, with OS font fallback if unavailable. Legacy resource fonts requested at weight 600. Windows validation pending.

## Native 应用规则

在“历史 → 捕获设置”中选择“内容排除规则”或“按应用设置复制、剪切和粘贴”。每类最多 15 个槽位，清空单条文本后应用即可删除。规则存放在本地配置中，不要在表达式中填写真实凭据。

- 每行使用 `应用=规则`。应用名用 ASCII 可执行文件名，大小写不敏感，可使用星号和问号。单独的星号匹配所有应用。
- 例如 `*.exe=验证码\s*\d{6}` 会在 Unicode 正文包含匹配片段时忽略整次复制。区分大小写，支持字面字符、点、字符集合与范围、反向集合、开头和结尾锚点、`\d`、`\s`、`\w`、`*`、`+`、`?`、`{n}`。不支持分组、分支、回溯引用。点包含换行。按 UTF-16 代码单元匹配，数字、空白与单词类使用 ASCII。
- 适用规则检查完整 Unicode 文本，超出 2 MiB、缺少可读 Unicode 的文本或计算超过预算时拒绝保存。不会解析图片、文件内容或 HTML 私有字段。规则只处理新捕获，不扫描既有历史。Ditto 规则不会自动执行。
- 例如 `WindowsTerminal.exe=Ctrl+Shift+V` 或 `editor.exe=Shift+Insert`。复制、剪切、粘贴分别采用首个匹配槽位，支持 Ctrl+C/X/V、Ctrl+Shift+C/X/V 以及 Ctrl+Insert、Shift+Delete、Shift+Insert。未匹配时使用标准按键。按键以目标主窗口的进程为准，重新绑定目标后生效。
- 卡片标注“部分格式”时可在属性中查看提示。已丢弃的格式无法恢复，记录不会进入同步。

### 原生历史搜索

筛选菜单中可以切换正文、通配符、正则或恢复普通搜索。搜索框里的前缀可直接编辑。

| 输入 | 匹配规则 |
|---|---|
| `发票` | 标题或快速粘贴名称包含该文字 |
| `:body 发票` | 已存 Unicode 正文包含该文字 |
| `:glob *202?-*` | 整个字段匹配，星号代表任意长度，问号代表一个 UTF-16 码元 |
| `:body :re 单号\d{6}$` | 正文使用与内容排除规则相同的受限正则，区分大小写 |
| `:body ? app:chrome type:text "项目 1" is:favorite` | 来源名包含 chrome，文本类型，正文含短语且已收藏 |
| `? is:pinned` | 当前范围的置顶条目 |
| `? from:local` / `from:iphone` / `from:sync` / `from:sync:<设备 ID 前 8 位>` | 按同步来源：本机复制的、从 iPhone 收到的、从任意已配对电脑收到的、从某一台电脑收到的。筛选菜单的“同步来源”子菜单会写入这一项 |
| `:text ? is:pinned` | 在标题和别名中按原文查找问号及后续内容 |

普通和通配符匹配只折叠 ASCII 大小写。`? ` 后最多八个词，均需满足。正文仅查 CF_UNICODETEXT 或可解码的原生 Unicode 数据，不解析 RTF 和图片。正则及通配符最多 128 个状态，超出匹配预算会中止查询。

### 多图片粘贴

独立原生面板多选后打开右键菜单，选择横向或纵向拼接。按面板显示顺序排列，遵循反向多选设置。横向顶对齐，纵向左对齐，透明 PNG 合成到白底，空白处填白。保留像素尺寸。任一条无法解码或画布超限则整次取消。关闭选择后粘贴或没有绑定目标时只复制。此命令不自动另存拼接记录。

### 统一原生动画模块（DK/UI/Motion）
- `MotionCurves.h`：Fluent 三次贝塞尔曲线（standard / decelerate / accelerate）、`Tween`，以及临界阻尼弹簧 `Spring`（无回弹，重新设定目标时保留当前速度，可随时打断）。
- `FrameClock.h`：用 QueryPerformanceCounter 计时；全进程一个出帧线程按 DWM 合成节奏（DwmFlush，按显示器刷新率 30–250 Hz 限速）向已登记的窗口投递合并后的帧消息，取代原来 6 个 16 ms 的 `SetTimer`。没有动画时不登记、线程休眠、不出帧；出帧线程不可用时退回 `USER_TIMER_MINIMUM` 计时器。面板隐藏（park）时释放全部动画通道。
- `FramePacer.h`：只在软件渲染（处理器绘制）时启用的动态刷新率。单帧占用不超过一个处理器核心时跟随显示器刷新率，超过时降到刷新率的整数分之一但不低于约 60 Hz；滚动位移不足 1 个像素的帧合并，最低约 30 帧/秒；动画最后一帧总会绘制。显卡绘制时行为不变。
- 绘制方式：设置 › 布局 › 绘制方式，可选“自动：省内存（推荐）”或“显卡：滚动时省处理器”（保存在 `DasteRenderDevice`，默认 0 自动）。自动时 SDR 用软件绘制、HDR 用显卡；切换后面板立即改用新的绘制设备，菜单和对话框从下次打开起生效。从显卡切回自动后，已载入的显卡驱动要到 Daste 重启才会释放内存。
- 卡片阴影和选中辉光由 `Renderer/HaloCache.h` 画一次存成九宫格小图后重复使用，随渲染目标、DPI 和缓存清理一起释放；每帧都在变的值和 HDR 输出仍直接绘制。
- `CardMotion.h`：按条目 id 的卡片动画状态：悬停辉光交叉淡入淡出（入 110 ms / 出 190 ms），收藏、置顶、移动分组后原地刷新并用 FLIP 位移（约 300 ms，无回弹），新出现的条目淡入并上移 8 DIP（240 ms）。移动中的卡片不走原生 HDR 叠加通道。
- 搜索框获得焦点时只放大胶囊外框（130 ms decelerate），原生 EDIT/TSF 宿主直接放在最终位置，不影响输入法候选窗和光标。
- 图片预览从卡片中的图片位置放大到预览区（220 ms decelerate），动画期间不启用原生 HDR 输出，结束后恢复。
- 右键菜单（含子菜单）在 Acrylic 材质路径上做 120/90 ms 的内容淡入；GDI 回退、高对比度、屏幕阅读器和关闭动画时不播放。悬停高亮保持即时。
- 窗口唤出/隐藏仍是窗口级 SetWindowPos 位移（保持 Acrylic 同步），曲线和时长不变，只改为按帧时钟推进。
- 动画速度：设置 › 外观 › 动画 打开菜单，可选“关闭动画”或 很慢 0.5× / 较慢 0.75× / 标准 1× / 较快 1.5× / 很快 2×（保存在 `DasteAnimationSpeed`，百分比，读取时限制在 25–400，默认 100；“恢复默认外观”回到 100）。所有动画读取同一个按速度缩放的时钟 `dk::motion::nowMs()`（`ScaledClock`），因此时长、弹簧和逐帧步进一起变快或变慢；改速度时时钟重新对齐，不跳变、不倒退，正在播放的动画按新速度继续。粘贴、焦点恢复和剪贴板路径不等待动画，不受速度影响。
- 关闭面板动画、系统“显示动画”关闭或高对比度时全部即时到位。`motion_test` 覆盖曲线、弹簧无超调、打断连续性和长时间卡顿后的收敛。真机 144 Hz、HDR、Acrylic 同步和快速连续操作的视觉验收尚未执行。

### 右键菜单文字与浅色/深色材质
- 右键菜单走 Acrylic/常驻亚克力路径时，菜单文字、子菜单箭头、滚动箭头和悬停底板改用 Direct2D/DirectWrite 绘制在玻璃之上（微软雅黑 Semibold，按菜单字号，灰度抗锯齿），不再把 GDI ClearType 文字烘进半透明位图，因此没有彩色毛边和卡片色光晕，中文字形也不会被 GDI 字形微调压扁。DirectWrite 不可用时退回原来的 GDI 文字。悬停底板：深色用主题 active 色，浅色用正文色 7.5% 叠加。底板画在图标和文字下面，选中项的图标不会被盖住。
- 菜单和面板用同一种玻璃，深浅主题都只多盖一层 12% 的底色（深色用面板背景色，浅色用卡片色），比面板略实一点；见 `popupStyledOverlayAlpha`。玻璃样式画不出来或文字退回 GDI 时，才使用原来的下限：浅色至少 76%，深色至少 30%，见 `popupOverlayAlpha(opacity,dark)`。
- 材质参数按浅色和深色分别保存：背景不透明度 `DasteAcrylicTint`、背景色 `DasteBackgroundColor`、系统 Acrylic 色调/亮度 `DasteSystemAcrylicTint` / `DasteSystemAcrylicLuminosity`、常驻亚克力 `DasteLiveBlur` / `DasteLiveTint` / `DasteLiveSaturation` / `DasteLiveBrightness`。浅色写原键名，深色写同名加 `Dark` 后缀；深色键不存在时沿用原键，第一次只改浅色时会先把原值复制到深色键，所以两边互不影响。材质类型和开关仍是全局一个。切换外观（含跟随系统）时重新读取对应的一组。设置里的参数入口和背景色、不透明度标题会标出当前是“浅色模式”还是“深色模式”。“恢复默认外观”把两组都恢复默认。

Accessible bounds: MSAA card rectangles use the same `cardPaintOffset` as painting (hover lift, page reveal, reflow) and round to the nearest pixel. Favorite and Pin header buttons are nested children of their card and are exposed only while painted; obscured or moving pinned cards expose none. Top-level child IDs are unchanged.

## 拖动条目

- 超过 8 DIP 的拖动会立刻在指针处显示半透明磁贴：图标（来源应用、文件图标或图片预览）、类型角标和单行名称，多选时右上角显示数量。磁贴跟随深浅色、强调色、高对比度和所在显示器的 DPI。
- 磁贴是 Daste 自己的分层穿透窗口（`CardDragImage`），在面板内、任何程序上方外观都一致，不依赖目标程序是否支持系统拖动图像。移动时只改位置，不重绘。
- 松手时按顺序处理：
  1. 在面板内：排序、收藏或分组，与以前相同。Esc 或右键取消。
  2. 目标接受 OLE 拖放：以“复制”交给目标，内容与粘贴的原始格式相同，不改动剪贴板。
  3. 目标不接受拖放：普通 `Edit` 插入到指针所指字符处；RichEdit、控制台直接聚焦；其他控件由 UI Automation 确认可编辑后聚焦；都不是时，如果窗口就是唤出面板前的窗口，则使用其中原来选中的输入框。随后走与双击相同的粘贴流程，这一步会写剪贴板。
  4. 其他位置不做任何事。Daste 不会模拟鼠标点击，所以不会误按按钮或链接。
- 只提供“复制”，不提供“移动”，避免目标删除文件条目指向的原文件。
- “拖出单条内容时导出为文件”开启时改为提供文件，且只在目标真正读取时才写入 `Exports`；未放下则删除。
- 以管理员身份运行的窗口受 Windows 限制，不能接收普通权限的拖放或粘贴。
