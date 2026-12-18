# Daste Alpha 206 — Cryptex1 DDI 下载修复、弹窗统一排版/毛玻璃与菜单单层圆角对齐

Windows x64 预发布版，基于 Alpha 205。

- **修复 Cryptex1 DDI 开发者镜像下载失败**：修正 `doronz88/DeveloperDiskImage` 固定提交 `dcec53989fa57695c2b3d3e11c2585f4735b2fef` 下的实际目录路径为 `/PersonalizedImages/Xcode_iOS_DDI_Cryptex/`（替换已失效域名与 `/Restore/` 404 路径），启用 WinHTTP 重定向跟随及代理回退，保持 5 个固件文件的大小与固定 SHA-256 严格校验。
- **修复「连接 iPhone」设置向导样式、锯齿与文字发扁问题**：将 `IPhoneSetupDialog` 完整接入 `popupMaterialMode` 与 `DialogChrome` 色彩键控毛玻璃通道及 `dk::nativePrompt` 确认框；在 `DialogChrome` 新增按需 `GdiplusStartup` 消除实色按钮圆角及关闭图标锯齿，并使用 Direct2D + DirectWrite 灰度抗锯齿排版取代传统 GDI `DrawTextW`（统一应用到向导/弹窗标题、标签和自绘按钮）。
- **修复右键菜单四角圆角分层问题**：将菜单默认外圆角统一为 8 DIP（与主面板一致），将 `NativeMenu` 材质背景注册为 `SurfaceRole::Menu` / `SingleLayerHost` 以精确使用同一菜单圆角并禁用多余系统窗体边框及 `CS_DROPSHADOW`，同时移除材质路径上的 `SetWindowRgn`，由 Direct2D 绘制单层抗锯齿卡片底色与柔和内描边。

本版本已通过本地及 CI 全套编译与单元测试（含 `apple_cryptex_ddi` 镜像路径断言、`mcp_streamable_http` 协议检查、`standalone_native_package` 独立安装包及实网 WinHTTP 下载 5 个 DDI 文件 SHA-256 校验验证）；物理 iPhone 实机 TSS 签名挂载、新版向导/菜单桌面截图及公网在线更新覆盖升级待真机复核。
