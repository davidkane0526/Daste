# `DKMaterial` 原生材质引擎架构设计

## 1. 设计目标与边界
`DKMaterial`（位于 `DK/UI/Material/`）是面向 Win32 / DirectComposition / DWM / Qt 宿主的可复用 **C++20 静态库**，完全不依赖 Windows App SDK（`Microsoft.WindowsAppRuntime.dll`）、MFC、Qt 或 Daste 业务代码（无历史记录/同步/SQLite/MCP 依赖）。

- **独立构建**：`DK/UI/Material/CMakeLists.txt` 可独立 `cmake -S DK/UI/Material -B ...` 编译产出 `DKMaterial.lib` 与 `dk_material_test.exe`，也可通过 `add_subdirectory()` 接入 Daste 或 C ABI DLL（如 `dnest_glass.dll`）。
- **单窗单实例不变量**：`Win32Host.cpp` 维护 HWND 与 `MaterialSession::Impl` 唯一注册映射，阻止同一 HWND 同时附加多个竞争 `Compositor` / `DWM` 后端。
- **前景分离架构**：`DKMaterial` 仅负责**背景材质管线、几何裁剪、外环阴影、气泡尖角、子控件挖空与状态同步**；宿主侧的 D2D/Skia/Qt 前景、HDR `DXGI_FORMAT_R16G16B16A16_FLOAT` 交换链、原生字体排版与业务逻辑由各自宿主独立拥有。

## 2. 目录结构与模块职责

```text
DK/UI/Material/
├── CMakeLists.txt
├── include/
│   ├── MaterialParameters.h   # GlassParamsV1, MaterialKind(0..8), Backend(0..6), SurfaceRole, BlendPolicy, ControlShapeV1
│   ├── MaterialCapabilities.h # CapabilitiesSnapshot, queryCapabilities(), isMaterialAllowed(), supportsDwmSystemBackdrop()
│   ├── MaterialEngine.h       # DesktopAcrylicStrategy, EngineOptions, MaterialSession, 弹窗策略辅助函数
│   └── MaterialABI.h          # 稳定 C ABI (dkm_attach_v1, dkm_update_v1, dkm_set_visible, ...)
├── src/
│   ├── MaterialInternal.h     # 内部 WinRT/DirectComposition/WRL 互操作与驱动接口 IBackendDriver
│   ├── Diagnostics.cpp        # 线程安全错误记录 (setLastError/getLastError) 与能力门控辅助
│   ├── MaterialPolicy.cpp     # OS 版本探测 (RtlGetVersion)、无障碍/透明开关检测、calibrateDesktopAcrylicParams()
│   ├── EffectInterop.cpp      # Win2D 等价 Custom Effect 实现 (IGraphicsEffect/ID2D1PropertiesBlob: GaussianBlur + Saturation)
│   ├── GeometryClip.cpp       # Win2D D2D1GeometrySource2D 与气泡尖角几何生成 (makeBubbleGeometrySource)
│   ├── ShadowEffect.cpp       # DNest 外环裁剪 DropShadow（外环排除透明窗口主体，避免阴影透进毛玻璃采样）
│   ├── BackdropHost.cpp       # 伴生 click-through / WS_EX_TOOLWINDOW / WS_EX_NOACTIVATE 宿主窗与子类化同步
│   ├── CompositionGlass.cpp   # 通用 Windows.UI.Composition BackdropBrush 模糊 + 饱和度 + 明度 + Tint 引擎
│   ├── OpticalGlass.cpp       # Mode 6 九分区光学折射镜面场景 (OpticalGlassDriver)
│   ├── SystemBackdrop.cpp     # Mode 1/2/3B/4 原生 DWM_SYSTEMBACKDROP_TYPE 与 LegacyAccent 降级驱动
│   └── MaterialEngine.cpp     # MaterialSession 生命周期、策略路由与 Fallback 状态机
├── adapters/
│   ├── Win32Host.cpp          # 单 HWND 唯一注册表与 C ABI 查找映射
│   └── CAbiBridge.cpp         # MaterialABI.h 导出实现（结构体大小/ABI 版本校验与 noexcept HRESULT 转换）
└── tests/
    └── MaterialEngineTest.cpp # 参数钳制/混合数学、C ABI 校验、单窗互斥及 --stress 稳定性压测
```

## 3. 核心 API 与策略矩阵

### 3.1 材质枚举与默认策略路由
- **Mode 0 (`Solid`)**：无后端特效，纯色背景。
- **Mode 1 (`Mica`)** / **Mode 2 (`MicaAlt`)**：路由至 `SystemBackdropDriver` → `Backend::DwmSystem`（Windows 11 Build ≥ 22621 使用 `DWMWA_SYSTEMBACKDROP_TYPE = 2 / 4` + `DWMWA_USE_IMMERSIVE_DARK_MODE`）；在 Build < 22621 环境记为 `FallbackReason::OsUnsupported` 并显式降级 `Backend::LegacyAccent`。
- **Mode 3 (`DesktopAcrylic`)**：
  - 默认策略 `DesktopAcrylicStrategy::CalibratedComposition`：经由 `calibrateDesktopAcrylicParams()` 将 Daste 的 `tint` / `systemLuminosity` 校准映射为 `CompositionGlassDriver` 参数（`blur=34.0`、`saturation=116/112`、`darkShift=lumNorm*68`、`lightShift=4+lumNorm*71`、`cornerRadiusDip=8.0`），输出 `Backend::CompositionGlass`。
  - 可选诊断切换（`DASTE_MATERIAL_CANDIDATE=dwm`）：`DesktopAcrylicStrategy::DwmTransient` → `Backend::DwmSystem`（`DWMSBT_TRANSIENTWINDOW = 3`）。
- **Mode 4 (`Aero`)**：`Backend::LegacyAccent`（`SetWindowCompositionAttribute` state `3`）。
- **Mode 5 (`GaussianBlur`)**：策略禁用（`attach()` 返回 `false`，错误码 `ERROR_NOT_SUPPORTED`），维持既有行为。
- **Mode 6 (`LiquidGlass`)**：`OpticalGlassDriver` → `Backend::OpticalGlass`。
- **Mode 7 (`AlphaTransparency`)**：`Backend::AlphaSurface`（透明 D2D 交换链，无伴生窗）。
- **Mode 8 (`PersistentAcrylic`)**：`CompositionGlassDriver` → `Backend::CompositionGlass`。

### 3.2 `BlendPolicy` 与双层/单层宿主兼容性
- `BlendPolicy::DasteMultiLayer`（Daste 主面板默认）：`MainPanel` 下 `CompositionGlassDriver` 不叠加前缀 `overlay`（由宿主 `D2DRenderer` 独立绘制前景贴纸与文字）；弹窗角色下保留最小对比度底限（`dark ≥ 30`、`light ≥ 76`）。
- `BlendPolicy::SingleLayerHost`（DNest 宿主适用）：由伴生玻璃层一次性合成 `tint` 与 `overlay`（`100 - (100 - tint)*(100 - overlay)/100`），并支持可选 `shadowStrength`（外环裁剪阴影）与 `setBubbleBeak()`（提示气泡尖角）。

## 4. 宿主同步与生命周期不变量
1. **DComp 层级 (`CreateTargetForHwnd`)**：`DwmSystem` / `LegacyAccent` 模式采用 `WS_EX_NOREDIRECTIONBITMAP` 并以 `topmost = TRUE` 创建 DirectComposition 目标；`CompositionGlass` / `OpticalGlass` 采用伴生宿主窗口置后（同 Owner HWND Z-order 同步，带 `WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`），主窗通过 `WS_EX_LAYERED`（alpha=255）保持 `FALSE` target 叠加其上。
2. **线程与 COM 安全**：按需复用或创建当前线程 `DispatcherQueueController`，不销毁宿主既有的线程队列；`detach()` / 析构时精确摘除子类化回调、清零 `SetRoot(nullptr)`、恢复窗口样式与 DWM 属性。
3. **跨屏幕与 DPI 同步**：响应 `WM_WINDOWPOSCHANGED`、`WM_DPICHANGED` 与 `resize()`，基于物理窗口尺寸重算圆角矩形 / 气泡路径与外环阴影裁剪掩码。
