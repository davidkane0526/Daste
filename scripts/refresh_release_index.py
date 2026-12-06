"""Maintain Daste's numeric release index without modifying release assets/tags."""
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

def gh(*args):
    return subprocess.check_output(["gh", *args], encoding="utf-8").strip()

def api(path, *args):
    return gh("api", f"repos/{REPO}/{path}", *args)

def classify(releases):
    native, ui = [], []
    for item in releases:
        if item.get("draft") or not item.get("published_at"):
            continue
        tag = item.get("tag_name", "")
        a = NATIVE.fullmatch(tag)
        b = UI.fullmatch(tag)
        assets = {x["name"] for x in item.get("assets", [])
                  if x.get("size", 0) > 0 and x.get("state") == "uploaded"}
        if a and f"Daste-{tag}-win-x64.zip" in assets and "SHA256SUMS.txt" in assets:
            native.append(int(a[1]))
        elif b and int(b[2]) > 0 and {"Daste-UI-bundle.json", "SHA256SUMS.txt"} <= assets:
            ui.append((int(b[1]), int(b[2])))
    return sorted(set(native), reverse=True), sorted(set(ui), reverse=True)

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

def render(native, ui):
    root = f"https://github.com/{REPO}/releases"
    lines = ["# Daste 版本下载", "", "按数字版本降序排列。以下仅列已发布且具有对应资产与校验清单的版本。", "",
             "## 完整程序（Windows x64）", ""]
    if native:
        n = native[0]
        tag = PREFIX + str(n)
        lines += [f"**最新测试版：[Alpha {n}]({root}/tag/{tag})** · [直接下载]({root}/download/{tag}/Daste-{tag}-win-x64.zip)", ""]
    lines += ["| 版本 | 下载 | 校验 |", "|---|---|---|"]
    for n in native:
        tag = PREFIX + str(n)
        lines.append(f"| [Alpha {n}]({root}/tag/{tag}) | [Windows x64 ZIP]({root}/download/{tag}/Daste-{tag}-win-x64.zip) | [SHA256]({root}/download/{tag}/SHA256SUMS.txt) |")
    lines += ["", "## UI 热更新包（非完整安装包）", ""]
    for n, rev in ui:
        tag = f"{PREFIX}{n}-a{rev:04d}"
        lines.append(f"- [Alpha {n} / a{rev:04d}]({root}/tag/{tag})")
    if not ui:
        lines.append("暂无已发布的 UI-only 资产。")
    lines += ["", "旧版本保留原标签、源代码和下载资产。此索引不依赖 GitHub Releases 页面的显示排序。", ""]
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

def self_test():
    def item(n, *, draft=False, complete=True):
        tag = PREFIX + str(n)
        return {"tag_name": tag, "draft": draft, "published_at": "2026-12-01",
                "assets": [{"name": f"Daste-{tag}-win-x64.zip", "size": 123, "state": "uploaded"},
                           {"name": "SHA256SUMS.txt", "size": 5 if complete else 0, "state": "uploaded"}]}
    patch = {"tag_name": PREFIX+"17-a0010", "draft":False,"published_at":"2026-12-01",
             "assets":[{"name":name,"size":12,"state":"uploaded"} for name in ["Daste-UI-bundle.json","SHA256SUMS.txt"]]}
    n, u = classify([item(8), item(17), item(11), item(18,draft=True), item(19,complete=False), patch])
    assert n == [17,11,8] and u == [(17,10)]
    assert render(n,u).index("Alpha 17") < render(n,u).index("Alpha 11") < render(n,u).index("Alpha 8")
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
    native, ui = listing(args.published_tag)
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
    pointer = file_at("ui/native-release.txt")
    old = re.fullmatch(rb"DASTE-NATIVE 1 (0|[1-9][0-9]{0,3})\r?\n?", pointer[1])
    if not old or int(old[1]) > native[0]:
        raise RuntimeError("Refusing invalid or decreasing native pointer")
    index = file_at("docs/RELEASES.md")
    put("ui/native-release.txt", f"DASTE-NATIVE 1 {native[0]}\n".encode("ascii"), pointer)
    put("docs/RELEASES.md", render(native, ui).encode("utf-8"), index)
    print(f"Verified native Alpha {native[0]}; indexed {len(native)} native and {len(ui)} UI releases")

if __name__ == "__main__":
    main()
