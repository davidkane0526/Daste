# Daste 材质引擎迁移与宿主映射清单

本文档记录 Daste 宿主从原生 Windows App SDK（`NativeAcrylicBridge` + 独立 `LiquidGlass.cpp`）迁移至 `DKMaterial` 静态库后各窗口、配置键及诊断属性的精确映射。

## 1. 源码文件变更映射

| 组件 | 改造前 (`89a3ee6`) | 改造后 (`feat/native-material-engine`) | 说明 |
|---|---|---|---|
| 核心玻璃引擎 | `DK/UI/Renderer/LiquidGlass.cpp`（内联 WinRT/DComp） | `DK/UI/Material/src/*` (`DKMaterial.lib`) + `LiquidGlass.cpp` 适配壳 | 保留 `LiquidGlass` C++ 接口与 `thread_local PersistentGlassParameters`，底层委托 `dk::material::MaterialSession` |
| 系统与亚克力桥 | `DK/UI/Renderer/NativeAcrylicBridge.h` + `NativeAcrylicBridge/*` | **已删除**；由 `DK/UI/Renderer/AcrylicLayer.h` 调用 `DKMaterial::MaterialSession` 替代 | 彻底移除 `Microsoft.WindowsAppRuntime.Bootstrap.lib`、`DesktopAcrylicController` 与 `MicaController` |
| 构造与安装配置 | `cmake/NativeApplication.cmake`, `scripts/build-native-acrylic.ps1`, `installer/Daste.iss`, `scripts/build-native.ps1` | 移除 `DASTE_NATIVE_ACRYLIC_RUNTIME`、`build-native-acrylic.ps1` 与 `AcrylicRuntime` 安装条目 | 保持全部 D2D/DWM/DXGI/D3D11/SQLite/PDB 策略与 `/MT` 编译选项不变 |
| PE 与打包校验 | `cmake/TestNativePackage.cmake`, `scripts/verify_native_pe_imports.py`, `scripts/check-native-panel.ps1` | 禁止出现 `AcrylicRuntime`、`DasteAcrylicBridge.dll`、`Microsoft.WindowsAppRuntime*`；双跑 `--self-test-acrylic` 与 `--self-test-materials` | 保留旧命令兼容性同时拒绝伪装旧 SDK 标志 |
| 自动更新脚本 | `scripts/DasteUpdate.ps1`（强制要求 `AcrylicRuntime/` 存在） | 支持无 Runtime 7 文件清单；对已提交老版本升级执行基于哈希与重解析点校验的旧 SDK 清理及完整回滚 | 保留用户及未知文件，无递归删目录 |

## 2. Daste 窗口角色与参数映射

| Daste 宿主类 | `SurfaceRole` | 材质路由 | 参数来源与保留语义 |
|---|---|---|---|
| 主面板 (`EmbeddedHistoryPanel`) | `MainPanel` | `0`: `Solid`；`1/2`: `DwmSystem`；`3`: `CalibratedComposition`（可切 `DwmTransient`）；`4`: `LegacyAccent`；`5`: 禁用；`6`: `OpticalGlass`；`7`: `AlphaSurface`；`8`: `CompositionGlass` | 亮暗主题分别读取 `DasteSystemAcrylicTint`、`DasteSystemAcrylicLuminosity`、`DasteAcrylicTint`；保留 Mode 3/6/8 `D2DRenderer` HDR (`scRGB FP16`) 与描边逻辑 |
| 右键/多级子菜单 (`NativeMenu`) | `Menu` | 经由 `PopupMaterialPolicy` 解析：材质开启时固定映射为 Mode 8 (`PersistentAcrylic` / `CompositionGlass`)，不透明度下限 `dark ≥ 30` / `light ≥ 76` | 保留 GDI color-key、键盘导航及嵌套子菜单层级 |
| 设置/确认对话窗 (`DialogChrome`, `NativePrompt`, `AcrylicTuningDialog`, 快捷键/导入框) | `Dialog` | 同 `PopupMaterialPolicy`，支持实时预览 `acrylicParameters()`（Mode 3 即时刷新 `nativeSession_.update()`）与取消回滚 | 保留所有控件对比度策略与 `HDR` / `SDR` 降级 |

## 3. 诊断窗口属性对比（`GetPropW` / `--self-test-*`）

| 窗口属性 (`Daste.*`) | 改造前 (SDK) | 改造后 (Group D 原生 `DKMaterial`) | 说明 |
|---|---|---|---|
| `Daste.MaterialRequestedMode` | 无 | `0..8` (`1,2,3,4,6,7,8`) | 请求的材质 ID |
| `Daste.MaterialBackend` | 无 | `1`=`DwmSystem`, `2`=`CompositionGlass`, `3`=`OpticalGlass`, `4`=`AlphaSurface`, `5`=`LegacyAccent` | 实际激活后端枚举值 |
| `Daste.MaterialFallbackReason` | 无 | `0` (`None`) 或 `FallbackReason` 枚举 | 降级原因码（如 pre-22621 `OsUnsupported=5`） |
| `Daste.MaterialHResult` | 无 | `HRESULT`（`0` = `S_OK`） | 最近一次系统调用返回码 |
| `Daste.AcrylicBackend` | `1` (SDK) / `2` (DWM) / `3` (Accent) | `4` (`CalibratedComposition`) / `2` (`DwmSystem`) / `3` (`LegacyAccent`) | 不再写入 `1` (SDK) |
| `Daste.AcrylicRuntimePath` | `2` (私有) / `1` (共享) | **未设置 (`nullptr` / `0`)** | 严禁伪造私有/共享 SDK 路径 |
| `Daste.BackdropState` | `1` (Active) / `2` (Fallback) | `1` (Active) / `2` (Fallback) | Mode 3 失焦后在 `CalibratedComposition` 下仍保持 `1` |
| `Daste.AcrylicTintApplied` | `tint + 1` | `tint + 1`（默认 `13`） | 实际应用于 `MaterialSession` 的 Tint Readback |
| `Daste.AcrylicLuminosityApplied` | `lum + 1` | `lum + 1`（默认 `66`） | 实际应用于 `MaterialSession` 的 Luminosity Readback |
