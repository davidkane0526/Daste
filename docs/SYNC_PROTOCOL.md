# Daste 多设备同步协议 v1（设计草案）

## 范围与拓扑

Windows 多设备共享，无需 iCloud。每台独立 SQLite，禁止共享数据库文件。P0 支持局域网直连及 Tailscale 跨网络直连（可能经 Tailscale relay）；手动地址配对优先，发现仅用于找到候选设备，不用于认证。可选自建中转存储在 P2；两台设备都离线且没有在线副本时无法即时同步，恢复在线后补齐。Tailscale 不替代应用身份认证。

```mermaid
flowchart LR
  A[PC A local SQLite] <-->|TLS| B[PC B local SQLite]
  A <-->|TLS| C[PC C local SQLite]
  B <-->|TLS| C
```

Ditto 原网络模块可复用格式序列化或连接经验，但不直接依赖其旧传输协议的安全性；新旧自动发送不得同时作用于同一记录。

## 内容规则

| 类型 | 规则 |
| --- | --- |
| 文本/代码/URL | 自动同步（授权后） |
| HTML/RTF | 原格式同步及安全预览 |
| 图片 | 按大小策略，分块传输，校验 |
| 收藏/编辑/删除 | P1 双向事件同步；全局删除明确操作 |
| 文件 | 默认仅本地；路径不代表文件内容，显式文件传输 P2 |
| 未知自定义格式 | 默认本地，安全审查后允许同步 |
| 密码/验证码 | 尽力检测，默认排除命中规则；不能保证识别所有秘密 |
| 设置 | 可选同步，不同步本机密钥 |

远端新记录默认进入历史而不覆盖系统剪贴板；允许用户主动开启同步当前剪贴板，但接收后更新系统剪贴板必须有来源标记，防止重新采集和无限转发。默认仅在明确配对并开启自动同步后发送；用户可暂停记录/同步及排除应用，已有记录导出或初次历史回填需单独选择。

## 传输与安全

Winsock TCP + Schannel TLS 1.2/1.3（按 OS 支持），CNG 生成设备密钥、DPAPI 保护本机私钥/认证凭据。配对使用短时随机码和经验证的公钥/证书指纹（双方确认，防 MITM），之后双向身份认证或公钥 pinning；限制尝试次数、超时、撤销设备并拒绝后续访问。发现包不包含剪贴板内容或密钥；只允许可信设备访问，绑定适当网络接口。网络流量加密不等于本地 DB 加密；默认本地 DB 无加密，P2 可选。若新增中继，需单独实现端到端加密；不把明文交给服务器。日志不得写入剪贴板内容、私钥、配对码。

帧格式待实现时固定：长度前缀、协议版本、消息类型、元数据长度、二进制 payload；网络字节序，严格长度限制，拒绝未知版本/非法字段；图片/大内容采用分块而非 Base64。建议初始单条 16 MiB、批次 32 MiB、chunk 256 KiB（可调，待压测）。解码前校验尺寸和分配上限，防止超大帧、解压炸弹、路径穿越及资源耗尽。未知格式与不受支持的 OLE 对象不得自动执行。

| 消息 | 用途 |
| --- | --- |
| HELLO | 认证后的版本/能力协商 |
| PAIR_REQUEST / PAIR_CONFIRM | 配对阶段证明身份并授权 |
| CLIP_CREATE / CLIP_UPDATE / CLIP_DELETE | 剪贴板对象变化 |
| GROUP_UPDATE | 分组或成员变化 |
| SYNC_REQUEST / SYNC_BATCH | 游标与缺失事件，支持断点 |
| BLOB_REQUEST / BLOB_CHUNK | 按需传输原始数据 |
| ACK | 事务提交后确认 |
| PING / PONG | 低频在线检测 |

示意事件：

```json
{
  "protocol_version": 1,
  "event_id": "uuid",
  "clip_id": "uuid",
  "origin_device_id": "uuid",
  "sequence": 1024,
  "event_type": "CLIP_CREATE",
  "content_hash": "sha256",
  "created_at": 1796000000000,
  "revision": 1
}
```

实际实现补充 schema：对象 ID、事件 ID、原始设备 ID、每原始设备单调持久化序号、Lamport 逻辑时钟、版本及 format descriptors。格式名称而非本机动态 CLIPFORMAT 数值跨设备传输。SHA-256 基于规范化格式名称及长度分隔的原始 bytes，区分内容去重和事件幂等；不可将相同内容的不同复制事件直接丢弃。

## 事件和冲突

本地捕获 -> 敏感规则 -> SQLite 事务写入记录、事件及 outbox -> 授权连接发送 -> 远端验证及去重 -> 原子应用、持久化序号 -> 更新 UI -> ACK。重复事件不再次插入，不生成新的本地事件。转发保持原 origin/序号/ID；每个 peer 对每个 origin 记录连续确认水位及缺口，不能仅记录最大值。断线退避重试；崩溃后从持久化 outbox 恢复；无 ACK 不当作已交付。新设备可选同步历史快照并继续事件流。内容未完整接收前不标记记录可粘贴。

并发编辑按 (Lamport, origin_device_id, event_id) 确定性排序；删除 tombstone 优先于旧编辑，不允许旧快照复活；明确重新创建用新 ID。收藏组成员采用独立 membership 事件，删除与添加冲突按明确顺序收敛。自动历史清理仅本地，不默认全设备删除。日志压缩和 tombstone GC 需所有相关设备确认或明确过期后通过重新快照防复活。测试设备不同时间、重复、乱序、断网、重启、三节点环路及撤销。P0 先实现新增文本/图片同步，但安全配对、幂等、断网重试、大小限制是上线前置门禁，不得延后。

## 第四轮：独立元数据 outbox

`DK/Sync/Outbox.h` 使用调用方拥有的单 worker SQLite 连接与 v1 schema。仅支持 CLIP_CREATE 元数据（type=4）；调用方必须先提供真实用户授权和隐私判断，`allowed=false` 不写入。事件和初次 outbox 插入在单事务；相同事件仅接受相同字段，不重复入队；同 origin 序号不同 event ID 拒绝。只为 trust_state=1 的非来源设备入队；due/retry/ACK 每次检查信任状态。重试按调用方提供的毫秒时间，1 秒指数增长到 300 秒，attempts 饱和为 10；ACK 只清除该 peer 的已安排尝试的具体 event，不更新连续游标。

这不是安全传输或完整同步系统：调用者必须在真正发送时再次检查授权并验证 TLS 身份及远端事务 ACK；目前没有实际发送调用者。撤销只阻断队列操作，不清除旧队列，重新配对策略未实现；不得在生产环境直接重新设 trust_state=1。无 payload、接收应用、持久序号分配、隐私规则、历史回填、游标缺口或跨设备验证。独立 fixture INT-03 PASS；S01–S07 NOT RUN。

## 第五轮：二进制格式载荷

`DK/Sync/ClipPayload.h` 的 body 为 BE uint32 格式数，随后每项 BE uint32 名称长度、BE uint32 数据长度、名称字节与原始数据。总长度最多 16 MiB，非空格式、去重、拒绝未知或文件格式、严格消费整帧；允许 CF_UNICODETEXT/CF_TEXT/CF_DIB/CF_DIBV5/PNG/HTML Format/Rich Text Format。只验证容器结构，不验证实际文本、图片、HTML 或 RTF 内容，不解码、不执行、不写入系统剪贴板；测试字节是合成 fixture。Ditto 的实际格式名称映射、规范化 SHA-256、分块、接收应用及 TLS 均待实现。UNIT-05 PASS。
