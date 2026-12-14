# Daste Alpha 191 · Windows x64 手动试用版

本次只开放手动下载，应用内更新通道仍为 [Alpha 190](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.190)。两个版本各自保留安装版、便携版和 SHA-256 校验文件。

## 建议先独立试用

1. 完全退出 Daste 和 Ditto，将 **Daste-alpha191-win-x64.zip** 解压到新目录。单独换程序目录不会隔离原历史。
2. 在解压目录打开 PowerShell，执行以下命令，以新的历史目录启动。首次启动按提示选择是否允许捕获。每次隔离试用都用这条命令：

   ```powershell
   .\Daste.exe --profile-dir "$env:LOCALAPPDATA\DasteTrial191" --fresh
   ```

3. 用不含敏感信息的样本检查连续复制、历史回填和异常恢复。托盘菜单选择“关于”，可打开本地诊断目录。请勿公开上传原始转储或历史库。
4. 回退时退出试用版，打开原来的 Alpha 190。安装版会更新程序文件，不能直接覆盖降级；若选择安装，请先完整备份现有历史、设置和程序目录。

## 与 Alpha 190 相比

- 确认空闲监听窗口意外丢失且没有竞争实例时，尝试恢复一次。不会跨次重启重放未完成的复制、剪切或手动保存。
- 增加诊断入口、工作线程异常和转储验证，构建时核对程序与调试符号。不能据此认定所有崩溃已解决。
- 加强更新文件校验和中断恢复。此机制用于新更新器与支持该机制的目标安装包，不会改变旧版本自身的更新流程。
- 修正部分旧历史的格式顺序、同步队列和归档图片预览选择。实际 HDR 显示、跨网络双机、桌面 Office 及长时间稳定性仍需独立验证。

程序基于 GPLv3 发布，源自 [Ditto](https://github.com/sabrogden/Ditto/tree/a80fd3536bc407cac8cce43b5682022282ace983)。[源码与构建脚本](https://github.com/davidkane0526/Daste/tree/v0.1.0-alpha.191)见对应标签；包内 source-commit.txt 标明本次构建提交。
