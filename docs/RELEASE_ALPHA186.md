# Daste Alpha 186 · Windows x64

从本版起，独立版统一使用 Daste 品牌。主程序为 Daste.exe，安装版和便携版共用同一套核心。依赖 Ditto 的旧实现冻结，仅供兼容性对照和回退。

## 首次升级

1. 退出原程序，备份数据库、配置和原安装目录。从 GitHub Releases 下载 Daste-alpha186-setup-x64.exe 或 Daste-alpha186-win-x64.zip，核对相应的 .sha256 文件。
2. 选择新目录安装或解压，运行 Daste.exe。不要直接覆盖旧版 Ditto 程序目录。已有独立版数据库继续在原位置使用，新建历史默认保存在 %LOCALAPPDATA%\Daste\History.db。不要重复导入已合并的历史。
3. 检查快捷方式和开机启动项，避免两版同时启动。首次跨版本需要手动升级。此后安装版通过 Daste 更新通道获取新版，便携版继续手动更新。

## 本版变化

- 改进截图缩略图和增强型图元文件预览，属性中显示未完整捕获条目已保存的格式。
- 支持外部编辑副本、文本比较、复制提示音和仅记录时间的本地日志。拖出导出需主动开启，副本保留在 %LOCALAPPDATA%\Daste\Exports，即使取消拖放也可能保留。
- 支持覆盖编辑时保留描述、缓冲区与分组复制延迟。原始格式回填继续保留部分捕获标识和同步限制。

Office 嵌入对象的可编辑性、跨权限焦点切换及长期双机同步仍需进一步实测。旧脚本引擎不包含在本版内。

Daste 基于 GPLv3 发布，详见 LICENSE.txt。项目源于 [Ditto 及其贡献者](https://github.com/sabrogden/Ditto/tree/a80fd3536bc407cac8cce43b5682022282ace983)。本版修改日期为 2026-12-12。源码及构建脚本见 [Daste](https://github.com/davidkane0526/Daste)，包内 source-commit.txt 标明对应提交。第三方运行库适用各自的许可条款。
