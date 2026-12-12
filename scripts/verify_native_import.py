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
    with closing(sqlite3.connect(old, uri=True)) as db:
        db.execute("PRAGMA trusted_schema=OFF")
        db.execute("PRAGMA temp_store=MEMORY")
        db.execute("ATTACH DATABASE ? AS dest", (new,))
        db.execute("PRAGMA query_only=ON")

        def count(sql):
            return db.execute(sql).fetchone()[0]

        if count("PRAGMA dest.application_id") != 0x44415354 or count("PRAGMA dest.user_version") != 2:
            raise ValueError("Expected a native v2 destination")
        for schema in ("main", "dest"):
            if count(f"PRAGMA {schema}.quick_check") != "ok":
                raise ValueError("Database integrity check failed")
        if count("SELECT count(*) FROM dest.clips WHERE legacy_id IS NULL"):
            raise ValueError("Use a fresh direct import before merging or capturing")
        columns = {row[1].lower() for row in db.execute("PRAGMA main.table_info(Main)")}
        pasted = "coalesce(m.lastPasteDate,0)*1000" if "lastpastedate" in columns else "0"
        alias = "coalesce(m.QuickPasteText,'')" if "quickpastetext" in columns else "''"
        records = count("SELECT count(*) FROM main.Main")
        formats = count("SELECT count(*) FROM main.Data")
        differences = {
            "record_count_delta": count("SELECT count(*) FROM dest.clips") - records,
            "format_count_delta": count("SELECT count(*) FROM dest.imported_formats") - formats,
            "foreign_key_errors": sum(1 for _ in db.execute("PRAGMA dest.foreign_key_check")),
            "missing_or_changed_records": count(f"""
                SELECT count(*) FROM main.Main m
                LEFT JOIN dest.clips c ON c.legacy_id=m.lID
                LEFT JOIN dest.clips p ON p.legacy_id=m.lParentID AND p.is_group=1
                LEFT JOIN dest.native_clip_usage u ON u.clip_id=c.id
                WHERE c.id IS NULL OR c.origin IS NOT 1
                   OR c.title COLLATE BINARY IS NOT coalesce(m.mText,'')
                   OR c.captured_ms IS NOT coalesce(m.lDate,0)*1000
                   OR c.is_group IS NOT coalesce(m.bIsGroup,0)
                   OR c.parent_legacy IS NOT coalesce(m.lParentID,0)
                   OR (m.lParentID>0 AND p.id IS NULL)
                   OR c.parent_id IS NOT coalesce(p.id,0)
                   OR c.favorite IS NOT coalesce(m.lDontAutoDelete,0)
                   OR c.rank IS NOT coalesce(m.clipOrder,0)
                   OR c.group_rank IS NOT coalesce(m.clipGroupOrder,0)
                   OR c.pin IS NOT coalesce(m.stickyClipOrder,-2147483647)
                   OR c.group_pin IS NOT coalesce(m.stickyClipGroupOrder,-2147483647)
                   OR c.legacy_crc IS NOT coalesce(m.CRC,0)
                   OR coalesce(u.last_paste_ms,0) IS NOT {pasted}
                   OR coalesce(u.quick_paste,'') COLLATE BINARY IS NOT {alias}
            """),
            "missing_or_changed_formats": count("""
                SELECT count(*) FROM main.Data d
                LEFT JOIN dest.clips c ON c.legacy_id=d.lParentID
                LEFT JOIN dest.imported_formats f ON f.clip_id=c.id AND f.ordinal=d.lID
                WHERE f.clip_id IS NULL OR f.format_name COLLATE BINARY IS NOT d.strClipBoardFormat
                   OR typeof(d.ooData)!='blob' OR f.bytes IS NOT d.ooData
            """),
        }
        expected = 0
        for action, key, scope in ((0, "lShortCut", "globalShortCut"),
                                   (1, "MoveToGroupShortCut", "GlobalMoveToGroupShortCut")):
            if key.lower() not in columns:
                continue
            expected += count(f"SELECT count(*) FROM main.Main WHERE {key}>0")
            globally = f"coalesce(m.{scope}=1,0)" if scope.lower() in columns else "0"
            differences["missing_or_changed_" + key] = count(f"""
                SELECT count(*) FROM main.Main m
                LEFT JOIN dest.clips c ON c.legacy_id=m.lID
                LEFT JOIN dest.native_history_shortcuts s ON s.clip_id=c.id AND s.action={action}
                WHERE m.{key}>0 AND (s.code IS NOT m.{key} OR s.global_scope IS NOT {globally})
            """)
        differences["shortcut_count_delta"] = count("SELECT count(*) FROM dest.native_history_shortcuts") - expected
        buffers = {}
        if count("SELECT count(*) FROM main.sqlite_master WHERE type='table' AND name='CopyBuffers'"):
            for slot, old_id in db.execute("""
                SELECT b.lCopyBuffer, b.lClipID FROM main.CopyBuffers b
                JOIN main.Main m ON m.lID=b.lClipID AND coalesce(m.bIsGroup,0)=0
                WHERE b.lCopyBuffer BETWEEN 0 AND 4 ORDER BY b.lID DESC
            """):
                buffers.setdefault(slot, old_id)
        stored = dict(db.execute("""
            SELECT b.slot,c.legacy_id FROM dest.native_copy_buffers b
            LEFT JOIN dest.clips c ON c.id=b.clip_id
        """))
        differences["changed_buffer_slots"] = sum(
            slot not in buffers or slot not in stored or buffers[slot] != stored[slot]
            for slot in buffers.keys() | stored.keys()
        )
        return {"records": records, "formats": formats, "shortcuts": expected,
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
