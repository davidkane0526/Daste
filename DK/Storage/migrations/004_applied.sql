-- Experimental offline extension, after 001, 002 and 003. Receipt survives local clip deletion.
BEGIN IMMEDIATE;
CREATE TABLE IF NOT EXISTS dk_text_applied(event_uuid TEXT PRIMARY KEY NOT NULL REFERENCES dk_text_inbox(event_uuid),local_clip_id INTEGER NOT NULL UNIQUE);
INSERT OR IGNORE INTO dk_schema_version VALUES(4,CAST(strftime('%s','now') AS INTEGER));
COMMIT;
