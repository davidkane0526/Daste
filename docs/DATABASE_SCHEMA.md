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
