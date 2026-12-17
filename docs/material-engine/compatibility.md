# 兼容性、运行环境与 PE/模块审计说明

## 1. Windows 版本与能力矩阵（`CapabilitiesSnapshot`）

`DK/UI/Material/src/MaterialPolicy.cpp` 通过 `RtlGetVersion`、DWM 状态与系统个性化/无障碍开关实时计算 `CapabilitiesSnapshot`：

| 系统与环境条件 | `backdropAllowed` | `systemBackdropSupported` | Mode 1/2 (`Mica`/`MicaAlt`) | Mode 3 (`DesktopAcrylic`) | Mode 4 (`Aero`) | Mode 6 / Mode 8 (`Optical`/`Persistent`) |
|---|---|---|---|---|---|---|
| **Windows 11 Build ≥ 22621**（透明开启、非高对比度，本次实机：Build 26300） | `true` | `true` | 原生 `Backend::DwmSystem` (`DWMSBT_MAINWINDOW=2`, `DWMSBT_TABBEDWINDOW=4`) | 默认 `Backend::CompositionGlass`（`CalibratedComposition`）；诊断可选 `Backend::DwmSystem` | `Backend::LegacyAccent` (`ACCENT_ENABLE_BLURBEHIND`) | `Backend::OpticalGlass` / `Backend::CompositionGlass` |
| **Windows 11 Build 22000**（无官方 `DWMSBT_*` API） | `true` | `false` | `FallbackReason::OsUnsupported (5)`，不以实时模糊冒充 Mica，显式降级 `LegacyAccent` | `Backend::CompositionGlass` | `Backend::LegacyAccent` | `Backend::OpticalGlass` / `Backend::CompositionGlass` |
| **Windows 10 (≥ 1809 / 19045)** | `true` | `false` | 降级 `LegacyAccent` + 显式 `OsUnsupported` | `Backend::CompositionGlass`（需系统 DComp；失败降级 `LegacyAccent`/`Solid`） | `Backend::LegacyAccent` | `Backend::CompositionGlass` / 降级 `Solid` |
| **高对比度模式开启 / `EnableTransparency=0` / DWM 禁用** | `false` | `false` | `FallbackReason::PolicyDisallowed (4)` → `Solid` | `FallbackReason::PolicyDisallowed (4)` → `Solid` | `FallbackReason::PolicyDisallowed (4)` → `Solid` | 退回 D2D `Solid` 渲染 |
| **物理 HDR vs SDR 显示器** | — | — | 前景保留 `HdrPolicy` + `scRGB FP16`；无 HDR 回退 SDR `BGRA8` | 前景保留 `HdrPolicy` + `scRGB FP16`（SDR `BGRA8` 回退） | 同左 | 同左 |

---

## 2. Group D 静态 PE 导入与运行时加载模块审计

### 2.1 静态 PE 导入与延迟加载审计（`verify_native_pe_imports.py`）
- 目标：`build/group-d-native/standalone-package-test/Daste.exe`（SHA256 `24eead796d4809556ab18b82776786f32e4477a4f881ab853e60a96e4cae70d3`）
- 证据：`build/group-d-native/Testing/Temporary/native-dependency-audit.txt`
- 结果：**PASS** — 仅导入 Windows 标准系统 DLL（`advapi32.dll`、`d2d1.dll`、`d3d11.dll`、`d3dcompiler_47.dll`、`dcomp.dll`、`dwmapi.dll`、`dwrite.dll`、`dxgi.dll`、`user32.dll` 等）及静态运行时。**无** `mfc*`、`ditto*`、`focus.dll`、`icu_loader.dll`、`DasteAcrylicBridge.dll`、`Microsoft.WindowsAppRuntime*` 或 `Microsoft.UI.Composition*`。

### 2.2 实机运行加载模块审计（`docs/material-engine/logs/m6_runtime_modules.json`）
在真实桌面进程中依次激活 Mode 1、Mode 2、Mode 3、Mode 6、Mode 8 并扫描 `Process.Modules` 全部已加载 DLL：
- **Mode 1** (`MatBackend=1` `DwmSystem`): 加载 119 个模块，违规 SDK 模块数 `0` — **PASS**
- **Mode 2** (`MatBackend=1` `DwmSystem`): 加载 119 个模块，违规 SDK 模块数 `0` — **PASS**
- **Mode 3** (`MatBackend=2` `CompositionGlass`): 加载 120 个模块，违规 SDK 模块数 `0` — **PASS**
- **Mode 6** (`MatBackend=3` `OpticalGlass`): 加载 119 个模块，违规 SDK 模块数 `0` — **PASS**
- **Mode 8** (`MatBackend=2` `CompositionGlass`): 加载 120 个模块，违规 SDK 模块数 `0` — **PASS**

---

## 3. 未在本机运行项（标记为 `NOT RUN` 及手工验收指南）

由于当前宿主机物理条件限制，以下条目未自动实机运行，严格标为 **`NOT RUN`**，发布前须在目标物理机/干净虚拟机按以下步骤实测：

1. **未安装 Windows App SDK 的干净无网虚拟机测试 (`NOT RUN`)**
   - 原因：当前开发宿主机系统预先安装有 `Microsoft.WindowsAppRuntime.*` Appx 包；虽已通过静态 PE 检查与运行时 `Process.Modules` 审计确认 Group D 零加载任何 App SDK 模块，但仍需在全新无网 VM（`Get-AppxPackage *WindowsAppRuntime*` 为空）核验独立性。
   - 验证命令：拷贝 Group D 便携包，分别切换材质 Mode 1/2/3/4/6/7/8 与亮/暗主题，运行 `Daste.exe --self-test-materials` 及实机面板操作。
2. **物理 HDR 显示器实机测试 (`NOT RUN`)**
   - 原因：当前显示器运行于 SDR 模式（`windows_display_capability_test.exe` 输出 `topology=1 advanced=1 hdr-state=5 output=1 white-known=1 bpc=8`，`HdrSignal::Off`、`OutputColor::SDR`）。
   - 验证流程：在连接支持 HDR 的物理显示器上开启 Windows HDR，运行 `scripts/Collect-DasteAcceptance.ps1`，核查 `Daste.HdrDisplayState`、`Daste.HdrOutput`、`Daste.HdrImageOutput`、`Daste.HdrWhiteLevel`，切换 SDR ↔ HDR ↔ SDR、修改 HDR 参考白滑块并实拍检查透明前景色温与 HDR 图片显示。
3. **Win10 (19045) / Win11 (22000) / 多显示器异构 DPI 实机测试 (`NOT RUN`)**
   - 当前实机仅覆盖单屏 Windows 11 Build 26300 @ 144 DPI（150% 缩放）；多屏负坐标跨 DPI 拖动与旧版系统降级效果待物理机实测。
