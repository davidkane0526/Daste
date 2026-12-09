# Alpha 150–153 incremental implementation and remaining gates

Baseline Alpha 149 all six jobs passed (48351009701). No new executable or workflow; main only.

## Production pinned order
Right-click pinned card: earlier/later, pick up and insert relative, or explicit reorder menu. The pinned overflow menu also exposes all loaded pins for selection and placement. Flat pinned cards can drag relative to another pinned card; stack mode uses explicit menu to avoid ambiguous hit geometry. Search/type/favorites filters must be cleared, so the order is the actual scope. Up to 200 loaded pinned cards in the existing panel; storage handles up to 10,000 pins in one scope. Reorder uses a transaction with observed rank validation, deterministic tie handling and normalized ranks. Ordinary order, other board scope, content and favorites untouched. Both native and legacy repository adapters implement the same mutation. The reorder menu is not an OS clipboard paste action.

## 150 / 152 actual host migration entry
Existing System > Database settings menu can prepare an explicitly approved native archive (separate sibling .native-trial.db, CREATE_NEW, never overwrite, read-only source snapshot) or roll back the journal while retaining files. Background task and shutdown drain use the existing UI worker gate. Native archive is NOT the active profile; no automatic device trust migration. Interrupted/failed archive can be retained for inspection; remove manually only if sure. Source identity and archive report recorded via existing journal. Does not assert parity or arm a full trial. Production host still uses Ditto provider and capture.

## 151 format compatibility subset
Native local Unicode CF_HDROP references, original OLE write and path-only preview (no filesystem traversal, no file content copy), safe local-only envelope with unchanged existing format IDs. File references explicitly denied by network wire validation and existing automatic policy. Strict capture can reject shell companion formats; arbitrary custom formats and ANSI locale reconstruction remain unsupported. Native DIB/DIBV5 and Windows PNG thumbnail/preview, bounded thumbnail budget. Safe RTF/Unicode native edit with backup, rejects other formats and stale revision. No claims of complete format/shortcut parity.

## 152 / 153 verification
New real production Windows peer-connection fixture selects native history on both ends, fresh identities and sidecars, verifies pin/trust and exact inserted payload, forwarding denial, binding rejection. This is automated loopback, not two physical PCs; test pending CI. Native archive preparation and rollback are reachable in existing UI. Full runtime switch, full shell and capture parity, native persistent auto-sync real-device test, trusted sidecar migration, and removal of vendor build dependency still outstanding. Do not delete Ditto or replace user's live DB. Release 153 is an incremental preview, not standalone completion.

## Alpha 153 CI correction
Run 48356806887 passed all builds, macOS/Linux core and 74/75 Windows tests (including native history TLS fixture). Legacy loaded CClip reader unintentionally included the new CF_HDROP mapping. Explicitly retain its original seven-format projection; file references remain available in native local storage and ordinary legacy history, not this sync snapshot. Add mixed-format and file-only regression assertions. No test disabled or publication gate bypassed.
