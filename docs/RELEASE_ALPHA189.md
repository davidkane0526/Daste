# Daste Alpha 189 · Windows x64

## 升级

- 已安装 Alpha 186、187 或 188 安装版：可以通过 Daste 更新通道直接升级。便携版仍需手动下载新包。
- 从 Ditto 或 Alpha 186 之前的版本首次升级：请按 [Alpha 186 首次升级说明](https://github.com/davidkane0526/Daste/blob/main/docs/RELEASE_ALPHA186.md) 操作，先备份数据库、配置和原安装目录。
- 从 GitHub Releases 下载 Daste-alpha189-setup-x64.exe 或 Daste-alpha189-win-x64.zip 后，核对相应的 .sha256 文件。

## 本版变化

- 优化卡片圆角描边及悬停、选中辉光。辉光由三层离散描边改为五层渐进实心圆角填充，消除卡片外缘与光晕之间的空隙及明显的层次断层，使边缘过渡更加连续。
- 非高对比度模式下，卡片上下圆角分开绘制，避免顶部圆角重复绘制造成的抗锯齿渗色。扩大裁剪边距，避免卡片悬停上浮时顶部辉光被截断。
- 优化置顶卡片叠放模式的边框。选中或悬停的卡片不再重复绘制默认边框，默认描边与卡片圆角保持同心，避免高亮重叠和边框偏移。

长期双机同步仍需进一步实测。旧脚本引擎不包含在本版内。

Daste 基于 GPLv3 发布，详见 LICENSE.txt。项目源于 [Ditto 及其贡献者](https://github.com/sabrogden/Ditto/tree/a80fd3536bc407cac8cce43b5682022282ace983)。本版修改日期为 2026-12-13。源码及构建脚本见 [Daste](https://github.com/davidkane0526/Daste)，包内 source-commit.txt 标明对应提交。第三方运行库适用各自的许可条款。
