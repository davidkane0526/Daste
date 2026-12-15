"""Hosted Windows application round trip; no synthetic Office success claims."""
import argparse
from contextlib import closing
import ctypes as C
from ctypes import wintypes as W
import hashlib
import http.server
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import threading
import time
import uuid
import winreg
import zipfile

u = C.WinDLL("user32", use_last_error=True)
k = C.WinDLL("kernel32", use_last_error=True)

def api(dll, name, restype, *argtypes):
    fn = getattr(dll, name)
    fn.restype, fn.argtypes = restype, argtypes
    return fn

foreground = api(u, "GetForegroundWindow", W.HWND)
set_foreground = api(u, "SetForegroundWindow", W.BOOL, W.HWND)
visible = api(u, "IsWindowVisible", W.BOOL, W.HWND)
pid_of = api(u, "GetWindowThreadProcessId", W.DWORD, W.HWND, C.POINTER(W.DWORD))
title_of = api(u, "GetWindowTextW", C.c_int, W.HWND, W.LPWSTR, C.c_int)
show = api(u, "ShowWindow", W.BOOL, W.HWND, C.c_int)
class_of = api(u, "GetClassNameW", C.c_int, W.HWND, W.LPWSTR, C.c_int)
seq = api(u, "GetClipboardSequenceNumber", W.DWORD)
open_cb = api(u, "OpenClipboard", W.BOOL, W.HWND)
close_cb = api(u, "CloseClipboard", W.BOOL)
empty_cb = api(u, "EmptyClipboard", W.BOOL)
get_cb = api(u, "GetClipboardData", W.HANDLE, W.UINT)
set_cb = api(u, "SetClipboardData", W.HANDLE, W.UINT, W.HANDLE)
enum_cb = api(u, "EnumClipboardFormats", W.UINT, W.UINT)
format_name = api(u, "GetClipboardFormatNameW", C.c_int, W.UINT, W.LPWSTR, C.c_int)
reg_format = api(u, "RegisterClipboardFormatW", W.UINT, W.LPCWSTR)
global_alloc = api(k, "GlobalAlloc", W.HANDLE, W.UINT, C.c_size_t)
global_lock = api(k, "GlobalLock", C.c_void_p, W.HANDLE)
global_unlock = api(k, "GlobalUnlock", W.BOOL, W.HANDLE)
global_free = api(k, "GlobalFree", W.HANDLE, W.HANDLE)
global_size = api(k, "GlobalSize", C.c_size_t, W.HANDLE)
create_window = api(u, "CreateWindowExW", W.HWND, W.DWORD, W.LPCWSTR, W.LPCWSTR,
                    W.DWORD, C.c_int, C.c_int, C.c_int, C.c_int, W.HWND, W.HMENU,
                    W.HINSTANCE, C.c_void_p)
destroy_window = api(u, "DestroyWindow", W.BOOL, W.HWND)
key_event = api(u, "keybd_event", None, W.BYTE, W.BYTE, W.DWORD, C.c_size_t)
open_process = api(k, "OpenProcess", W.HANDLE, W.DWORD, W.BOOL, W.DWORD)
query_image = api(k, "QueryFullProcessImageNameW", W.BOOL, W.HANDLE, W.DWORD,
                  W.LPWSTR, C.POINTER(W.DWORD))
close_handle = api(k, "CloseHandle", W.BOOL, W.HANDLE)
CALLBACK = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
enum_windows = api(u, "EnumWindows", W.BOOL, CALLBACK, W.LPARAM)
HTML = reg_format("HTML Format")
IGNORE = reg_format("Clipboard Viewer Ignore")
SENTINEL = "Daste application replay sentinel - not history content"
PROFILE = Path(os.environ["LOCALAPPDATA"]) / "Daste"
DB = PROFILE / "History.db"

def wait(fn, desc, timeout=20):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        value = fn()
        if value:
            return value
        time.sleep(.1)
    raise RuntimeError("Timeout: " + desc)

def pid(hwnd):
    value = W.DWORD()
    pid_of(hwnd, C.byref(value))
    return value.value

def image(hwnd):
    handle = open_process(0x1000, False, pid(hwnd))
    if not handle:
        return ""
    try:
        name = C.create_unicode_buffer(32768)
        n = W.DWORD(len(name))
        return Path(name.value).name.lower() if query_image(handle, 0, name, C.byref(n)) else ""
    finally:
        close_handle(handle)

def window(predicate):
    found = []
    @CALLBACK
    def cb(hwnd, _):
        if visible(hwnd):
            title = C.create_unicode_buffer(512)
            cls = C.create_unicode_buffer(256)
            title_of(hwnd, title, len(title))
            class_of(hwnd, cls, len(cls))
            if predicate(hwnd, title.value, cls.value):
                found.append(hwnd)
                return False
        return True
    enum_windows(cb, 0)
    return found[0] if found else None

def focus(hwnd, allowed):
    if image(hwnd) not in allowed:
        raise RuntimeError("Refusing input to non-fixture application")
    show(hwnd, 9)
    def stable():
        if foreground() != hwnd:
            set_foreground(hwnd)
            return False
        time.sleep(.25)
        return foreground() == hwnd
    wait(stable, "stable foreground of fixture application")

def chord(hwnd, *keys):
    if foreground() != hwnd:
        raise RuntimeError("Foreground changed before keyboard input")
    for vk in keys:
        key_event(vk, 0, 0, 0)
    for vk in reversed(keys):
        key_event(vk, 0, 2, 0)

def read_clip():
    wait(lambda: open_cb(None), "open clipboard", 5)
    try:
        inventory, fmt = [], 0
        while True:
            fmt = enum_cb(fmt)
            if not fmt:
                break
            name = C.create_unicode_buffer(256)
            format_name(fmt, name, len(name))
            inventory.append({"id": fmt, "name": name.value or {1:"CF_TEXT", 13:"CF_UNICODETEXT", 8:"CF_DIB", 14:"CF_ENHMETAFILE", 15:"CF_HDROP"}.get(fmt, str(fmt))})
        result = {}
        # Only dereference formats documented as HGLOBAL. Do not mistake GDI,
        # IStorage or opaque Office handles for memory.
        for fmt, name in ((13, "CF_UNICODETEXT"), (HTML, "HTML Format")):
            h = get_cb(fmt)
            if not h:
                continue
            n = global_size(h)
            if not 0 < n <= 16 * 1024 * 1024:
                raise RuntimeError("Unexpected clipboard byte length: " + name)
            ptr = global_lock(h)
            if not ptr:
                raise RuntimeError("Could not lock " + name)
            try:
                result[name] = C.string_at(ptr, n)
            finally:
                global_unlock(h)
        return result, inventory
    finally:
        close_cb()

def semantic(name, data):
    if name == "CF_UNICODETEXT":
        end = next((i for i in range(0, len(data)-1, 2) if data[i:i+2]==b"\0\0"), len(data)//2*2)
        return data[:end].decode("utf-16-le")
    return data.rstrip(b"\0")

def digest(data):
    return {"length": len(data), "sha256": hashlib.sha256(data).hexdigest()}

def set_sentinel():
    owner = create_window(0, "STATIC", "Daste hosted sentinel", 0, 0, 0, 1, 1, None, None, None, None)
    if not owner:
        raise RuntimeError("No sentinel owner")
    try:
        wait(lambda: open_cb(owner), "sentinel clipboard", 5)
        try:
            if not empty_cb():
                raise RuntimeError("EmptyClipboard failed")
            for fmt, data in ((13, (SENTINEL + "\0").encode("utf-16-le")), (IGNORE, b"Ignore\0")):
                h = global_alloc(2, len(data))
                if not h:
                    raise RuntimeError("GlobalAlloc failed")
                p = global_lock(h)
                if not p:
                    global_free(h)
                    raise RuntimeError("GlobalLock failed")
                C.memmove(p, data, len(data))
                global_unlock(h)
                if not set_cb(fmt, h):
                    global_free(h)
                    raise RuntimeError("SetClipboardData failed")
        finally:
            close_cb()
    finally:
        destroy_window(owner)

def stored_clip(marker, source):
    with closing(sqlite3.connect(DB.resolve().as_uri() + "?mode=ro", uri=True, timeout=3)) as db:
        rows = db.execute("SELECT id,source FROM clips WHERE is_group=0 ORDER BY id").fetchall()
        for clip_id, actual_source in reversed(rows):
            if actual_source != "win32:" + source:
                continue
            formats = dict(db.execute("SELECT format_name,bytes FROM imported_formats WHERE clip_id=?", (clip_id,)))
            text = formats.get("CF_UNICODETEXT")
            if text and marker in semantic("CF_UNICODETEXT", text):
                return clip_id, formats
    return None

def capture_and_reload(hwnd, source, marker, before, evidence, prepare_target=None, await_paste=None):
    wait(lambda: seq() != before, "application clipboard generation")
    def expected_clip():
        formats, inventory = read_clip()
        if marker in semantic("CF_UNICODETEXT", formats.get("CF_UNICODETEXT", b"")) and "HTML Format" in formats:
            return formats, inventory
        return None
    original, inventory = wait(expected_clip, "application text and HTML clipboard data")
    evidence["application_formats"] = inventory
    evidence["original"] = {n: digest(b) for n, b in original.items()}
    clip_id, stored = wait(lambda: stored_clip(marker, source), "actual persisted source record")
    evidence["clip_id"] = clip_id
    evidence["stored"] = {n: digest(b) for n, b in stored.items()}
    # Compare source bytes with stored bytes, allowing only NUL allocation
    # padding in native text formats; record exact hashes independently.
    for name, data in original.items():
        if name not in stored or semantic(name, data) != semantic(name, stored[name]):
            raise RuntimeError("Source-to-database mismatch: " + name)
    set_sentinel()
    sentinel, _ = read_clip()
    if semantic("CF_UNICODETEXT", sentinel["CF_UNICODETEXT"]) != SENTINEL:
        raise RuntimeError("Sentinel not installed")
    if prepare_target:
        prepare_target()
    # The original fixture uses copy-only. The second fixture lets Daste
    # dispatch the configured key chord into the actual browser target.
    focus(hwnd, {source})
    before_load = seq()
    chord(hwnd, 0x11, 0x12, 0x77)  # Ctrl+Alt+F8
    wait(lambda: seq() != before_load, "normal Daste history hotkey")
    # OpenClipboard is exclusive. Never compete with a real paste consumer
    # for the clipboard, including when delayed formats first render.
    if await_paste:
        await_paste()
    try:
        replayed, replay_inventory = wait(expected_clip, "history replay text and HTML")
    except RuntimeError:
        observed, inventory = read_clip()
        evidence["replay_inventory"] = inventory
        evidence["replay_observed"] = {n: digest(b) for n, b in observed.items()}
        raise
    evidence["replayed"] = {n: digest(b) for n, b in replayed.items()}
    evidence["replayed_formats"] = replay_inventory
    for name, data in original.items():
        if name not in replayed or semantic(name, data) != semantic(name, replayed[name]):
            raise RuntimeError("Database-to-clipboard mismatch: " + name)
    return original

def browser_test(edge, work, evidence, automatic=False):
    marker = "DasteBrowser-" + uuid.uuid4().hex[:10]
    state = {"cmd": "excluded" if automatic else "select", "events": {}}
    title = "DasteApplicationFixture-" + marker
    # Real browser renders the local page. JavaScript only arranges selection
    # and observes paste; it never reads/writes the system clipboard itself.
    page = """<!doctype html><meta charset=utf-8><title>TITLE</title>
    <style>body{font:20px sans-serif;margin:40px}td{border:1px solid #555}#target{border:1px solid #777;min-height:180px}</style>
    <div id=excluded>DasteExclude246810</div>
    <div id=source><p><b>MARKER</b> <i>富文本 Ω</i> <a href="https://example.invalid/fixture">link</a></p>
    <table><tr><td>Cell A</td><td>Cell B</td></tr></table><ul><li>List item</li></ul></div>
    <div id=target contenteditable=true></div>
    <script>
    const report=(name,value)=>fetch('/event',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({name,value})});
    let last='';
    setInterval(async()=>{try{
      const cmd=await (await fetch('/command',{cache:'no-store'})).text();
      if(cmd===last||!document.hasFocus())return;
      const action=cmd.split(':')[0];
      if(action==='select'||action==='excluded'){
        document.body.tabIndex=-1;document.body.focus({preventScroll:true});
        const r=document.createRange();r.selectNodeContents(document.getElementById(action==='select'?'source':'excluded'));
        const s=getSelection();s.removeAllRanges();s.addRange(r);last=cmd;
        report('selected',{command:cmd,text:s.toString(),focused:document.hasFocus()});
      }
      if(action==='target'){getSelection().removeAllRanges();document.getElementById('target').focus();last=cmd;report('target',document.activeElement.id);}
    }catch(e){}},100);
    document.addEventListener('copy',e=>{
      if(e.isTrusted)report('copied',{command:last,text:getSelection().toString(),focused:document.hasFocus()});
    });
    document.getElementById('target').addEventListener('keydown',e=>{
      if(e.isTrusted&&e.key==='Insert'&&e.shiftKey&&!e.ctrlKey&&!e.altKey)report('shiftInsert',true);
    });
    document.getElementById('target').addEventListener('paste',e=>{
      const text=e.clipboardData.getData('text/plain'),html=e.clipboardData.getData('text/html');
      setTimeout(()=>{const t=document.getElementById('target');report('paste',{text,html,rendered:t.innerText,table:!!t.querySelector('table'),link:!!t.querySelector('a'),list:!!t.querySelector('li')})},300);
    });
    </script>""".replace("TITLE",title).replace("MARKER",marker)
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            body = state["cmd"].encode() if self.path == "/command" else page.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/plain; charset=utf-8" if self.path == "/command" else "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)
        def do_POST(self):
            if self.path == "/event":
                event = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                state["events"][event["name"]] = event["value"]
            self.send_response(204)
            self.end_headers()
        def log_message(self, *args):
            pass
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        source = edge.name.lower()
        app = subprocess.Popen([str(edge), "--user-data-dir=" + str(work / "browser-profile"), "--no-first-run",
                                "--no-default-browser-check", "--app=http://127.0.0.1:" + str(server.server_port)],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            hwnd = wait(lambda: window(lambda h,t,c: title in t and image(h)==source), "real browser fixture window", 45)
            focus(hwnd, {source})
            def prepare_target():
                state["cmd"] = "target"
                wait(lambda: state["events"].get("target")=="target", "browser contenteditable target")
                focus(hwnd, {source})
            def copy_selection(action, expected):
                # A selection acknowledgement can be stale after browser
                # startup or focus changes. Re-arm it with a unique command,
                # and verify focus and the selection before real keyboard input.
                # Retry only if Windows never observed a new clipboard generation.
                for attempt in range(3):
                    focus(hwnd, {source})
                    command = action + ":" + uuid.uuid4().hex
                    state["cmd"] = command
                    def selected():
                        reply = state["events"].get("selected", {})
                        return (reply.get("command") == command and reply.get("focused")
                                and expected in reply.get("text", "") and foreground() == hwnd)
                    wait(selected, "focused browser selection")
                    before = seq()
                    chord(hwnd, 0x11, 0x43)
                    end = time.monotonic() + 3
                    while time.monotonic() < end:
                        if seq() != before:
                            evidence.setdefault("copy_attempts", []).append({"action": action, "attempt": attempt + 1, "changed": True})
                            return before
                        time.sleep(.05)
                    event = state["events"].get("copied", {})
                    evidence.setdefault("copy_attempts", []).append({"action": action, "attempt": attempt + 1,
                        "changed": False, "trusted_copy": event.get("command") == command,
                        "foreground": foreground() == hwnd})
                    if event.get("command") == command:
                        # The browser received the actual copy command.
                        # Do not retry or mask a clipboard production failure.
                        wait(lambda: seq() != before, "trusted browser copy clipboard generation")
                        return before
                    if seq() != before:
                        return before
                raise RuntimeError("Browser keyboard copy did not reach focused page")
            if automatic:
                before = copy_selection("excluded", "DasteExclude246810")
                wait(lambda: seq()!=before and "DasteExclude246810" in semantic("CF_UNICODETEXT",read_clip()[0].get("CF_UNICODETEXT",b"")), "excluded browser copy")
                time.sleep(1)
            before = copy_selection("select", marker)
            def await_paste():
                return wait(lambda: state["events"].get("paste"), "real browser paste event")
            original = capture_and_reload(hwnd, source, marker, before, evidence,
                                          prepare_target if automatic else None,
                                          await_paste if automatic else None)
            if "HTML Format" not in original:
                raise RuntimeError("Browser did not publish CF_HTML")
            if automatic:
                wait(lambda: state["events"].get("shiftInsert"), "Daste Shift+Insert dispatch")
                evidence["shift_insert"] = True
                with closing(sqlite3.connect(DB.resolve().as_uri()+"?mode=ro",uri=True)) as db:
                    if db.execute("SELECT count(*) FROM clips WHERE is_group=0").fetchone()[0]!=1:
                        raise RuntimeError("Unexpected history after excluded copy")
                evidence["excluded_copy_absent"] = True
            else:
                prepare_target()
                chord(hwnd, 0x11, 0x56)
            result = await_paste()
            evidence["target"] = {
                name: digest(value.encode("utf-8")) if isinstance(value, str) else value
                for name, value in result.items()
            }
            if (marker not in result["text"] or marker not in result["rendered"]
                    or not all(item in result["rendered"] for item in ("富文本 Ω", "Cell A", "Cell B", "List item"))
                    or not result["html"] or not result["table"] or not result["link"] or not result["list"]):
                raise RuntimeError("Rich browser DOM paste lost expected content/structure")
        finally:
            # Only stop this isolated browser instance and its descendants.
            if app.poll() is None:
                subprocess.run(["taskkill","/PID",str(app.pid),"/T","/F"], capture_output=True)
            server.shutdown()

def office_installed(progid):
    try:
        with winreg.OpenKey(winreg.HKEY_CLASSES_ROOT, progid + r"\CLSID"):
            return True
    except FileNotFoundError:
        return False

def office_test(kind, work, evidence):
    source = {"Word":"winword.exe", "Excel":"excel.exe"}[kind]
    marker = "Daste" + kind + uuid.uuid4().hex[:10]
    state = work / "office-state.json"
    command = work / "office-command.txt"
    log = work / "office-worker.log"
    def status():
        if state.exists():
            try:
                return json.loads(state.read_text(encoding="utf-8-sig"))
            except (OSError, json.JSONDecodeError):
                return {}
        return {}
    def phase(name):
        def check():
            s = status()
            if s.get("phase") == "error":
                raise RuntimeError("Office worker: " + s.get("error","unknown"))
            return s if s.get("phase") == name else None
        return wait(check, "Office " + kind + " " + name, 60)
    with log.open("w",encoding="utf-8") as out:
        worker = subprocess.Popen(["powershell.exe","-NoProfile","-ExecutionPolicy","Bypass","-File",
                                   str(Path(__file__).with_name("test-native-office-worker.ps1")),
                                   "-Kind",kind,"-Marker",marker,"-State",str(state),"-Command",str(command)],
                                  stdout=out,stderr=subprocess.STDOUT)
        try:
            ready = phase("ready")
            hwnd = int(ready["hwnd"])
            focus(hwnd,{source})
            before = seq()
            if kind == "Excel":
                if ready.get("copyMode") != "Ctrl+C" or image(hwnd) != source:
                    raise RuntimeError("Excel copy target changed or selection not ready")
                chord(hwnd, 0x11, 0x43)  # checks foreground again immediately before input
                command.write_text("copy-sent",encoding="ascii")
                evidence["copy_mode"] = "interactive-ctrl-c"
            else:
                command.write_text("copy",encoding="ascii")
                evidence["copy_mode"] = "word-content-copy"
            phase("copied")
            original = capture_and_reload(hwnd,source,marker,before,evidence)
            if "HTML Format" not in original:
                raise RuntimeError(kind + " did not publish expected HTML format")
            command.write_text("paste",encoding="ascii")
            result = phase("pasted")
            evidence["target"] = result
            if not result.get("verified"):
                raise RuntimeError(kind + " actual target semantics mismatch")
        finally:
            if worker.poll() is None:
                command.write_text("stop",encoding="ascii")
                try:
                    worker.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    worker.terminate()
                    worker.wait(timeout=5)

def main():
    if os.environ.get("GITHUB_ACTIONS")!="true" or os.environ.get("RUNNER_ENVIRONMENT")!="github-hosted":
        raise RuntimeError("Hosted disposable CI only")
    p=argparse.ArgumentParser()
    p.add_argument("--producer",type=Path,required=True)
    p.add_argument("--candidate-zip",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--require-all-apps", action="store_true",
                   help="Fail if any browser or desktop Office case is blocked")
    a=p.parse_args()
    output=a.output.resolve();output.mkdir(parents=True,exist_ok=True)
    root=Path(os.environ["RUNNER_TEMP"])/("daste-app-replay-"+uuid.uuid4().hex)
    root.mkdir()
    bundle=a.candidate_zip.resolve()
    expected=Path(str(bundle)+".sha256").read_text().split()[0].lower()
    if hashlib.sha256(bundle.read_bytes()).hexdigest()!=expected:
        raise RuntimeError("Candidate checksum mismatch")
    package=root/"package"
    with zipfile.ZipFile(bundle) as z:
        z.extractall(package)
    if (package/"source-commit.txt").read_text(encoding="utf-8-sig").strip()!=os.environ["GITHUB_SHA"]:
        raise RuntimeError("Candidate source SHA mismatch")
    exe=package/"Daste.exe"
    browser_paths=[Path(os.environ.get("ProgramFiles(x86)",r"C:\Program Files (x86)"))/"Microsoft/Edge/Application/msedge.exe",
                   Path(os.environ.get("ProgramFiles",r"C:\Program Files"))/"Google/Chrome/Application/chrome.exe"]
    # LOCALAPPDATA and RUNNER_TEMP may be on different volumes. Rename
    # only fresh CI profiles into an exclusive sibling directory.
    archive=PROFILE.parent/root.name
    archive.mkdir()
    report={"source_sha":os.environ["GITHUB_SHA"],"candidate_sha256":expected,
            "exe_sha256":hashlib.sha256(exe.read_bytes()).hexdigest(),
            "status":"incomplete","cases":{}}
    def save_report():
        (output/"application-clipboard.json").write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding="utf-8")
    cases=[(edge.stem,edge.is_file(),lambda w,e,b=edge:browser_test(b,w,e)) for edge in browser_paths]
    cases += [(edge.stem+"-auto",edge.is_file(),lambda w,e,b=edge:browser_test(b,w,e,True)) for edge in browser_paths]
    cases += [("Word",office_installed("Word.Application"),lambda w,e:office_test("Word",w,e)),
              ("Excel",office_installed("Excel.Application"),lambda w,e:office_test("Excel",w,e))]
    failures=[] if any(edge.is_file() for edge in browser_paths) else ["no installed browser"]
    for name,available,run in cases:
        evidence=report["cases"][name]={}
        if not available:
            evidence.update(status="blocked",reason="Application is not installed/registered on this runner")
            continue
        if PROFILE.exists() or (PROFILE.parent/"DasteNative").exists():
            raise RuntimeError("Existing profile; refusing to adopt it")
        work=root/name;work.mkdir()
        app=None
        try:
            env=dict(os.environ,DASTE_CI_BINARY_PARITY="1",DASTE_CI_APPLICATION_CLIPBOARD="1",DASTE_CI_APP_AUTO="1" if name.endswith("-auto") else "0")
            subprocess.run([str(a.producer.resolve()),"--ci-prepare-binary-profile"],env=env,check=True,timeout=30)
            app=subprocess.Popen([str(exe),"--fresh"],cwd=package)
            wait(lambda: window(lambda h,t,c: pid(h)==app.pid and c=="DasteEmbeddedHistory"),"candidate panel",45)
            run(work,evidence)
            evidence["status"]="passed"
        except Exception as exc:
            print(f"{name} failed: {exc}",flush=True)
            evidence.update(status="failed",error=str(exc))
            failures.append(name)
        finally:
            try:
                save_report()
            finally:
                if app is not None and app.poll() is None:
                    app.terminate();app.wait(timeout=15)
            if PROFILE.exists():
                for attempt in range(10):
                    try:
                        PROFILE.rename(archive/name)
                        break
                    except PermissionError:
                        if attempt==9:
                            raise
                        time.sleep(.25)
            for log in work.glob("*.log"):
                (output/(name+"-"+log.name)).write_bytes(log.read_bytes())
    blocked = [name for name, case in report["cases"].items() if case["status"] == "blocked"]
    report["status"] = "failed" if failures else "blocked" if blocked else "passed"
    save_report()
    print(json.dumps(report,indent=2,ensure_ascii=True))
    if blocked:
        print("::warning::Application clipboard tests NOT RUN: " + ", ".join(blocked))
    if failures:
        raise RuntimeError("Application round trip failed: "+", ".join(failures))
    if blocked and a.require_all_apps:
        raise SystemExit("Required application cases blocked: " + ", ".join(blocked))

if __name__=="__main__":
    main()
