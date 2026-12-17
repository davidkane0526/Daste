# Daste 原生材质引擎统一与减包总验收状态报告

> **工作分支**：`feat/native-material-engine`（基于 `main` 提交 `89a3ee653438fe098663082408e22a0321da1d80`）。  
> **隔离原则**：未改动 `D:\文稿\ChatGPT\Daste`、`E:\Daste`、`%LOCALAPPDATA%\Daste`、`HKCU\Software\Daste` 与 DNest 文件，未向 `origin/main` 推送或发布任何 Release。

---

## 1. 全项目 M0–M7 验收矩阵（严格按实测结果标记 `PASS` / `NOT RUN`）

| 阶段 / 验收项 | 状态 | 关键实测数值与证据路径 |
|---|---|---|
| **M0 三基线建立** | **PASS** | `baseline.json`、`size-baseline.json`、`material-inventory.md`、`backend-matrix.md`；Alpha 203 官方 SHA256 与 DNest v106 SHA256 核验通过；Group A 22 组实机截图（`screenshots/baseline-a/`）与 30 次冷启动基线（中位数 `996.16 ms`、`P95 1124.0 ms`，工作集 `141.80 MiB`）已记录 |
| **M1 公共引擎 `DKMaterial` 提取** | **PASS** | `DK/UI/Material/` 可独立编译 `DKMaterial.lib`；`LiquidGlass.cpp` 迁移为轻量适配层；`m1_dkmaterial_test.log`、`m1_daste_ctest.log`（`16.24s`）、`m1_unit_tests.log`（6/6 PASS）；Mode 6/8 12/12 组截图回归 SSIM **`0.99919–1.00000`**（`m1_ssim_report.json`） |
| **M2 原生系统材质与 Mode 3 校准** | **PASS** | 锁定 Mode 1/2 → `DwmSystem`（浅色 SSIM `0.99924`，暗色正向修复 SDK 忽略应用暗色主题的灰底缺陷）；锁定 Mode 3 → `CalibratedComposition` (3C)，2 轮校准后全图 ΔE00 **`0.9433–1.8429`**、内缩去外框 SSIM **`0.99546–0.99915`**（`visual-acceptance.md`、`m2_comp_round2.json`） |
| **M3 宿主切换与真实诊断** | **PASS** | `AcrylicLayer.h` 默认切为 `DKMaterial`；实现真实 `Daste.MaterialBackend` / `Daste.BackdropState` / `Daste.AcrylicBackend=4` / `Daste.AcrylicTintApplied` / `Daste.AcrylicLuminosityApplied`，不设置 `AcrylicRuntimePath`；支持 `--self-test-acrylic`（兼容）与 `--self-test-materials` |
| **M4 移除 Windows App SDK 与构建/CI 清理** | **PASS** | 删除 `NativeAcrylicBridge.h`、`NativeAcrylicBridge/`、`scripts/build-native-acrylic.ps1`；清理 `NativeApplication.cmake`、`TestNativePackage.cmake`、`build-native.ps1`、`Daste.iss`、`package-native-installer.ps1`、`check-native-panel.ps1` 与 CI 工作流；`verify_native_pe_imports.py` 扩展拒绝 App SDK 导入 |
| **M5 自动更新与事务回滚测试** | **PASS** | `scripts/DasteUpdate.ps1 -SelfTest` 通过全部 **9 项基础事务 + 7 项历史工作区 + 4 项无运行时迁移/回滚测试**（`m5_updater_selftest.log`）：含验证哈希清理旧 `AcrylicRuntime/`、保留外置用户文件 `user-note.txt`、失败完整恢复旧 `AcrylicRuntime/` |
| **M6 Group D 构建与打包烟测** | **PASS** | `build/group-d-native` `standalone_native_package` PASS（`13.46s`，`m6_group_d_ctest.log`），涵盖 PE 审计、MCP Stdio、`--self-test-acrylic`、`--self-test-materials`、PDB 校验与 3 项崩溃转储夹具 |
| **M6 四组包体对比（ZIP）** | **PASS** | `size-comparison.json`：Group D 便携 ZIP 降至 **`2,009,350` B（`1.9163 MiB`）**，仅 **7 个文件**，相较 Group A 复现 ZIP（`44,188,965` B / `42.1419 MiB` / 289 文件）实现 **95.45% ZIP 减包**，解压体积从 **`107.8401 MiB` 降至 `5.9547 MiB`（减少 94.48%）** |
| **M6 运行时加载模块与 PE 审计** | **PASS** | `native-dependency-audit.txt` 零 SDK 导入；`m6_runtime_modules.json` 实机覆盖 Mode 1/2/3/6/8（各 119–120 模块），**`forbiddenMatches = 0`** |
| **M6 Group D 全材质实机截图与冷启动/内存** | **PASS** | 42/42 组全材质（Modes 0–8 除 5、Mode 3 参数扫描、弹窗/激活/失活）完成（`m6_group_d_vs_a.json`）；30 次冷启动首帧中位数 **`983.14 ms`**（Group A `996.16 ms`，快 13 ms）、P95 **`1062.92 ms`**（Group A `1124.0 ms`，快 61 ms）、工作集中位数 **`144.36 MiB`**（Group A `141.80 MiB`，+2.56 MiB / +1.8%） |
| **M6 压力浸泡测试 (`--stress`) 与核心单测** | **PASS** | `m6_soak_test.log`：1000 次显隐 + 100 次材质切换 + 50 次主题切换，`GDI=0->0 (delta=0)`、`USER=5->3 (delta=-2)`、`WS=13.11->13.16 MiB`，无残留子窗；`m6_unit_tests.log` 7/7 核心单测 PASS（`0.72s`） |
| **M7 公共库架构、映射、DNest 与运维文档** | **PASS** | 已完成 `architecture.md`、`migration-mapping.md`、`dnest-adapter.md`、`compatibility.md`、`update-and-rollback.md`、`visual-acceptance.md` 与本报告 |
| **Inno Setup 安装包 `.exe`（B/C/D 组）与静默安装卸载** | **NOT RUN** | 本机未安装 Inno Setup 6（`ISCC.exe` 缺失），需在 CI / 安装 `ISCC.exe` 的打包机运行 `package-native-installer.ps1` |
| **无 Windows App SDK 断网干净 VM 实测** | **NOT RUN** | 本机预装 `Microsoft.WindowsAppRuntime.*` Appx 包，需在 `Get-AppxPackage *WindowsAppRuntime*` 为空的纯净 VM 实机运行 `compatibility.md` 第 3.1 节清单 |
| **物理 HDR 显示器实机验收** | **NOT RUN** | 本机显示器当前为 SDR（`HdrSignal::Off` / `OutputColor::SDR` / `bpc=8`），需连接 HDR 显示器按 `compatibility.md` 第 3.2 节执行 `Collect-DasteAcceptance.ps1` |
| **Alpha 198 / 203 真实安装版原地升级回归与多屏跨 DPI** | **NOT RUN** | 需结合 `.exe` 安装包与本地测试更新源在隔离 VM 验证，见 `update-and-rollback.md` 第 3.2 节 |

---

## 2. 核心量化对比汇总

### 2.1 四组产物包体与文件数实测（来源：`size-comparison.json`）

| 组别 | 便携 ZIP 字节 / MiB | 解压总字节 / MiB | 文件总数 | `AcrylicRuntime` 解压体积 / 文件数 | `Daste.exe` 字节 / MiB |
|---|---:|---:|---:|---:|---:|
| **Alpha 203 官方发布包** | 44,161,220 B (`42.12 MiB`) | 112,572,696 B (`107.36 MiB`) | 289 | 106,567,481 B (`101.63 MiB`) / 282 | 5,927,936 B (`5.65 MiB`) |
| **Group A（源码复现基线）** | 44,188,965 B (`42.14 MiB`) | 113,078,552 B (`107.84 MiB`) | 289 | 106,567,481 B (`101.63 MiB`) / 282 | 6,433,792 B (`6.14 MiB`) |
| **Group B（A 仅移除 Runtime）** | 2,153,568 B (`2.05 MiB`) | 6,511,071 B (`6.21 MiB`) | 7 | 0 B / 0 | 6,433,792 B (`6.14 MiB`) |
| **Group C（`DKMaterial` + SDK 对照）** | 44,047,805 B (`42.01 MiB`) | 112,813,848 B (`107.59 MiB`) | 289 | 106,567,481 B (`101.63 MiB`) / 282 | 6,169,088 B (`5.88 MiB`) |
| **Group D（`DKMaterial` 无 SDK 候选）** | **2,009,350 B (`1.92 MiB`)** | **6,243,930 B (`5.95 MiB`)** | **7** | **0 B / 0** | **6,160,896 B (`5.88 MiB`)** |

---

## 3. 已知差异与发布门控结论

1. **已核准视觉/行为差异**：
   - Mode 1 / Mode 2 暗色模式下修复了原 App SDK `MicaController` 忽视应用暗色主题的灰底问题，正确呈现深色 Mica / Mica Alt；
   - Mode 3 在失去焦点（打开弹窗并激活背景窗口）时，由原 SDK 的纯色灰块退化改为 `CalibratedComposition` 平滑实时磨砂；因无非客户区 2px 边框，主区域内缩 3px SSIM `0.99546–0.99915`（全图 ΔE00 `0.9556–1.8589`）。
2. **发布申请状态**：**暂缓发布（HOLD）** — 需用户审阅全部变更并补齐四项标注为 `NOT RUN` 的环境验收（Inno Setup `.exe` 构建、无 App SDK 纯净 VM、物理 HDR 显示器、Alpha 198/203 本地更新源原地升级）后方可批准合入主线并发布。
