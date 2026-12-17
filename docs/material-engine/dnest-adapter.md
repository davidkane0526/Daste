# DNest v106 `DKMaterial` C ABI 适配方案说明

> **范围声明**：根据开发规范要求，本轮**未修改任何 DNest 工作树或源码**；本文档仅基于随附源码包 `dnest_2.0.0_pyside6_mvvm-v106.zip`（SHA256 `4a81bb9507af0eb3346dbd603b344dcf970fefc3b66dd6dd9c4b409ce819b07d`）中的 `native/dnest_glass/dnest_glass.cpp`、`dnest/services/persistent_glass.py`、`dnest/widgets/window/windows/window_effect.py` 与 `scripts/build_glass_dll.py` 提供精确的 C ABI 接入规范与零破坏迁移方案，供后续授权专项迁移时直接实施。

---

## 1. DNest v106 现有玻璃体系与 Daste 差异审计

| 维度 | DNest v106 (`native/dnest_glass/dnest_glass.cpp` + `persistent_glass.py`) | `DKMaterial` 公共静态引擎 | 迁移对策 |
|---|---|---|---|
| 构建产出形态 | 通过 `scripts/build_glass_dll.py` 编译单文件 **`dnest_glass.dll`**，打包为资源并动态加载 | `DKMaterial.lib` + `DK/UI/Material/include/MaterialABI.h` + `adapters/CAbiBridge.cpp` | 将 `dnest_glass.cpp` 瘦身为静态链接 `DKMaterial.lib` 的薄导出垫片（Shim），保留全部原有 DLL 导出符号与 PySide6 `ctypes` 调用协议 |
| 混合层策略 | 单层宿主（Qt 透明窗口直接叠加 `CompositionGlass` 底衬，`tint` + `overlay` 由玻璃层统一计算：`100 - (100-tint)*(100-overlay)/100`） | 内置 `BlendPolicy::SingleLayerHost` | DNest 适配器在构造 `GlassParamsV1` 时显式传入 `BlendPolicy::SingleLayerHost`，完整保留 DNest 的不透明度曲线与颜色合成 |
| 独有几何与阴影 | 1. **外环裁剪阴影 (`DropShadow`)**：`shadowStrength > 0` 时伴生宿主窗口四边外扩 `pad = round(32 * scale)` px，并通过 `CompositionGeometricClip` 将阴影掩码挖空面板内部。<br>2. **气泡尖角 (`set_bubble_beak`)**：支持方向 `-1`/`0`/`+1`（Tooltip/Bubble）。<br>3. **QPalette 自动取色与透明度叠加 (`set_opacity`)** | 完整内置于 `ShadowEffect.cpp`、`GeometryClip.cpp`（`makeBubbleGeometrySource`）与 `MaterialSession::setOpacity()` / `setBubbleBeak()` | 直接映射至 `dkm_set_bubble_beak()` / `dkm_set_opacity()` 及 `GlassParamsV1.shadowStrength` |
| Acrylic / Mica 回退 | Python 侧 `window_effect.py` 通过 Win32 API 处理传统 Aero/Acrylic/Mica，但在不同 Win11 版本缺少统一能力探测与 `SystemBackdrop` 封装 | `DKMaterial` 原生集成 `MaterialKind::Mica (1)`、`MicaAlt (2)`、`DesktopAcrylic (3)`、`Aero (4)` 及能力探测 `queryCapabilities()` | Python `WindowEffect` 可按需切由 `dnest_glass.dll` 统一分发 `Mica`/`MicaAlt`/`DesktopAcrylic` 策略，保留原 GUI 与主题配置键兼容 |

---

## 2. `dnest_glass.dll` 旧导出 → `DKMaterial` (`MaterialABI.h`) 精确映射

| DNest v106 旧导出签名 | 对应 `DKMaterial` 调用 (`MaterialABI.h` / `MaterialParameters.h`) | 关键映射与兼容细节 |
|---|---|---|
| `dnest_glass_attach(HWND, float blur, UINT32 rgb, int tint, int overlay, int sat, int bright, float radiusDip, float shadowStrength, int isMainPanel)`（等价旧版参列） | `GlassParamsV1 gp{}; gp.rgb = rgb; gp.blur = blur; gp.tint = tint; gp.overlay = overlay; gp.saturation = sat; gp.brightness = bright; gp.cornerRadiusDip = radiusDip; gp.shadowStrength = shadowStrength; gp.blendPolicy = BlendPolicy::SingleLayerHost; gp.flags = kGlassFlagPersistent | (dark ? kGlassFlagDark : 0);` → `dkm_attach_v1((uintptr_t)hwnd, role, (uint32_t)MaterialKind::PersistentAcrylic, &gp)` | 按窗口类型映射 `SurfaceRole`（主面板 `0`、菜单 `1`、气泡提示 `3`、预览 `4`），`MainPanel` 下保持 `radiusDip` 由 Qt 传参透传 |
| `dnest_glass_update(...)` | 构造更新后的 `GlassParamsV1` → `dkm_update_v1((uintptr_t)hwnd, &gp)` | 实时响应滑块或 QPalette 主题色变化，返回 `HRESULT` 转 `BOOL`/错误码与原 DLL 语义一致 |
| `dnest_glass_set_visible(HWND, BOOL)` | `dkm_set_visible((uintptr_t)hwnd, visible ? 1 : 0)` | 对接 Qt `showEvent` / `hideEvent` 与淡入淡出状态 |
| `dnest_glass_set_opacity(HWND, float)` | `dkm_set_opacity((uintptr_t)hwnd, opacity)` | 驱动伴生根视觉节点透明度（匹配 DNest fade 动画） |
| `dnest_glass_set_bubble_beak(HWND, float heightDip, int dir)` | `dkm_set_bubble_beak((uintptr_t)hwnd, heightDip, dir)` | 直接复用 `GeometryClip.cpp` 对称三角气泡轮廓 |
| `dnest_glass_resize(HWND, UINT w, UINT h, float dpi)` | `dkm_resize((uintptr_t)hwnd, w, h, dpi)` | 匹配 `hidpi_utils.py` PerMonitorV2 物理尺寸 |
| `dnest_glass_sync(HWND)` | `dkm_sync((uintptr_t)hwnd)` | 同步 owner 窗口位置与 Z-order（含外环阴影外扩偏移 `pad`） |
| `dnest_glass_paint_control(HWND parent, HWND child, const ControlRect*, int count)` | `ControlShapeV1` 数组映射 → `dkm_paint_control(...)` / C++ `MaterialSession::paintControl` | 若后续需要通过 `MaterialABI.h` 开放子控件形状绘制，只需在 `MaterialABI.h` 增加 2 个 C 函数声明并复用 `Win32Host.cpp` 的 `MaterialSession` 查找器 |
| `dnest_glass_detach(HWND)` | `dkm_detach((uintptr_t)hwnd)` | 安全幂等销毁并撤销 Win32 子类化钩子 |
| 系统材质切换（`window_effect.py`） | `dkm_attach_v1((uintptr_t)hwnd, role, 1 /*Mica*/ | 2 /*MicaAlt*/ | 3 /*DesktopAcrylic*/ | 4 /*Aero*/, &gp)` + `dkm_query_result_v1()` | 替代原生 Win11 下易失效的非官方 Composition 属性调用，可查回具体后端与 `fallbackReason` |

---

## 3. 构建与 `.dat` 资源打包说明（供后续 DNest 仓库实施）

1. **CMake / MSVC 编译 `dnest_glass.dll`**：
   - 使用与 `DKMaterial` 一致的 MSVC 19.x / Windows SDK ≥ 10.0.22621 / C++20 / `/MT` 静态运行时选项（避免目标机器缺少 VCRUNTIME 依赖）：
     ```cmake
     add_subdirectory(path/to/DK/UI/Material DKMaterial)
     add_library(dnest_glass SHARED dnest_glass_shim.cpp dnest_glass.def)
     target_link_libraries(dnest_glass PRIVATE DKMaterial)
     target_compile_features(dnest_glass PRIVATE cxx_std_20)
     set_property(TARGET dnest_glass PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
     ```
2. **`.dat` 打包与加载路径兼容性**：
   - `scripts/build_glass_dll.py` 将编译产物 `dnest_glass.dll` 重命名或打包进受保护资源目录（`.dat` / 资源归档）并供 `persistent_glass.py` 解压/加载。
   - 由于 `DKMaterial.lib` 全量静态链接至 `dnest_glass.dll`，且内部仅静态/延迟依赖 Windows 系统 DLL（`dwmapi.dll`、`d3d11.dll`、`dxgi.dll`、`dcomp.dll`、`user32.dll`、`gdi32.dll`、`Windows.UI.Composition` 系统 WinRT），**`dnest_glass.dll` 为单文件零外部三方 DLL 依赖**，完全兼容现有 `.dat` 加载与卸载清理机制。
3. **后续授权迁移待验证项（当前 `NOT RUN`）**：
   - Qt 主窗口 / 托盘弹窗 / `GlassMenu` / `Tooltip` / `Preview` / QR 窗口在不同 DPI（100%–200%）下的置顶、淡入淡出及鼠标穿透行为；
   - DNest 原有 `OLE` / `Shell` / 剪贴板监听与 Qt 事件循环兼容回归测试。
