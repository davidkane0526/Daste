"""Audit a fresh native import against an offline Ditto snapshot. Counts only."""
import argparse
from contextlib import closing
import json
from pathlib import Path
import sqlite3


def offline_uri(path):
    path = Path(path).resolve(strict=True)
    if not path.is_file() or any(Path(str(path) + suffix).exists()
                                 for suffix in ("-wal", "-journal", "-shm")):
        raise ValueError("Provide closed, standalone database snapshots")
    return path.as_uri() + "?mode=ro&immutable=1"


def verify(source, target):
    # A merge has no reliable old-to-new ID mapping. Never infer one from titles.
    old, new = offline_uri(source), offline_uri(target)
    if Path(source).samefile(target):
        raise ValueError("Source and destination are the same file")
    # ATTACH requires identical database encodings. Ditto commonly uses
    # UTF-16LE while the native store uses UTF-8. Compare decoded text and
    # original BLOBs across two independent read-only connections.
    with closing(sqlite3.connect(old, uri=True)) as db, closing(sqlite3.connect(new, uri=True)) as dest:
        for connection in (db, dest):
            connection.execute("PRAGMA trusted_schema=OFF")
            connection.execute("PRAGMA temp_store=MEMORY")
            connection.execute("PRAGMA query_only=ON")
            if connection.execute("PRAGMA quick_check").fetchone() != ("ok",):
                raise ValueError("Database integrity check failed")

        def count(sql, connection=db):
            return connection.execute(sql).fetchone()[0]

        if count("PRAGMA application_id", dest) != 0x44415354 or count("PRAGMA user_version", dest) != 2:
            raise ValueError("Expected a native v2 destination")
        if count("SELECT count(*) FROM clips WHERE legacy_id IS NULL", dest):
            raise ValueError("Use a fresh direct import before merging or capturing")
        columns = {row[1].lower() for row in db.execute("PRAGMA table_info(Main)")}
        pasted = "coalesce(lastPasteDate,0)*1000" if "lastpastedate" in columns else "0"
        alias = "coalesce(QuickPasteText,'')" if "quickpastetext" in columns else "''"
        records = count("SELECT count(*) FROM Main")
        pending = 0
        where = ""
        if count("SELECT count(*) FROM sqlite_master WHERE type='table' AND name='MainDeletes' COLLATE NOCASE"):
            queued = """coalesce(d.lParentID IN (SELECT clipID FROM MainDeletes),0)
                        AND NOT EXISTS(SELECT 1 FROM Main m WHERE m.lID=d.lParentID)"""
            pending = count(f"SELECT count(*) FROM Data d WHERE {queued}")
            where = f"WHERE NOT ({queued})"
        formats = count("SELECT count(*) FROM Data") - pending
        differences = {
            "record_count_delta": count("SELECT count(*) FROM clips", dest) - records,
            "format_count_delta": count("SELECT count(*) FROM imported_formats", dest) - formats,
            "foreign_key_errors": sum(1 for _ in dest.execute("PRAGMA foreign_key_check")),
        }

        def mismatches(source_sql, lookup):
            changed = 0
            for key, *values in db.execute(source_sql):
                if dest.execute(lookup, (key,)).fetchone() != tuple(values):
                    changed += 1
            return changed

        differences["missing_or_changed_records"] = mismatches(f"""
            SELECT lID,1,coalesce(mText,''),coalesce(lDate,0)*1000,coalesce(bIsGroup,0),
                   coalesce(lParentID,0),max(coalesce(lParentID,0),0),coalesce(lDontAutoDelete,0),
                   coalesce(clipOrder,0),coalesce(clipGroupOrder,0),coalesce(stickyClipOrder,-2147483647),
                   coalesce(stickyClipGroupOrder,-2147483647),coalesce(CRC,0),{pasted},{alias}
            FROM Main
        """, """
            SELECT c.origin,c.title,c.captured_ms,c.is_group,c.parent_legacy,
                   CASE WHEN c.parent_id=0 THEN 0 ELSE p.legacy_id END,
                   c.favorite,c.rank,c.group_rank,c.pin,c.group_pin,c.legacy_crc,
                   coalesce(u.last_paste_ms,0),coalesce(u.quick_paste,'')
            FROM clips c LEFT JOIN clips p ON p.id=c.parent_id AND p.is_group=1
            LEFT JOIN native_clip_usage u ON u.clip_id=c.id WHERE c.legacy_id=?
        """)
        changed = 0
        for parent, ordinal, name, data in db.execute(f"""
            SELECT lParentID,lID,strClipBoardFormat,ooData FROM Data d {where}
        """):
            row = dest.execute("""
                SELECT f.format_name,f.bytes FROM clips c JOIN imported_formats f ON f.clip_id=c.id
                WHERE c.legacy_id=? AND f.ordinal=?
            """, (parent, ordinal)).fetchone()
            if not isinstance(data, bytes) or row != (name, data):
                changed += 1
        differences["missing_or_changed_formats"] = changed
        expected = 0
        for action, key, scope in ((0, "lShortCut", "globalShortCut"),
                                   (1, "MoveToGroupShortCut", "GlobalMoveToGroupShortCut")):
            if key.lower() not in columns:
                continue
            expected += count(f"SELECT count(*) FROM Main WHERE {key}>0")
            globally = f"coalesce({scope}=1,0)" if scope.lower() in columns else "0"
            differences["missing_or_changed_" + key] = mismatches(
                f"SELECT lID,{key},{globally} FROM Main WHERE {key}>0",
                f"""SELECT s.code,s.global_scope FROM clips c JOIN native_history_shortcuts s
                    ON s.clip_id=c.id WHERE c.legacy_id=? AND s.action={action}""")
        differences["shortcut_count_delta"] = count("SELECT count(*) FROM native_history_shortcuts", dest) - expected
        buffers = {}
        if count("SELECT count(*) FROM main.sqlite_master WHERE type='table' AND name='CopyBuffers'"):
            for slot, old_id in db.execute("""
                SELECT b.lCopyBuffer, b.lClipID FROM main.CopyBuffers b
                JOIN main.Main m ON m.lID=b.lClipID AND coalesce(m.bIsGroup,0)=0
                WHERE b.lCopyBuffer BETWEEN 0 AND 4 ORDER BY b.lID DESC
            """):
                buffers.setdefault(slot, old_id)
        stored = dict(dest.execute("""
            SELECT b.slot,c.legacy_id FROM native_copy_buffers b
            LEFT JOIN clips c ON c.id=b.clip_id
        """))
        differences["changed_buffer_slots"] = sum(
            slot not in buffers or slot not in stored or buffers[slot] != stored[slot]
            for slot in buffers.keys() | stored.keys()
        )
        return {"records": records, "formats": formats, "shortcuts": expected, "pending_delete_formats": pending,
                "differences": differences, "matched": not any(differences.values())}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source")
    parser.add_argument("target")
    args = parser.parse_args()
    try:
        report = verify(args.source, args.target)
    except ValueError as exc:
        print(json.dumps({"error": str(exc)}))
        return 2
    except (OSError, sqlite3.Error):
        print(json.dumps({"error": "Cannot read snapshots or unsupported schema"}))
        return 2
    print(json.dumps(report, indent=2))
    return 0 if report["matched"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
