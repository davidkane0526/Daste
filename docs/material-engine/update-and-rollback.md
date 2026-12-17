# 安装器、自动更新与事务回滚兼容说明

## 1. 事务兼容与清理机制（`scripts/DasteUpdate.ps1`）

### 1.1 `--self-test-acrylic` 与 `--self-test-materials` 兼容路由
- **历史入口兼容**：已发布的 Alpha 203 `DasteUpdate.ps1` 第 652 行在应用更新后会以 `--self-test-acrylic` 启动新版本 `Daste.exe`；若删除该参数将导致老版本用户在线升级至新版本时 smoke 失败并触发回滚。
- **双入口与防伪造校验**：新版本 `DK/App/NativePanelMain.cpp` 与 `DK/Services/NativeStartupCommand.h` 同时支持 `--self-test-acrylic` 与新增 `--self-test-materials`，并在 `selfTest(true)` 中验证：
  - `Daste.MaterialBackend == 2`（`CompositionGlass`）且 `Daste.AcrylicBackend == 4`（或显式 `DwmSystem` 下 `1`/`2`）；
  - `Daste.BackdropState == 1`；
  - `Daste.AcrylicTintApplied == 13` 与 `Daste.AcrylicLuminosityApplied == 66`；
  - `Daste.AcrylicRuntimePath == nullptr`（绝不伪装旧 SDK 私有/共享标志）。

### 1.2 无 Runtime `daste-payload/1` 清单与旧 SDK 安全清理 (`Remove-ObsoleteRuntime`)
1. **7 文件新清单**：`Get-ManagedFiles` 仅在安装目录实际存在 `AcrylicRuntime` 子目录时扫描 SDK 文件，无 SDK 的 Group D 包会生成干净的 7 文件清单（`Daste.exe`, `Daste-version.txt`, `Daste-installed.txt`, `DasteUpdate.ps1`, `source-commit.txt`, `LICENSE.txt`, `READ-FIRST.md`）。
2. **交易前完整备份**：从包含 `AcrylicRuntime/` 的旧版本（如 Alpha 198 / 203）发起更新时，`New-Journal` 会将旧 `Daste.exe` 与旧 `AcrylicRuntime/*` 全部备份到 `.daste-update-<id>/backup/`，并校验 SHA256。一旦安装失败或 smoke 未通过，`Restore-Managed` 会原子化将旧程序及整个旧 `AcrylicRuntime/` 恢复。
3. **提交后定点精准清理**：只有当事务标记为 `committed` 后，`Clear-Resolved` 调用 `Remove-ObsoleteRuntime`：
   - 仅处理旧事务 `$tx.old` 中记录过、满足 `Test-Runtime` 正则且不在 `$tx.next` 中的文件；
   - 逐层调用 `Assert-Ordinary` 拒绝任何符号链接 / reparse point；
   - 重新计算磁盘文件 SHA256，严格匹配 `$tx.old[$name]` 后才删除（哈希冲突则保留并记 `obsolete-hash-conflict`）；
   - 从深到浅逐层检查空目录，仅当目录为空时删除 `AcrylicRuntime/...` 与 `AcrylicRuntime`；目录中若存在用户自建或第三方未知文件，保留文件及目录并记录 `obsolete-dir-not-empty`。

---

## 2. 本机自动化测试验证

- **执行命令**：`powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\DasteUpdate.ps1 -SelfTest`
- **结果 (`docs/material-engine/logs/m5_updater_selftest.log`, exit=0)**：
  - `PASS Daste offline updater: 9 transaction cases, 7 legacy states, 4 no-runtime migration/rollback cases, protected data, lock, partial download, health and cleanup evidence`
  - 覆盖全部 9 个既有事务案例 + 7 个历史工作区状态 + 新增 4 个无 Runtime 迁移与回滚测试（`v191→v204` 提交清理空目录、含用户外置文件 `AcrylicRuntime/user-note.txt` 保留测试、`v191→v204` 故障回滚恢复旧 EXE 与 `AcrylicRuntime`、`v204→v205` 纯原生升级与回滚）。

---

## 3. 未在本机运行项（`NOT RUN` 及打包/实机升级步骤）

1. **Inno Setup 安装器构建（Groups B/C/D `.exe`）与 `/SILENT` 安装卸载测试 (`NOT RUN`)**：
   - 原因：本机未安装 Inno Setup 6（`C:\Program Files (x86)\Inno Setup 6\ISCC.exe` 缺失）。
   - 执行步骤：在安装有 Inno Setup 6 的 Windows 构建机/CI 上执行 `scripts/package-native-installer.ps1 -Payload build/group-d-native/standalone-package-test -Output build/native-installer`（需带 `-Verify` 于隔离 CI 运行）。
2. **Alpha 198 / 203 真实安装版经本地测试源原地升级至 Group D (`NOT RUN`)**：
   - 原因：需独立完整 `.exe` 安装器配合隔离测试本地 HTTPS/目录更新源，且严禁改动生产更新源或宿主机个人安装环境。
   - 验收检查项：升级前后验证 `%LOCALAPPDATA%\Daste\History.db`、收藏、快捷键、`ui/Daste.ui.json` 与同步信任完好；验证升级后应用目录不存在 `AcrylicRuntime/`，同时用户手动文件完好留存。
