# Daste Alpha 190 · Windows x64

## 升级

- 已安装 Alpha 186–189 安装版：可通过 Daste 更新通道升级。便携版请手动下载新包。
- 从 Ditto 或 Alpha 186 之前首次升级：请按 [Alpha 186 首次升级说明](https://github.com/davidkane0526/Daste/blob/main/docs/RELEASE_ALPHA186.md) 操作，先备份数据库、配置和原安装目录。
- 安装版与便携版均附 SHA256 校验文件。原数据库及用户配置不属于更新临时文件清理范围。

## 本版变化

- 恢复条目右键菜单及多级子菜单的统一样式。
- 简化设备同步、配对及授权；新增可选的安全富文本同步（双方均升级并重新配对后启用）。
- 持久化 HDR 偏好，增加实际输出状态诊断；支持带明确 PQ/HLG 色彩标记的 16 位 PNG，扩展 HDR 缩略图及适用的 WIC HDR 解码路径。
- 更新器清理已确认完成或回滚的临时备份；无法确认的恢复事务保留。
- 新增本地运行日志及崩溃转储，路径为 %LOCALAPPDATA%\Daste\Diagnostics；不会自动上传。
- 修复重复启动及进程枚举失败可能导致的意外退出。

## 验收与限制

本版为 Alpha 预发行版。发布工作流必须通过 Windows 原生测试、实际浏览器与 Office 剪贴板往返、安装包验证和 macOS/Linux 核心测试后才可发布。实际 HDR 显示器及跨网络双机长期验收尚未完成。原生编辑控件保留 Windows SDR 渲染；JPEG XR、HEIF、AVIF 的 HDR 支持取决于系统解码器，不保证所有编码。遇到异常请先查看本地诊断日志。

Daste 基于 GPLv3 发布，详见 LICENSE.txt。项目源于 [Ditto 及其贡献者](https://github.com/sabrogden/Ditto/tree/a80fd3536bc407cac8cce43b5682022282ace983)。源码与构建脚本见 [Daste](https://github.com/davidkane0526/Daste)，包内 source-commit.txt 标明对应提交。第三方运行库适用各自的许可条款。
