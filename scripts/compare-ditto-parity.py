"""Compare real captured formats, not an imitation of Ditto's algorithms."""
import json
import os
import sqlite3
import sys
import time
from pathlib import Path

def main():
    if os.environ.get("GITHUB_ACTIONS") != "true":
        raise RuntimeError("Disposable CI only")
    database, reference, output = map(Path, sys.argv[1:])
    database = database.resolve()
    if database.parent.parent != Path(os.environ["RUNNER_TEMP"]).resolve() or not database.parent.name.startswith("ditto-parity-"):
        raise ValueError("Unexpected reference database")
    expected = dict((name, bytes.fromhex(value)) for name, value in (line.split("\t") for line in reference.read_text().splitlines()))
    required = {"CF_UNICODETEXT", "Rich Text Format", "HTML Format", "CF_HDROP", "CF_DIB", "Daste.CI.External", "CF_TEXT", "CF_OEMTEXT", "CF_LOCALE", "CF_SYLK", "PNG"}
    if set(expected) != required:
        raise ValueError("Incomplete native reference")
    actual = {}
    for _ in range(80):
        try:
            with sqlite3.connect(database.as_uri() + "?mode=ro", uri=True, timeout=1) as db:
                rows = db.execute("SELECT d.strClipBoardFormat,d.ooData FROM Data d JOIN Main m ON m.lID=d.lParentID WHERE m.lID=(SELECT lID FROM Main WHERE mText LIKE 'Daste parity 180%' ORDER BY lID DESC LIMIT 1) ORDER BY d.lID").fetchall()
                actual = {}
                for name, value in rows:
                    actual.setdefault(name, value)
            if required.issubset(actual):
                break
        except sqlite3.Error:
            pass
        time.sleep(.25)
    evidence = {"upstream": "a80fd3536bc407cac8cce43b5682022282ace983", "cases": []}
    for name in sorted(required):
        a, b = actual.get(name), expected[name]
        evidence["cases"].append({"format": name, "upstream_bytes": len(a) if a is not None else None, "native_bytes": len(b), "equal": a == b})
    burst_reference = reference.with_name("native-burst.tsv")
    native_burst = {}
    for line in burst_reference.read_text().splitlines():
        index, name, value = line.split("\t")
        formats = native_burst.setdefault(int(index), {})
        if name in formats:
            raise ValueError("Duplicate native burst format")
        formats[name] = bytes.fromhex(value)
    upstream_burst = []
    for _ in range(80):
        try:
            with sqlite3.connect(database.as_uri() + "?mode=ro", uri=True, timeout=1) as db:
                clips = db.execute("SELECT lID,mText FROM Main WHERE mText LIKE 'Daste burst %' ORDER BY clipOrder ASC,lID ASC").fetchall()
                upstream_burst = [
                    (title, dict(db.execute("SELECT strClipBoardFormat,ooData FROM Data WHERE lParentID=? ORDER BY lID", (clip_id,)).fetchall()))
                    for clip_id, title in clips
                ]
            if len(upstream_burst) >= 3:
                break
        except sqlite3.Error:
            pass
        time.sleep(.25)
    burst_cases = []
    for index in range(1, 4):
        native = native_burst.get(index, {})
        title, upstream = upstream_burst[index-1] if len(upstream_burst) >= index else (None, {})
        names = sorted(set(native) | set(upstream))
        burst_cases.append({
            "index": index, "upstream_title": title,
            "expected_title": f"Daste burst {index:02}",
            "formats": [{"format": name, "native_bytes": len(native[name]) if name in native else None,
                         "upstream_bytes": len(upstream[name]) if name in upstream else None,
                         "equal": name in native and name in upstream and native[name] == upstream[name]} for name in names],
        })
    burst_passed = (len(native_burst) == len(upstream_burst) == 3 and
                    all(case["upstream_title"] == case["expected_title"] and case["formats"] and
                        all(fmt["equal"] for fmt in case["formats"]) for case in burst_cases))
    evidence["burst"] = {"native_count": len(native_burst), "upstream_count": len(upstream_burst),
                         "cases": burst_cases, "passed": burst_passed}
    evidence["source_sha"] = os.environ.get("GITHUB_SHA")
    evidence["passed"] = all(row["equal"] for row in evidence["cases"]) and burst_passed
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(evidence, indent=2), encoding="utf-8")
    print(json.dumps(evidence, indent=2))
    return 0 if evidence["passed"] else 1

if __name__ == "__main__":
    sys.exit(main())
