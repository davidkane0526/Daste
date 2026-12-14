# 数据库与迁移

### Ditto 延迟删除与迁移

首次导入与合并均以同一个只读事务内的 `Main` 为准。Ditto 删除条目后先把 ID 写入 `MainDeletes`，稍后才清理 `Data`。仅当父 ID 已不在 `Main` 且出现在删除队列中时，将相应的格式行计入 `pendingDeleteFormats`，不恢复其内容。队列重复项不重复计数。导入格式数与待清理格式数之和必须等于源库格式总数。无法解释的孤立格式仍会使整个导入回滚。源库和原生 v2 表结构均保持不变。

### 归档与本地回填

`readLocalNamed` 按 `ordinal` 升序返回归档格式，不改字节。[Ditto a80fd353](https://github.com/sabrogden/Ditto/blob/a80fd3536bc407cac8cce43b5682022282ace983/src/Clip.cpp#L1056-L1095) 倒序插入格式，[回填按 Data.lID 降序读取](https://github.com/sabrogden/Ditto/blob/a80fd3536bc407cac8cce43b5682022282ace983/src/Clip.cpp#L1671-L1706)。[Daste Alpha 158](https://github.com/davidkane0526/Daste/blob/5e78970505b94e463be96da42ebace82c75ddc5e/DK/Adapters/DittoOperations.h#L29-L38) 也调用这条粘贴路径。因此 `readPasteFormats` 对保留正数 `Data.lID` 的旧库记录按降序回填。合并和快照恢复可能不保留 `legacy_id`，但仍保留这些格式序号。原生记录即使仅限本地也从 0 开始，顺序不反转。删除单一格式时保留其他旧库序号；原生记录若删掉首项，下一项改为 0。

`DASTECLP` 不保存序号，导出时按回填顺序写入全部原始格式。仅实际回填时再应用 `DK/Services/LocalPasteFormats.h` 的投影规则。例如 Word 来源的记录以 Unicode 开头且包含 RTF 时，回填优先提供 RTF。旧版本中已被重新编号为从 0 开始的记录无法可靠识别，不猜测其原顺序。

导入时遇到旧式 `CF_BITMAP`、`CF_METAFILEPICT` 或 `FileGroupDescriptorW`，保留全部字节并在 `native_partial_clips` 中标记回填限制。只有已标记的导入记录才适用以下规则。

- 同时保存 DIB、DIBV5、RTF 或 HTML 时，回填可略过旧式位图和图元文件句柄。原生序列化的 GDI 格式不受影响。
- 有完整 Unicode 文件列表且没有 `FileContents` 时，回填可略过旧式虚拟文件描述符。检查不访问文件路径。
- 其他情况继续由严格写入器判定，不自动降级为纯文本，不扩大同步范围。既有未标记的旧导入保持原行为，避免重复导入。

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

原生 v2 可写打开时创建可选表 `native_app_names(source TEXT PRIMARY KEY, name TEXT NOT NULL)`，以本地来源 ID（如 `win32:chrome.exe`）为键，保存收录时按程序完整路径取到的、Windows 给用户看的软件名，最多 64 个字符。名称来自系统本身而不是逐个软件适配，依次是：商店应用的 AUMID；开始菜单和桌面快捷方式显示的名字（含 desktop.ini 本地化名）；AppsFolder 里的应用；已安装程序列表的 DisplayName（去掉版本号）；以及位于这些程序安装目录里的辅助进程（取所属软件的名字）；都取不到时才用程序自带的 FriendlyAppName 或 FileDescription。只用于卡片标题，不参与去重、规则匹配或同步。没有名称的旧记录按 exe 文件名在同一份系统名单里现场查找（同名 exe 对应多个软件时不猜），再退到 App Paths 注册信息，仍取不到则显示首字母大写的 exe 名。Alpha 196 及以前写入的旧表 `native_source_names` 只存了程序文件描述，打开时删除，旧卡片改按系统名单重新显示。旧快照缺少这些表时照常读取。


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

## Native v2 可选使用记录

可写打开时增量创建 `native_clip_usage`，主键 `clip_id` 引用 `clips.id`，删除条目时级联删除。保留 v2 原表、版本号和旧库只读入口。旧版本的清理器不识别新增保护，回退前应保留备份并停用自动清理。

- `last_paste_ms` 为本地成功派发粘贴时的 Unix 毫秒数，未知为 0。Ditto 的 `lastPasteDate` 从秒转换。过期清理要求捕获时间和最近粘贴时间都早于截止时刻。按数量或按日期清理均保护绑定快捷键的条目。
- `quick_paste` 保存原库 `QuickPasteText`，与标题一起做字面包含搜索。别名只在本地历史使用。旧库缺字段时保留默认值。
- Ditto 导入和原生快照合并在目标事务内重新映射 ID。旧快照缺少此表时仍可查询和合并。已经导入且没有这些字段的历史不会自动回读旧库。

## 部分捕获与按应用规则

原生 v2 可写打开时创建可选表 `native_partial_clips(clip_id INTEGER PRIMARY KEY REFERENCES clips(id) ON DELETE CASCADE)`。只记录是否缺少部分格式，不记录被丢弃的内容。标记与原始字节在同一事务提交，参与去重，恢复备份时映射新 ID。旧快照没有此表时无法推断历史缺失情况。部分记录按仅本地格式保存，无同步载荷。仅本地策略本身不表示格式缺失。

`native_settings` 两个文本键 `DasteNativeContentExclusions` 和 `DasteNativeApplicationKeys` 分别保存排除规则和按键规则。每行一个槽位，最多 15 行。保存完整列表时使用单一事务。规则属于当前配置，不随历史快照合并或同步。
