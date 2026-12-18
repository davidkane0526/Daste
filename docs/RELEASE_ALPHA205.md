# Daste Alpha 205 — 纯 C++20 iPhone USB 协议栈与独立 `DKMaterial v1.0.0` 接入

Windows x64 预发布版，基于 Alpha 204。

- **纯 C++20 原生 iPhone USB CoreDevice 协议栈（彻底移除 `idevice_ffi.dll` 依赖）**：内置基于 Windows Winsock2 + 原生 CNG / Schannel 双向 TLS（`DeviceCertificate` / `RootCertificate` 严格校验）与 `CDTunnel` 封装的 `usbmuxd` → `lockdownd` → `CoreDeviceProxy` 完整链路。安装/便携包开箱即可进行 USB 诊断与首次配对，修复「连接 iPhone」设置向导步骤 1 提示缺少 `idevice_ffi.dll` 的问题。
- **接入独立 `DKMaterial v1.0.0` 材质引擎仓库**：移除仓库内联副本，通过 CMake `FetchContent` 锁定引入独立 [davidkane0526/DKMaterial](https://github.com/davidkane0526/DKMaterial) `v1.0.0`，维持零 Windows App SDK 依赖及全部现有材质与减包特性。

本版本已通过本地及 CI 自动化构建、单元测试（含真实 Windows Schannel 双向 TLS 与模拟 `usbmuxd`/`lockdownd`/`CoreDeviceProxy` 回环测试）、独立包与 PE 导入门禁验证；物理 iPhone 实机插线/无线同步联调、真实 HDR 显示器视觉效果及实机公网在线更新覆盖升级待实体设备复核。
