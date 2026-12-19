# Daste Alpha 211 (Windows x64)

## 更新内容

1. **修复 iPhone 同步时的崩溃**：发送到 iPhone 失败、会话断开和退出同时发生时，Alpha 210 可能直接退出。现在每个连接只会被关闭一次，详见 docs/IPHONE_COREDEVICE.md。
2. **iPhone 内容进入历史**：从 iPhone 收到的文字、图片和文件除了写入 Windows 剪贴板，也会保存到 Daste 历史，卡片显示“iPhone · 设备名”。会经过现有的去重、隐私规则和大小上限，同一条内容只保存一次，也不会再发回手机。
3. **图片和文件双向同步**：iPhone 上复制的图片（含 HEIC 照片，转成 JPEG/PNG）和文件可以同步到电脑；电脑上复制的图片会同步到 iPhone，文件卡片菜单里可以“发送到 iPhone”（单个文件，最大 32 MB）。
4. **重连更快**：同时尝试多个地址，并监听 iPhone 的局域网广播，手机出现后马上重连。
5. **按同步来源筛选历史**：筛选菜单新增“同步来源”，可选本机、iPhone、其他电脑或某台电脑；高级搜索支持 `from:local`、`from:iphone`、`from:sync`、`from:sync:<设备 ID 前缀>`。
6. 部分规则参考了 CopiaGo（GPL-3.0），见 docs/IPHONE_COREDEVICE.md 的说明。

## 验证范围说明

- 离线单元测试（错峰拨号、剪贴板内容分类、图片转换、来源筛选、历史入库、TCP 栈并发关闭）通过；Windows CI 结果以本次构建为准。
- 真机场景：重连耗时、Safari/快捷指令文字、HEIC 照片、文件双向、历史来源显示、发送失败与断线同时发生、断线重连后双向同步，**NOT RUN**，需要真机验证。
