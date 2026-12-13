# Daste Alpha 188 · Windows x64

## 升级

- 已安装 Alpha 186 或 187 安装版：可以通过 Daste 更新通道直接升级。便携版仍需手动下载新包。
- 从 Ditto 或 Alpha 186 之前的版本首次升级：请按 [Alpha 186 首次升级说明](https://github.com/davidkane0526/Daste/blob/main/docs/RELEASE_ALPHA186.md) 操作，先备份数据库、配置和原安装目录。
- 从 GitHub Releases 下载 Daste-alpha188-setup-x64.exe 或 Daste-alpha188-win-x64.zip 后，核对相应的 .sha256 文件。

## 本版变化

- 悬停和选中分开高亮。悬停的轮廓和光晕默认为白色（浅色主题下为中性灰），选中的卡片用选中高亮色发光，默认橙色。此前悬停光晕会混入选中的橙色。
- 设置 > 外观 > 高亮颜色 中可分别选择选中高亮和悬停高亮，并调整光晕程度（0–200%，默认 100%，设为 0 关闭光晕）。恢复默认外观时这三项一并恢复。

长期双机同步仍需进一步实测。旧脚本引擎不包含在本版内。

Daste 基于 GPLv3 发布，详见 LICENSE.txt。项目源于 [Ditto 及其贡献者](https://github.com/sabrogden/Ditto/tree/a80fd3536bc407cac8cce43b5682022282ace983)。本版修改日期为 2026-12-13。源码及构建脚本见 [Daste](https://github.com/davidkane0526/Daste)，包内 source-commit.txt 标明对应提交。第三方运行库适用各自的许可条款。
