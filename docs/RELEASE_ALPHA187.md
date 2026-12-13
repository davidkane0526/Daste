# Daste Alpha 187 · Windows x64

## 升级

- 已安装 Alpha 186 安装版：可以通过 Daste 更新通道直接升级。便携版仍需手动下载新包。
- 从 Ditto 或 Alpha 186 之前的版本首次升级：请按 [Alpha 186 首次升级说明](https://github.com/davidkane0526/Daste/blob/main/docs/RELEASE_ALPHA186.md) 操作，先备份数据库、配置和原安装目录。
- 从 GitHub Releases 下载 Daste-alpha187-setup-x64.exe 或 Daste-alpha187-win-x64.zip 后，核对相应的 .sha256 文件。

## 本版变化

- 修复 Word 中嵌入的 Excel 工作表对象回填后变成图片的问题，粘贴后仍是可编辑的嵌入对象。
- 在真机上验收了 Word、Excel、OriginPro 2026 和资源管理器的复制与回填，包括富文本、公式、OLE 图形和中文文件名的多文件。
- 补齐此前未移植的功能：新建条目、导入和导出条目文件、清空未保护条目、转换后粘贴、删除指定存储格式、HTML 文本预览，以及默认同步端口、接收通知和同步错误日志等同步设置。
- 移除依赖 Ditto 的兼容构建和不再使用的旧代码。界面、数据库和设置不受影响。

长期双机同步仍需进一步实测。旧脚本引擎不包含在本版内。

Daste 基于 GPLv3 发布，详见 LICENSE.txt。项目源于 [Ditto 及其贡献者](https://github.com/sabrogden/Ditto/tree/a80fd3536bc407cac8cce43b5682022282ace983)。本版修改日期为 2026-12-13。源码及构建脚本见 [Daste](https://github.com/davidkane0526/Daste)，包内 source-commit.txt 标明对应提交。第三方运行库适用各自的许可条款。
