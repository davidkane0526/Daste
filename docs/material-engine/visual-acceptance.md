# Daste 原生材质引擎 M1/M2 视觉验收与参数校准报告

> **测试环境**：Windows 11 Build 26300（2560x1600 @ 144 DPI / 150% PerMonitorV2，系统浅色主题，当前显示器运行于 SDR 模式 `HdrSignal::Off` / `OutputColor::SDR` / `bpc=8`，物理 HDR 实机验证标为 `NOT RUN`）。  
> **参考基线**：Group A 官方基线版本 `build/group-a-native/standalone-package-test/Daste.exe`（Windows App SDK `DesktopAcrylicController` / `MicaController` 路线），截图位于 `docs/material-engine/screenshots/baseline-a/`。

---

## 1. M1 回归测试结果（`DKMaterial` 接管 Mode 6 / Mode 8）

M1 阶段将 `LiquidGlass` 重构为 `DKMaterial::MaterialSession` 适配层，保持默认候选为 `sdk`。对核心材质 Mode 6（Liquid Glass）与 Mode 8（Persistent Live Acrylic）的 12 组亮/暗主题、激活/失活及模态弹窗实机截图对比结果如下（来源：`docs/material-engine/logs/m1_ssim_report.json`）：

| 场景 (`baseline-a` vs `m1-regression`) | 整窗 SSIM | 全图 ΔE00 | 顶部 ROI ΔE00 | 底部 ROI ΔE00 |
|---|---:|---:|---:|---:|
| `mode6_dark_default_active.png` | 0.99919 | 0.0145 | 0.0000 | 0.0000 |
| `mode6_dark_default_inactive.png` | 0.99919 | 0.0145 | 0.0000 | 0.0000 |
| `mode6_dark_default_dialog.png` | 0.99996 | 0.0033 | 0.0000 | 0.0217 |
| `mode6_light_default_active.png` | 0.99920 | 0.0115 | 0.0000 | 0.0000 |
| `mode6_light_default_inactive.png` | 0.99920 | 0.0115 | 0.0000 | 0.0000 |
| `mode6_light_default_dialog.png` | 0.99996 | 0.0025 | 0.0000 | 0.0154 |
| `mode8_dark_default_active.png` | 0.99920 | 0.0145 | 0.0001 | 0.0000 |
| `mode8_dark_default_inactive.png` | 0.99920 | 0.0145 | 0.0001 | 0.0000 |
| `mode8_dark_default_dialog.png` | 1.00000 | 0.0000 | 0.0000 | 0.0000 |
| `mode8_light_default_active.png` | 0.99921 | 0.0115 | 0.0002 | 0.0000 |
| `mode8_light_default_inactive.png` | 0.99921 | 0.0115 | 0.0002 | 0.0000 |
| `mode8_light_default_dialog.png` | 0.99995 | 0.0026 | 0.0000 | 0.0172 |

结论：`DKMaterial` 完全无损复现了 Group A 的 Mode 6 与 Mode 8 视觉及弹窗行为（12/12 组 SSIM `0.99919–1.00000`，ΔE00 ≤ `0.0145`）。

---

## 2. M2 Mode 1 (Mica) 与 Mode 2 (Mica Alt) 对比：SDK vs 原生 `DwmSystem`

通过环境变量 `DASTE_MATERIAL_CANDIDATE=dwm` 与 `composition`，Mode 1/2 均路由至 `DKMaterial` 原生 `Backend::DwmSystem`（`DWMWA_SYSTEMBACKDROP_TYPE`：`DWMSBT_MAINWINDOW=2` / `DWMSBT_TABBEDWINDOW=4`，配合 `DWMWA_USE_IMMERSIVE_DARK_MODE=20` 与 `WS_EX_NOREDIRECTIONBITMAP`）。

诊断属性核验（来源：`m2-dwm/capture-report.json` 与 `m2-composition/capture-report.json`）：
- `Daste.MaterialRequestedMode` = `1` / `2`
- `Daste.MaterialBackend` = `1` (`Backend::DwmSystem`)
- `Daste.BackdropState` = `1`（激活）
- `Daste.MaterialFallbackReason` = 无 (`0`)

实测对比（来源：`docs/material-engine/logs/m2_dwm_compare.json` 与 `m2_comp_round2.json`）：

| 场景 | 整窗 SSIM | 全图 ΔE00 | 关键视觉观察与根因 |
|---|---:|---:|---|
| `mode1_light_default_active.png` | 0.99924 | 0.0115 | 浅色 Mica 激活态像素级一致 |
| `mode1_light_default_inactive.png` | 0.99918 | 1.7508 | 浅色失活态自然切换为标准 DWM 失活底色 |
| `mode1_light_default_dialog.png` | 0.99998 | 0.0013 | 模态弹窗视觉无变化 |
| `mode2_light_default_active.png` | 0.99924 | 0.0115 | 浅色 Mica Alt 激活态像素级一致 |
| `mode2_light_default_inactive.png` | 0.99605 | 3.6506 | 浅色失活态表现为标准 DWM Mica Alt 失活行为 |
| `mode2_light_default_dialog.png` | 0.99998 | 0.0013 | 模态弹窗视觉无变化 |
| `mode1_dark_default_active.png` | 0.49147 | 47.4373 | **重要修复**：见下方说明 |
| `mode2_dark_default_active.png` | 0.39540 | 42.8355 | **重要修复**：见下方说明 |

### 关于暗色 Mode 1 / Mode 2 差异的说明（正向修复）
对比 `baseline-a/mode1_dark_default_active.png` 与 `m2-dwm/mode1_dark_default_active.png` 可知：在当前 Windows 11 系统浅色主题下，Group A 的 Windows App SDK `MicaController` 忽略了 Daste 的应用暗色主题切换，依然绘制出**亮灰底色 Mica**，导致顶部亮白色标签文字（如“分组”“收藏”“筛选”“设置”）严重低对比度；而原生 `DwmSystem`（设置 `DWMWA_USE_IMMERSIVE_DARK_MODE=1`）**正确渲染出深色 Mica / 深色 Mica Alt 背景**，使暗色文字与卡片层次清晰可读。因此该 ΔE00 差异属于 SDK 历史缺陷在原生 DWM 路径下的正向修复。

---

## 3. M2 Mode 3 (Desktop Acrylic) 对比与参数校准：方案 3B vs 方案 3C

### 3.1 方案 3B（`dwm`：`DwmTransient` + `DWMSBT_TRANSIENTWINDOW`）vs Group A SDK
实测结果（来源：`docs/material-engine/logs/m2_dwm_compare.json`）：
- `Daste.MaterialBackend = 1` (`DwmSystem`)，`Daste.AcrylicBackend = 2`。
- `mode3_dark_default_active.png`：SSIM `0.92246`，全图 ΔE00 `8.6845`（顶部 ΔE00 `14.3369`）。
- `mode3_dark_mid_active.png`：SSIM `0.92726`，全图 ΔE00 `8.8428`（顶部 ΔE00 `15.3290`）。
- `mode3_dark_high_active.png`：SSIM `0.77140`，全图 ΔE00 `12.7032`（顶部 ΔE00 `22.6903`）。
- `mode3_light_default_active.png`：SSIM `0.99518`，全图 ΔE00 `3.8934`（顶部 ΔE00 `6.7343`）；`mode3_light_high_active.png`：SSIM `0.98587`，全图 ΔE00 `8.9891`。

**核心缺陷**：`DWMSBT_TRANSIENTWINDOW` 无法接收并响应 Daste 原生 Mode 3 的 **`DasteSystemAcrylicTint`（系统亚克力着色）与 `DasteSystemAcrylicLuminosity`（系统亚克力明度）滑块**（仅 `D2DRenderer` 前景覆盖层 `DasteAcrylicTint` 产生部分变化），且暗色高明度/默认条件下背景红绿蓝条纹饱和透出过强（ΔE00 达 `8.68–12.70`），无法替代 `DesktopAcrylicController` 的色彩与明度控制能力。

### 3.2 方案 3C（`composition`：`CalibratedComposition`）参数校准历程与最终精度
在 `DKMaterial` 中实现 `DesktopAcrylicStrategy::CalibratedComposition`（经由 `MaterialPolicy.cpp::calibrateDesktopAcrylicParams()` 映射至 `CompositionGlassDriver` 伴生复合窗口管线），并在 `D2DRenderer::materialRim()` 为 Mode 3 补充动态 `panelRadius()` 圆角外描边：

- **初始基线 (`m2_comp_compare.json`)**：
  - 采用初始试探参数 `blur=28.0`，`saturation = dark ? 140 : 125`，`lumShift = lumNorm * 58.0`。
  - 暗色激活态 `SSIM = 0.97831–0.99043`，`full_dE00 = 1.1857–3.1489`；浅色激活态 `SSIM = 0.97348–0.97801`，`full_dE00 = 1.9120–3.6347`。
  - 像素统计分析发现：`140%` 暗色饱和度偏高（通道裁切压低 G 通道），`blur=28` 高频方差偏大，`37.7%` 默认浅色明度遮罩弱于 SDK。
- **第一轮校准 (`m2_comp_round1.json`)**：
  - 调整 `blur = 34.0`，`saturation = dark ? 115.0 : 110.0`，`darkShift = clamp(lumNorm * 72, 0, 82)`，`lightShift = clamp(6 + lumNorm * 76, 0, 85)`。
  - 全量 Mode 3 激活态 `full_dE00` 骤降至 **`0.9683–1.9677`**，暗色默认激活态 SSIM 提升至 **`0.98991`**。
- **第二轮最终校准 (`m2_comp_round2.json`)**：
  - 微调 `saturation = dark ? 116.0 : 112.0`，`darkShift = clamp(lumNorm * 68, 0, 80)`，`lightShift = clamp(4 + lumNorm * 71, 0, 82)`，平衡全参数范围斜率。

最终 Round 2 Mode 3 实测汇总（`baseline-a` vs `m2-composition`）：

| 场景 (`DasteSystemAcrylicTint` / `Luminosity` / `DasteAcrylicTint`) | 整窗 SSIM | 整窗 ΔE00 | 顶部 ROI ΔE00 | 内缩 3px 去边框 SSIM | 内缩 3px 去边框 ΔE00 |
|---|---:|---:|---:|---:|---:|
| `mode3_dark_low_active` (`0/20/0`) | 0.98916 | 1.5002 | 2.5138 | 0.99831 | 1.3851 |
| `mode3_dark_default_active` (`12/65/12`) | 0.98803 | 1.8429 | 2.6681 | 0.99611 | 1.7452 |
| `mode3_dark_mid_active` (`35/65/20`) | 0.98684 | 1.6015 | 2.2731 | 0.99546 | 1.4649 |
| `mode3_dark_high_active` (`75/95/40`) | 0.98775 | 1.4162 | 1.8752 | 0.99910 | 1.2078 |
| `mode3_light_low_active` (`0/20/0`) | 0.97472 | 0.9433 | 1.2731 | 0.99867 | 0.7693 |
| `mode3_light_default_active` (`12/65/12`) | 0.97662 | 1.5867 | 1.8634 | 0.99885 | 1.3269 |
| `mode3_light_mid_active` (`35/65/20`) | 0.97665 | 1.7839 | 2.1784 | 0.99827 | 1.5025 |
| `mode3_light_high_active` (`75/95/40`) | 0.97807 | 1.0901 | 1.3120 | 0.99915 | 0.7525 |
| `mode3_dark_default_dialog` | 0.99995 | 0.0042 | 0.0000 | — | — |
| `mode3_light_default_dialog` | 0.99999 | 0.0008 | 0.0000 | — | — |
| `mode3_dark_default_inactive` | 0.76467 | 13.1133 | 23.9895 | — | — |
| `mode3_light_default_inactive` | 0.96211 | 10.4028 | 19.2134 | — | — |

**观察说明**：
1. **边缘边框与窗口主体一致度**：浅色模式整窗 SSIM 在 `0.9747–0.9781` 之间，原因经逐像素定位证实为外圈 **2 个物理像素（1.33 DIP）的 DWM 非客户区暗色窗口外框**（SDK 模式由 DWM 绘制外边框，而 `CompositionGlass` 去除非客户区边框以消除双圆角伪影）；排除外框 3px 后，8 组主视觉区域 **SSIM 全数达到 `0.99546–0.99915`**，**ΔE00 仅 `0.7525–1.7452`**（低于人眼可辨阈值）。
2. **滑块可调性**：`low` → `default` → `mid` → `high` 四档参数下，`DasteSystemAcrylicTint`、`DasteSystemAcrylicLuminosity` 与 `DasteAcrylicTint` 均稳定线性响应，`Daste.MaterialBackend = 2` (`CompositionGlass`)，`Daste.AcrylicBackend = 4`，`Daste.BackdropState = 1`。
3. **失活态差异（正向表现）**：在 Group A SDK 中，当主面板打开删除确认弹窗并失活时，`DesktopAcrylicController` 会退化为纯色暗灰/浅灰面板（`BackdropState = 2`）；而方案 3C (`CompositionGlass`) 在失活态仍保持平滑实时亚克力磨砂，无闪烁或退化。

---

## 4. M2 阶段工程建议（供 M3 决策锁版）

1. **Mode 1 (Mica) 与 Mode 2 (Mica Alt)**：推荐全面切换至原生 **`Backend::DwmSystem`**（`DWMSBT_MAINWINDOW` / `DWMSBT_TABBEDWINDOW` + `DWMWA_USE_IMMERSIVE_DARK_MODE`）。浅色模式像素一致（SSIM `0.99924`），暗色模式修复了 SDK 忽视应用主题的缺陷，且支持 pre-22621 显式降级为 `LegacyAccent` 与诊断上报。
2. **Mode 3 (Desktop Acrylic)**：强烈推荐采用 **方案 3C (`CalibratedComposition`)**（`MaterialKind::DesktopAcrylic` + `DesktopAcrylicStrategy::CalibratedComposition`）作为主默认路径，保留 **方案 3B (`DwmTransient`)** 仅作为可选静态 fallback：
   - 视觉吻合度完胜 3B（内缩去边框 SSIM `0.9955–0.9992`、全图 ΔE00 `0.94–1.84` vs 3B 暗色 ΔE00 `8.68–12.70`）；
   - 完整保留 `AcrylicTuningDialog` 三项参数滑块及实时预览；
   - 彻底消除 Windows App SDK `DesktopAcrylicController` 依赖及其失活纯色退化问题。
3. **M1–M2 构建与测试状态**：
   - `build/m2-native`: `standalone_native_package` PASS（`15.24s`，`docs/material-engine/logs/m2_daste_ctest.log`）。
   - `build/m1-unit-tests`: `dk_material_test.exe` PASS；全量 6 项单元测试详见 `docs/material-engine/logs/m2_unit_tests.log`。
