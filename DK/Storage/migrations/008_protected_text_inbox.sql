-- Protected sync sidecar only; never apply to a live history database.
BEGIN IMMEDIATE;
CREATE TABLE IF NOT EXISTS dk_protected_text_inbox(
 event_uuid TEXT PRIMARY KEY NOT NULL,
 origin_device_id TEXT NOT NULL REFERENCES dk_devices(device_uuid),
 origin_seq INTEGER NOT NULL CHECK(origin_seq>0),
 object_uuid TEXT NOT NULL UNIQUE,
 peer_pin TEXT NOT NULL CHECK(length(peer_pin)=64),
 envelope BLOB NOT NULL CHECK(typeof(envelope)='blob' AND length(envelope) BETWEEN 1 AND 1053184),
 UNIQUE(origin_device_id,origin_seq)
);
CREATE TRIGGER IF NOT EXISTS dk_protected_text_revoke
AFTER UPDATE OF trust_state,public_key_fingerprint ON dk_devices
WHEN NEW.trust_state<>1 OR NEW.public_key_fingerprint<>OLD.public_key_fingerprint
BEGIN
 DELETE FROM dk_protected_text_inbox WHERE origin_device_id=OLD.device_uuid;
END;
INSERT OR IGNORE INTO dk_schema_version VALUES(8,CAST(strftime('%s','now') AS INTEGER));
COMMIT;
