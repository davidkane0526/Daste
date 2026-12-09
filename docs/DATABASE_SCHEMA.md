# 数据库与迁移

保留 Ditto Main、Data、Types 及相关原有表结构。Daste 扩展采用 dk_ 命名空间，通过本地 Main.lID 映射全局 UUID，避免直接使用本地行号跨设备。以下为逻辑 schema，待原版 DB 实测后编写 SQL migration。

| 表 | 建议核心列及约束 |
| --- | --- |
| dk_clip_metadata | clip_uuid PK, local_clip_id UNIQUE, origin_device_id, source_app, source_title（可禁用）, category, content_hash, revision, logical_clock, created_at, sync_policy |
| dk_devices | device_uuid PK, display_name, public_key_fingerprint, endpoint, trust_state, last_seen |
| dk_sync_events | event_uuid PK, origin_device_id, origin_seq, object_uuid, event_type, logical_clock, revision, metadata, UNIQUE(origin_device_id, origin_seq) |
| dk_sync_cursors | peer_id, origin_id, contiguous_ack, gap_ranges；联合 PK |
| dk_sync_outbox | peer_id, event_uuid, attempts, retry_at, status；联合 PK |
| dk_groups | group_uuid PK, ditto_group_id nullable, name, color, position, revision |
| dk_group_members | group_uuid, clip_uuid, version, membership_state；联合 PK |
| dk_thumbnails | clip_uuid, variant, cache_key, byte_size, last_access；联合 PK |
| dk_tombstones | object_uuid PK, delete_event_uuid, logical_clock, origin_id, deleted_at |
| dk_settings | key PK, value, scope |
| dk_schema_version | version PK, applied_at |

原始格式依然由 Ditto Data BLOB 保存；同步时按格式名称还原，单独的缩略图不是原始数据。索引：clip_uuid、来源、类型、时间、收藏、origin+seq、outbox retry_at；查询采用分页/稳定排序，避免深分页性能退化。全文索引优先 FTS5，先验证现有 SQLite 编译选项；中文分词/子串搜索要测试，未支持时回退现有搜索。索引与原始数据一致性需回归验证。

迁移：锁定上游版本，检测已有 schema，使用 SQLite backup API 或关闭所有连接后复制完整一致备份（不得只复制活跃 WAL 数据库主文件）；在事务中创建扩展表、填充 UUID 和默认元数据；失败回滚，日志不泄露内容，备份可恢复。应用升级需要可重复执行；旧版兼容性以回归为准，不承诺任意降级。禁止在两台设备共享同一数据库路径。检查 foreign_keys、事务边界及现有删除 trigger 的交互。同步事件、对象与 outbox 原子提交；远端应用禁止重新生成本地事件。持久化本地序号，恢复备份时防止复用旧设备身份+序号。

本地清理仅删本地历史/缓存；全局删除单独确认并记录 tombstone。大小/数量限制、缓存淘汰和日志压缩明确配置。密钥通过 DPAPI 保护，不写入普通设置表明文。源应用标题可能含敏感信息，默认不跨设备发送，允许关闭采集。

## 实验性实现（第二轮）

`DK/Storage/migrations/001.sql` 已实现 version、clip_metadata、devices、sync_events、sync_outbox、sync_cursors、tombstones 七张扩展表及 outbox 索引。只供测试或经备份的离线副本使用；尚非正式迁移工具。调用者必须启用 foreign_keys、检测 schema/version、管理一致性备份并在失败时 rollback。无 UUID 回填、元数据完整列、组/缩略图/设置、ACK 缺口、原子捕获事务或生产队列。测试中的未授权 peer 仅用于验证表约束，不表示允许向它发送内容。真实 Ditto DB 与其内嵌 SQLite 兼容性 NOT RUN。

`DK/Adapters/HistoryReader.h` 为独立 SQLite C API 只读查询，不写原库，读取 Main.lID/mText/bIsGroup，按 ID 降序分页、按大小写敏感字面量子串检索摘要，返回最多 200 条。预览截为 512 字符。当前 ID 顺序不等于 Ditto clipOrder 或 sticky 排序；尚未集成服务、UI、FTS5、格式和粘贴。生产构建须复用或协调上游 SQLite，不能盲目引入第二份 SQLite 实现。详见验收记录。

## 第三轮：只迁移新快照

`scripts/migrate_snapshot.py` 使用 SQLite backup API 将只读源库复制到独占新建的目标文件，再在目标执行 v1 SQL；拒绝已有目标、未知列、任何已有 dk_ schema，检查 quick_check、foreign_key_check 与版本。失败删除新副本；不替换原库，不声称支持既有 Daste 升级或 UUID 回填。请使用权限受限的目录并保护包含剪贴板明文的副本。Windows ACL、真实用户数据库及恢复验收 NOT RUN。

`python scripts/migrate_snapshot.py <source.db> <new-copy.db>`

### 实验性 v2 隔离表（第六轮）

`002_inbox.sql` 为离线测试副本的手动扩展，新增 dk_text_inbox 和版本 2 记录。事件 UUID、对象 UUID、来源+序号均唯一。包含明文 UTF-16LE BLOB，需以私有目录权限保护；没有加密、累计配额和过期清理。不得在真实数据库启用。现有快照迁移脚本仍只支持 v1，尚未更新为生产 v2 迁移器；仅测试调用新脚本。隔离表中的记录不可直接粘贴。

### 实验性 v3 发送载荷表

003_peer.sql 新增 dk_text_payloads，event_uuid 外键关联 dk_sync_events，存储明确授权的 UTF-16LE 快照（1 MiB/项）。PeerStore 仅对新发送快照施加 64 MiB 累计上限；尚无专项边界验证。撤销删除对应 outbox 与游标，但保留事件和 payload；后续需清理策略且不能复用旧序号。无生产迁移、无加密保护、无 ACK 清理。仅用于备份测试副本，快照迁移脚本仍为 v1。

补充：TextDelivery::finish 在确认后清除无待发引用的 payload，cleanup 可显式清理撤销后的孤立快照；保留事件元数据，逻辑删除不等于 SQLite 物理安全擦除。生产调度、真实 ACK、清理策略仍未接入。

### 实验性 v4 已应用回执

`004_applied.sql` 新增 dk_text_applied(event_uuid, local_clip_id)，外键指向隔离事件而不是 Main，故本地记录删除后回执仍保留，重发不会复活。离线 adapter 在同一 SQLite 事务写 Main、Data、dk_clip_metadata 与回执，使用单格式 Unicode，保留原始 BLOB。真实 Ditto 数据库、删除 trigger、CRC 和排序兼容尚未验收；不得用于用户生产库。现有 snapshot 脚本仍仅支持 v1，不是 v4 正式迁移工具。


### 本地应用图标索引
`daste_ui_source(clip_id, owner_exe)` 保留历史来源引用；`daste_ui_app_icon(owner_exe COLLATE NOCASE PRIMARY KEY, pixels)` 每个可识别的 exe basename 最多存一份 64×64 BGRA 图标（上限 1024 个应用）。不写入可执行文件路径，不自动联网。同 basename 的不同程序可能共用图标。原有 `daste_ui_icon` 与 `daste_ui_icon_v2` 保留只读兼容，暂不删除或重建旧表，避免破坏旧版本回退；新记录不再写入逐条图标表。读取时优先查共享索引，旧记录按原 clip_id 回退。同页共享内存对象，渲染缓存以共享对象为键。删除单条历史不会删除共享图标。实际存储节约及迁移验收仍需测试。

共享图标支持合法预乘 alpha（透明边缘），旧不透明 BGRA 仍兼容。图标优先请求高 DPI 大图标，使用黑白背景两次 GDI 合成恢复透明度；不支持的窗口仍使用类型图标。


Existing DB adoption: first-run Daste checks configured portable path first, then the installed Ditto registry DBPath3, roaming Ditto.Settings and Ditto.db, and executable-adjacent Ditto.db. Read-only schema validation before selecting; incompatible existing selected DB fails closed without upstream ValidDB rename/drop/recreate. Compatible DB is opened using the pinned core connection, auxiliary Daste tables only, missing metadata retains format-specific placeholder. On adoption automatic retention disabled; running Ditto concurrently is not recommended. Older schemas require separate compatibility work, not automatic migration. No Daste metadata deletion on uninstall.

## Alpha 102 — crash-safe import/backup publication
Backup and protected/full merge now reserve a private same-directory `.daste-...partial` path with CREATE_NEW. Read-only SQLite online backup includes committed WAL data but excludes uncommitted writes. Backup steps are bounded to a 30-second retry window (individual SQLite operations can take longer). Private copy/merge uses synchronous FULL, standalone DELETE journal, quick_check and required Ditto schema validation; close all connections, reject residual journal/WAL/SHM sidecars, flush private file and rename without replacement. Crash before publication leaves no final destination; a private orphan may remain and is not automatically discovered or deleted. Failure cleanup only removes the reserved private files; a racing destination is retained. Never overwrite original or existing backup. Existing protected import path change now checks SetDBPath result. Snapshot is point-in-time, not a continuously mirrored DB; writes to the original after snapshot remain there. No automatic orphan recovery, live DB crash repair or guarantee against hardware power-loss beyond OS/SQLite durability; actual child-process crash and WAL/collision fixture pending CI.


### Alpha 123 — experimental v5 DCP1 outbox

005_payload_outbox.sql applies only to an explicitly backed-up offline fixture after 001–004. dk_payload_outbox stores one authorized DCP1 envelope per event, one destination peer ID and its certificate pin, retry time and attempt count. Existing dk_sync_events shares identity/sequence allocation; the separate queue prevents legacy Outbox/TextDelivery ACKs from clearing multi-format payloads. Event and envelope insertion are atomic; event metadata survives delivery and revocation. A device trust/pin update deletes that peer's pending envelopes in the same transaction. Per-envelope limit 16 MiB including header; queue limit 64 MiB/1024 entries. Logical deletion is not physical secure erasure; envelopes are plaintext in this experimental DB. No production migration or capture hook is enabled. A future production caller must independently establish source, privacy and consent and use authenticated transport; this module does not prove those properties. Retry is per complete envelope, not chunk-level resume.


### Alpha 123 — multi-peer payload outbox v5

The experimental v5 schema uses dk_payload_blobs(event_uuid PRIMARY KEY, envelope) plus dk_payload_outbox(event_uuid, peer_id, peer_pin, attempts, retry_at, PRIMARY KEY(event_uuid, peer_id)). One DCP1 envelope is stored per event and fan-out delivery state is independent per trusted peer (maximum eight peers per enqueue). The unique-envelope quota is 64 MiB/1024 items; per-envelope encoded size is capped at 16 MiB. ACK from one peer removes only its row; blob deletion occurs only after the last pending peer is removed. A trust-state or certificate-pin change removes only that peer's rows and garbage-collects unreferenced blobs in the same SQLite trigger transaction. This schema supersedes the initial single-peer v5 experiment and has not been released or applied to any user database.


### Alpha 123 — local history identity mapping

The durable payload enqueue transaction now inserts dk_clip_metadata(clip_uuid, local_clip_id, origin_device_id, revision=1, sync_policy=1) for the successfully committed local Ditto record. local_clip_id is unique and positive; an existing clip ID or object UUID cannot be re-enqueued as a new create event. The mapping, event sequence, DCP1 blob and all per-peer outbox rows share one transaction, so a partial enqueue cannot leave an orphan identity. This API is C++17-compatible. It is not yet wired to the production capture worker or a user database.


### Alpha 123 — DPAPI-protected payload blobs

`dk_payload_blobs.envelope` stores a protected envelope, not plaintext DCP1. PayloadOutbox requires a PayloadProtector dependency and rejects missing/failed protection or unprotection. The Windows implementation uses current-user DPAPI with UI forbidden; protected size is bounded to 16 MiB + 4 KiB and the global quota counts protected bytes. The SQL length constraint is 20..16,781,312 bytes. DPAPI is local at-rest protection only: it is not an application-level E2E protocol, does not encrypt metadata or the original Ditto Main/Data tables, and another Windows account cannot decrypt it. A test-only deterministic protector is used in portable fixtures; Windows native test verifies actual DPAPI round-trip and tamper rejection. No production sidecar is initialized yet.


### Alpha 123 — isolated Windows sync sidecar

`Windows PayloadStore` stores sync metadata/outbox in %LOCALAPPDATA%\Daste\Sync\sync.db, separate from Ditto Main/Data. It refuses an identical history DB path, remote/removable volumes, reparse-point directories/files, unknown unversioned DBs, future versions and the obsolete single-peer v5 table shape. Schema v5 is created/upgraded only in this new sidecar, with WAL + synchronous FULL, foreign keys, secure_delete, trusted_schema OFF, quick_check and foreign_key_check. The connection uses SQLITE_OPEN_FULLMUTEX and is intended to remain owned by one worker. The default LocalAppData ACL is inherited; no custom ACL rewrite is performed. Payload bytes are DPAPI protected; metadata is not. The sidecar is not yet connected to the capture thread or enabled in UI.


### Alpha 123 — sidecar schema v6

The dedicated sync sidecar adds two singleton tables:

- `dk_local_identity`: a random 128-bit installation ID and editable display name. The ID is stable across launches. It is not a certificate key or TLS pin.
- `dk_sync_preferences`: `sync_enabled` and `receive_to_clipboard`, both initialized to 0. Enabling requires an explicit confirmation from the caller; disabling sync also disables receive-to-clipboard.

A valid multi-peer v5 sidecar is migrated to v6 in the same schema transaction without deleting queued events or delivery rows. The Ditto Main/Data database is not altered. No production UI or automatic network/capture startup is implied by these tables.


### Alpha 123 — settings UI access

The Secure Sync settings page opens the sidecar only when the user navigates to that page. All SQLite work runs in a dedicated `BackgroundTaskSlot`; no connection crosses the worker/UI boundary. The active history database path is captured before launch and checked again before the UI accepts the result. The device ID and name are read from `dk_local_identity`; the two consent values are read from `dk_sync_preferences`. Renaming updates the sidecar, not Ditto Main/Data. The UI does not start capture or networking.

### Alpha 137 独立历史库 v2

`history-v1.db` 沿用原路径，通过 SQLite `user_version=2` 标记 Pinboard schema。版本 1 升级前以 `VACUUM INTO` 创建同目录的独立快照 `history-v1.db.pre-pinboards-<随机后缀>.db`，备份失败时中止升级。新表在一个事务中创建，原剪贴板载荷继续存放在 `clips`。

- `boards` 保存 Pinboard ID 和名称。名称按 SQLite NOCASE 保持唯一。
- `board_clips` 保存多对多成员关系，复合主键防止重复关联。删除条目级联移除其成员关系。移出 Pinboard 仅删除关联，UI 只允许删除空 Pinboard。

Alpha 138 的本地 DCP1 剪贴板载荷可保存 Windows `CF_LOCALE`。格式 ID 为 9，编码值为 8，数据为 4 字节小端 LCID。旧载荷照常读取，原有格式 ID 保持稳定。

### Alpha 139 Ditto 导入记录

成功导入后 `user_version=3`。`ditto_import_ids` 的主键为源文件标识与旧条目 ID，记录新的条目或 Pinboard ID 以及类型。源库的只读快照和目标库的导入前快照保存在目标库同目录。导入信息与导入条目在同一事务中提交。同一源中的已导入记录继续作为去重记录，用户删除旧的导入项后，重新导入该源不会恢复该项。

### Alpha 140 独立历史库同步回执

首次接收前创建 `history-v1.db.pre-sync-<随机后缀>.db`，之后在一次事务中建立 `sync_receipts` 并推进 `user_version=4`。回执记录事件、对象、来源序号、指纹、协议、条目 ID 和 DPAPI 保护的事件信封。回执与条目以 FULL 同步级别提交。删除条目保留回执，以便重复事件仍被幂等确认。隔离收件箱、设备信任和发送队列存放在独立的 `history-v1.db.sync.db`。
