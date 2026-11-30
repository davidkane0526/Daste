-- Experimental offline extension after 001 and 002. Keep events for sequence allocation.
BEGIN IMMEDIATE;
CREATE TABLE IF NOT EXISTS dk_text_payloads(event_uuid TEXT PRIMARY KEY NOT NULL REFERENCES dk_sync_events(event_uuid),payload BLOB NOT NULL CHECK(typeof(payload)='blob' AND length(payload) BETWEEN 4 AND 1048576));
INSERT OR IGNORE INTO dk_schema_version VALUES(3, CAST(strftime('%s','now') AS INTEGER));
COMMIT;
