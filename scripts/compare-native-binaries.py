"""Read only the exclusive CI fixture and compare actual package capture."""
import hashlib
import json
import os
import sqlite3
import sys
from pathlib import Path

def snapshot(db, output):
    expected = Path(os.environ["LOCALAPPDATA"]) / ("DasteNative" if os.getenv("DASTE_CI_OLD_PROFILE")=="1" else "Daste") / "History.db"
    if db.resolve() != expected.resolve() or not db.is_file():
        raise RuntimeError("Unexpected fixture path")
    with sqlite3.connect(db.resolve().as_uri() + "?mode=ro", uri=True, timeout=5) as conn:
        conn.execute("BEGIN")
        assert conn.execute("PRAGMA application_id").fetchone()[0] == 1145131860
        assert conn.execute("PRAGMA quick_check").fetchone()[0] == "ok"
        rows = []
        for clip_id, title, source in conn.execute(
            "SELECT id,title,source FROM clips WHERE is_group=0 ORDER BY rank,id"
        ):
            formats = conn.execute(
                "SELECT format_name,bytes FROM imported_formats WHERE clip_id=? ORDER BY ordinal", (clip_id,)
            ).fetchall()
            if len({name for name, _ in formats}) != len(formats):
                raise ValueError("Duplicate format")
            rows.append({"title": title, "source": source,
                         "formats": {name: value.hex() for name, value in formats}})
        icons = {name: {"length": len(pixels), "sha256": hashlib.sha256(pixels).hexdigest()}
                 for name, pixels in conn.execute("SELECT source,pixels FROM native_source_icons")}
        conn.commit()
    output.write_text(json.dumps({"rows": rows, "icons": icons}, indent=2), encoding="utf-8")

def compare(directory):
    def read(kind, stage):
        return json.loads((directory / f"{kind}-{stage}.json").read_text(encoding="utf-8-sig"))
    stages = ["public", "alternate", "fallback"]
    titles = [r"C:\DasteParity\sample.txt", "Daste burst 01", "Daste burst 02", "Daste burst 03",
              "External clipboard fixture", "Alternate owner icon fixture", "Executable fallback icon fixture"]
    required = {"CF_UNICODETEXT", "CF_TEXT", "CF_OEMTEXT", "CF_LOCALE", "CF_HDROP",
                "CF_DIB", "PNG", "Rich Text Format", "HTML Format", "CF_SYLK", "Daste.CI.External"}
    evidence = {"source_sha": os.environ["GITHUB_SHA"], "stages": []}
    good = True
    for i, stage in enumerate(stages):
        old, new = read("old", stage), read("candidate", stage)
        expected = titles[:5+i]
        new_titles = [r["title"] for r in new["rows"]]
        old_titles = [r["title"] for r in old["rows"]]
        row_equal = old["rows"] == new["rows"]
        expected_text = ["Daste parity 180", *expected[1:]]
        def unicode_value(row):
            raw = row["formats"].get("CF_UNICODETEXT", "")
            return bytes.fromhex(raw).decode("utf-16-le").split("\0", 1)[0] if raw else None
        complete = (new_titles == expected and required.issubset(new["rows"][0]["formats"])
                    and [unicode_value(row) for row in new["rows"]] == expected_text
                    and all(r["source"] == "win32:windows_clipboard_data_object_test.exe" for r in new["rows"]))
        evidence["stages"].append({"stage": stage, "expected_titles": expected, "old_titles": old_titles,
                                   "candidate_titles": new_titles, "all_record_bytes_and_source_equal": row_equal,
                                   "candidate_complete": complete, "old_icons": old["icons"], "candidate_icons": new["icons"]})
        good = good and complete and row_equal
    def icon_hash(kind, stage):
        icons = read(kind, stage)["icons"]
        icon = icons.get("win32:windows_clipboard_data_object_test.exe", {})
        return icon.get("sha256") if icon.get("length") == 16384 else None
    old_hashes = [icon_hash("old", stage) for stage in stages]
    new_hashes = [icon_hash("candidate", stage) for stage in stages]
    icon_fixed = all(new_hashes) and len(set(new_hashes)) == 3
    evidence["icon"] = {"old_hashes": old_hashes, "candidate_hashes": new_hashes,
                         "old_reuses_icon": len(set(old_hashes)) < 3, "candidate_distinct": bool(icon_fixed)}
    evidence["passed"] = bool(good and icon_fixed)
    (directory / "comparison.json").write_text(json.dumps(evidence, indent=2), encoding="utf-8")
    print(json.dumps(evidence, indent=2))
    return 0 if evidence["passed"] else 1

if __name__ == "__main__":
    if os.environ.get("GITHUB_ACTIONS") != "true" or os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted":
        raise RuntimeError("Hosted disposable CI only")
    if sys.argv[1] == "snapshot":
        snapshot(Path(sys.argv[2]), Path(sys.argv[3]))
    elif sys.argv[1] == "compare":
        sys.exit(compare(Path(sys.argv[2])))
    else:
        raise ValueError("Unknown operation")
