#!/usr/bin/env python3
"""Runs the helper from dist/ on an Android emulator and checks the real clipboard.

Used by .github/workflows/android-clipboard-emulator.yml. It changes the clipboard
and restarts adbd, so do not point it at a phone in use.

An emulator is not a phone: this says nothing about vendor builds, Wi-Fi, pairing
or battery limits, and the Windows clipboard is a stand-in.
"""
import os
import pathlib
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE.parent), str(HERE.parent / "probe")]
import build  # noqa: E402
import clip_probe as probe  # noqa: E402

SAMPLES = ["plain", "中文，标点。", "a\nb\n", "😀👨‍👩‍👧", "x" * 20000]
OTHER = "/data/local/tmp/daste-test.jar"  # outside the helper's folder, which "clean" removes


class Clipboard:
    def __init__(self):
        self.texts = []

    def write(self, text):
        self.texts.append(text)
        return True


class Emulator:
    def __init__(self, phone):
        self.phone = phone
        self.clipboard, self.lines = Clipboard(), []
        self.sync = probe.Sync(self.clipboard, report=self.lines.append)
        self.link = self.thread = None
        self.serial_number = 0

    def connect(self):
        self.link = self.phone.connect_new()
        self.thread = probe.start_pump(self.link, self.sync)

    def other(self, *arguments):
        return self.phone.shell(f"CLASSPATH={OTHER} app_process /system/bin daste.clip.OtherProgram " + " ".join(arguments))

    def expect(self, condition, what, seconds=10):
        end = time.monotonic() + seconds
        while not condition():
            if time.monotonic() > end:
                status = probe.ask_status(self.link, self.sync) if self.thread.is_alive() else {}
                status = {key: status.get(key) for key in ("events", "own_events", "empty_reads", "last_error")}
                raise AssertionError(f"{what}; {status}; {self.lines[-3:]}")
            time.sleep(0.01)

    def from_phone(self, text, command="copy"):
        count = len(self.clipboard.texts)
        self.other(command, text.encode().hex())
        self.expect(lambda: self.clipboard.texts[count:] == [text], f"{text[:20]!r} did not reach the PC")

    def to_phone(self, text):
        before = self.sync.sent
        assert self.sync.pc_copied(text) is not None, "the connection was lost"
        self.expect(lambda: self.sync.sent == before + 1, f"{text[:20]!r} was not stored on the phone")
        found = self.other("read")
        assert f"clip:{text.encode().hex()}" in found.splitlines(), f"another program read something else: {found[:200]}"

    def both_ways(self):
        self.serial_number += 1
        self.from_phone(f"phone 手机 {self.serial_number}")
        self.to_phone(f"pc 电脑 {self.serial_number}")

    # ------------------------------------------------------------ checks

    def starts(self):
        """starts as the shell user"""
        self.connect()
        probe.show(self.link.info)
        assert self.link.info["uid"] == "2000", self.link.info["uid"]

    def phone_to_pc(self):
        """phone to PC, copied by another program in the background"""
        for text in SAMPLES:
            self.from_phone(text)

    def pc_to_phone(self):
        """PC to phone, read back by another program"""
        for text in SAMPLES:
            self.to_phone(text + "!")

    def fifty(self):
        """50 texts in a row to the phone, no echo"""
        seen, slowest = len(self.clipboard.texts), 0.0
        for index in range(50):
            before, begin = self.sync.sent, time.monotonic()
            assert self.sync.pc_copied(f"第 {index} 条") is not None, "the connection was lost"
            self.expect(lambda: self.sync.sent == before + 1, f"text {index} was not stored")
            slowest = max(slowest, time.monotonic() - begin)
        time.sleep(3)
        assert len(self.clipboard.texts) == seen and not self.sync.echoes, f"the phone sent our own text back: {len(self.clipboard.texts) - seen} old, {self.sync.echoes} latest"
        return f"slowest {slowest * 1000:.0f} ms"

    def sensitive(self):
        """sensitive flag arrives"""
        self.from_phone("synthetic secret", "sensitive")
        self.expect(lambda: "sensitive" in self.lines[-1], "the flag was lost")

    def image(self):
        """an image is reported, not sent"""
        count = len(self.clipboard.texts)
        self.other("image")
        self.expect(lambda: "phone: not_text image/png" in self.lines, "no notice")
        assert len(self.clipboard.texts) == count

    def app_in_front(self):
        """with an app in front"""
        self.phone.shell("am start -W -a android.settings.SETTINGS")
        self.both_ways()

    def screen_off(self):
        """screen off and Doze forced for one minute"""
        self.phone.shell("input keyevent KEYCODE_SLEEP; dumpsys battery unplug; dumpsys deviceidle force-idle")
        try:
            time.sleep(60)
            awake = self.phone.shell("dumpsys power | grep -m1 mWakefulness=")
            idle = self.phone.shell("dumpsys deviceidle get deep")
            self.both_ways()
        finally:
            self.phone.shell("dumpsys deviceidle unforce; dumpsys battery reset; input keyevent KEYCODE_WAKEUP")
        return f"{awake.strip()}, deep {idle}"

    def copy_later(self, seconds, text):
        """Copy on the phone without keeping an adb connection."""
        self.phone.shell(f"setsid sh -c 'sleep {seconds}; CLASSPATH={OTHER} app_process /system/bin daste.clip.OtherProgram copy "
                         f"{text.encode().hex()}' </dev/null >/dev/null 2>&1 &")

    def missed(self, text):
        count = len(self.clipboard.texts)
        pid = self.link.info["pid"]
        self.link = self.phone.resume()
        self.thread = probe.start_pump(self.link, self.sync)
        self.expect(lambda: self.clipboard.texts[count:] == [text], "the missed copy did not arrive")
        self.both_ways()
        return self.link.info["pid"] == pid

    def connection_lost(self):
        """connection lost while copying: same helper, copy arrives later"""
        self.copy_later(4, "copied while away 1")
        count = len(self.clipboard.texts)
        subprocess.run(["adb", "kill-server"], check=True)
        self.thread.join(20)
        assert not self.thread.is_alive(), "the connection is still there"
        assert len(self.clipboard.texts) == count, "copied too early for this test"
        time.sleep(8)
        subprocess.run(["adb", "wait-for-device"], check=True, timeout=60)
        assert self.missed("copied while away 1"), "the helper was started again"

    def adbd_restart(self):
        """adbd restarted: helper started again if needed, copy arrives later"""
        print("cgroups:", self.phone.shell(f"cat /proc/{self.link.info['pid']}/cgroup /proc/$(pidof adbd)/cgroup 2>&1; true"))
        if "cannot run as root" in self.phone.run("root"):
            raise Skip("this image has no adb root, which is how the test restarts adbd")
        self.thread.join(20)
        assert not self.thread.is_alive(), "the connection survived, so adbd did not restart"
        self.phone.run("wait-for-device", timeout=60)
        time.sleep(5)
        try:
            self.phone.run("unroot")
        except probe.ProbeError:  # adbd may still be starting
            time.sleep(5)
            self.phone.run("wait-for-device", timeout=60)
            self.phone.run("unroot")
        time.sleep(3)
        self.phone.run("wait-for-device", timeout=60)
        self.other("copy", b"copied while away 2".hex())
        same = self.missed("copied while away 2")
        return f"adb shell uid {self.phone.shell('id -u')}, " + ("helper survived" if same else "helper was killed and started again")

    def cleans_up(self):
        """stops and leaves nothing behind"""
        pid = self.link.info["pid"]
        self.phone.clean()
        time.sleep(1)
        left = self.phone.shell(f"ls -d {probe.PHONE_DIR} /proc/{pid} 2>/dev/null; true")
        assert not left, left


class Skip(Exception):
    pass


def main():
    android, d8 = build.sdk_tools()
    phone = probe.Phone("adb")
    with tempfile.TemporaryDirectory() as temp:
        jar = pathlib.Path(temp, "other.jar")
        build.make_jar([*sorted((HERE.parent / "src").rglob("*.java")), HERE / "daste/clip/OtherProgram.java"],
                       jar, android, d8)
        phone.run("push", str(jar), OTHER, timeout=60)
        phone.shell(f"chmod 400 {OTHER}")
    phone.start_helper()
    emulator = Emulator(phone)
    rows, failed = [], False
    for check in (emulator.starts, emulator.phone_to_pc, emulator.pc_to_phone, emulator.fifty, emulator.sensitive,
                  emulator.image, emulator.app_in_front, emulator.screen_off, emulator.connection_lost,
                  emulator.adbd_restart, emulator.cleans_up):
        try:
            result, detail = "PASS", check() or ""
        except Skip as reason:
            result, detail = "NOT RUN", str(reason)
        except Exception as error:  # every check is reported
            result, detail, failed = "FAIL", f"{type(error).__name__}: {error}", True
        rows.append((check.__doc__, result, detail))
        print(f"{result:8}{check.__doc__}  {detail}", flush=True)
        if check == emulator.starts and failed:
            print(phone.shell(f"cat {probe.PHONE_DIR}/log; true"))
            break
    info = emulator.link.info if emulator.link else {}
    lines = [f"### Android {info.get('release', '?')} (API {info.get('sdk', '?')}) {info.get('build', '')}", "",
             *(f"- `{key}` = {info.get(key, '?')}" for key in
               ("read_in_background", "suppress_read_toast", "write_secure_settings")), "",
             "| Check | Result | Detail |", "| --- | --- | --- |",
             *("| " + " | ".join(cell.replace("|", "/").replace("\n", " ") for cell in row) + " |" for row in rows)]
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as out:
            out.write("\n".join(lines) + "\n")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
