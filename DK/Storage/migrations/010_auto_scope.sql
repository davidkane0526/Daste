BEGIN IMMEDIATE;
CREATE TABLE dk_auto_payload_events(event_uuid TEXT PRIMARY KEY NOT NULL REFERENCES dk_sync_events(event_uuid) ON DELETE CASCADE);
INSERT INTO dk_schema_version VALUES(10,CAST(strftime('%s','now') AS INTEGER));
COMMIT;
