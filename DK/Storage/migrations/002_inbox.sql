-- Experimental offline schema extension. Apply only after 001 on a backed-up test copy.
BEGIN IMMEDIATE;
CREATE TABLE IF NOT EXISTS dk_text_inbox(event_uuid TEXT PRIMARY KEY NOT NULL, origin_device_id TEXT NOT NULL, origin_seq INTEGER NOT NULL CHECK(origin_seq>0), object_uuid TEXT NOT NULL UNIQUE, payload BLOB NOT NULL CHECK(typeof(payload)='blob' AND length(payload) BETWEEN 4 AND 1048576), UNIQUE(origin_device_id,origin_seq));
INSERT OR IGNORE INTO dk_schema_version VALUES(2, CAST(strftime('%s','now') AS INTEGER));
COMMIT;
