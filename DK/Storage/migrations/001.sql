-- Experimental schema: run only on an explicitly backed-up offline Ditto copy.
-- The caller must check schema/version and roll back on any error.
BEGIN IMMEDIATE;
CREATE TABLE IF NOT EXISTS dk_schema_version(version INTEGER PRIMARY KEY, applied_at INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS dk_clip_metadata(clip_uuid TEXT PRIMARY KEY NOT NULL, local_clip_id INTEGER NOT NULL UNIQUE, origin_device_id TEXT NOT NULL, revision INTEGER NOT NULL DEFAULT 1 CHECK(revision>0), sync_policy INTEGER NOT NULL DEFAULT 0 CHECK(sync_policy IN(0,1)));
CREATE TABLE IF NOT EXISTS dk_devices(device_uuid TEXT PRIMARY KEY NOT NULL, display_name TEXT NOT NULL, public_key_fingerprint TEXT NOT NULL UNIQUE, trust_state INTEGER NOT NULL DEFAULT 0 CHECK(trust_state IN(0,1,2)));
CREATE TABLE IF NOT EXISTS dk_sync_events(event_uuid TEXT PRIMARY KEY NOT NULL, origin_device_id TEXT NOT NULL, origin_seq INTEGER NOT NULL CHECK(origin_seq>0), object_uuid TEXT NOT NULL, event_type INTEGER NOT NULL, logical_clock INTEGER NOT NULL CHECK(logical_clock>0), UNIQUE(origin_device_id,origin_seq));
CREATE TABLE IF NOT EXISTS dk_sync_outbox(peer_id TEXT NOT NULL REFERENCES dk_devices(device_uuid), event_uuid TEXT NOT NULL REFERENCES dk_sync_events(event_uuid), attempts INTEGER NOT NULL DEFAULT 0 CHECK(attempts>=0), retry_at INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(peer_id,event_uuid));
CREATE INDEX IF NOT EXISTS dk_outbox_due ON dk_sync_outbox(peer_id,retry_at);
CREATE TABLE IF NOT EXISTS dk_sync_cursors(peer_id TEXT NOT NULL, origin_id TEXT NOT NULL, contiguous_ack INTEGER NOT NULL DEFAULT 0 CHECK(contiguous_ack>=0), PRIMARY KEY(peer_id,origin_id));
CREATE TABLE IF NOT EXISTS dk_tombstones(object_uuid TEXT PRIMARY KEY NOT NULL, delete_event_uuid TEXT NOT NULL, logical_clock INTEGER NOT NULL, origin_id TEXT NOT NULL);
INSERT OR IGNORE INTO dk_schema_version VALUES(1, CAST(strftime('%s','now') AS INTEGER));
COMMIT;
