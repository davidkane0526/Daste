"""Offline file-level replay, not a Windows installer or live-upgrade result.

Supply a directory containing the exact four GitHub release ZIPs. Nothing is
downloaded, executed from a release or read from an installed profile.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import uuid
import zipfile

DIGESTS = {
    "Daste-v0.1.0-alpha.157-win-x64.zip": "bd99a525c261c85d899a071596e7fad4943e0fe127768ecb4baacd9844b940ba",
    "Daste-v0.1.0-alpha.158-win-x64.zip": "8338a5219510efb739cf8a1b3f064d0e2498faa0b5c74fc71a6655332bebe5d5",
    "Daste-alpha189-win-x64.zip": "531925cf0c4e45363978aedba2588cd5583ff8137b6405fa3e45079fbc197b72",
    "Daste-alpha190-win-x64.zip": "745d2b5dcb9b8757705fa6a704d5890a88dec9e9ad957b2b2106faa2b7e3d802",
}
CANDIDATE = Path(__file__).with_name("DasteUpdate.ps1")


def require(condition, reason):
    if not condition:
        raise RuntimeError(reason)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(value)


def save_json(path, data):
    write(path, json.dumps(data, separators=(",", ":")).encode())


def call(shell, root, *args, expected=0):
    # Never run DasteUpdate.ps1 from any release; the runner lives in a sibling
    # test-only file, outside the exact byte set under examination.
    runner = root / "Candidate-Test.ps1"
    shutil.copyfile(CANDIDATE, runner)
    result = subprocess.run(
        [shell, "-NoLogo", "-NoProfile", "-NonInteractive", "-File", str(runner), *args],
        check=False, capture_output=True, text=True, timeout=180,
    )
    require(result.returncode == expected, f"{args}: {result.stderr} {result.stdout[:300]}")
    return result.stdout


def legacy(shell, root, previous, update):
    root.mkdir()
    work = root / (".daste-update-" + uuid.uuid4().hex)
    (work / "stage").mkdir(parents=True)
    plan = []
    for name in update.namelist():
        if name.endswith("/") or name in ("portable", "ui/Daste.ui.json"):
            continue  # Alpha 157/158 skipped the portable flag and existing UI.
        old = previous.read(name) if name in previous.namelist() else None
        plan.append({"name": name, "old": digest(old) if old is not None else "", "new": digest(update.read(name))})
        if old is not None:
            write(work / "backup" / (name + (".rollback" if name.lower().endswith(".exe") else "")), old)
    save_json(work / "intent.json", plan)
    write(work / "Recover-DasteUpdate.ps1", previous.read("DasteUpdate.ps1"))
    write(work / "committed", b"DASTE-NATIVE 158")
    total = sum(p.stat().st_size for p in work.rglob("*") if p.is_file())
    # An installed standalone host is required for the startup cleanup entrypoint.
    write(root / "Daste.exe", b"offline fixture")
    write(root / "Daste-version.txt", b"DASTE-STANDALONE 190")
    manual = root / "manual-backup" / "Daste.exe"
    write(manual, previous.read("Daste.exe"))
    # An unexpected link inside a genuine old workspace must keep the whole tree.
    if os.name == "posix":
        extra = work / "backup" / "unexpected-link"
        extra.symlink_to(manual)
        call(shell, root, "-CleanupResolved")
        first = json.loads((root / "DasteUpdate.last-cleanup.json").read_bytes())
        require(first["reasons"].get("reparse-point") == 1 and (work / "backup/Daste.exe.rollback").exists(), first)
        extra.unlink()
    call(shell, root, "-CleanupResolved")
    result = json.loads((root / "DasteUpdate.last-cleanup.json").read_bytes())
    require(not work.exists() and result["removed"] == 1 and result["bytes"] == total, result)
    require(manual.read_bytes() == previous.read("Daste.exe"), "Manual copy changed")
    print(f"PASS 157->158: {len(plan)} records in reconstructed legacy journal, {total} verified file bytes removed")


def standalone(shell, root, previous, update):
    def stage(directory, archive, version):
        for filename in archive.namelist():
            if not filename.endswith("/"):
                write(directory / filename, archive.read(filename))
        # The installer, unlike the portable archive, adds this one marker.
        write(directory / "Daste-installed.txt", b"DASTE-STANDALONE-INSTALLED 1\r\n")
        manifest = json.loads(call(shell, directory, "-PackageManifest", "-Target", str(version)))
        require(manifest["version"] == version and manifest["schema"] == "daste-payload/1", manifest["version"])
        packaged = {p for p in archive.namelist() if not p.endswith("/") and p != "ui/Daste.ui.json"}
        require({f["name"] for f in manifest["files"]} == packaged | {"Daste-installed.txt"}, "Inventory mismatch")
        return manifest

    payload = root.parent / "payload"
    old = stage(root, previous, 189)
    new = stage(payload, update, 190)
    protected = ["History.db", "ui/Daste.ui.json", "manual/Daste.exe", "identity.pem", "Favorites.json"]
    for name in protected:
        write(root / name, b"do not replace")
    work = root / (".daste-update-" + uuid.uuid4().hex)
    save_json(work / "transaction.json", {
        "schema": "daste-transaction/1", "current": 189, "target": 190, "id": work.name,
        "root": digest(str(root).upper().encode()), "files": old["files"],
    })
    write(work / "installing", digest((work / "transaction.json").read_bytes()).encode())
    write(work / "Recover-DasteUpdate.ps1", previous.read("DasteUpdate.ps1"))
    for item in old["files"]:
        name = item["name"]
        write(work / "backup" / (name + (".rollback" if name.lower().endswith(".exe") else "")), (root / name).read_bytes())
    save_json(work / "payload.json", new)
    for item in new["files"]:
        name = item["name"]
        write(root / name, (payload / name).read_bytes())
    # Fail closed for simultaneous unresolved journals and modified live files.
    second = root / (".daste-update-" + uuid.uuid4().hex)
    save_json(second / "transaction.json", {"schema": "invalid"})
    call(shell, root, "-RecoverPending", expected=1)
    (second / "transaction.json").unlink()
    second.rmdir()
    write(root / "Daste-version.txt", b"unexpected")
    call(shell, root, "-RecoverPending", expected=1)
    require((root / "Daste.exe").read_bytes() == update.read("Daste.exe"), "Partial recovery despite a conflict")
    write(root / "Daste-version.txt", update.read("Daste-version.txt"))
    # Simulate a stop after moving the target but before restoring the previous EXE.
    (work / "replaced").mkdir()
    os.replace(root / "Daste.exe", work / "replaced/Daste.exe.rollback")
    if os.name == "posix" and os.geteuid() != 0:
        (work / "backup").chmod(0o555)
        try:
            call(shell, root, "-RecoverPending", expected=1)
            require((work / "backup/Daste.exe.rollback").exists(), "Read-only backup lost")
        finally:
            (work / "backup").chmod(0o755)
    call(shell, root, "-RecoverPending")
    result = json.loads((root / "DasteUpdate.last-cleanup.json").read_bytes())
    require(result["retained"] == 0 and result["removed"] == 1, result)
    require(not work.exists(), "Resolved transaction remained")
    call(shell, root, "-RecoverPending")
    for item in old["files"]:
        require(digest((root / item["name"]).read_bytes()) == item["hash"], "Original bytes not recovered")
    for name in protected:
        require((root / name).read_bytes() == b"do not replace", "Protected data changed")
    print(f"PASS 189->190 file replay: restored {len(old['files'])} hashes, verified {len(protected)} protected files")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archives", type=Path)
    parser.add_argument("--shell", default="powershell.exe" if os.name == "nt" else "pwsh")
    args = parser.parse_args()
    archives = [args.archives / name for name in DIGESTS]
    for path in archives:
        require(digest(path.read_bytes()) == DIGESTS[path.name], "Wrong package bytes: " + path.name)
    with tempfile.TemporaryDirectory(prefix="daste-offline-") as temp:
        with zipfile.ZipFile(archives[0]) as old, zipfile.ZipFile(archives[1]) as new:
            legacy(args.shell, Path(temp) / "legacy", old, new)
        with zipfile.ZipFile(archives[2]) as old, zipfile.ZipFile(archives[3]) as new:
            standalone(args.shell, Path(temp) / "standalone", old, new)


if __name__ == "__main__":
    main()
