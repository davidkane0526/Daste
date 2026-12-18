# Daste Alpha 207 (Windows x64)

## 更新内容

1. **Cryptex1 DDI 安装支持 USB 优先通路**
   - 在 iPhone 设置向导第 3 步执行开发者服务镜像安装时，若检测到目标设备已通过 USB（`usbmuxd`）连接，优先经 USB 直接完成 DDI 安装与签名挂载，不再受限于当前无线网络 mDNS 广播发现状态。
2. **新增原始 UDP 5353 mDNS QU 回退发现**
   - 当系统 DNS-SD 浏览未发现已配对 iPhone 时，`findPairedIPhoneEndpoints` 会并发向所有活动 IPv4 及 IPv6 link-local 接口发送单播响应（QU）mDNS PTR 查询包，并解析压缩 DNS 报文中的 PTR/SRV/TXT/A/AAAA 记录以匹配 `discoveryTag`，改善复杂局域网、多网卡或系统 mDNS 受阻环境下的无线发现成功率。
3. **补充向导第 3 / 第 4 步可操作诊断反馈**
   - 在无法发现可用 iPhone 端点时，向导界面会展示包含系统 mDNS 发现计数、UDP 回退探针数、应答解析数及标签未匹配统计在内的诊断摘要，便于快速定位网络隔离、USB 连接或设备锁屏等问题。

## 验证范围说明

- 本版本已通过本地 `AppleIPhoneClipboardTest`（含 RFC 6762 mDNS 查询编码、应答报文解析及畸形指针循环拦截测试）与其余 Apple 协议/组件单元测试，以及 GitHub Actions 上的 Windows 原生构建、打包、升级与剪贴板自动化回归测试。
- 实验室真实网络环境下的物理 iPhone USB 优先 DDI 安装及原始 UDP mDNS 回退发现效果，需待设备侧更新至 Alpha 207 后进行实机验证。
