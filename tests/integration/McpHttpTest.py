"""Offline integration: real sockets on 127.0.0.1, real grants, synthetic owner.
No user files or clipboard, no external requests. Never print a token or body.
"""
import base64
import concurrent.futures as futures
import contextlib
import http.client
import json
from pathlib import Path
import re
import socket
import subprocess
import sys
import time
import zlib

OLD = "2025-11-25"
MODERN = "2026-07-28"
PREVIOUS = "2025-06-18"
SAMPLE = "Silver cloud over a quiet sea"
LOCAL = "127.0.0.1"
EXE = str(Path(sys.argv[1]).resolve())
assert Path(EXE).stem == "mcp_http_fixture"


def port():
    with socket.socket() as s:
        s.bind((LOCAL, 0))
        return s.getsockname()[1]


class Owner:
    def __init__(self, scope="loopback", external=None):
        self.port = port()
        self.host = external or f"{LOCAL}:{self.port}"
        self.origin = ("https://" if external else "http://") + self.host
        self.extra = {}
        if external:
            self.extra = {
                "X-Forwarded-Host": external, "X-Forwarded-Proto": "https",
                "X-Forwarded-For": "100.88.4.9" if scope == "tailscale" else "192.168.88.9",
            }
        args = [EXE, "--test-owner", str(self.port), scope]
        if external:
            args.append(external)
        self.proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.config(self.proc.stdout.readline())

    def config(self, line):
        assert line and line != "unavailable\n", "fixture did not start"
        config = json.loads(line)["mcpServers"]["daste"]
        assert config["url"] == self.origin + "/mcp" and config["type"] == "http"
        self.auth = config["headers"]["Authorization"]
        assert re.fullmatch("Bearer [0-9a-f]{64}", self.auth)
        self.base = {"Host": self.host, "Authorization": self.auth,
                     "Accept": "application/json, text/event-stream", "Content-Type": "application/json",
                     **self.extra}

    def command(self, cmd):
        self.proc.stdin.write(cmd + "\n")
        self.proc.stdin.flush()
        line = self.proc.stdout.readline()
        assert line, "fixture unexpectedly stopped"
        return line.strip()

    def status(self):
        return tuple(int(v) for v in self.command("status").split())

    def active(self, expected):
        # A disconnected call can clear the host's grant before its worker
        # finishes closing the transport. Both transitions must complete.
        end = time.monotonic() + 2
        while time.monotonic() < end:
            if self.status()[1] == expected:
                return
            time.sleep(.012)
        raise AssertionError("request or session still active")

    def pending(self, expected):
        end = time.monotonic() + 2
        while time.monotonic() < end:
            if self.status()[3] == expected:
                return
            time.sleep(.012)
        raise AssertionError("pending grant did not transition")

    def close(self):
        try:
            self.proc.stdin.close()
            assert self.proc.wait(timeout=3) == 0
        finally:
            if self.proc.poll() is None:
                self.proc.kill()
            self.proc.stdout.close()

    def packet(self, obj, headers=None, method="POST", target="/mcp", extra=b"", chunks=False):
        body = obj if isinstance(obj, bytes) else json.dumps(obj, ensure_ascii=False).encode()
        fields = dict(self.base)
        if chunks:
            fields["Transfer-Encoding"] = "chunked"
            body = b"".join(b"%x\r\n" % len(v) + v + b"\r\n" for v in (body[:7], body[7:])) + b"0\r\n\r\n"
        elif body:
            fields["Content-Length"] = str(len(body))
        if headers:
            fields.update(headers)
        lines = [f"{method} {target} HTTP/1.1", *(f"{k}: {v}" for k, v in fields.items() if v is not None)]
        return ("\r\n".join(lines) + "\r\n").encode() + extra + b"\r\n" + body

    def connect(self):
        return socket.create_connection((LOCAL, self.port), 6)

    def raw(self, data, expected=200, split=False, late=0):
        with self.connect() as sock:
            if split:
                for i in range(0, len(data), 7):
                    sock.sendall(data[i:i + 7])
            elif late:
                sock.sendall(data[:late])
                time.sleep(.15)
                sock.sendall(data[late:])
                time.sleep(.05)
            else:
                sock.sendall(data)
            res = http.client.HTTPResponse(sock)
            res.begin()
            with res:
                body = res.read()
                assert res.status == expected, (res.status, expected)
                assert res.getheader("Cache-Control") == "no-store" and not res.getheader("Access-Control-Allow-Origin")
                assert res.getheader("Connection") == "close"
                assert self.auth[7:].encode() not in body
                if expected in (202, 204):
                    assert body == b""
                if expected == 401:
                    assert res.getheader("WWW-Authenticate").startswith("Bearer")
                if expected == 405:
                    assert res.getheader("Allow") == "POST, DELETE"
                if body:
                    assert res.getheader("Content-Type") == "application/json"
                return json.loads(body) if body else {}, res.getheader("Mcp-Session-Id")

    def post(self, obj, headers=None, expected=200, **kw):
        return self.raw(self.packet(obj, headers, **kw), expected)[0]

    def init(self, version=OLD, activate=True):
        obj = rpc("initialize", {"protocolVersion": version, "capabilities": {},
                                 "clientInfo": {"name": "synthetic", "version": "1"}})
        reply, sid = self.raw(self.packet(obj), split=True)
        assert re.fullmatch("[0-9a-f]{64}", sid) and sid != self.auth[7:]
        assert reply["result"]["protocolVersion"] == version
        headers = {"Mcp-Session-Id": sid, "MCP-Protocol-Version": version}
        if activate:
            self.post({"jsonrpc": "2.0", "method": "notifications/initialized"}, headers, 202)
        return headers


def rpc(method, params=None, ident=1):
    return {"jsonrpc": "2.0", "id": ident, "method": method, "params": params or {}}


def modern(method, params=None, version=MODERN):
    args = {"_meta": {"io.modelcontextprotocol/protocolVersion": version,
                      "io.modelcontextprotocol/clientCapabilities": {}}, **(params or {})}
    headers = {"MCP-Protocol-Version": version, "Mcp-Method": method}
    if method in ("tools/call", "resources/read"):
        headers["Mcp-Name"] = args.get("name", args.get("uri"))
    return rpc(method, args, "probe"), headers


def reject(scope, external="", useport=None):
    argv = [EXE, "--test-owner", str(port() if useport is None else useport), scope]
    if external:
        argv.append(external)
    run = subprocess.run(argv, input=b"", capture_output=True, timeout=4)
    assert run.returncode == 2 and run.stdout.strip() == b"unavailable"


def boundaries(s):
    obj, good = modern("tools/list")
    assert s.status() == (1, 0, 0, 0, 1)
    reject("loopback", useport=s.port)
    for fields, code in [
        ({"Authorization": None}, 401), ({"Authorization": "Bearer " + "0" * 64}, 401),
        ({"Host": "unrelated.example"}, 403), ({"Host": "localhost"}, 403), ({"Host": None}, 403),
        ({"Origin": "null"}, 403), ({"Origin": "https://example.invalid"}, 403),
        ({"Origin": s.origin + "/"}, 403), ({"Origin": ""}, 403), ({"Sec-Fetch-Site": "cross-site"}, 403),
        ({"X-Forwarded-For": LOCAL}, 403), ({"Forwarded": "proto=https"}, 403),
        ({"X-Forwarded-Proto": "https"}, 403), ({"X-Original-URL": "/mcp"}, 403),
        ({"Accept": "*/*"}, 406), ({"Accept": "text/event-stream"}, 406),
        ({"Accept": "application/json, text/event-stream;q=0.0"}, 406),
        ({"Content-Type": "text/plain"}, 415), ({"Content-Type": None}, 415),
        ({"Content-Encoding": "gzip"}, 415), ({"Expect": "100-continue"}, 417),
        ({"Content-Length": "65537"}, 413), ({"Content-Length": None}, 411),
    ]:
        s.post(obj, {**good, **fields}, code)
    s.post(obj, {**good, "Origin": s.origin, "Content-Type": "Application/Json; Charset=UTF-8",
                 "Accept": "application/json;q=1.0, text/event-stream;q=0.2"})
    for target in ("/", "/sse", "/mcp?token=invalid", "/api", "/MCP", "/mcp/"):
        s.post(obj, good, 404, target=target)
    for method in ("GET", "PUT", "OPTIONS"):
        s.post(b"", expected=405, method=method)
    for extra, status in [
        (b"authorization: duplicate\r\n", 400), (b"Host: duplicate\r\n", 400),
        (b"Origin: null\r\norigin: null\r\n", 403), (b"Content-Length: 1\r\n", 400),
        (b"Transfer-Encoding: chunked\r\n", 400), (b"X-Test: a\r\n folded\r\n", 400),
        (b"X_Test: alias\r\n", 400), (b"X-Hop: " + b"x" * 16384 + b"\r\n", 431),
    ]:
        s.post(obj, good, status, extra=extra)
    # A refusal sent before the whole request arrived must still be readable:
    # the late rest must not turn the reply into a connection reset.
    padded = json.dumps(obj).encode().ljust(60000)
    for headers, extra, code in [({**good, "Authorization": None}, b"", 401), ({**good, "Host": "other"}, b"", 403),
                                 (good, b"X-Hop: " + b"x" * 40000 + b"\r\n", 431)]:
        s.raw(s.packet(padded, headers, extra=extra), code, late=20000)
    s.raw(s.packet(obj, good, chunks=True), split=True)
    s.raw(s.packet(obj, good, chunks=True)[:-2] + b"Host: duplicate\r\n\r\n", 400)
    for value in (b"{", b"[]", b"null", b'{"id":"test"}', b"{}\n{}", b"\xff", b'{"id":1,"id":2}'):
        result = s.post(value, good, 400)
        assert result["error"]["code"] in (-32700, -32600)
    bounded = json.dumps(obj).encode().ljust(65536)
    s.post(bounded, good)
    s.post(bounded + b" ", good, 413, chunks=True)
    s.active(0)
    assert s.status()[1:4] == (0, 0, 0)


def versions(s):
    obj, head = modern("tools/call", {"name": "daste_status"})
    for change in [{"Mcp-Name": None}, {"Mcp-Name": "daste_health"}, {"Mcp-Name": "=?base64?x?="},
                   {"Mcp-Method": None}, {"Mcp-Method": "resources/read"},
                   {"MCP-Protocol-Version": None}, {"MCP-Protocol-Version": OLD},
                   {"Mcp-Param-Unknown": "invalid"}]:
        out = s.post(obj, {**head, **change}, 400)
        assert out["error"]["code"] == -32020 and out["id"] == "probe"
    encoded = "=?base64?" + base64.b64encode(b"daste_status").decode() + "?="
    assert s.post(obj, {**head, "Mcp-Name": encoded})["result"]["structuredContent"]["bridge"] == "live"
    out = s.post(*modern("tools/list", version="2028-01-01"), expected=400)
    assert out["error"]["code"] == -32022 and MODERN in out["error"]["data"]["supported"]
    assert s.post(*modern("unknown"), expected=404)["error"]["code"] == -32601
    assert s.post(*modern("tools/call", {"name": "missing"}))["error"]["code"] == -32602
    assert s.post(*modern("server/discover"))["result"]["ttlMs"] == 0
    assert s.post(*modern("ping"), expected=404)["error"]["code"] == -32601
    notice, hdr = modern("notifications/cancelled")
    del notice["id"]
    s.post(notice, hdr, 202)
    s.post({"jsonrpc": "2.0", "id": 1, "result": {}}, hdr, 400)
    s.post(rpc("tools/list"), {"MCP-Protocol-Version": OLD}, 400)
    old = s.init(PREVIOUS)
    s.post(rpc("tools/list"), old)
    s.post(rpc("tools/list"), {**old, "MCP-Protocol-Version": OLD}, 400)
    s.post(rpc("tools/list"), {**old, "Mcp-Session-Id": "x" * 64}, 404)
    s.post(b"", old, 204, method="DELETE")
    s.post(rpc("tools/list"), old, 404)
    h = s.init(activate=False)
    assert s.post(rpc("tools/list"), h)["error"]["code"] == -32600
    s.post(b"", h, 204, method="DELETE")
    assert s.status()[1] == 0


def consent(s):
    first, second = s.init(), s.init()
    assert first != second
    status = rpc("tools/call", {"name": "daste_status"})
    item = rpc("tools/call", {"name": "daste_read_selected_text"})
    assert s.post(status, first)["result"]["structuredContent"]["bridge"] == "live"
    assert s.post(item, second)["result"]["isError"]
    s.active(2)
    assert s.status()[2] >= 1
    with futures.ThreadPoolExecutor(max_workers=6) as pool:
        held = pool.submit(s.post, item, first)
        s.pending(1)
        assert s.post(status, second)["result"]["structuredContent"]["host"] == "running"
        assert s.post(item, second)["result"]["isError"]
        assert s.command("allow") == "1"
        assert held.result()["result"]["structuredContent"]["text"] == SAMPLE
        assert s.post(item, first)["result"]["isError"]
        modern_item = modern("tools/call", {"name": "daste_read_selected_text"})
        held = pool.submit(s.post, *modern_item)
        s.pending(1)
        assert s.command("deny") == "denied"
        assert held.result()["result"]["isError"]
        held = pool.submit(s.post, *modern_item)
        s.pending(1)
        assert s.command("allow") == "1"
        assert held.result()["result"]["structuredContent"]["text"] == SAMPLE
        for _ in range(3):
            with s.connect() as sock:
                sock.sendall(s.packet(*modern_item))
                s.pending(1)
            s.pending(0)
            assert s.command("allow") == "0"
        for headers in (first, second):
            s.post(status, headers)
            # Cooldown is a real part of the host's grant policy.
            time.sleep(1.03)
            with s.connect() as sock:
                sock.sendall(s.packet(item, headers))
                s.pending(1)
                s.post(b"", headers, 204, method="DELETE")
                s.pending(0)
                assert not sock.recv(1)
            s.post(status, headers, 404)
        assert s.status()[1] == 0
        result = list(pool.map(lambda _: s.post(*modern("tools/list")), range(40)))
        assert all("result" in value for value in result)
        clients = [s.init() for i in range(12)]
        assert len({c["Mcp-Session-Id"] for c in clients}) == 12
        s.post(rpc("initialize", {"protocolVersion": OLD, "capabilities": {},
                                   "clientInfo": {"name": "x", "version": "1"}}), expected=429)
        original = s.auth
        with s.connect() as sock:
            sock.sendall(s.packet(*modern_item))
            s.pending(1)
            s.config(s.command("rotate"))
            s.pending(0)
            assert not sock.recv(1)
        assert original != s.auth
        s.post(status, {**clients[0], "Authorization": original}, 401)
        s.post(status, clients[0], 404)
        s.post(*modern("tools/list"))
        s.active(0)
        assert s.status()[1:4] == (0, 0, 0)
        for mode in ("stop", "disable"):
            with s.connect() as paused, s.connect() as active:
                paused.sendall(b"POST /mcp HTTP/1.1\r\n")
                active.sendall(s.packet(*modern_item))
                s.pending(1)
                start = time.monotonic()
                assert s.command(mode) == "off" and time.monotonic() - start < 2
                assert not active.recv(1)
            assert s.status() == (0, 0, 0, 0, int(mode == "stop"))
            with socket.socket() as check:
                check.settimeout(.3)
                assert check.connect_ex((LOCAL, s.port)) != 0
            if mode == "stop":
                before = s.auth
                s.config(s.command("start"))
                assert s.auth != before


def lifetime(s):
    # The owner can keep one token across restarts. A lapsed deadline refuses
    # every request with 401; a malformed stored token is never accepted.
    before = s.auth
    s.config(s.command("keep"))
    assert s.auth == before
    s.post(*modern("tools/list"))
    s.config(s.command("keep-malformed"))
    assert s.auth != before
    probe, headers = modern("tools/list")
    s.post(probe, {**headers, "Authorization": before}, 401)
    s.post(*modern("tools/list"))
    kept = s.auth
    s.config(s.command("keep-lapsed"))
    assert s.auth == kept
    s.post(*modern("tools/list"), expected=401)
    s.config(s.command("rotate"))
    assert s.auth != kept
    s.post(*modern("tools/list"))


def previews(s):
    call = modern("tools/call", {"name": "daste_read_selected_image"})
    resource = "daste://clipboard/selected-image"
    read = rpc("resources/read", {"uri": resource})
    old = s.init()
    denied = s.post(read, old)
    assert denied["error"]["code"] == -32002
    with futures.ThreadPoolExecutor(max_workers=2) as pool:
        first = pool.submit(s.post, *call)
        s.pending(1)
        assert s.command("allow") == "0"  # a text grant cannot satisfy an image
        if not first.done():
            s.command("deny")
        assert first.result()["result"]["isError"]
        held = pool.submit(s.post, *call)
        s.pending(1)
        assert s.command("image") == "1"
        value = held.result()["result"]["content"][0]
        assert value["type"] == "image" and value["mimeType"] == "image/png"
        assert len(value["data"]) == 262596
        png = base64.b64decode(value["data"], validate=True)
        assert png[:8] == b"\x89PNG\r\n\x1a\n"
        pos, chunks = 8, []
        while pos < len(png):
            n = int.from_bytes(png[pos:pos+4], "big")
            chunk = png[pos+4:pos+8+n]
            assert zlib.crc32(chunk) == int.from_bytes(png[pos+8+n:pos+12+n], "big")
            chunks.append(chunk)
            pos += n + 12
        assert pos == len(png) and [c[:4] for c in chunks] == [b"IHDR", b"IDAT", b"IEND"]
        actual = zlib.decompress(chunks[1][4:])
        assert actual == b"".join(b"\0" + bytes(k for x in range(256) for k in (x ^ y, y, x)) for y in range(256))
        s.post(rpc("tools/call", {"name": "daste_status"}), old)
        held = pool.submit(s.post, read, old)
        s.pending(1)
        assert s.command("image") == "1"
        item = held.result()["result"]["contents"][0]
        assert item["mimeType"] == "image/png" and item["blob"] == value["data"]
        assert s.post(read, old)["error"]["code"] == -32002
        s.post(b"", old, 204, method="DELETE")
        with s.connect() as active:
            active.sendall(s.packet(*call))
            s.pending(1)
        s.pending(0)
        assert s.command("image") == "0"
        s.active(0)


def proxy():
    for mode, authority, ip6 in [("tailscale", "pc.demo.ts.net", "fd7a:115c:a1e0::1"),
                                  ("lan", "pc.home.arpa:9443", "fd16::4")]:
        with contextlib.closing(Owner(mode, authority)) as s:
            obj, good = modern("server/discover")
            s.post(obj, good)
            s.post(obj, {**good, "X-Forwarded-For": ip6, "Origin": s.origin})
            s.post(obj, {**good, "Authorization": None}, 401)
            for change in [
                {"Host": f"{LOCAL}:{s.port}"}, {"X-Forwarded-Host": "unrelated.example"},
                {"X-Forwarded-Proto": None}, {"X-Forwarded-Proto": "http"},
                {"X-Forwarded-For": "203.0.113.1"}, {"X-Forwarded-For": "10.1.0.1, 10.2.0.1"},
                {"X-Forwarded-For": "192.168.0.1" if mode == "tailscale" else "100.75.0.1"},
            ]:
                s.post(obj, {**good, **change}, 403)


if __name__ == "__main__":
    for value in (0, 23, 65536):
        reject("loopback", useport=value)
    for scope, address in [("loopback", "0.0.0.0"), ("lan", "https://test.lan"), ("lan", "8.8.8.8"),
                           ("lan", "pc.local/path"), ("lan", "me@example.local"), ("lan", "pc.local:0"),
                           ("tailscale", "fake.ts.net"), ("tailscale", "host.local"), ("tailscale", "*.pc.ts.net")]:
        reject(scope, address)
    with contextlib.closing(Owner()) as owner:
        boundaries(owner)
        versions(owner)
        previews(owner)
        lifetime(owner)
        consent(owner)
    proxy()
    print("PASS: loopback HTTP, legacy/current, framing, origin, auth, session limits, real grant cancellation, proxy policy")
