#!/usr/bin/env python3
"""Step 1 test tool: two-way text clipboard between Windows and an Android phone
without an app on the phone. Daste itself is not touched.

Needs Python 3.9 or newer and Google's adb. The phone must already be paired
and shown as "device" by "adb devices". Commands:

  check      start the helper, print what this phone allows, stop
  sync       copy text both ways until Ctrl+C
  stress     send 50 texts to the phone and check each one (changes its clipboard)
  reenable   test whether the helper can switch wireless debugging on again
  clean      stop the helper and delete its folder from the phone

Clipboard text is never printed or saved, only its length.
"""
import argparse
import ctypes
import hashlib
import hmac
import os
import pathlib
import queue
import re
import secrets
import shutil
import socket
import struct
import subprocess
import sys
import threading
import time

HELLO, AUTH, READY, CLIP, SET, ACK, PING, PONG, QUIT, NOTE, REENABLE, STATUS = range(1, 13)
VERSION = 1
FLAG_SENSITIVE = 1
FLAG_CATCH_UP = 2
MAX_TEXT = 64 * 1024
MAX_FRAME = MAX_TEXT + 64
SET_RESULTS = {0: "ok", 1: "refused by the phone", 2: "accepted but not stored", 3: "invalid text"}

PHONE_DIR = "/data/local/tmp/daste"
JAR = pathlib.Path(__file__).resolve().parent.parent / "dist" / "daste-clip.jar"
ECHO_SECONDS = 120  # as in WindowsIPhoneClipboard::echoSuppressionWindow


class ProbeError(Exception):
    pass


class IdentityError(ProbeError):
    """The other side does not hold this run's secret."""


# ---------------------------------------------------------------- protocol

class Link:
    """One authenticated connection to the helper."""

    def __init__(self, sock, secret):
        self.sock = sock
        self.lock = threading.Lock()
        sock.settimeout(10)
        kind, body = self.read()
        if kind != HELLO or len(body) != 33 or body[0] != VERSION:
            raise ProbeError("the helper speaks another protocol version")
        theirs, ours = body[1:], secrets.token_bytes(32)
        self.send(AUTH, ours + self.mac(secret, b"daste-pc", theirs, ours))
        kind, body = self.read()
        # Nothing from the PC clipboard is sent before this check.
        if kind != READY or not hmac.compare_digest(body[:32], self.mac(secret, b"daste-phone", ours, theirs)):
            raise IdentityError("this is not the phone the helper was started on; nothing was sent")
        self.info = parse_info(body[32:])
        sock.settimeout(45)

    @staticmethod
    def mac(secret, role, first, second):
        return hmac.new(secret, role + first + second, hashlib.sha256).digest()

    def read_exactly(self, count):
        data = bytearray()
        while len(data) < count:
            part = self.sock.recv(count - len(data))
            if not part:
                raise ConnectionError("connection closed")
            data += part
        return bytes(data)

    def read(self):
        length, = struct.unpack(">I", self.read_exactly(4))
        if not 1 <= length <= MAX_FRAME:
            raise ProbeError("bad frame from the phone")
        data = self.read_exactly(length)
        return data[0], data[1:]

    def send(self, kind, body=b""):
        with self.lock:
            self.sock.sendall(struct.pack(">IB", len(body) + 1, kind) + body)

    def close(self):
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.sock.close()


def parse_info(raw):
    lines = raw.decode("utf-8", "replace").splitlines()
    return dict(line.split("=", 1) for line in lines if "=" in line)


class Sync:
    """Loop prevention and delivery for both directions, separate from Windows and adb."""

    def __init__(self, clipboard, report=print):
        self.clipboard = clipboard
        self.report = report
        self.lock = threading.Lock()
        self.from_phone = (b"", 0.0)
        self.to_phone = (b"", 0.0)
        self.phone_holds = b""  # hash of the last text known to be on the phone
        self.sequence = 0
        self.waiting = {}  # sequence -> (hash, sent at)
        self.unsent = None  # newest PC text while the phone is away
        self.link = None
        self.status = queue.Queue()
        self.received = self.sent = self.echoes = 0

    def attach(self, link):
        with self.lock:
            self.link = link
            self.waiting.clear()
            pending, self.unsent = self.unsent, None
        if pending is not None:
            self.pc_copied(pending)

    def detach(self, link):
        with self.lock:
            if self.link is link:
                self.link = None

    @staticmethod
    def fresh(entry, digest):
        return entry[0] == digest and time.monotonic() - entry[1] < ECHO_SECONDS

    def pc_copied(self, text):
        data = text.encode("utf-8", "surrogatepass")
        try:
            data.decode("utf-8")
        except UnicodeDecodeError:
            self.report("PC text skipped: not valid Unicode")
            return None
        if not data or len(data) > MAX_TEXT:
            self.report(f"PC text skipped: {len(data)} bytes, limit {MAX_TEXT}")
            return None
        digest = hashlib.sha256(data).digest()
        with self.lock:
            if self.fresh(self.from_phone, digest):
                return None
            link = self.link
            if link is None:
                self.unsent = text
                return None
            self.sequence += 1
            sequence = self.sequence
            self.waiting[sequence] = (digest, time.monotonic())
            self.to_phone = (digest, time.monotonic())
            self.from_phone = (b"", 0.0)  # copying the phone's text again is a new copy now
        try:
            link.send(SET, struct.pack(">IB", sequence, 0) + data)
        except OSError:
            with self.lock:
                self.waiting.pop(sequence, None)
                self.unsent = text
            return None
        return sequence

    def handle(self, kind, body):
        if kind == CLIP and body:
            data = body[1:]
            digest = hashlib.sha256(data).digest()
            with self.lock:
                if self.fresh(self.to_phone, digest):
                    self.echoes += 1
                    return
                if body[0] & FLAG_CATCH_UP and digest == self.phone_holds:
                    return  # nothing was copied while the phone was away
                self.phone_holds = digest
                self.from_phone = (digest, time.monotonic())
                self.to_phone = (b"", 0.0)
            text = data.decode("utf-8", "replace")
            done = self.clipboard.write(text)
            self.received += 1
            hidden = ", marked sensitive" if body[0] & FLAG_SENSITIVE else ""
            self.report(f"phone -> PC  {len(text)} characters{hidden}" + ("" if done else "  WINDOWS CLIPBOARD WRITE FAILED"))
        elif kind == ACK and len(body) == 5:
            sequence, result = struct.unpack(">IB", body)
            with self.lock:
                sent = self.waiting.pop(sequence, None)
                if sent and result == 0:
                    self.phone_holds = sent[0]
            if sent:
                self.sent += result == 0
                ms = (time.monotonic() - sent[1]) * 1000
                self.report(f"PC -> phone  {SET_RESULTS.get(result, result)}  {ms:.0f} ms")
        elif kind == NOTE:
            self.report("phone: " + body.decode("ascii", "replace"))
        elif kind == STATUS:
            self.status.put(parse_info(body))


# ---------------------------------------------------------------- Windows clipboard

class WindowsClipboard:
    CF_UNICODETEXT = 13
    GMEM_MOVEABLE = 2
    HWND_MESSAGE = -3

    def __init__(self):
        from ctypes import wintypes as w
        self.user = ctypes.WinDLL("user32", use_last_error=True)
        self.kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        for library, name, result, arguments in (
                (self.user, "OpenClipboard", w.BOOL, [w.HWND]),
                (self.user, "CloseClipboard", w.BOOL, []),
                (self.user, "EmptyClipboard", w.BOOL, []),
                (self.user, "GetClipboardData", w.HANDLE, [w.UINT]),
                (self.user, "SetClipboardData", w.HANDLE, [w.UINT, w.HANDLE]),
                (self.user, "IsClipboardFormatAvailable", w.BOOL, [w.UINT]),
                (self.user, "GetClipboardSequenceNumber", w.DWORD, []),
                (self.user, "RegisterClipboardFormatW", w.UINT, [w.LPCWSTR]),
                (self.user, "CreateWindowExW", w.HWND,
                 [w.DWORD, w.LPCWSTR, w.LPCWSTR, w.DWORD] + [ctypes.c_int] * 4 + [w.HWND, w.HMENU, w.HINSTANCE, w.LPVOID]),
                (self.user, "DestroyWindow", w.BOOL, [w.HWND]),
                (self.kernel, "GlobalAlloc", w.HGLOBAL, [w.UINT, ctypes.c_size_t]),
                (self.kernel, "GlobalFree", w.HGLOBAL, [w.HGLOBAL]),
                (self.kernel, "GlobalLock", w.LPVOID, [w.HGLOBAL]),
                (self.kernel, "GlobalUnlock", w.BOOL, [w.HGLOBAL]),
                (self.kernel, "GlobalSize", ctypes.c_size_t, [w.HGLOBAL])):
            function = getattr(library, name)
            function.restype, function.argtypes = result, arguments
        register = self.user.RegisterClipboardFormatW
        self.ignore = register("Clipboard Viewer Ignore")
        self.exclude = register("ExcludeClipboardContentFromMonitorProcessing")
        self.history = register("CanIncludeInClipboardHistory")
        self.lock = threading.Lock()
        self.last = self.user.GetClipboardSequenceNumber()

    def open(self, window=None):
        for _ in range(20):
            if self.user.OpenClipboard(window):
                return True
            time.sleep(0.02)
        return False

    def private(self):
        """Marked by a password manager or by Daste itself as not for other programs."""
        available = self.user.IsClipboardFormatAvailable
        if available(self.ignore) or available(self.exclude):
            return True
        return available(self.history) and self.get(self.history)[:4] == bytes(4)

    def get(self, kind):
        handle = self.user.GetClipboardData(kind)
        pointer = self.kernel.GlobalLock(handle) if handle else None
        if not pointer:
            return b""
        try:
            return ctypes.string_at(pointer, self.kernel.GlobalSize(handle))
        finally:
            self.kernel.GlobalUnlock(handle)

    def changed_text(self):
        """New text copied on this PC, or None. Private copies are left alone."""
        with self.lock:
            now = self.user.GetClipboardSequenceNumber()
            if now == self.last:
                return None
            if not self.open():
                return None  # try again on the next poll
            try:
                self.last = self.user.GetClipboardSequenceNumber()
                if not self.user.IsClipboardFormatAvailable(self.CF_UNICODETEXT) or self.private():
                    return None
                raw = self.get(self.CF_UNICODETEXT)
            finally:
                self.user.CloseClipboard()
        return raw[:len(raw) & ~1].decode("utf-16-le", "surrogatepass").split("\0", 1)[0] or None

    def put(self, kind, data):
        handle = self.kernel.GlobalAlloc(self.GMEM_MOVEABLE, len(data))
        if not handle:
            return False
        ctypes.memmove(self.kernel.GlobalLock(handle), data, len(data))
        self.kernel.GlobalUnlock(handle)
        if self.user.SetClipboardData(kind, handle):
            return True
        self.kernel.GlobalFree(handle)
        return False

    def write(self, text):
        # Android uses \n; most Windows programs expect \r\n.
        data = re.sub(r"\r?\n", "\r\n", text).encode("utf-16-le", "surrogatepass") + b"\0\0"
        with self.lock:
            # SetClipboardData needs an owner window after EmptyClipboard. It lives only
            # for this write: this thread has no message loop to answer for it later.
            window = self.user.CreateWindowExW(0, "STATIC", None, 0, 0, 0, 0, 0, self.HWND_MESSAGE, None, None, None)
            if not window:
                return False
            try:
                if not self.open(window):
                    return False
                try:
                    self.user.EmptyClipboard()
                    # The same markers Daste sets for iPhone clips: not captured again.
                    one = struct.pack("<I", 1)
                    return (self.put(self.ignore, one) and self.put(self.exclude, one)
                            and self.put(self.CF_UNICODETEXT, data))
                finally:
                    self.user.CloseClipboard()
                    self.last = self.user.GetClipboardSequenceNumber()
            finally:
                self.user.DestroyWindow(window)


class NoClipboard:
    """For commands that never use the PC clipboard."""

    @staticmethod
    def write(_text):
        return True


# ---------------------------------------------------------------- phone over adb

class Phone:
    def __init__(self, adb, serial=None):
        self.adb = adb
        self.serial = serial or self.only_device()
        self.identity = self.shell("getprop ro.serialno")
        self.secret = None
        self.name = None
        self.port = None
        sdk = self.shell("getprop ro.build.version.sdk")
        if not sdk.isdigit() or int(sdk) < 30:
            raise ProbeError(f"Android 11 or newer is needed (this phone reports API {sdk or 'unknown'})")

    def run(self, *arguments, data=None, timeout=30, serial=None):
        command = [self.adb]
        if serial or getattr(self, "serial", None):
            command += ["-s", serial or self.serial]
        try:
            done = subprocess.run(command + list(arguments), input=data if data is not None else b"",
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout)
        except subprocess.TimeoutExpired:
            raise ProbeError(f"adb {arguments[0]} did not answer")
        if done.returncode:
            message = (done.stderr or done.stdout).decode("utf-8", "replace").strip().splitlines()
            raise ProbeError(f"adb {arguments[0]} failed: {message[-1] if message else done.returncode}")
        return done.stdout.decode("utf-8", "replace").strip()

    def shell(self, command, data=None, serial=None):
        return self.run("shell", command, data=data, serial=serial)

    def devices(self):
        lines = subprocess.run([self.adb, "devices"], stdout=subprocess.PIPE, timeout=30).stdout.decode().splitlines()
        return [line.split("\t")[0] for line in lines[1:] if line.endswith("\tdevice")]

    def only_device(self):
        found = self.devices()
        if len(found) != 1:
            raise ProbeError("no phone is connected; pair it first and check \"adb devices\"" if not found
                             else "several devices are connected; choose one with --serial: " + ", ".join(found))
        return found[0]

    def find_again(self):
        """The phone may come back under another address after wireless debugging restarts."""
        for serial in self.devices():
            try:
                if self.shell("getprop ro.serialno", serial=serial) == self.identity:
                    self.serial = serial
                    return True
            except ProbeError:
                continue
        return False

    def stop_helper(self):
        # The pid file may be stale, so the process must also carry our name.
        self.shell(f"p=$(cat {PHONE_DIR}/pid 2>/dev/null); "
                   "case \"$p\" in ''|*[!0-9]*) ;; *) "
                   "if tr '\\0' ' ' </proc/$p/cmdline 2>/dev/null | grep -q daste.clip.Main; then kill $p; fi ;; esac; "
                   f"rm -f {PHONE_DIR}/pid")

    def helper_alive(self):
        return self.shell(f"tr '\\0' ' ' </proc/$(cat {PHONE_DIR}/pid)/cmdline 2>/dev/null | grep -c daste.clip.Main; true") == "1"

    def resume(self):
        """Connect again. Android kills the helper when it restarts adbd, so it may need a new start."""
        if self.helper_alive():
            return self.connect()
        self.start_helper(catch_up=True)
        return self.connect_new()

    def start_helper(self, catch_up=False):
        if not JAR.is_file():
            raise ProbeError(f"{JAR} is missing; run build.py")
        digest = hashlib.sha256(JAR.read_bytes()).hexdigest()
        self.stop_helper()
        self.shell(f"mkdir -p {PHONE_DIR} && chmod 700 {PHONE_DIR}")
        remote = f"{PHONE_DIR}/daste-clip.jar"
        self.shell(f"rm -f {remote}")
        self.run("push", str(JAR), remote, timeout=60)
        if self.shell(f"sha256sum {remote}").split(" ")[0] != digest:
            raise ProbeError("the helper on the phone does not match this copy")
        # Newer Android versions refuse to load code from a writable file.
        self.shell(f"chmod 400 {remote}")
        self.secret = secrets.token_bytes(32)
        self.name = "daste-clip-" + secrets.token_hex(8)
        # Through stdin: other shell processes can read command lines.
        self.shell(f"umask 077; rm -f {PHONE_DIR}/secret; cat > {PHONE_DIR}/secret", data=self.secret.hex().encode())
        self.shell(f"cd {PHONE_DIR}; CLASSPATH={remote} setsid app_process /system/bin daste.clip.Main {self.name} {PHONE_DIR} "
                   f"{'catchup' if catch_up else ''} </dev/null >{PHONE_DIR}/log 2>&1 &")

    def connect(self):
        if self.port:
            try:
                self.run("forward", "--remove", f"tcp:{self.port}")
            except ProbeError:
                pass
            self.port = None
        port = self.run("forward", "tcp:0", f"localabstract:{self.name}")
        if not port.isdigit():
            raise ProbeError("adb gave no local port")
        self.port = int(port)
        sock = socket.create_connection(("127.0.0.1", self.port), timeout=5)
        try:
            return Link(sock, self.secret)
        except BaseException:
            sock.close()
            raise

    def connect_new(self):
        deadline = time.monotonic() + 15
        while True:
            try:
                return self.connect()
            except IdentityError:
                raise
            except (OSError, ProbeError):
                if time.monotonic() > deadline:
                    log = self.shell(f"tail -n 5 {PHONE_DIR}/log 2>/dev/null; true")
                    raise ProbeError("the helper did not start. Its log:\n" + (log or "(empty)"))
                time.sleep(0.5)

    def clean(self):
        self.stop_helper()
        self.shell(f"rm -rf {PHONE_DIR}")
        if self.port:
            try:
                self.run("forward", "--remove", f"tcp:{self.port}")
            except ProbeError:
                pass


# ---------------------------------------------------------------- commands

def pump(link, sync):
    """Read one connection until it ends; a second thread keeps it alive."""
    stop = threading.Event()

    def ping():
        while not stop.wait(10):
            try:
                link.send(PING)
            except OSError:
                return
    threading.Thread(target=ping, daemon=True).start()
    try:
        while True:
            sync.handle(*link.read())
    except (OSError, ProbeError):
        pass
    finally:
        stop.set()
        sync.detach(link)
        link.close()


def start_pump(link, sync):
    sync.attach(link)
    thread = threading.Thread(target=pump, args=(link, sync), daemon=True)
    thread.start()
    return thread


def ask_status(link, sync, timeout=10):
    link.send(STATUS)
    try:
        return sync.status.get(timeout=timeout)
    except queue.Empty:
        raise ProbeError("the helper did not answer")


def show(info):
    for key, value in info.items():
        print(f"  {key:24}{value}")


def command_check(phone, _args):
    link = phone.connect_new()
    show(link.info)
    link.close()
    if link.info.get("read_in_background") == "no":
        print("This phone does not grant the shell background clipboard access; reading will probably fail.")


def command_stress(phone, args):
    sync = Sync(NoClipboard(), report=lambda _line: None)
    link = phone.connect_new()
    start_pump(link, sync)
    samples = ["Daste {}", "中文剪贴板 {}", "line 1\nline 2 {}\n", "emoji 😀👨‍👩‍👧 {}", "x" * 4000 + " {}"]
    slowest = 0.0
    for index in range(args.count):
        begin = time.monotonic()
        before = sync.sent
        if sync.pc_copied(samples[index % len(samples)].format(index)) is None:
            raise ProbeError("the connection was lost")
        while sync.sent == before:
            if time.monotonic() - begin > 5:
                raise ProbeError(f"text {index + 1} was not stored on the phone")
            time.sleep(0.002)
        slowest = max(slowest, time.monotonic() - begin)
    time.sleep(1)  # late echoes
    status = ask_status(link, sync)
    print(f"{sync.sent} of {args.count} stored and read back, slowest {slowest * 1000:.0f} ms, "
          f"echoes {sync.echoes + sync.received}, change events {status.get('events')}")
    if status.get("events") == "0":
        print("The phone sends no change events, so phone -> PC needs the polling fallback.")
    link.close()


def command_sync(phone, _args):
    clipboard = WindowsClipboard()
    sync = Sync(clipboard, report=lambda line: print(time.strftime("%H:%M:%S ") + line, flush=True))
    link = phone.connect_new()
    pid = link.info.get("pid")
    thread = start_pump(link, sync)
    print("Connected. Copy text on either side. Ctrl+C stops.")
    lost, retry = None, 0.0
    while True:
        text = clipboard.changed_text()
        if text:
            sync.pc_copied(text)
        if not thread.is_alive():
            now = time.monotonic()
            if lost is None:
                lost, retry = now, now + 1
                sync.report("connection lost; if this lasts, switch wireless debugging on again")
            elif now >= retry:
                try:
                    if phone.find_again():
                        link = phone.resume()
                        again = "same helper" if link.info.get("pid") == pid else "helper started again"
                        pid = link.info.get("pid")
                        thread = start_pump(link, sync)
                        sync.report(f"reconnected after {time.monotonic() - lost:.0f} s, {again}")
                        lost = None
                except IdentityError:
                    raise
                except (OSError, ProbeError, subprocess.SubprocessError):
                    pass
                retry = time.monotonic() + 4
        time.sleep(0.15)


def command_reenable(phone, _args):
    sync = Sync(NoClipboard(), report=lambda _line: None)
    link = phone.connect_new()
    pid = link.info.get("pid")
    thread = start_pump(link, sync)
    link.send(REENABLE)
    ask_status(link, sync)
    print("Now switch wireless debugging OFF on the phone and leave the settings page open.\n"
          "The helper tries to switch it on again after about 3 seconds. Waiting up to 5 minutes.")
    deadline = time.monotonic() + 300
    while time.monotonic() < deadline:
        time.sleep(3)
        if thread.is_alive():
            continue
        try:
            if not phone.find_again():
                continue
            if not phone.helper_alive():
                print("The phone stopped the helper together with wireless debugging, so it could not switch it on again.\n"
                      "Try once more with USB debugging also on; that may keep the helper running.")
                return
            link = phone.connect()
        except IdentityError:
            raise
        except (OSError, ProbeError, subprocess.SubprocessError):
            continue
        print(f"Reconnected. Helper result: {link.info.get('reenable')}. "
              f"Same process: {'yes' if link.info.get('pid') == pid else 'no'}.")
        link.close()
        return
    print("Not reconnected. If the switch is still off, this phone needs it switched on by hand.")


def command_clean(_phone, _args):
    print("Removed the helper from the phone. Remove this PC under Wireless debugging > Paired devices if you are done.")


COMMANDS = {"check": command_check, "sync": command_sync, "stress": command_stress,
            "reenable": command_reenable, "clean": command_clean}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=COMMANDS)
    parser.add_argument("--adb", help="path to adb (default: from PATH)")
    parser.add_argument("--serial", help="device from \"adb devices\", when several are connected")
    parser.add_argument("--count", type=int, default=50, help="texts sent by stress")
    args = parser.parse_args()
    adb = args.adb or shutil.which("adb")
    if not adb:
        parser.error("adb not found; get Google's platform-tools and pass --adb PATH")
    if args.command == "sync" and os.name != "nt":
        parser.error("sync uses the Windows clipboard; run it on Windows")
    phone = None
    try:
        phone = Phone(adb, args.serial)
        if args.command != "clean":
            phone.start_helper()
        COMMANDS[args.command](phone, args)
    except KeyboardInterrupt:
        print("Stopping.")
    except (ProbeError, OSError, subprocess.SubprocessError) as error:
        print(f"FAILED: {error}", file=sys.stderr)
        return 1
    finally:
        if phone:
            try:
                phone.clean()
            except (ProbeError, OSError, subprocess.SubprocessError):
                print("Could not clean up; run \"clean\" when the phone is connected again.", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
