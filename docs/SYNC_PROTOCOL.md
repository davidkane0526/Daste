# Daste 多设备同步协议 v1（设计草案）

## 范围与拓扑

Windows 多设备共享，无需 iCloud。每台独立 SQLite，禁止共享数据库文件。P0 支持局域网直连及 Tailscale 跨网络直连（可能经 Tailscale relay）；手动地址配对优先，发现仅用于找到候选设备，不用于认证。另可经用户自己的中转服务器互联（见 RELAY_SERVER.md）：服务器只盲转发两条外连 TCP，双向 pin 的 TLS 端到端运行，服务器不接触明文；可选自建中转存储在 P2；两台设备都离线且没有在线副本时无法即时同步，恢复在线后补齐。Tailscale 不替代应用身份认证。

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

## 第六轮：文本提取与隔离接收（实验性）

`TextInbox.h` 仅接受明确逐条授权、单一 CF_UNICODETEXT 格式，保留符合严格 UTF-16LE（末尾 NUL、无内部 NUL、合法代理对）的原始字节，最多 1 MiB；多格式（含文本与图片）、文件或未知格式一律拒绝。接收需调用者提供已经通过真实传输认证的设备 ID 和指纹，且与数据库信任记录一致；模块不执行身份认证，只检查传入身份和记录。直连来源必须等于发送方，不允许转发。`Stored` 或 `Duplicate` 仅表示隔离表事务已提交；不得将其视作最终应用 ACK。隔离表不会修改 Main/Data 或系统剪贴板，不自动转发，亦无自动导入、加密存储、累计配额、捕获钩子或生产迁移。默认无生产调用者。真实 Ditto 格式兼容、内容哈希、TLS、设备配对和端到端验证仍未完成。INT-04 PASS。

## 第七轮：信任与单设备文本发送事务

PeerStore 为实验性 worker 模块。approve 需要真实用户确认（目前由调用方布尔值表达），仅登记新 ID 和小写 64 位十六进制 SHA-256 证书指纹；不覆盖已知身份，也不允许撤销后直接重信任。这里仅匹配指纹字符串，不生成或验证证书，不是 TLS 认证。revoke 原子删除对应 peer 的 outbox 和游标并设撤销状态；已存在的明文 payload 不删除。queueText 明确指定唯一目标 peer，检查已知指纹和逐条批准，拒绝 metadata 标记为外部来源的记录，事务内获取单一 Unicode BLOB、分配该 origin 的 max(seq)+1、保存事件/载荷/outbox；保留事件日志才能确保序号不复用。origin 与 UUID 暂由可信本地调用方分配；不能接收任意网络输入。逻辑时钟目前等于本地序号，不用于冲突收敛。发送快照累计限 64 MiB（边界未测），没有自动清理、配额恢复、payload 读取传输或 ACK 后销毁；不要启用生产同步。后续需要证书绑定、实际身份生成、会话撤销、真实源标记、清理、配对 UI、网络层及远端导入。INT-05 PASS。

### 第七轮补充：TextDelivery

该 worker-only 模块在事务内复查信任记录，选择一条到期的指定 peer 文本快照，更新退避后返回事件与字节。仅在调用方已验证最终应用 ACK 时 finish 才能删除指定队列项和无其他目标的 payload；保留事件序号。cleanup 可在撤销后显式清除孤立载荷，不是安全擦除，也不会自动运行。接收隔离表 Stored/Duplicate 不得当作最终 ACK；当前未实现真实入库，网络不得启用。历史 Outbox::acknowledge 不能直接用于新文本队列，应使用 TextDelivery::finish。INT-06 PASS；无 socket/TLS 会话及实际认证。

## 第八轮：文本 wire 与 Schannel 握手候选

TextWire.h 是实验性 P0 单格式子协议（不同于通用 ClipPayload 容器，尚未接入网络）。使用既有 12 字节 BE 帧头，类型 4/12；metadata 由三个 1 字节长度 + ASCII ID（event/origin/object，1–128 字节），8 字节 BE 序号（1..INT64_MAX），ACK 再加 1 字节 stage 构成。Create body 余下为严格 UTF-16LE（1 MiB），ACK 无 payload。stage=1 隔离接收，stage=2 最终应用；finalAck 要求 stage=2 及全部四个标识匹配。它不是认证验证，调用方必须绑定已认证 peer 与当前发出事件。UNIT-06 PASS。

WindowsIdentity.h 提供 BCryptGenRandom 随机 ID、CryptHashCertificate2 计算完整 DER 证书 SHA-256（非 SPKI；现有 public_key_fingerprint 字段暂保存此值）、用户级 DPAPI blob helper。证书/私钥生成及持久化未实现，DPAPI 未应用于 SQLite 或密钥。SchannelHandshake.h 使用调用者提供的证书和已独立确认的预期 pin，TLS 1.2 token 握手（TLS 1.3 未实现），双端请求互认证、stream、机密性；协商后检查协议/强度/证书/指纹与本地证书一致。手动证书验证依赖精确预配 DER pin，不替代一般 PKI 信任。状态机保留不完整输入与 extra 长度信息；需要外部实现缓冲、超时、最终 token 发送及失败关闭，当前无应用数据 API。未编译、未实测，不能声称已实现可用 TLS。必须补齐证书生命周期、真实配对、Winsock、EncryptMessage/DecryptMessage、证书及错误场景测试、撤销检查与真实导入后 ACK；在此之前不开放端口或传输内容。

Windows API 参考：https://learn.microsoft.com/en-us/windows/win32/secauthn/querycontextattributes--schannel 、 https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptgenrandom 、 https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata 。

## 第九轮：增量重组及 Windows 传输候选

TextStream.h 逐步接收已解密 bytes，先验证固定帧头，再缓冲单条有界消息。返回已消费长度，调用方保留剩余数据，继续处理粘连帧。非法消息永久闭锁；断开时 cleanEnd 判定是否有未完成帧。UNIT-07 sanitizer PASS。

WindowsTcp.h 仅为原始 TLS token/record 的候选底层，使用数字 IPv4/IPv6、非阻塞 socket、绝对 deadline、部分发送和失败关闭；仅提供 loopback listener 用于合成测试，不开放 LAN 端口。SchannelHandshake.h 新增 beginRecords/seal/open：必须先完成已 pin 的双向握手、发送最后 token、复查当前信任与授权；调用者布尔值不构成认证本身。限制单记录与密文输入大小，处理 incomplete/extra、拒绝重新协商，失败后不得继续使用；不返回 SSPI 原始 context。尚无完整 TLS driver（握手/record 与 TCP 整合、关闭通知、撤销、真正配对及网络 ACK），Windows 源码未编译/运行，不能投入生产。严禁原始 TCP 直接发送剪贴板内容。无真实 LAN/Tailscale listener、无运行时同步开关。

## 第十轮：会话驱动与证书测试入口

SecureChannel 组合 token transport 与 record provider，单 worker 持有 socket、SSPI 对象；最多 256 KiB 输入缓存、256 轮握手、绝对 deadline，发送最后 token 后才开启 records，分块密文发送和 extra 保留。信任 gate 失败或抛异常即关闭，发送/接收前后检查 gate；无法在阻塞 I/O 中即时中止，需生产取消机制。WindowsTextSession 绑定本地/远端 ID，Create origin 等于发送方，ACK origin 等于被确认事件来源；仍须匹配具体事件、验证真实应用提交，不得把 Quarantined 当最终 ACK。没有生产 DB 调用者。UNIT-08 使用合成记录 provider，仅验证控制流程，不证明 TLS。

WindowsCertificate 从 CurrentUser/My 按 DER SHA-256 pin 查找未过期、具有可获取 CNG 私钥的证书。scripts/new-daste-certificate.ps1 是显式测试证书生成工具，CurrentUser/My、非导出 RSA 2048、SHA-256、自签、客户端/服务端 EKU，不添加受信任根、不覆盖既有 subject；不在安装或运行时自动执行。CNG provider 保管私钥，未使用 DPAPI 包装私钥；续期、撤销、删除及配对 UI 待实现。测试脚本及 Windows 代码均 NOT RUN。

### Windows 本机验证入口（未执行）

在隔离测试用户下执行 `scripts/new-daste-certificate.ps1 -DeviceId testA` 和 `-DeviceId testB`，分别记录 CertificatePin；配置 CMake + Visual Studio SDK 后构建 windows_tls_loopback_test，显式传入两个 pin。仅 loopback、合成文本、隔离 ACK，无 Main/Data 写入或系统剪贴板操作。不要使用正式身份；不安装到 Root。测试完成后由用户管理测试证书及关联私钥；没有自动清理。真实负向证书/中间人、撤销期间 I/O、关闭通知、重连、LAN/Tailscale、真实入库 ACK 等仍需测试。未启用生产网络。

## 第十一轮：离线文本导入候选

OfflineTextImport::apply 在显式授权、当前信任记录及 DER pin 一致、隔离记录 event/origin/seq/object/payload 完全匹配后，在一个事务中写入固定 Ditto schema 的 Main/Data、来源 metadata（sync_policy=0）及 dk_text_applied 事务回执。以严格 UTF-16LE bytes 生成有界 UTF-8 摘要、原始格式 BLOB 和 CRC32 候选，不触碰系统剪贴板，不生成转发事件；重复回执不重建已本地删除的记录。拒绝 tombstone 或对象 ID 冲突。INT-07 在合成表结构和实际迁移 SQL 上 PASS；未验证上游 CRC/排序、真实 DB、实际删除 trigger、UI refresh 或原生 OLE。该适配器只用于离线备份测试，不得接入运行中的 Ditto 或自动应用；Applied/Duplicate 是本地事务结果，实际 final ACK 尚未接入会话和发送队列。隔离 payload 继续保留以验证重复事件，尚无累计配额/过期策略。

## Beta 3 / first increment (source)

`DK/Core/TextModel.h` owns the portable text event DTO, UTF-16LE validation, text limit and wire identifier validation. TextInbox and TextWire reuse it; v1 wire bytes and SQLite schema are unchanged. No platform headers or database dependency in the model. Existing per-item consent and trust requirements are unchanged. Added shared-model checks to the existing registered TextWire test. Build and real-device verification pending; no production listener or automatic sync enabled.

## Beta 3 / 90: manual pairing foundation

`DK/Core/PairingSession.h` validates distinct device IDs and full lowercase SHA-256 DER certificate pins; rejects self/clone identities, malformed IDs and control characters in names. A worker-owned single pending offer lasts five minutes on a monotonic clock, cannot be silently replaced, and is consumed on every confirmation attempt or cancellation. User must independently read the remote ID and entire pin from a trusted screen/channel; both devices perform their own confirmation. PeerStore now requires this ceremony instead of its previous raw boolean-only registration API. SQLite uniqueness and revoked-ID rejection remain unchanged. This is manual out-of-band trust enrollment, not a short-code PAKE, proof of possession, or network pairing. The later pinned mutual TLS handshake must prove possession before clipboard data is sent. No production UI, automatic certificate provisioning, persistent local identity, listener or sync enabled. Fixture tests cover mismatch, self, expiry, replay, cancellation, duplicate pin and revoked identity; CI pending.

## Beta 3 / 91: authenticated transport gate

WindowsTextSession now takes local and remote DeviceIdentity (ID and full DER pin) and a trust gate receiving the exact expected remote identity. The configured local certificate must match the local pin, and self/clone identity is rejected before session start. Schannel additionally checks local certificate validity. Real Windows TLS loopback is registered in existing CTest on disposable GitHub runners (local opt-in DASTE_TLS_LOOPBACK_TEST=ON); the script provisions unique temporary non-exportable test certificates in CurrentUser/My and attempts cleanup of certificates and keys in finally. It exercises mutual TLS, 1 MiB text, reverse text, quarantine ACK, gate revocation and wrong pins in both directions. Tests are synthetic data on localhost, not LAN or persistent store integration. CI pending; no production listener, TLS 1.3, live pairing UI or instant cancellation of an in-flight socket operation.

### Alpha 91 handshake regression

Run 47737385201: 35/36 registered tests passed, Windows TLS loopback failed at client.start; both Windows builds passed. Initial output did not include SSPI status, so exact first failure is unknown. Candidate correction sets SCH_CRED_NO_SYSTEM_MAPPER for the application-managed server identity and ISC_REQ_USE_SUPPLIED_CREDS for the client. Keep ASC_REQ_MUTUAL_AUTH and explicit checks of both negotiated certificates, exact pins, expiry, TLS 1.2 and confidentiality/stream; do not require the Windows account-mapping-dependent mutual-auth return flag. No trust-root installation or unauthenticated fallback. Test-only diagnostic output contains stage, status and flags only. Existing positive and wrong-pin tests remain mandatory. Rerun pending.

### Alpha 91 SSPI output descriptor correction

Second run 47745954344 still passed both builds and 35/36 tests; client first InitializeSecurityContext returned SEC_E_UNSUPPORTED_FUNCTION (0x80090302). Code review against Microsoft Learn found that allocated Schannel output requires both SECBUFFER_TOKEN and SECBUFFER_ALERT, while our client/server supplied only TOKEN. Add both outputs, release both provider allocations, keep only TOKEN for transport, set TargetDataRep=0 as documented, and distinguish first/subsequent handshake steps in diagnostics. This is a concrete API-contract fix, not yet a confirmed causal resolution. Keep mutual certificate request, exact local/remote certificate validation, TLS 1.2 and all integration assertions unchanged. References: https://learn.microsoft.com/en-us/windows/win32/secauthn/initializesecuritycontext--schannel and https://learn.microsoft.com/en-us/windows/win32/secauthn/acceptsecuritycontext--schannel . CI pending.

### Alpha 91 initial ClientHello isolation

Run 47747663681 still returned 0x80090302 on the first client SSPI call, with 35/36 tests and both Windows builds passing. Align client context flags with cURL Schannel practice (sequence/replay, confidentiality, allocate, stream, supplied credentials), use a fixed non-routing target label and credential-level manual validation, and restrict SCH_CRED_DISABLE_RECONNECTS to server credentials. Server ASC_REQ_MUTUAL_AUTH remains mandatory and verify() requires actual negotiated local and remote certificates, exact pins, validity and TLS 1.2 before any records. Add standalone first-ClientHello assertion; on failure, test-only differential probes vary explicit certificate, target and manual-request flag, using fresh handles without any sockets or fallback. Only status and token size logged; no clipboard or certificate contents. This is a candidate correction, not a verified root cause. Existing full loopback and wrong-pin tests remain unchanged. CI pending. References: https://learn.microsoft.com/en-us/windows/win32/secauthn/performing-authentication-using-schannel and https://github.com/curl/curl/blob/master/lib/vtls/schannel.c .

## Beta 3 / 92: durable delivery and ACK validation

Alpha 91 run 47748906224 passed all 36 CTest cases, including real mutually pinned TLS loopback. Alpha 92 replaces TextDelivery's raw applied boolean ACK API with authenticated peer identity, full typed wire ACK and explicit current consent. Final Applied ACK must match persisted event ID, origin, object and sequence atomically; quarantine receipt, mismatches, wrong peer, revoked trust and unsolicited ACK before claim cannot remove pending data. The sender snapshot and outbox deletion are in the same transaction. Claims persist retry schedule before transfer and validate the full portable event; queue creation rejects invalid wire IDs. Recovery on authenticated reconnect can clamp a far-future persisted deadline after a backward clock jump to the maximum 300-second retry delay without resetting attempts or other peers. Caller provides epoch milliseconds consistently. Real file-backed SQLite test closes/reopens after claim and retry, verifies exact snapshot replay, rollback on injected cleanup failure, ACK idempotence and per-peer clock recovery. No schema or wire changes. No automatic reconnect scheduler or production database/network caller yet; power-loss durability and live end-to-end application ACK still require integration. CI pending.

## Beta 3 / 93: conflict and tombstone foundation

Alpha 92 run 47750411993 passed native and both Windows builds. TextInbox now validates the same strict portable text event and authenticated identity as the wire and distinguishes exact replay, conflicting event/object/origin-sequence and suppression by tombstone. Check collisions across inbound and outbound journals, clip metadata and deletion event IDs under the existing write transaction; no INSERT OR IGNORE masking unexpected failures. PeerStore also checks global event/object collision before queueing, and allocates sequence above both journals for that origin. Independent events with identical text and out-of-order sequences remain valid. OfflineTextImport can record an explicitly approved local deletion marker only for a previously applied remote object whose Main and Data rows are already absent; it never deletes a clip or accepts a remote delete command. Exact previously applied replay remains Duplicate, not a new insertion. No schema or wire changes, no tombstone propagation, no live database hook, no automatic merge or content-based deduplication. Tests use the actual schema and cover mismatches, cross-journal collision, out-of-order delivery, marker idempotence and resurrection suppression. CI pending.

## Beta 3 / 94: native secure-sync setup UI

Alpha 93 CI run 47752861422 passed. New native Secure sync and Pairing preparation pages are separate from the legacy Ditto network friends UI. They display the service as not available, text-only planned scope, per-item manual approval and unavailable pending transfers (not fabricated online state or queue count). Local display name is persisted with the existing Daste profile. Bounded, session-only device drafts store a label, validated remote ID and full lowercase SHA-256 certificate fingerprint; duplicate IDs/pins are rejected. Users may add, review, rename, remove or clear drafts. Drafts are NOT trusted peers and cannot authorize a connection or access the clipboard. No automatic trust enrollment, production identity generation, listener, queue worker, database migration or settings switch enabling network traffic. Native settings grid supports a partial bank and five category rows; English/Chinese labels, keyboard and accessibility navigation preserved. Added portable draft tests and native UI navigation/cancel acceptance fixture; CI pending. Actual enrollment and authenticated session/queue wiring remain Alpha 95 work.

### Alpha 94 native build compatibility correction

Run 47754977359 passed registered native tests and upstream build, but CP_Main Release x64 failed with C2039 (std::span) and C7589 (defaulted comparison requires C++20). The setup UI had pulled in PairingSession and TextModel, while the staged Ditto project is C++17. Extract DeviceIdentity.h with the existing single-source ID/pin/name validation and explicit equivalent equality/inequality; SyncSetup now depends only on this C++17 model, not TextModel or PairingSession. Keep C++20 transport and native project compiler flags unchanged. Compile sync_setup_test explicitly in C++17 to prevent recurrence. No trust or UI behavior changes; rerun pending.

## Beta 3 / 95: first authenticated offline end-to-end exchange

Alpha 94 run 47756968955 succeeded. OfflineSyncExchange connects current authenticated session readiness and pinned identities to PeerStore, TextDelivery, TextInbox and OfflineTextImport. Each explicit one-direction exchange claims a durable snapshot, sends one Create, and checks the exact event tuple before accepting a final Applied ACK. Quarantine receipts leave the outbox intact. Receiver persists the inbox, requires local approval before the first import, and can acknowledge an exact previously committed receipt again without reimporting after ACK loss. Failed or conflicting exchanges close; trust is rechecked before sending/applying/ACK. Portable template session contract is not a new crypto implementation. Windows session exposes readiness only after successful authenticated handshake and current gate. New CTest provisions disposable certificates, two file-backed offline fixture databases, reopens per attempt, verifies quarantine, dropped final ACK after commit, idempotent replay, original snapshot, no forwarding, reverse transfer. No live Ditto DB access, automatic listener/reconnect scheduler, remote deletion propagation, actual two-machine test, or production trust enrollment. Production UI remains setup-only; no installer or release claimed. CI pending.


## Alpha 123 — persistent DCP1 outbox (offline only)

PayloadOutbox.h uses the Alpha 122 DCP1 stable format envelope, not legacy native-format names. Enqueue requires an explicitly authorized local-origin snapshot and exact trusted peer pin; SQLite commits event metadata and envelope atomically. Pending snapshots are isolated from the legacy text outbox. Claim persists bounded retry backoff before returning a copy; restart recovery preserves retry times except clamping implausibly distant deadlines after a wall-clock rollback. Final applied receipts must match peer pin, event, origin, object and sequence; the caller must independently establish authentication and remote transactional application. Revocation/pin changes purge the peer's pending snapshots. This is a local offline queue only: no chunk protocol, receiver, TLS wiring, production migration, content inspection or automatic synchronization. Consent booleans are caller assertions, not proof of consent. No plaintext payload should be logged.


## Alpha 123 — DCP1 multi-peer durable outbox

The current experimental v5 schema separates immutable payload bytes from peer delivery state. One event/object/sequence and one DCP1 envelope fan out to up to eight peers in one SQLite transaction after every peer's exact fingerprint and trust state is checked. Each peer has independent attempts and retry_at. A matching final applied receipt removes only that peer's delivery row; the payload blob is retained while any peer remains pending. Revocation or certificate-pin replacement removes that peer's pending rows and deletes the blob only when no peer remains. Quotas count unique envelopes rather than multiplying by fan-out. The payload codec and queue headers are C++17-compatible so the existing pinned Ditto host can consume them; no capture call site or live transport has been added yet. CI #276 pending.


## Alpha 123 — post-commit capture handoff contract

`PayloadCaptureCoordinator` is the explicit boundary a future Ditto persistence worker calls after AddToDB succeeds. It requires localCommitSucceeded, an explicit global syncEnabled opt-in, privacyAllowed, locallyOriginated, a positive local clip ID, a valid DCP1 snapshot, and explicit approval for each of up to eight trusted peers. In one transaction it records the local clip UUID mapping, event/sequence, shared envelope and peer-specific delivery rows. It does not inspect the OS clipboard, determine consent by itself, provision trust, or open a socket. It is not yet called by MainFrmThread; production handoff remains disabled until a durable private sync store and persistent enrollment/opt-in UI exist.


## Alpha 123 — local payload protection boundary

PayloadOutbox has no implicit plaintext storage mode: callers must inject a PayloadProtector. WindowsPayloadProtector uses CryptProtectData/CryptUnprotectData under the current Windows user profile, rejects empty/oversize data, and zeroes DPAPI temporary buffers. DCP1 is encoded first, then protected before SQLite insertion; claim decrypts and validates DCP1 before returning a sendable snapshot. The 64 MiB quota counts stored ciphertext and schema allows up to 4 KiB DPAPI overhead per 16 MiB envelope. This is at-rest protection for the outbox only, not end-to-end network encryption or encryption of Ditto's original history DB. The actual production caller must use WindowsPayloadProtector; deterministic protector exists only in test fixtures.


## Alpha 123 — local sidecar lifecycle

The Windows-only PayloadStore owns a separate SQLite file under the current user's LocalAppData directory. It rejects a path equal to the original Ditto history DB, remote volumes, reparse points, unknown non-empty databases, future versions and the obsolete single-peer schema. It initializes/upgrades only the sidecar and validates SQLite quick_check, foreign_key_check and multi-peer key shape. WAL + FULL synchronous commits are enabled; connection ownership is single worker even though SQLite is opened FULLMUTEX. The store does not create a network listener, does not auto-start a worker, and is not yet wired into MainFrmThread. Production capture remains off until persistent peer approval and a visible user opt-in are connected.


## Alpha 123 — persistent device identity and consent

Sidecar schema v6 persists a random per-installation device ID and editable display name. The ID is generated from the Windows system-preferred CNG random source and is not a certificate identity; mutual TLS still requires an independently verified certificate pin and private-key proof.

The singleton sync preference row defaults to disabled. Sending local captures and applying received content to the OS clipboard are separate choices; both default off. Enabling either requires explicit user confirmation, and disabling sync clears the receive-to-clipboard permission. The store itself does not start a listener or access the OS clipboard. A valid multi-peer v5 sidecar is upgraded transactionally to v6 without dropping its queued delivery rows.


## Alpha 123 — Secure Sync settings integration

The Secure Sync page reads the local device ID/name and default-off consent from the sidecar using a dedicated background task. The worker owns its SQLite connection and returns an immutable value snapshot; the UI rechecks the active history database path before applying it. A local device-name edit is persisted to the sidecar. The UI explicitly reports that the transport is not connected. Sending and receive-to-clipboard remain disabled and are not user-toggleable until pairing and transport are implemented.


## 经中转服务器（DASTE3）

邀请码 `DASTE3|中转主机|中转端口|过期时间|设备 ID|证书指纹|邀请密钥|模式|中转访问密钥`。中转主机为小写域名或公网 IPv4，访问密钥为 64 位十六进制且不得等于邀请密钥或证书指纹。DASTE2 只接受私有 IPv4，且不得带访问密钥。

保存的设备记录用地址名 `relay` 表示“经中转”，端口为中转端口；实际主机、端口和访问密钥在每次启动连接时从当前设置读取（配置项 DasteSyncRelayHost / DasteSyncRelayPort / DasteSyncRelayKey），不写入启动记录。多个经中转的设备可以同时处于监听角色，因为各自房间不同。

线路协议、房间计算和部署见 RELAY_SERVER.md。服务器只做认证和转发，TLS 握手、证书 pin、信任复查与原直连完全相同；访问密钥错误或服务器不可达时连接失败并按原退避重试，不会降级为明文。

## 双通道（主通道 + 备用通道）

每台已配对设备可以再存一条备用通道，与主通道种类不同：主通道是 Tailscale/局域网直连时，备用是中转服务器；主通道是中转服务器时，备用是 Tailscale 直连地址和端口。备用通道存在单独的配置项 `DasteSyncBackupChannelsV1`，格式 `B1|设备ID|证书指纹|地址|端口`（每台设备一组，最多 8 组）；地址为 `relay` 时端口写 0，连接时读当前中转设置。启动记录 `DasteNativeSyncStartupV2` 和已配对记录 `DasteNativeSyncRememberedV2` 的格式不变，旧版本照常读取并忽略备用通道。记录中任一项不合法时整条记录作废，不部分采用。

两条通道使用相同的角色和相同的证书 pin，各自独立做 TLS 握手，备用通道不放宽任何校验：直连地址仍只接受私有 IPv4，中转仍要求有效主机和 64 位访问密钥。`FailoverSyncConnection` 只决定走哪条路：

- 连接方：先试上一次成功的通道，失败再试另一条，每条各给完整的超时时间。
- 监听方：两条同时监听，哪条先来就接哪条；某条监听失败（例如 Tailscale 地址不在本机、中转服务器断开）时只关掉这一条，稍后重试（15 秒起，连续失败最多拉长到 2 分钟），另一条照常工作。两条都失败时才按原退避重建监听。
- 当前会话走的通道记录在 `SyncServiceControl::channel`，只用于状态显示。

直连备用通道的监听端口与主通道一样计入端口占用检查（同一地址和端口只属于一台设备），新邀请也会避开它。
