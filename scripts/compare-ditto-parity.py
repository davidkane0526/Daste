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
    evidence["passed"] = all(row["equal"] for row in evidence["cases"])
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(evidence, indent=2), encoding="utf-8")
    print(json.dumps(evidence, indent=2))
    return 0 if evidence["passed"] else 1

if __name__ == "__main__":
    sys.exit(main())
