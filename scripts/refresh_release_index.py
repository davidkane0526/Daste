"""Maintain Daste's numeric release index without modifying release assets/tags.

Beta releases carry " Beta" in their title. Once ui/daste-release.txt points at
one, a refresh removes the marker from the title and lists it as stable.
"""
import argparse
import base64
import json
import os
import re
import subprocess

REPO = "davidkane0526/Daste"
PREFIX = "v0.1.0-alpha."
NATIVE = re.compile(r"v0\.1\.0-alpha\.([1-9][0-9]{0,3})")
UI = re.compile(r"v0\.1\.0-alpha\.([1-9][0-9]{0,3})-a([0-9]{4})")

STABLE_POINTER = re.compile(r"DASTE-STANDALONE 1 ([1-9][0-9]{0,3})")
BETA_TITLE = re.compile(r"Daste Alpha ([1-9][0-9]{0,3}) Beta\b")

def gh(*args):
    return subprocess.check_output(["gh", *args], encoding="utf-8").strip()

def api(path, *args):
    return gh("api", f"repos/{REPO}/{path}", *args)

def classify(releases):
    native, ui, betas = [], [], set()
    for item in releases:
        if item.get("draft") or not item.get("published_at"):
            continue
        tag = item.get("tag_name", "")
        a = NATIVE.fullmatch(tag)
        b = UI.fullmatch(tag)
        assets = {x["name"] for x in item.get("assets", [])
                  if x.get("size", 0) > 0 and x.get("state") == "uploaded"}
        if a and int(a[1]) >= 186 and {
                f"Daste-alpha{a[1]}-{suffix}{checksum}"
                for suffix in ("win-x64.zip", "setup-x64.exe")
                for checksum in ("", ".sha256")} <= assets:
            native.append(int(a[1]))
            title = BETA_TITLE.match(item.get("name") or "")
            if title and title[1] == a[1]:
                betas.add(int(a[1]))
        elif b and int(b[2]) > 0 and {"Daste-UI-bundle.json", "SHA256SUMS.txt"} <= assets:
            ui.append((int(b[1]), int(b[2])))
    return sorted(set(native), reverse=True), sorted(set(ui), reverse=True), betas

def listing(published_tag=None):
    pages = json.loads(gh("api", "--paginate", "--slurp", f"repos/{REPO}/releases?per_page=100"))
    releases = [item for page in pages for item in page]
    if published_tag:
        if not NATIVE.fullmatch(published_tag):
            raise ValueError("Expected a native release tag")
        # The paginated list can lag behind a newly published release. Verify
        # that exact tag and its uploaded assets before advancing either file.
        releases.append(json.loads(api(f"releases/tags/{published_tag}")))
    return classify(releases)

def render(native, ui, betas=frozenset()):
    root = f"https://github.com/{REPO}/releases"
    lines = ["# Daste 下载", "", "Windows x64 · [首次升级说明](RELEASE_ALPHA186.md)", ""]
    if betas:
        lines += ["标注“测试版”的版本只推送给选择了测试版通道的用户，可能不稳定。", ""]
    if not native:
        lines += [f"新通道尚未发布安装包。[查看已发布版本]({root})", ""]
    for n in native:
        tag = PREFIX + str(n)
        lines += [f"## [Alpha {n}{' 测试版' if n in betas else ''}]({root}/tag/{tag})", ""]
        for title, suffix in (("安装版", "setup-x64.exe"), ("便携版", "win-x64.zip")):
            url = f"{root}/download/{tag}/Daste-alpha{n}-{suffix}"
            lines.append(f"- [{title}]({url}) · [SHA256]({url}.sha256)")
        lines.append("")
    lines += ["[早期版本索引（冻结）](archive/RELEASES-before-186.md)", ""]
    return "\n".join(lines)

def file_at(path):
    obj = json.loads(api(f"contents/{path}?ref=main"))
    return obj["sha"], base64.b64decode(obj["content"])

def put(path, data, old):
    sha, prior = old
    if data == prior:
        return
    # Pass JSON via stdin, never a growing base64 command-line argument.
    # Windows CreateProcess rejects command lines longer than 32767 chars.
    payload = json.dumps({
        "message": f"Refresh verified release metadata: {path}",
        "branch": "main",
        "sha": sha,
        "content": base64.b64encode(data).decode("ascii"),
    })
    subprocess.check_output(
        ["gh", "api", f"repos/{REPO}/contents/{path}", "--method", "PUT", "--input", "-"],
        input=payload, encoding="utf-8")

def promote_title(betas, pointer):
    """Drop the Beta marker from the release the stable channel now points at."""
    match = STABLE_POINTER.fullmatch(pointer.decode("ascii").strip())
    if not match:
        raise RuntimeError("Malformed stable update channel")
    stable = int(match[1])
    if stable not in betas:
        return betas
    gh("release", "edit", PREFIX + str(stable), "--repo", REPO,
       "--title", f"Daste Alpha {stable} (Windows x64)")
    return betas - {stable}

def self_test():
    def item(n, *, draft=False, complete=True):
        tag = PREFIX + str(n)
        return {"tag_name": tag, "draft": draft, "published_at": "2026-12-01",
                "assets": [{"name": f"Daste-alpha{n}-{suffix}{ext}", "size": 5 if complete or not ext else 0, "state": "uploaded"} for suffix in ("win-x64.zip","setup-x64.exe") for ext in ("",".sha256")]}
    patch = {"tag_name": PREFIX+"17-a0010", "draft":False,"published_at":"2026-12-01",
             "assets":[{"name":name,"size":12,"state":"uploaded"} for name in ["Daste-UI-bundle.json","SHA256SUMS.txt"]]}
    n, u, b = classify([item(186), item(197), item(191), item(198,draft=True), item(199,complete=False), item(158), patch])
    assert n == [197,191,186] and u == [(17,10)] and not b
    betas = classify([dict(item(231), name="Daste Alpha 231 Beta (Windows x64)"),
                      dict(item(230), name="Daste Alpha 230 (Windows x64)"),
                      dict(item(229), name="Daste Alpha 231 Beta (Windows x64)")])
    assert betas == ([231,230,229], [], {231})
    page = render(*betas)
    assert "[Alpha 231 测试版]" in page and "[Alpha 230]" in page and "测试版" not in render(n, u)
    from unittest.mock import patch as mock
    with mock("subprocess.check_output", return_value="") as call:
        assert promote_title({231}, b"DASTE-STANDALONE 1 230\n") == {231}
        call.assert_not_called()
        assert promote_title({231}, b"DASTE-STANDALONE 1 231\n") == set()
        assert call.call_args[0][0][-1] == "Daste Alpha 231 (Windows x64)"
        for bad in (b"DASTE-BETA 1 231", b"DASTE-STANDALONE 1 0"):
            try:
                promote_title({231}, bad)
            except RuntimeError:
                continue
            raise AssertionError("Malformed stable pointer accepted")
    assert render(n,u).index("Alpha 197") < render(n,u).index("Alpha 191") < render(n,u).index("Alpha 186")
    # Regression: a realistic growing index must stay below the Windows
    # command-line limit regardless of the serialized request-body size.
    from unittest.mock import patch
    large = render(list(range(1, 301))[::-1], u).encode("utf-8")
    with patch("subprocess.check_output", return_value="{}") as call:
        put("docs/RELEASES.md", large, ("expected-blob-sha", b"old"))
        call.assert_called_once()
        args, kwargs = call.call_args
        assert args[0][-2:] == ["--input", "-"]
        assert len(subprocess.list2cmdline(args[0])) < 1024
        assert len(kwargs["input"]) > 32767
        payload = json.loads(kwargs["input"])
        assert payload["branch"] == "main" and payload["sha"] == "expected-blob-sha"
        assert base64.b64decode(payload["content"]) == large
        call.reset_mock()
        put("docs/RELEASES.md", large, ("expected-blob-sha", large))
        call.assert_not_called()
    print("Release numeric ordering, asset filtering and large stdin payload PASS")

def main():
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--self-test", action="store_true")
    mode.add_argument("--check-new")
    mode.add_argument("--published-tag")
    mode.add_argument("--refresh", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if os.environ.get("GITHUB_ACTIONS") != "true" or os.environ.get("GITHUB_REPOSITORY") != REPO or os.environ.get("GITHUB_REF") != "refs/heads/main":
        raise RuntimeError("Only the fixed main-branch workflow may write release metadata")
    native, ui, betas = listing(args.published_tag)
    if args.check_new:
        match = NATIVE.fullmatch(args.check_new)
        if not match or (native and int(match[1]) <= native[0]):
            raise RuntimeError("Native version must be strictly greater than published versions")
        return
    if args.published_tag:
        match = NATIVE.fullmatch(args.published_tag)
        if not match or int(match[1]) not in native:
            raise RuntimeError("Published binary asset or checksum missing")
    if not native:
        raise RuntimeError("No eligible published native releases")
    # Only the gated publication workflow writes the program channel.
    betas = promote_title(betas, file_at("ui/daste-release.txt")[1])
    index = file_at("docs/RELEASES.md")
    put("docs/RELEASES.md", render(native, ui, betas).encode("utf-8"), index)
    print(f"Indexed {len(native)} Daste releases")

if __name__ == "__main__":
    main()
