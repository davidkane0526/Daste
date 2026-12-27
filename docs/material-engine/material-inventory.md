# Daste 材质清单与依赖审计（M0）

- 审计基准：`89a3ee653438fe098663082408e22a0321da1d80`（最新 `origin/main` 与规范已审计基准一致）
- 分支：`feat/native-material-engine`

## 1. 材质模式 × 窗口角色 × 实际后端矩阵

### 1.1 主面板（`DasteEmbeddedHistory`, `mainPanel = true`）

| 模式 ID | 名称 | 首选实现（主面板） | 窗口重定向/DWM设置 | 前景绘制路径 | 降级链 |
|---:|---|---|---|---|---|
| 0 | Solid | `D2DRenderer` `ID2D1HwndRenderTarget` 不启用 `AcrylicLayer` | `WS_EX_NOREDIRECTIONBITMAP` 关闭 | `target_->Clear(ColorF(background, 1.f))` | N/A |
| 1 | Mica Glass | `NativeAcrylicBridge` (`MicaController` `Kind=Base`, `IsInputActive=true`, `DWMWA_USE_HOSTBACKDROPBRUSH(17)=TRUE`) | `redirect(hwnd, true, false)` | DComp + DXGI SwapChain (`Clear(bg, tint_)`) | 失败 → `redirect(hwnd, true, false)` → `DwmSetWindowAttribute(38, DWMSBT_MAINWINDOW=2)` + `DwmExtendFrameIntoClientArea(-1)` → 失败 → `SetWindowCompositionAttribute(ACCENT_ENABLE_ACRYLICBLURBEHIND=4)` |
| 2 | Mica Alt Glass | `NativeAcrylicBridge` (`MicaController` `Kind=BaseAlt`, `IsInputActive=true`, `DWMWA_USE_HOSTBACKDROPBRUSH(17)=TRUE`) | `redirect(hwnd, true, false)` | 同上 | 失败 → `redirect(hwnd, true, false)` → `DwmSetWindowAttribute(38, DWMSBT_TABBEDWINDOW=4)` + `DwmExtendFrameIntoClientArea(-1)` → 失败 → `ACCENT_ENABLE_ACRYLICBLURBEHIND(4)` |
| 3 | Desktop Acrylic（默认） | `NativeAcrylicBridge` (`DesktopAcrylicController`, `TintColor/FallbackColor/TintOpacity/LuminosityOpacity`, `IsInputActive=true`, `DWMWA_USE_HOSTBACKDROPBRUSH(17)=TRUE`) | `start()` 时 `redirect(hwnd, false, false)`，`backdrop()` 内 `redirect(hwnd, true, false)` | DComp + DXGI SwapChain + 1px `materialRim` (`0xffffff, 0.12f`) | 失败 → `redirect(hwnd, false, false)` → `DwmSetWindowAttribute(38, DWMSBT_TRANSIENTWINDOW=3)` (`AcrylicBackend=2`) → 失败 → `ACCENT_ENABLE_ACRYLICBLURBEHIND(4)` (`AcrylicBackend=3`) |
| 4 | Aero Glass | `SetWindowCompositionAttribute(19, state=3)` (`ACCENT_ENABLE_BLURBEHIND`) | `redirect(hwnd, true, false)` | DComp + DXGI SwapChain | 失败 → `DwmSetWindowAttribute(38, 3)` → `accentBlur(4)` |
| 5 | Gaussian Blur | 菜单 `MF_GRAYED` 禁用；`start()` 与 `popupMaterialMode()` 明确拒绝 `mode==5` | 无 | 回退 Solid | N/A（保持禁用） |
| 6 | Liquid Glass | `LiquidGlass` 九分区 Snell 折射（9 个 `Band`，`CompositionBackdropBrush` + `RoundedRectangleGeometry` 裁剪）+ `liveGlassAlpha::enable` (`DwmEnableBlurBehindWindow` 空区域) | `redirect(hwnd, false, false)` | D2D `FillRoundedRectangle` (`r = panelRadius()`) + `materialRim` 6 层渐进高光描边 + 内阴影 | 失败 → `D2DRenderer` 回退 `HwndRenderTarget` Solid |
| 7 | Alpha Transparency | `D2DRenderer` + `AcrylicLayer`（无后台玻璃、无 DWM backdrop，直接透明表面） | `redirect(hwnd, true, false)` | DComp `DXGI_ALPHA_MODE_PREMULTIPLIED` 透明表面 | 失败 → Solid |
| 8 | Persistent live Acrylic | `LiquidGlass` 单层常驻模糊（`blur=26` -> 读自 `PersistentGlassParameters`；`CompositionBackdropBrush` → `D2D1GaussianBlur` → `D2D1Saturation` → `lightVisual` → `tintVisual`）+ `liveGlassAlpha::enable` | `redirect(hwnd, false, false)` | D2D `FillRoundedRectangle` (`r = panelRadius()`)，不画 `materialRim` 外框（防双圆角边） | 失败 → Solid |

### 1.2 弹窗与菜单角色

| 角色 | 来源文件 | 策略（`popupMaterialMode(enabled, mode)`） | 实际后端 |
|---|---|---|---|
| `NativeMenu`（托盘菜单/右键/子菜单） | `DK/UI/Renderer/NativeMenu.h`, `PopupMaterialPolicy.h` | 材质启用且 `mode` 为 1/2/3/4/6/7/8 → 统一走 `mode = 8`；禁用/0/5/非法值 → `0` | `AcrylicLayer` (`mode=8` -> `LiquidGlass` 常驻模糊，无 SDK 依赖)，GDI DIB 绘图 + 像素 Alpha 抠空（玻璃样式生效时只盖 `popupStyledOverlayAlpha` 12%；否则 `theme_.card` 用 `popupOverlayAlpha(opacity, dark)`：暗底最低 30%，亮底最低 76%，上限 85%）+ D2D/DWrite 灰度文本覆盖 |
| `NativePrompt`（模态提示框） | `DK/UI/Renderer/NativePrompt.h`, `DialogChrome.h` | 经 `popupMaterialMode` 映射为 `8` 或 `0` | `dialogChrome::KeyedGlass`：`WS_EX_LAYERED` + `LWA_COLORKEY`（暗 `RGB(21,26,33)` / 亮 `RGB(233,238,243)`）+ `LiquidGlass::attach(hwnd, 26.f, ..., popup=true)` + `paintControl` 平滑按钮轮廓；HDR 时启用 `AcrylicLayer` (`mode=8`) + `HdrFrame` |
| `MaterialSliderDialog` / 其他原生对话框（`NameDialog`、`HotkeyEditor`、`GlobalHotkeyDialog`） | `DK/UI/Renderer/MaterialSliderDialog.h`, `DialogChrome.h` | `popupMaterialMode` 映射为 `8` 或 `0` | 同 `dialogChrome::KeyedGlass` (`LiquidGlass` `popup=true`, `overlay = max(30, p.overlay)`)；原生 `EDIT`/`TRACKBAR`/`HOTKEY` 保留 GDI/Win32 IME 与无障碍 |
| 搜索框宿主 / 预览编辑框宿主 | `DK/App/EmbeddedHistory/PanelWindow.h`, `DialogChrome` | Color-keyed 子窗口宿主 | 与主面板同背景键值保留原生 RichEdit/Edit 清晰文本与 IME |

## 2. 编译与运行时 SDK 依赖清单

1. **编译时工程**：
   - `DK/UI/Renderer/NativeAcrylicBridge/DasteAcrylicBridge.vcxproj`（MSBuild / `v145` / `PackageReference`: `Microsoft.WindowsAppSDK 1.8.260921001`, `Microsoft.Windows.CppWinRT 2.0.240405.15`, `WindowsAppSDKSelfContained=true`）
   - `DK/UI/Renderer/NativeAcrylicBridge/Bridge.cpp`（引用 `<winrt/Microsoft.UI.Composition.SystemBackdrops.h>`、`DesktopAcrylicController`、`MicaController`、`SystemBackdropConfiguration`）
   - `scripts/build-native-acrylic.ps1`、`scripts/build-native.ps1`
2. **宿主动态加载**：
   - `DK/UI/Renderer/NativeAcrylicBridge.h`：优先探测可执行文件同级 `AcrylicRuntime\DasteAcrylicBridge.dll` 与 `AcrylicRuntime\Microsoft.WindowsAppRuntime.dll`，设置 `MICROSOFT_WINDOWSAPPRUNTIME_BASE_DIRECTORY`、`SetDllDirectoryW`、`AddDllDirectory`、`CreateActCtxW`，并 `LoadLibraryExW`；无私有目录时回退加载 `Microsoft.WindowsAppRuntime.Bootstrap.dll` (`MddBootstrapInitialize2`)。
3. **打包、测试与更新脚本**：
   - `cmake/NativeApplication.cmake`（`DASTE_NATIVE_ACRYLIC_RUNTIME` 安装 `AcrylicRuntime/`）
   - `cmake/TestNativePackage.cmake`（PE 检查 `DasteAcrylicBridge.dll`、带 `AcrylicRuntime` 时触发 `--self-test-acrylic`）
   - `installer/Daste.iss`（打包 `{#Payload}\AcrylicRuntime\*`）
   - `scripts/package-native-installer.ps1`（强制要求 `AcrylicRuntime/DasteAcrylicBridge.dll` 与 `Microsoft.WindowsAppRuntime.dll`）
   - `scripts/DasteUpdate.ps1`（`Test-Runtime` 正则白名单、事务备份与清理、安装后调用 `Daste.exe --self-test-acrylic`）
   - `DK/App/NativePanelMain.cpp`（`selfTest(true)` 断言 `Daste.AcrylicBackend == 1 && Daste.AcrylicRuntimePath == 2 && Daste.AcrylicTintApplied == 13 && Daste.AcrylicLuminosityApplied == 66`）

## 3. 完整配置键清单（不可破坏）

从 `DK/Storage/NativeSettingsStore.h`、`DK/App/EmbeddedHistory/PanelActions.h`、`Settings.h`、`WindowProc.h`、`SettingsDispatch.h`、`NativePanelMain.cpp` 核实：

- `DasteAcrylic` (0/1，材质总开关)
- `DasteMaterialMode` (1..8，默认 `3` Desktop Acrylic)
- `DasteAcrylicTint` / `DasteAcrylicTintDark` (0..100，默认 `12`，面板叠加透明度/模式 8 前景 overlay)
- `DasteBackgroundColor` / `DasteBackgroundColorDark` (`-1` 跟随主题，或 `0xRRGGBB`)
- `DasteSystemAcrylicTint` / `DasteSystemAcrylicTintDark` (0..100，默认 `12`，模式 3 系统色调不透明度)
- `DasteSystemAcrylicLuminosity` / `DasteSystemAcrylicLuminosityDark` (0..100，默认浅色 `80`、深色 `65`，模式 3 系统亮度不透明度；浅色原来是 65，黑色窗口透上来会发灰)
- `DasteGlassTone` / `DasteGlassToneDark`（已停用：现在的玻璃本身就防发灰；旧值保留但不读取）
- `DastePopupElevation` (0/1，默认 `1`，设置里的“浮起效果”；开 = 菜单和对话框用 DKMaterial 1.4 的 Windows 菜单描边和阴影，跟随深浅主题；关 = 传空的 `ElevationV1{}`，恢复下面的立体边)
- `DastePopupEdgeThickness` (0..16，默认 `4`，菜单和对话框的立体边，DIP；0 = 不画；主界面不加；只在“浮起效果”关闭时使用，设置里不再提供)
- `DastePopupEdgeLayers`（已停用：DKMaterial 1.3 起立体边逐像素绘制，不再有层数；旧值保留在注册表里但不读取）
- `DasteGlassStyle` / `DasteGlassStyleDark`（已停用的开关：DKMaterial 1.3 的玻璃样式已并入模式 3、8 和所有实时玻璃弹窗，始终使用；旧值保留但不读取）。这两种材质由下面三个值决定，「亚克力参数」/「常驻亚克力参数」里调；主界面不再另叠底色，设置里的「背景不透明度」改为调 `DasteGlassStyleFill`。经典的模糊、色调、饱和度、明暗、亮度和背景色只在合成器拒绝该样式时作为回退使用
- `DasteGlassStyleThickness` / `…Dark` (0..100，默认 `67`；0 超薄、33 薄、67 标准、100 厚)
- `DasteGlassStyleAccent` / `…Dark` (0..100，默认 `0`，强调色浓度，颜色取 `DasteAccentColor`；100 也只是淡淡一层，占色相的 18%)
- `DasteGlassStyleFill` / `…Dark` (0..100，默认 `0`，底色浓度)
- `DastePopupEdgeLight` (0..359，默认 `315`，光照方向：0 上、90 右，315 = 左上；同上)
- `DastePopupEdgeIntensity` (0..200，默认 `100`，边缘高光 %；同上)
- `DasteLiveBlur` / `DasteLiveBlurDark` (0..100，默认 `26`)
- `DasteLiveTint` / `DasteLiveTintDark` (0..100，默认 `12`)
- `DasteLiveSaturation` / `DasteLiveSaturationDark` (0..200，默认 `100`)
- `DasteLiveBrightness` / `DasteLiveBrightnessDark` (0..200，默认 `100`)
- `DasteHdrPreference` (0 关闭, 1 自动[默认], 2 显式开启)
- `DasteRenderDevice` (0 自动[默认，SDR 用软件绘制、HDR 用显卡], 1 显卡)
- `DasteAppearance` (0 跟随系统, 1 浅色, 2 深色)
- `DasteAnimations` (0/1), `DasteAnimationSpeed` (25..400), `DasteAccentColor` (0..5), `DasteHoverAccent` (0..6), `DasteGlowPercent` (0..200)

## 4. 窗口诊断属性清单

- SDK 桥接属性：`Daste.AcrylicBackend` (1=SDK, 2=DWM, 3=Accent), `Daste.AcrylicRuntimePath` (1=Shared, 2=Private), `Daste.AcrylicStage`, `Daste.AcrylicError`, `Daste.AcrylicFactoryStatus`, `Daste.AcrylicSupportStatus`, `Daste.AcrylicTintApplied`, `Daste.AcrylicLuminosityApplied`, `Daste.BackdropState` (1=Active, 2=Fallback), `Daste.BackdropInputActive` (1/2), `Daste.NativeBackdropMode`
- Composition/LiquidGlass 属性：`Daste.LensAlphaEnabled`, `Daste.LensAlphaComposition`, `Daste.LensLayeredAlpha`, `Daste.LensStage`, `Daste.LensError`, `Daste.LensActive`, `Daste.LiveGlassHost`, `Daste.LiveGlassGeneration`, `Daste.LiveBlurAmount`, `Daste.LiveBlurValue`, `Daste.LiveTintValue`, `Daste.LiveSaturationValue`, `Daste.LiveBrightnessValue`, `Daste.LiveOverlayValue`, `Daste.LiveParameterError`, `Daste.PanelContourRadius`, `Daste.PopupSmoothRadius`, `Daste.PopupKeyedGlass`, `Daste.PopupBackdrop`, `Daste.PopupSolidSafety`, `Daste.GlassStyle` (2 柔和曲线, 3 线性回退，无 = 合成器拒绝，显示经典样式), `Daste.SmoothControl`
- HDR 与呈现属性：`Daste.HdrPreference`, `Daste.HdrRequested`, `Daste.HdrDisplayState`, `Daste.HdrOutput`, `Daste.HdrWhiteLevel`, `Daste.HdrImageOutput`, `Daste.MenuHdrOutput`, `Daste.DialogHdrOutput`, `Daste.PresentedPreference`, `Daste.PresentedMaterial`, `Daste.PresentedOpacity`
