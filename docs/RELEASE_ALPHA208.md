# Daste Alpha 208 (Windows x64)

## 更新内容

1. **iPhone 无线发现：无 mDNS 回退**
   - 当 mDNS 未匹配到已配对 iPhone（例如 NTUSECURE 等过滤组播的企业/校园 WLAN，或 iPhone 换了 IP）时，依次尝试配对记录中缓存的上次成功端点、物理 Wi-Fi/以太网卡真实链路前缀内 ARP 邻居（最多 256 个）的 TCP 49152 端口。
   - 仅在判定组播被屏蔽时才额外扫描本机所在 /24，且同步协调器每 5 分钟最多一次；只探测物理网卡，跳过 WSL/Hyper-V/VPN。
   - 扫描所得候选只有通过固定公钥的 PairVerify 才会被接受；遇到其他 Apple 设备拒绝时跳过，不再误判为身份不匹配而停止同步。
2. **iPhone 同步诊断增强**
   - 记录最近失败阶段（TCP、PairVerify、TLS-PSK、RSD 等）、错误码和连续未发现次数，并区分“组播疑似被屏蔽”和“未发现端点”；脱敏诊断信息包含这些字段。
3. **MCP 内核诊断工具**
   - 新增 `daste_kernel_overview`、`daste_sync_peers`、`daste_sync_logs`、`daste_iphone_status`、`daste_mdns_discover`、`daste_network_firewall`、`daste_tls_pairing`、`daste_iphone_probe`、`daste_settings_dump`、`daste_clipboard_recent` 等诊断工具；`daste_iphone_probe` 返回分阶段耗时与错误码。
4. **设置页调整**
   - iPhone 设置中的诊断复制与遗忘设备合并到重连菜单，iPhone 区域的入口改为跳转到设备同步页。
5. **隐私保护改为可关闭的设置项（默认开启）**
   - 引擎设置新增“隐私保护（拦截密码与隐私剪贴板）”。默认开启，与此前“始终开启”的行为一致：密码管理器和标记为隐私的复制内容不进入历史、不参与同步；用户可手动关闭。

## 验证范围说明

- 本地已通过 `apple_iphone_clipboard_test`（干净重建后连续 20 次）与 Windows 原生 Release 构建；ARP 邻居探测与 /24 扫描已在 NTUSECURE 上实际运行（29 个邻居 + 250 个主机，约 2.1 秒），但当时未发现开放 49152 的 iPhone，物理 iPhone 经该回退连上的端到端效果 NOT RUN，需实机验证。
- 校园网若启用客户端隔离，电脑与手机之间无法直连，任何发现方式都无法建立无线同步。
