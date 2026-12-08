-- Experimental offline extension after 001-004. Never apply automatically to a user DB.
-- One immutable envelope per event; delivery state is per trusted peer.
BEGIN IMMEDIATE;
CREATE TABLE IF NOT EXISTS dk_payload_blobs(
    event_uuid TEXT PRIMARY KEY NOT NULL REFERENCES dk_sync_events(event_uuid),
    envelope BLOB NOT NULL CHECK(typeof(envelope)='blob' AND length(envelope) BETWEEN 19 AND 16777216)
);
CREATE TABLE IF NOT EXISTS dk_payload_outbox(
    event_uuid TEXT NOT NULL REFERENCES dk_payload_blobs(event_uuid) ON DELETE CASCADE,
    peer_id TEXT NOT NULL REFERENCES dk_devices(device_uuid),
    peer_pin TEXT NOT NULL CHECK(length(peer_pin)=64),
    attempts INTEGER NOT NULL DEFAULT 0 CHECK(attempts BETWEEN 0 AND 10),
    retry_at INTEGER NOT NULL DEFAULT 0 CHECK(retry_at>=0),
    PRIMARY KEY(event_uuid,peer_id)
);
CREATE INDEX IF NOT EXISTS dk_payload_outbox_due ON dk_payload_outbox(peer_id,retry_at,event_uuid);
-- A revoked peer loses only its own delivery row. The shared envelope remains
-- until every peer has acknowledged or been revoked.
CREATE TRIGGER IF NOT EXISTS dk_payload_outbox_revoke
AFTER UPDATE OF trust_state,public_key_fingerprint ON dk_devices
WHEN NEW.trust_state<>1 OR NEW.public_key_fingerprint<>OLD.public_key_fingerprint
BEGIN
    DELETE FROM dk_payload_outbox WHERE peer_id=OLD.device_uuid;
    DELETE FROM dk_payload_blobs
      WHERE event_uuid NOT IN (SELECT event_uuid FROM dk_payload_outbox);
END;
INSERT OR IGNORE INTO dk_schema_version VALUES(5,CAST(strftime('%s','now') AS INTEGER));
COMMIT;
