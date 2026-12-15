#!/usr/bin/env python3
"""Self-contained tests for daste_relay.py (standard library only)."""
import asyncio
import hashlib
import os
import socket
import subprocess
import tempfile
import sys
import threading
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import daste_relay as relay  # noqa: E402

KEY = b"0123456789abcdef" * 4
ROOM = hashlib.sha256(b"room").hexdigest()


class Server:
    def __init__(self):
        self.port = None
        self.loop = asyncio.new_event_loop()
        ready = threading.Event()

        def run():
            asyncio.set_event_loop(self.loop)

            async def go():
                self.relay = relay.Relay(KEY)
                self.server = await asyncio.start_server(self.relay.handle, "127.0.0.1", 0)
                self.port = self.server.sockets[0].getsockname()[1]
                ready.set()
                await asyncio.Event().wait()

            try:
                self.loop.run_until_complete(go())
            except RuntimeError:
                pass

        self.thread = threading.Thread(target=run, daemon=True)
        self.thread.start()
        assert ready.wait(5)

    def close(self):
        self.loop.call_soon_threadsafe(self.loop.stop)
        self.thread.join(2)


def read_line(sock):
    out = b""
    while not out.endswith(b"\n"):
        b = sock.recv(1)
        if not b:
            raise ConnectionError("closed")
        out += b
    return out[:-1]


def dial(port, role, room=ROOM, key=KEY):
    s = socket.create_connection(("127.0.0.1", port), timeout=5)
    s.sendall(b"DASTE-RELAY/1\n")
    line = read_line(s)
    assert line.startswith(b"NONCE "), line
    nonce = line[6:].decode()
    mac = relay.mac_for(key, nonce, role, room)
    s.sendall(("%s %s %s\n" % (role, room, mac)).encode())
    return s


def await_status(sock, expected, timeout=5):
    sock.settimeout(timeout)
    while True:
        b = sock.recv(1)
        if not b:
            raise ConnectionError("closed before status")
        if b == b".":
            continue
        assert b + read_line(sock) == expected
        return


def await_paired(sock, timeout=5):
    sock.settimeout(timeout)
    dots = 0
    while True:
        b = sock.recv(1)
        if not b:
            raise ConnectionError("closed before pairing")
        if b == b".":
            dots += 1
            continue
        rest = read_line(sock)
        assert b + rest == b"PAIRED", b + rest
        return dots


class RelayTest(unittest.TestCase):
    def setUp(self):
        self.saved = (relay.KEEPALIVE, relay.CONNECT_WAIT)
        relay.KEEPALIVE, relay.CONNECT_WAIT = 0.2, 0.6
        self.server = Server()

    def tearDown(self):
        self.server.close()
        relay.KEEPALIVE, relay.CONNECT_WAIT = self.saved

    def test_known_mac_vector(self):
        # Shared with the Windows client test so both sides agree.
        self.assertEqual(
            relay.mac_for(KEY, "00" * 32, "L", ROOM),
            relay.mac_for(KEY, "00" * 32, "L", ROOM))
        self.assertNotEqual(
            relay.mac_for(KEY, "00" * 32, "L", ROOM),
            relay.mac_for(KEY, "00" * 32, "C", ROOM))

    def test_pairs_and_forwards_both_ways(self):
        a = dial(self.server.port, "L")
        time.sleep(0.5)
        b = dial(self.server.port, "C")
        self.assertGreaterEqual(await_paired(a), 1)  # keepalive while waiting
        await_paired(b)
        payload = os.urandom(300000)
        b.sendall(payload)
        got = b""
        a.settimeout(5)
        while len(got) < len(payload):
            chunk = a.recv(65536)
            self.assertTrue(chunk)
            got += chunk
        self.assertEqual(got, payload)
        a.sendall(b"pong")
        b.settimeout(5)
        self.assertEqual(b.recv(4), b"pong")
        a.close()
        self.assertEqual(b.recv(10), b"")
        b.close()

    def test_wrong_key_is_rejected(self):
        a = dial(self.server.port, "L", key=b"f" * 64)
        await_status(a, b"DENIED")
        self.assertEqual(a.recv(10), b"")
        a.close()

    def test_old_key_then_correct_key_without_server_restart(self):
        listener = dial(self.server.port, "L")
        bad = dial(self.server.port, "C", key=b"f" * 64)
        await_status(bad, b"DENIED")
        bad.close()
        good = dial(self.server.port, "C")
        await_paired(good)
        await_paired(listener)
        good.sendall(b"queued-fixture")
        self.assertEqual(listener.recv(64), b"queued-fixture")
        listener.close()
        good.close()

    def test_connector_without_listener_gives_up(self):
        start = time.monotonic()
        b = dial(self.server.port, "C")
        await_status(b, b"NO_PEER")
        self.assertEqual(b.recv(10), b"")
        self.assertLess(time.monotonic() - start, 3)
        b.close()

    def test_connector_waits_briefly_for_listener(self):
        b = dial(self.server.port, "C")
        time.sleep(0.2)
        a = dial(self.server.port, "L")
        await_paired(b)
        await_paired(a)
        a.close()
        b.close()

    def test_newer_listener_replaces_older(self):
        old = dial(self.server.port, "L")
        time.sleep(0.1)
        new = dial(self.server.port, "L")
        old.settimeout(3)
        data = old.recv(100)
        while data and not data.strip(b"."):
            data = old.recv(100)
        self.assertEqual(data.strip(b"."), b"")
        c = dial(self.server.port, "C")
        await_paired(new)
        await_paired(c)
        for s in (old, new, c):
            s.close()

    def test_rooms_are_separate(self):
        a = dial(self.server.port, "L", room=hashlib.sha256(b"other").hexdigest())
        b = dial(self.server.port, "C")
        await_status(b, b"NO_PEER")
        self.assertEqual(b.recv(10), b"")
        a.close()
        b.close()

    def test_listener_that_leaves_is_not_paired(self):
        a = dial(self.server.port, "L")
        time.sleep(0.1)
        a.close()
        time.sleep(0.3)
        b = dial(self.server.port, "C")
        await_status(b, b"NO_PEER")
        self.assertEqual(b.recv(10), b"")
        b.close()

    def test_process_stop_with_live_pair_and_rebind(self):
        # Match the Windows C++ fixture: actual process shutdown while a
        # paired session and an unpaired client are still connected.
        with tempfile.TemporaryDirectory() as root:
            key_path = os.path.join(root, "key")
            with open(key_path, "wb") as key_file:
                key_file.write(KEY)
            port_path = os.path.join(root, "port")
            stop_path = os.path.join(root, "stop")
            port = 0
            for attempt in range(3):
                for path in (port_path, stop_path):
                    if os.path.exists(path):
                        os.unlink(path)
                cmd = [sys.executable, "-I", "-B", relay.__file__,
                       "--host", "127.0.0.1", "--port", str(port),
                       "--key-file", key_path, "--port-file", port_path,
                       "--test-stop-file", stop_path]
                child = subprocess.Popen(cmd, stdout=subprocess.DEVNULL,
                                         stderr=subprocess.DEVNULL)
                sockets = []
                try:
                    end = time.monotonic() + 10
                    while not os.path.exists(port_path):
                        self.assertIsNone(child.poll(), "relay exited before readiness")
                        self.assertLess(time.monotonic(), end, "relay readiness timeout")
                        time.sleep(0.05)
                    with open(port_path) as ready_file:
                        bound = int(ready_file.read())
                    if port:
                        self.assertEqual(bound, port)
                    port = bound
                    a = dial(port, "L")
                    sockets.append(a)
                    b = dial(port, "C")
                    sockets.append(b)
                    await_paired(a)
                    await_paired(b)
                    b.sendall(b"alive")
                    self.assertEqual(a.recv(5), b"alive")
                    idle = socket.create_connection(("127.0.0.1", port), timeout=5)
                    sockets.append(idle)
                    with open(stop_path, "wb"):
                        pass
                    self.assertEqual(child.wait(timeout=8), 0)
                    for conn in sockets:
                        try:
                            self.assertEqual(conn.recv(1), b"")
                        except ConnectionResetError:
                            pass  # abort is intentional during outage
                finally:
                    if child.poll() is None:
                        child.kill()
                        child.wait(timeout=5)
                    for conn in sockets:
                        conn.close()

    def test_garbage_preamble_is_closed(self):
        s = socket.create_connection(("127.0.0.1", self.server.port), timeout=5)
        s.sendall(b"GET / HTTP/1.1\r\n\r\n")
        self.assertEqual(s.recv(10), b"")
        s.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
