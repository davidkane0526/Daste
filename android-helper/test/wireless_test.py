#!/usr/bin/env python3
"""Pairs Daste's own wireless-debugging code with an Android emulator and syncs text.

    wireless_test.py PROBE       PROBE is tests/integration/android_adb_probe.cpp, built

Used by .github/workflows/android-clipboard-emulator.yml. Google's adb only prepares
the emulator and drives it; the connection under test never uses it. The
settings screens, Wi-Fi discovery and Windows are not covered.
"""
import os
import pathlib
import queue
import re
import socket
import subprocess
import sys
import tempfile
import threading
import time

HERE = pathlib.Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE.parent)]
import build  # noqa: E402

TOOLS = "/data/local/tmp/daste-wireless-test.jar"
HELPER = HERE.parent / "dist/daste-clip.jar"


def adb(*arguments, check=True):
    done = subprocess.run(["adb", *arguments], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60, text=True)
    if check and done.returncode:
        raise AssertionError(f"adb {arguments[0]}: {done.stdout[-500:]}")
    return done.stdout.strip()


def shell(command):
    return adb("shell", command, check=False)


def tool(name, *arguments, user=""):
    command = f"CLASSPATH={TOOLS} app_process /system/bin daste.clip.{name} " + " ".join(arguments)
    return shell(f"su {user} sh -c '{command}'" if user else command)


def show_blocked_copy():
    """Android 11's emulator hands every clip to the host PC from inside the
    clipboard service. After a large text the next copy by any program can wait
    there for good. Real phones have no such link; this shows where it waits."""
    copy = subprocess.Popen(["adb", "shell", f"CLASSPATH={TOOLS} app_process /system/bin daste.clip.OtherProgram copy 61"],
                            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        copy.wait(8)
        print("Android 11 emulator: the copy after a large text went through")
    except subprocess.TimeoutExpired:
        print("Android 11 emulator: the copy after a large text is waiting in")
        print(shell("su 0 sh -c 'debuggerd -j $(pidof system_server)' | grep -i -B12 -A14 'clipboard' | grep -E '^\"|  at |waiting|locked|- ' | head -n 60"))
    finally:
        copy.kill()


def wait_for(value, what, seconds=20):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        found = value()
        if found:
            return found
        time.sleep(0.5)
    raise AssertionError(what)


def listening():
    ports = set()
    for line in shell("cat /proc/net/tcp /proc/net/tcp6").splitlines():
        fields = line.split()
        if len(fields) > 3 and fields[3] == "0A":
            ports.add(int(fields[1].rsplit(":", 1)[1], 16))
    return ports


def tls_port():
    port = shell("su 0 getprop service.adb.tls.port").splitlines()[-1:]
    port = port[0].strip() if port else ""
    if port in ("", "0"):  # Android 17 no longer sets the property
        logged = re.findall(r"adb wifi started on port (\d+)", shell("logcat -d -s adbd:I"))
        port = logged[-1] if logged and int(logged[-1]) in listening() else ""
    return port if port.isdigit() and port != "0" else None


REDIRECTED = {}


def reach(port):
    """A local port that leads to the phone's port through the emulator's network.

    Not `adb forward`: that runs through the same adbd as the connection under
    test, which then waits for itself when one of the two ends.
    """
    if port not in REDIRECTED:
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            local = probe.getsockname()[1]
        answer = adb("emu", "redir", "add", f"tcp:{local}:{port}")
        assert "OK" in answer, answer
        REDIRECTED[port] = str(local)
    return REDIRECTED[port]


class Daste:
    def __init__(self, program, state):
        self.program, self.state = program, state

    def once(self, mode, port, *arguments):
        # Like Daste, tries again when the connection breaks before anything is decided.
        for pause in (2, 5, 0):
            done = subprocess.run([self.program, mode, "127.0.0.1", port, *arguments], stdout=subprocess.PIPE,
                                  stdin=subprocess.DEVNULL, timeout=60, text=True)
            result = done.stdout.strip().splitlines()
            if result not in (["failed connect 1"], ["failed pairing 2"]) or not pause:
                return result
            print(f"{mode}: connection lost, trying again", flush=True)
            time.sleep(pause)

    def sync(self, port):
        process = subprocess.Popen([self.program, "sync", "127.0.0.1", port, self.state, str(HELPER)],
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        lines = queue.Queue()

        def read():
            for line in process.stdout:
                lines.put(line.strip())
            lines.put("closed")
        threading.Thread(target=read, daemon=True).start()
        return process, lines


def expect(lines, wanted, seconds=20):
    seen, end = [], time.monotonic() + seconds
    while True:
        try:
            line = lines.get(timeout=max(0.01, end - time.monotonic()))
        except queue.Empty:
            raise AssertionError(f"no {wanted!r}; saw {seen}")
        seen.append(line)
        if line.startswith(wanted):
            return line
        if line.startswith(("failed", "closed", "ended")):
            raise AssertionError(f"wanted {wanted!r}; saw {seen}")


ROWS = []


def passed(what, detail=""):
    ROWS.append((what, "PASS", detail))
    print(f"PASS    {what}  {detail}", flush=True)


def send_large(process, lines):
    process.stdin.write(("x" * 65536).encode().hex() + "\n")
    assert expect(lines, "stored").endswith(" 0")
    passed("text both ways, up to 64 KiB")


def run(program, state):
    for _ in range(3):  # adbd of the test before may still be restarting
        answer = adb("root", check=False)
        time.sleep(3)
        adb("wait-for-device")
        if "unable to connect" not in answer and "closed" not in answer:
            break
    if shell("id -u") != "0":
        print("NOT RUN  this image has no adb root, which the preparation needs")
        ROWS.append(("wireless debugging", "NOT RUN", "no adb root"))
        return
    bssid = wait_for(lambda: re.search(r"BSSID: ([0-9a-f:]{17})", shell("dumpsys wifi | grep -m5 'BSSID: '")), "no Wi-Fi").group(1)
    shell("settings put global adb_wifi_enabled 1")
    time.sleep(2)
    print(tool("Wireless", "allow", bssid, "'\"AndroidWifi\"'"))
    port = wait_for(tls_port, "wireless debugging did not start")
    daste = Daste(program, state)

    def pair(password, typed):
        before = listening()
        name = f"daste-{os.getpid()}-{len(ROWS)}"
        print(tool("Wireless", "pair", name, password))
        opened = wait_for(lambda: listening() - before, "no pairing port")
        print("new ports", opened)
        return daste.once("pair", reach(max(opened)), typed, state)

    result = pair("synthetic-password-1", "synthetic-password-2")
    assert result == ["failed pairing 1"], result
    passed("wrong pairing password is refused")
    time.sleep(3)
    result = pair("synthetic-password-3", "synthetic-password-3")
    assert result[0].startswith("paired adb-"), result
    passed("pairs", result[0].split(" ")[1][:4] + "…")

    # A rooted phone: adbd itself is root, and so is all that Daste writes.
    assert shell("id -u") == "0"
    result = daste.once("enroll", reach(port), state)
    assert result and result[0].startswith("connected ") and len(result) == 1, result
    folder = shell("ls -d /data/local/tmp/daste-" + "[0-9a-f]" * 8)
    assert re.fullmatch(r"/data/local/tmp/daste-[0-9a-f]{8}", folder), folder
    shell(f"chown -R 0:0 {folder}")  # what Daste before Alpha 241 left behind
    process, lines = daste.sync(reach(port))
    seen = expect(lines, "info uid")
    assert seen == "info uid 2000", seen
    tool("OtherProgram", "copy", b"rooted".hex(), user="2000")
    expect(lines, "clip 0 " + b"rooted".hex())
    process.stdin.write(b"to a rooted phone".hex() + "\n")
    assert expect(lines, "stored").endswith(" 0")
    assert "clip:" + b"to a rooted phone".hex() in tool("OtherProgram", "read", user="2000").splitlines()
    process.kill()
    assert shell(f"stat -c %u {folder} {folder}/secret {folder}/daste-clip.jar").split() == ["2000"] * 3
    passed("adbd running as root, also with files of an older Daste")

    # From here on as on other phones: adbd is the shell user.
    adb("unroot")
    time.sleep(4)
    adb("wait-for-device")
    try:
        port = wait_for(tls_port, "wireless debugging did not come back", 15)
    except AssertionError:  # the network is trusted now, so the switch alone is enough
        shell("settings put global adb_wifi_enabled 0; sleep 2; settings put global adb_wifi_enabled 1")
        port = wait_for(tls_port, "wireless debugging did not come back")
    user = shell("id -u")
    result = daste.once("enroll", reach(port), state)
    assert result and result[0].startswith("connected ") and len(result) == 1, result
    passed("connects with the paired key", f"{result[0]}, adb shell uid {user}")

    process, lines = daste.sync(reach(port))
    pid = expect(lines, "info pid").split(" ")[2]
    for text in ("plain", "中文，标点。\n第二行", "😀👨‍👩‍👧", "x" * 20000):
        tool("OtherProgram", "copy", text.encode().hex())
        expect(lines, "clip 0 " + text.encode().hex())
        process.stdin.write((text + "!").encode().hex() + "\n")
        assert expect(lines, "stored").endswith(" 0")
        assert f"clip:{(text + '!').encode().hex()}" in tool("OtherProgram", "read").splitlines()
    large_last = shell("getprop ro.build.version.sdk") == "30"  # see show_blocked_copy
    if not large_last:
        send_large(process, lines)
    process.kill()

    time.sleep(1)
    tool("OtherProgram", "copy", b"while away".hex())
    process, lines = daste.sync(reach(port))
    assert expect(lines, "info pid").split(" ")[2] == pid, "the helper was started again"
    expect(lines, "clip 1 " + b"while away".hex())
    passed("reconnects to the running helper and catches up")
    said = tool("Fallback")
    assert "fallback listening=yes stored=0 own=true" in said, said
    passed("clipboard works without a system context")
    if large_last:
        send_large(process, lines)
    process.kill()

    result = daste.once("wrong", reach(port), state, str(HELPER))
    assert result[-1].startswith("failed session 3"), result
    passed("a phone without the right secret gets nothing")

    result = daste.once("forget", reach(port), state)
    assert len(result) == 1 and result[0].startswith("connected"), result
    left = shell("ls -d /data/local/tmp/daste-[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]; pidof daste.clip.Main; true")
    assert "No such file" in left, left
    result = daste.once("sync", reach(port), state, str(HELPER))
    assert result[-1].startswith("failed session 2"), result
    passed("forgetting removes everything from the phone")
    if large_last:
        show_blocked_copy()


def main():
    program = os.path.abspath(sys.argv[1])
    android, d8 = build.sdk_tools()
    failed = False
    with tempfile.TemporaryDirectory() as temp:
        jar = pathlib.Path(temp, "tools.jar")
        build.make_jar([*sorted((HERE.parent / "src").rglob("*.java")), HERE / "daste/clip/OtherProgram.java",
                        HERE / "daste/clip/Wireless.java", HERE / "daste/clip/Fallback.java"], jar, android, d8)
        adb("push", str(jar), TOOLS)
        shell(f"chmod 444 {TOOLS}")
        try:
            run(program, str(pathlib.Path(temp, "state")))
        except Exception as error:  # reported with what came before it
            failed = True
            ROWS.append(("stopped", "FAIL", f"{type(error).__name__}: {error}"[:600]))
            print("FAIL   ", ROWS[-1][2])
            print(shell("logcat -d | grep -iE 'adb|daste' | grep -vE 'service requested|avc:|Access denied' | tail -n 60"))
            print(shell("settings get global adb_wifi_enabled; id -u; cat /data/local/tmp/daste-*/log; ps -A -o PID,ARGS | grep app_process; "
                        "for p in $(pidof app_process app_process64); do su 0 debuggerd $p | grep -A24 -E '^\"main\"|name: main|name: Binder|^\"Bind|^\"daste'; done "
                        "| head -n 150"))
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as out:
            out.write("\n#### Daste's own pairing and connection\n\n| Check | Result | Detail |\n| --- | --- | --- |\n")
            out.writelines("| " + " | ".join(c.replace("|", "/").replace("\n", " ") for c in row) + " |\n" for row in ROWS)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
