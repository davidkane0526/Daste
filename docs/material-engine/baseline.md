# Daste / DNest 原生材质引擎 M0 基线报告

## 1. 三基线与工作区隔离声明

- **已审计提交**：`89a3ee653438fe098663082408e22a0321da1d80`
- **实际 `origin/main` HEAD**：`89a3ee653438fe098663082408e22a0321da1d80`（与已审计基线完全一致）
- **开发仓库与分支**：`C:\Users\DK\.gemini\antigravity\scratch\Daste-material-engine` (`feat/native-material-engine`)
- **生产/用户目录未修改声明**：`D:\文稿\ChatGPT\Daste`（含未提交 iPhone 同步代码）、`E:\Daste`（Alpha 203 生产安装目录）、`%LOCALAPPDATA%\Daste` 与 `HKCU\Software\Daste` 均未写入或改动。
- **Alpha 203 官方 Release 校验**：
  - `Daste-alpha203-setup-x64.exe`：`31,777,561` B (30.3054 MiB)，SHA256 `4dec9e7ffe6744ca105a58cc76f595c40eca22a9bb9dabb0ed946bfd75f91adf`（匹配官方 `.sha256`）
  - `Daste-alpha203-win-x64.zip`：`44,161,220` B (42.1154 MiB)，SHA256 `7db268977274750c92390322966c6e4045a84ce05da0fc3f285b1ef199f7fc77`（匹配官方 `.sha256`）
- **DNest v106 参考压缩包**：SHA256 `4a81bb9507af0eb3346dbd603b344dcf970fefc3b66dd6dd9c4b409ce819b07d`（一致）。

## 2. 本机实测软硬件环境与限制

- **OS**：Windows 11 家庭版中文版 Build `26300`（`10.0.26300`）
- **GPU / 显示器**：Intel UHD Graphics (`32.0.101.7095`, 2560x1600, DPI 144 / 150%) + NVIDIA GeForce RTX 3060 Laptop GPU (`32.0.16.2140`)
- **HDR 真实探测**：`windows_display_capability_test.exe` 输出 `topology=1 advanced=1 hdr-state=5 (HdrSignal::Off) output=1 (OutputColor::SDR) white-known=1 bpc=8`。本机当前为 SDR 显示输出，因此 **物理 HDR 硬件验收标为 `NOT RUN`**（仅运行 GPU FP16 shader/表面单元测试）。
- **干净无 SDK 环境限制**：本机已预装多个 `Microsoft.WindowsAppRuntime.*` Appx 包，且未安装 Inno Setup 6 (`ISCC.exe`)；相关干净 VM 与安装器 EXE 体积实测需按实际情况记录与处理。

## 3. Alpha 203 包体积拆解与 Group A 复现构建

详见 [size-baseline.json](file:///C:/Users/DK/.gemini/antigravity/scratch/Daste-material-engine/docs/material-engine/size-baseline.json)：
- 官方 Alpha 203 ZIP 共 **289** 个文件，未压缩 **112,572,696 B (107.36 MiB)**，ZIP 大小 **44,161,220 B (42.12 MiB)**。
- `AcrylicRuntime/` 占 **282** 个文件，未压缩 **106,567,481 B (101.63 MiB)**，ZIP 内压缩大小 **41,950,205 B (40.01 MiB)**。
- 产品本体（`Daste.exe` 等 **7** 个文件）未压缩 **6,005,215 B (5.73 MiB)**，ZIP 内压缩大小 **2,124,513 B (2.03 MiB)**。
- Group A 本地复现构建（MSVC `19.52.37029.0` / Windows SDK `10.0.26100.0`）：`Daste.exe` = `6,433,792 B`，ZIP = `44,188,965 B`；`standalone_native_package` (`--self-test-acrylic` + PE 导入 + PDB + crash dump 验证) 16.43s 通过，6 项材质/HDR 单元测试 100% 通过（日志见 `docs/material-engine/logs/`）。

## 4. Group A 真机截图、诊断与性能基线

使用隔离 `--profile-dir` + 合成记录 + `Graphics.CopyFromScreen`（PerMonitorV2）采集全模式（0,1,2,3,4,6,7,8）浅/深主题、Mode 3 低/中/高参数组合、弹窗与外部激活失焦截图，结果存于 `docs/material-engine/screenshots/baseline-a/`：
- **冷启动首帧呈现（30 次）**：中位数 **996.16 ms**，P95 **1124 ms**；工作集内存：中位数 **141.80 MiB**，P95 **142.72 MiB**。
- **关键基线实测发现**：
  - 模式 3 默认 `(tint=12, lum=65)` 聚焦时 `AcrylicBackend=1`、`RuntimePath=2`、`BackdropState=1`；但当外部窗口获得系统焦点（同时保留主面板由模态框保护不自动隐藏）时，SDK `DesktopAcrylicController` 触发 `StateChanged` -> `BackdropState=2 (Fallback)` 并变为纯色背景。
  - 模式 6（九分区光学折射）与模式 8（Persistent live Acrylic）在聚焦与失焦状态均保持实时背景采样与 `LensActive=1`。
  - 弹窗在材质开启下全部通过 `PopupMaterialPolicy` 走模式 8 (`PopupBackdrop=8`)。
