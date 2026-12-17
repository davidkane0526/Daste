# Daste / DNest 后端映射与架构对照矩阵（M0）

## 1. Daste 目标架构映射（`DK/UI/Material`）

| Daste 模式 ID | 名称 | M0 基线后端 | M1（提取核心）默认 | M2 对照候选 | 目标生产候选（待 M2 实测裁决） |
|---:|---|---|---|---|---|
| 0 | Solid | D2D `HwndRenderTarget` | 不变 | 不变 | `Backend::Solid` |
| 1 | Mica Glass | `MicaController` (Base) → DWM 2 → Accent 4 | 保留 SDK 默认 | 原生 `DWMWA_SYSTEMBACKDROP_TYPE=2` | `Backend::DwmSystem` (22621+) / 回退不假冒 |
| 2 | Mica Alt Glass | `MicaController` (BaseAlt) → DWM 4 → Accent 4 | 保留 SDK 默认 | 原生 `DWMWA_SYSTEMBACKDROP_TYPE=4` | `Backend::DwmSystem` (22621+) / 保留与 Mica 差异 |
| 3 | Desktop Acrylic | `DesktopAcrylicController` → DWM 3 → Accent 4 | 保留 SDK 默认 | 3A(SDK) / 3B(DWM 3) / 3C(Calibrated CompositionGlass) | M2 根据 SSIM/ΔE00/滑杆可用性/失焦表现实测决定 |
| 4 | Aero Glass | Accent Blur (`state=3`) → DWM 3 → Accent 4 | 保留不变 | 保留 `LegacyAccent` | `Backend::LegacyAccent` |
| 5 | Gaussian Blur | 禁用 | 禁用 | 禁用 | 禁用 |
| 6 | Liquid Glass | `LiquidGlass` 九分区光学折射 | 迁移到 `DKMaterial` `OpticalGlass` | 不变 | `Backend::OpticalGlass` |
| 7 | Alpha Transparency | DComp 透明表面 | 不变 | 不变 | `Backend::AlphaSurface` |
| 8 | Persistent live Acrylic | `LiquidGlass` Composition Blur+Saturation | 迁移到 `DKMaterial` `CompositionGlass` | 不变 | `Backend::CompositionGlass` |

## 2. DNest v106 与 Daste 共享核心差异对照

| 维度 | Daste（模式 8） | DNest v106（`dnest_glass.cpp`） | 公共库 `DKMaterial` 设计处理 |
|---|---|---|---|
| 构建系统 | C++20 静态链接进 `Daste.exe` | MSVC `/O2 /LD /MT` 编译 `dnest_glass.dll`（及 `.dat` 缓存加载） | `DK/UI/Material` 提供静态库 `DKMaterial` 与独立 C ABI 适配层 `CAbiBridge.cpp` |
| 几何裁剪 | `CompositionRoundedRectangleGeometry` | 圆角矩形 + `BubbleGeometrySource`（气泡尖角 `beak_height_dip`, `beak_direction`） | `GeometryClip` 原生支持圆角与可选气泡尖角，Daste 默认 `beakHeightDip=0` |
| 阴影 | 使用 DWM/无阴影 | `ShadowEffect`：`DropShadow` + `HollowRingGeometrySource`（外环裁剪避免玻璃采样自身阴影）+ 宿主窗口外扩 `shadowPadPx` | `ShadowEffect` 仅在 `shadowStrength > 0` 时启用，Daste 默认 `shadowStrength=0`（外观与大小完全不变） |
| 色彩合成数学 | 背景 `lightVisual` + `tintVisual`（主面板 `overlay=0`，弹窗 `max(30, overlay)`），前景 D2D 单独再绘制 `overlay` | 背景单层 `effective = 100 - (100 - tint)*(100 - overlay)/100`；Aero 通过预设函数变换 blur/overlay/saturation | 提供显式 `BlendPolicy`（`DasteMultiLayer` / `SingleLayerHost`），各自保留原有色彩公式 |
| 整体透明度 | 宿主/D2D 自行控制 | `dnest_glass_set_opacity(hwnd, opacity)` 直接设 `root.Opacity(...)` | `MaterialSession::setOpacity(float)` 作为公共可选能力 |
| 光学九分区折射 | 模式 6 独有（9 `Band` Snell 公式）+ D2D `materialRim` | 无 | 保留在 `OpticalGlass.cpp`，不强塞入 DNest 路径 |
| OLE/Shell 导出 | 无（Daste 另有独立模块） | `dnest_shell_do_drag_drop`、`dnest_ole_capture_clipboard`、`dnest_ole_do_drag_drop`、`dnest_ole_write_clipboard` 共存于同一 DLL | M7 迁移映射保留该 4 个导出不动，只将玻璃部分转发至 `DKMaterial` C ABI |
