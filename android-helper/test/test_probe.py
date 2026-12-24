#!/usr/bin/env python3
"""Tests of clip_probe.py against the real helper protocol code on a PC.

    ANDROID_HOME=... python3 android-helper/test/test_probe.py

The clipboard, the phone and adb are stand-ins here. These tests say nothing
about Android's or Windows' own clipboard behaviour.
"""
import contextlib
import io
import os
import pathlib
import secrets
import shutil
import socket
import stat
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest import mock

HERE = pathlib.Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent / "probe"))
import clip_probe as probe  # noqa: E402

SOURCES = [HERE.parent / "src/daste/clip" / name for name in ("Wire.java", "ClipboardPort.java", "ClipServer.java")]
CLASSES = None


def setUpModule():
    global CLASSES
    CLASSES = tempfile.mkdtemp()
    subprocess.run(["javac", "-Xlint:-options", "--release", "8", "-d", CLASSES, *map(str, SOURCES),
                    str(HERE / "daste/clip/FakeHelper.java")], check=True, stderr=subprocess.DEVNULL)


def tearDownModule():
    shutil.rmtree(CLASSES)


def until(condition, seconds=5):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.01)
    return False


class Clipboard:
    def __init__(self):
        self.texts = []

    def write(self, text):
        self.texts.append(text)
        return True


class ProtocolTest(unittest.TestCase):
    def setUp(self):
        self.secret = secrets.token_bytes(32)
        self.helper = subprocess.Popen(["java", "-cp", CLASSES, "daste.clip.FakeHelper", self.secret.hex()],
                                       stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        self.port = int(self.helper.stdout.readline())
        self.clipboard, self.lines = Clipboard(), []
        self.sync = probe.Sync(self.clipboard, report=self.lines.append)

    def tearDown(self):
        self.helper.kill()
        self.helper.communicate()

    def socket(self):
        sock = socket.create_connection(("127.0.0.1", self.port), timeout=5)
        self.addCleanup(sock.close)
        return sock

    def connect(self):
        link = probe.Link(self.socket(), self.secret)
        return link, probe.start_pump(link, self.sync)

    def phone(self, command, text=None):
        line = command + ("" if text is None else " " + text.encode().hex())
        self.helper.stdin.write(line.encode() + b"\n")
        self.helper.stdin.flush()

    def test_phone_to_pc(self):
        self.connect()
        for text in ("plain", "中文，标点。", "a\nb\r\nc\n", "😀👨‍👩‍👧", "x" * probe.MAX_TEXT):
            self.phone("copy", text)
            self.assertTrue(until(lambda: self.clipboard.texts[-1:] == [text]), text[:20])

    def test_pc_to_phone(self):
        self.connect()
        for number, text in enumerate(("plain", "中文，标点。", "a\nb\n", "😀👨‍👩‍👧", "x" * probe.MAX_TEXT), 1):
            self.assertIsNotNone(self.sync.pc_copied(text))
            self.assertTrue(until(lambda: self.sync.sent == number))
        self.assertEqual(self.clipboard.texts, [])

    def test_limits(self):
        self.connect()
        self.assertIsNone(self.sync.pc_copied("x" * (probe.MAX_TEXT + 1)))
        self.assertIsNone(self.sync.pc_copied("\ud800"))
        self.phone("copy", "x" * (probe.MAX_TEXT + 1))
        self.assertTrue(until(lambda: "phone: too_large" in self.lines))
        self.assertEqual(self.clipboard.texts, [])

    def test_image_and_sensitive(self):
        self.connect()
        self.phone("image")
        self.assertTrue(until(lambda: "phone: not_text image/png" in self.lines))
        self.phone("secret", "p4ss")
        self.assertTrue(until(lambda: self.clipboard.texts == ["p4ss"]))
        self.assertTrue(until(lambda: "sensitive" in self.lines[-1]))
        self.assertNotIn("p4ss", "\n".join(self.lines))

    def test_received_text_is_not_sent_back(self):
        self.connect()
        self.phone("copy", "ping")
        self.assertTrue(until(lambda: self.clipboard.texts == ["ping"]))
        self.assertIsNone(self.sync.pc_copied("ping"))
        # After other text, the same text is a new copy.
        self.assertIsNotNone(self.sync.pc_copied("pong"))
        self.assertIsNotNone(self.sync.pc_copied("ping"))

    def test_same_text_again_after_another_copy(self):
        self.connect()
        self.phone("copy", "A")
        self.assertTrue(until(lambda: len(self.clipboard.texts) == 1))
        self.sync.pc_copied("B")
        self.assertTrue(until(lambda: self.sync.sent == 1))
        self.phone("copy", "A")
        self.assertTrue(until(lambda: self.clipboard.texts == ["A", "A"]))

    def test_second_event_for_one_copy(self):
        self.connect()
        self.phone("copy", "A")
        self.phone("again")
        self.phone("copy", "A")
        self.phone("copy", "end")
        self.assertTrue(until(lambda: self.clipboard.texts[-1:] == ["end"]))
        self.assertEqual(self.clipboard.texts, ["A", "A", "end"])

    def test_wrong_pc_secret(self):
        with self.assertRaises((probe.ProbeError, OSError)):
            probe.Link(self.socket(), secrets.token_bytes(32))
        # The right PC still gets in.
        self.connect()

    def test_silent_connection_does_not_block(self):
        self.socket()
        self.connect()
        self.phone("copy", "ok")
        self.assertTrue(until(lambda: self.clipboard.texts == ["ok"]))

    def test_impostor_phone_gets_nothing(self):
        server = socket.create_server(("127.0.0.1", 0))
        self.addCleanup(server.close)
        rest = []

        def impostor():
            sock, _ = server.accept()
            with sock:
                sock.sendall(struct.pack(">IBB", 34, probe.HELLO, probe.VERSION) + bytes(32))
                sock.recv(4096)
                sock.sendall(struct.pack(">IB", 33, probe.READY) + bytes(32))
                rest.append(sock.recv(4096))
        thread = threading.Thread(target=impostor)
        thread.start()
        sock = socket.create_connection(server.getsockname())
        with self.assertRaises(probe.IdentityError):
            probe.Link(sock, self.secret)
        sock.close()
        thread.join()
        self.assertEqual(rest, [b""])

    def test_reconnect(self):
        link, thread = self.connect()
        self.phone("copy", "before")
        self.assertTrue(until(lambda: self.clipboard.texts == ["before"]))
        self.phone("drop")
        thread.join(5)
        self.assertFalse(thread.is_alive())
        # Only the newest copy of each side is delivered later.
        self.phone("copy", "phone 1")
        self.phone("copy", "phone 2")
        time.sleep(0.3)
        self.assertEqual(self.sync.pc_copied("pc 1"), None)
        self.connect()
        self.assertTrue(until(lambda: self.clipboard.texts == ["before", "phone 2"]))
        self.assertTrue(until(lambda: self.sync.sent == 1))

    def test_repeat_after_reconnect_is_dropped(self):
        _, thread = self.connect()
        self.phone("copy", "once")
        self.assertTrue(until(lambda: self.clipboard.texts == ["once"]))
        self.phone("drop")
        thread.join(5)
        link, _ = self.connect()
        probe.ask_status(link, self.sync)
        self.assertEqual(self.clipboard.texts, ["once"])

    def test_catch_up_drops_only_what_the_phone_already_had(self):
        for text, flags, expected in (("a", 0, ["a"]), ("a", 2, ["a"]), ("b", 2, ["a", "b"]), ("b", 0, ["a", "b", "b"])):
            self.sync.handle(probe.CLIP, bytes([flags]) + text.encode())
            self.assertEqual(self.clipboard.texts, expected)
        self.connect()
        self.sync.pc_copied("c")
        self.assertTrue(until(lambda: self.sync.sent == 1))
        self.sync.handle(probe.CLIP, b"\2c")
        self.assertEqual(self.clipboard.texts, ["a", "b", "b"])

    def test_new_connection_replaces_the_old_one(self):
        _, first = self.connect()
        self.connect()
        first.join(5)
        self.assertFalse(first.is_alive())
        self.phone("copy", "new")
        self.assertTrue(until(lambda: self.clipboard.texts == ["new"]))


FAKE_ADB = r'''#!/usr/bin/env python3
import os, shutil, subprocess, sys
root, args = os.environ["FAKE_PHONE"], sys.argv[1:]
with open(root + "/calls", "a") as log:
    log.write(repr(args) + "\n")
if args[:1] == ["-s"]:
    args = args[2:]
if args[0] == "devices":
    print("List of devices attached\nphone:5555\tdevice\nother\tunauthorized\n")
elif args[0] == "push":
    shutil.copy(args[1], args[2])
elif args[0] == "forward" and args[1] == "tcp:0":
    port = open(root + "/daste/log").readline().strip()
    if not port:
        sys.exit("not started")
    print(port)
elif args[0] == "shell":
    sys.exit(subprocess.run(["sh", "-c", args[1]], env=dict(os.environ, PATH=root + "/bin:" + os.environ["PATH"])).returncode)
'''
GETPROP = '#!/bin/sh\ncase "$1" in *sdk) echo ${FAKE_SDK:-34} ;; *) echo SERIAL ;; esac\n'
# Keeps the arguments a real app_process shows in /proc, so stopping it is tested too.
APP_PROCESS = '#!/bin/sh\nunset JAVA_TOOL_OPTIONS  # its notice would come before the port\nexec java -cp "$FAKE_CLASSES" daste.clip.FakeHelperMain "$FAKE_PHONE/daste" "$4" daste.clip.Main\n'


@unittest.skipIf(os.name == "nt", "the stand-in phone needs a POSIX shell")
class CommandTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = pathlib.Path(folder.name)
        (self.root / "bin").mkdir()
        self.executable("adb", FAKE_ADB)
        self.executable("bin/getprop", GETPROP)
        self.executable("bin/app_process", APP_PROCESS)
        main = self.root / "FakeHelperMain.java"
        main.write_text("""package daste.clip;
            public final class FakeHelperMain { public static void main(String[] a) throws Exception {
                java.nio.file.Path d = java.nio.file.Paths.get(a[0]);
                String secret = new String(java.nio.file.Files.readAllBytes(d.resolve("secret")));
                java.nio.file.Files.write(d.resolve("pid"), (ProcessHandle.current().pid() + "").getBytes());
                System.setIn(new java.io.InputStream() { public int read() throws java.io.IOException {
                    try { Thread.sleep(60000); } catch (InterruptedException e) { } return -1; } });
                FakeHelper.main(new String[] { secret, a[1] }); } }""")
        subprocess.run(["javac", "-cp", CLASSES, "-d", CLASSES, str(main)], check=True, stderr=subprocess.DEVNULL)
        self.phone_dir = self.root / "daste"
        environment = {"FAKE_PHONE": str(self.root), "FAKE_CLASSES": CLASSES}
        for patch in (mock.patch.dict(os.environ, environment), mock.patch.object(probe, "PHONE_DIR", str(self.phone_dir))):
            patch.start()
            self.addCleanup(patch.stop)

    def executable(self, name, text):
        path = self.root / name
        path.write_text(text)
        path.chmod(0o755)

    def command(self, *arguments):
        out, err = io.StringIO(), io.StringIO()
        with mock.patch.object(sys, "argv", ["probe", *arguments, "--adb", str(self.root / "adb")]), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = probe.main()
        return code, out.getvalue(), err.getvalue()

    def test_check_cleans_up_and_keeps_the_secret_off_command_lines(self):
        seen = []
        original = probe.Phone.connect_new

        def connect_new(phone):
            link = original(phone)
            seen.append((phone.secret.hex(), stat.S_IMODE((self.phone_dir / "secret").stat().st_mode),
                         int((self.phone_dir / "pid").read_text())))
            return link
        with mock.patch.object(probe.Phone, "connect_new", connect_new):
            code, out, err = self.command("check")
        self.assertEqual((code, err), (0, ""))
        self.assertIn("fake", out)
        secret, mode, pid = seen[0]
        self.assertEqual(mode, 0o600)
        self.assertNotIn(secret, (self.root / "calls").read_text())
        self.assertFalse(self.phone_dir.exists())
        self.assertTrue(until(lambda: not self.running(pid)))

    @staticmethod
    def running(pid):
        try:
            return b"daste.clip.Main" in pathlib.Path(f"/proc/{pid}/cmdline").read_bytes()
        except OSError:
            return False

    def test_stress(self):
        code, out, err = self.command("stress", "--count", "10")
        self.assertEqual((code, err), (0, ""))
        self.assertIn("10 of 10 stored", out)

    def test_killed_helper_is_started_again(self):
        phone = probe.Phone(str(self.root / "adb"))
        phone.start_helper()
        self.addCleanup(phone.clean)
        first = phone.connect_new()
        first.close()
        pid = int((self.phone_dir / "pid").read_text())
        self.assertTrue(phone.helper_alive())
        phone.resume().close()
        self.assertEqual(int((self.phone_dir / "pid").read_text()), pid)
        os.kill(pid, 9)
        self.assertTrue(until(lambda: not self.running(pid)))
        self.assertFalse(phone.helper_alive())
        phone.resume().close()
        self.assertNotEqual(int((self.phone_dir / "pid").read_text()), pid)

    def test_old_android(self):
        with mock.patch.dict(os.environ, FAKE_SDK="29"):
            code, _, err = self.command("check")
        self.assertEqual(code, 1)
        self.assertIn("Android 11", err)

    def test_stale_pid_of_another_program_is_left_alone(self):
        other = subprocess.Popen(["sleep", "30"])
        self.addCleanup(other.wait)
        self.addCleanup(other.kill)
        self.phone_dir.mkdir()
        (self.phone_dir / "pid").write_text(str(other.pid))
        self.assertEqual(self.command("clean")[0], 0)
        self.assertIsNone(other.poll())
        self.assertFalse(self.phone_dir.exists())


if __name__ == "__main__":
    unittest.main()
