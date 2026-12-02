"""Publish an explicitly authorized Alpha 19 UI-only revision.
No native executable changes, no rewrite of issued release assets.
"""
import base64
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

REPO = "davidkane0526/Daste"
BASE = "v0.1.0-alpha.19"
CHANNEL = "ui/channel-alpha19.json"
UI = "ui/Daste.ui.json"

def run(*args):
    return subprocess.check_output(args, text=True).strip()

def gh(*args):
    return run("gh", *args)

def api(path, *args):
    return gh("api", f"repos/{REPO}/{path}", *args)

def head():
    return json.loads(api("git/ref/heads/main"))["object"]["sha"]

def main():
    if os.environ.get("GITHUB_ACTIONS") != "true" or os.environ.get("GITHUB_REPOSITORY") != REPO or os.environ.get("GITHUB_REF") != "refs/heads/main":
        raise RuntimeError("Only the fixed main-branch GitHub Actions release job may publish")
    sha = os.environ["GITHUB_SHA"]
    if run("git", "rev-parse", "HEAD") != sha or head() != sha:
        raise RuntimeError("Source no longer matches main; dispatch again")
    revision = int(os.environ["GITHUB_RUN_NUMBER"])
    if not 1 <= revision <= 9999:
        raise RuntimeError("Revision out of supported range")
    gh("release", "view", BASE, "--repo", REPO, "--json", "tagName")
    run("git", "merge-base", "--is-ancestor", BASE, sha)
    changed = run("git", "diff", "--name-only", BASE, sha).splitlines()
    for name in changed:
        if name not in {UI, CHANNEL, "ui/native-release.txt", "README.md", "CHANGELOG.md"} and not name.startswith("docs/"):
            raise RuntimeError(f"Native/full-package change requires a new native version: {name}")
    current = json.loads(api("contents/" + CHANNEL + "?ref=main"))
    pointer = json.loads(base64.b64decode(current["content"]))
    if pointer["native"] != 19 or pointer["version"] != 1 or not isinstance(pointer["revision"], int) or revision <= pointer["revision"]:
        raise RuntimeError("Channel revision must increase")
    data = Path(UI).read_bytes()
    if not 2 <= len(data) <= 8192:
        raise RuntimeError("UI asset outside size bound")
    digest = hashlib.sha256(data).hexdigest()
    tag = f"{BASE}-a{revision:04d}"
    with tempfile.TemporaryDirectory() as temp:
        asset = Path(temp) / "Daste-UI-bundle.json"
        asset.write_bytes(data)
        checksum = Path(temp) / "SHA256SUMS.txt"
        checksum.write_text(f"{digest}  {asset.name}\n", encoding="ascii")
        gh("release", "create", tag, str(asset), str(checksum), "--repo", REPO, "--target", sha,
           "--prerelease", "--latest=false", "--title", f"Daste Alpha 19 UI a{revision:04d}",
           "--notes", f"UI-only visual tokens; native Alpha 19 required.\nUI revision: a{revision:04d}\nSource: {sha}\nSHA256: {digest}\nNo executable package.")
        # Verify the real published asset digest, not only our local copy.
        verify = Path(temp) / "verify"
        verify.mkdir()
        gh("release", "download", tag, "--repo", REPO, "--pattern", asset.name, "--dir", str(verify))
        if (verify / asset.name).read_bytes() != data:
            raise RuntimeError("Published asset bytes do not match validated input")
    if head() != sha:
        raise RuntimeError("Main moved; release remains unadvertised; dispatch again")
    manifest = json.dumps({"version":1,"native":19,"revision":revision,"size":len(data),"sha256":digest}, indent=2) + "\n"
    # Contents API CAS on the existing pointer blob, never overwrite unrelated files.
    api("contents/" + CHANNEL, "--method", "PUT",
        "-f", f"message=Publish UI channel a{revision:04d}",
        "-f", "branch=main", "-f", "sha=" + current["sha"],
        "-f", "content=" + base64.b64encode(manifest.encode("ascii")).decode("ascii"))
    print(f"Published {tag}; verified SHA256 {digest}; advanced fixed channel pointer")
    run("python3", "scripts/refresh_release_index.py", "--refresh")

if __name__ == "__main__":
    main()
