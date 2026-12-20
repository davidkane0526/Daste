"""Protocol-level and isolated Windows acceptance. No app/file-control tools."""
import argparse
import base64
import struct
import zlib
import json
import os
from pathlib import Path
import subprocess
import time

MODERN = "2026-07-28"
LEGACY = "2025-11-25"
PRIOR = "2025-06-18"
META = {"io.modelcontextprotocol/protocolVersion": MODERN,
        "io.modelcontextprotocol/clientCapabilities": {}}
NAMES = ["daste_capabilities", "daste_status", "daste_health", "daste_performance", "daste_read_selected_text",
         "daste_read_selected_image"]
URIS = [f"daste://kernel/{item}" for item in ("capabilities", "status", "health", "performance")]
URIS.extend(["daste://clipboard/selected-text", "daste://clipboard/selected-image"])
FIELDS = [
    {"schemaVersion", "readOnly", "transport", "hostOptInRequired", "clipboardContent", "snapshotMaxAgeMs", "access"},
    {"schemaVersion", "bridge", "host", "trayVisible", "hostVersion", "ageMs"},
    {"schemaVersion", "listener", "listenerRestarts", "syncKnown", "syncActive", "syncWorkers", "syncOnline", "syncFault", "ageMs"},
    {"schemaVersion", "uptimeSeconds", "ageMs", "processKnown", "handles", "workingSetMiB", "peakWorkingSetMiB",
     "privateMiB", "privateWorkingSetMiB", "cardPreviewKiB", "openPreviewKiB", "renderCacheKiB"},
    {"schemaVersion", "text"},
    {"schemaVersion", "width", "height", "preview", "mimeType"},
]


def wire(obj):
    return json.dumps(obj, ensure_ascii=False, separators=(",", ":")).encode() + b"\n"


def rpc(i, method, **params):
    return wire({"jsonrpc": "2.0", "id": i, "method": method, "params": params})


def note(method):
    return wire({"jsonrpc": "2.0", "method": method})


def initialize(version=LEGACY):
    return rpc(1, "initialize", protocolVersion=version, capabilities={},
               clientInfo={"name": "test", "version": "1"})


def call(index, **params):
    return rpc(index + 10, "tools/call", name=NAMES[index], arguments={}, **params)


def exchange(command, frames, *, hosted=False, max_line=16384):
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as process:
        try:
            out, err = process.communicate(b"".join(frames), timeout=15)
        except subprocess.TimeoutExpired:
            process.kill()
            process.communicate()
            raise
        assert process.returncode == 0 and not err, "MCP process failed or emitted diagnostics"
        if hosted:
            logs = Path(os.environ["LOCALAPPDATA"]) / "Daste" / "Diagnostics"
            assert not list(logs.glob(f"Daste-*-{process.pid}.log")), "broker created a GUI log"
    assert not out or out.endswith(b"\n")
    assert b"DO_NOT_ECHO" not in out
    lines = out.split(b"\n")[:-1]
    assert all(0 < len(line) <= max_line and b"\r" not in line for line in lines)
    rows = [json.loads(line) for line in lines]
    for row in rows:
        assert row["jsonrpc"] == "2.0" and "id" in row and ("result" in row) != ("error" in row)
    return rows


def tool_value(result, index):
    assert result["isError"] is False
    value = result["structuredContent"]
    assert len(result["content"]) == 1 and result["content"][0]["type"] == "text"
    assert json.loads(result["content"][0]["text"]) == value
    assert value["schemaVersion"] == 1 and set(value) <= FIELDS[index]
    return value


def protocol(command):
    init = initialize()
    ready = note("notifications/initialized")
    unicode_id = '诊断🙂\n"\\'
    rows = exchange(command, [
        rpc(9, "tools/list"), init, rpc(2, "tools/list"), ready, note("notifications/cancelled"),
        rpc(unicode_id, "ping"), rpc(3, "tools/list"), call(0),
        rpc(4, "no_such_method"), rpc(5, "tools/call", name="DO_NOT_ECHO"),
        rpc(6, "tools/call", name=NAMES[2], arguments={"path": "DO_NOT_ECHO"}),
        rpc(7, "tools/call", name=NAMES[2], arguments=[]),
        rpc(8, "tools/list", cursor="DO_NOT_ECHO"), init,
        rpc(10, "tools/call", name=NAMES[1], command="DO_NOT_ECHO"),
        note("tools/call"), b'{"jsonrpc":"2.0","id":11,"method":"ping"}\r\n',
    ])
    assert [r["id"] for r in rows] == [9, 1, 2, unicode_id, 3, 10, 4, 5, 6, 7, 8, 1, 10, 11]
    assert [r["error"]["code"] for r in rows if "error" in r] == [
        -32600, -32600, -32601, -32602, -32602, -32602, -32600, -32602]
    assert rows[1]["result"]["protocolVersion"] == LEGACY
    assert set(rows[1]["result"]["capabilities"]) == {"tools", "resources"}
    assert rows[3]["result"] == rows[-1]["result"] == {}
    tools = rows[4]["result"]["tools"]
    assert [t["name"] for t in tools] == NAMES
    for i, t in enumerate(tools):
        assert t["annotations"]["readOnlyHint"] and not t["annotations"]["openWorldHint"]
        assert t["inputSchema"] == {"type": "object", "properties": {}, "additionalProperties": False}
        assert set(t["outputSchema"]["properties"]) == FIELDS[i]
        assert not t["outputSchema"]["additionalProperties"]
    caps = tool_value(rows[5]["result"], 0)
    assert not caps["clipboardContent"] and caps["access"] == tools[0]["outputSchema"]["properties"]["access"]["const"]
    assert caps["access"] == {"transports": ["streamable-http", "stdio"], "preferredTransport": "streamable-http",
                              "history": "none", "selectedText": "oneLocalConfirmation", "selectedTextMaxBytes": 1024,
                              "selectionWaitMs": 20000, "image": "oneLocalPreview", "imagePreviewMaxSide": 256,
                              "screenshot": "selectedPreviewOnly", "screenCapture": False}
    assert not any(t["annotations"]["idempotentHint"] for t in tools[4:])
    assert rows[8]["result"]["isError"] and "structuredContent" not in rows[8]["result"]
    assert exchange(command, [initialize(PRIOR)])[0]["result"]["protocolVersion"] == PRIOR
    assert exchange(command, [initialize("2099-01-01")])[0]["result"]["protocolVersion"] == LEGACY

    # Modern metadata applies per request, and never unlocks legacy calls.
    bad = dict(META, **{"io.modelcontextprotocol/protocolVersion": "2099-10-01"})
    rows = exchange(command, [
        rpc(1, "tools/list", _meta=META), rpc(2, "server/discover", _meta=META),
        call(0, _meta=META), rpc(3, "ping", _meta=META), rpc(4, "tools/list"),
        rpc(5, "server/discover", _meta=bad),
        rpc(6, "tools/list", _meta={"io.modelcontextprotocol/protocolVersion": MODERN}),
        rpc(7, "tools/list", _meta={"io.modelcontextprotocol/clientCapabilities": {}}),
    ])
    assert len(rows) == 8 and rows[0]["result"]["tools"] == tools
    assert rows[1]["result"]["supportedVersions"] == [MODERN, LEGACY, PRIOR]
    for row in rows[:3]:
        assert row["result"]["resultType"] == "complete"
        assert row["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["name"] == "daste-diagnostics"
    assert rows[3]["error"]["code"] == -32601  # 2026-07-28 removed ping (SEP-2575)
    for row in rows[:2]:
        assert row["result"]["cacheScope"] == "private" and row["result"]["ttlMs"] == 0
    assert [r["error"]["code"] for r in rows[4:]] == [-32600, -32022, -32602, -32602]
    assert rows[5]["error"]["data"]["requested"] == "2099-10-01"

    bad_lines = [b"\n", b"{\n", b'{"id":true,}\n', b'{"id":1,"\\u0069d":2}\n',
                 b'{"id":01}\n', b'{"id":1e+}\n', b'{"id":"\\ud800"}\n', b'{"id":"\\udc00"}\n',
                 b'"\x80"\n', b'"\xf0\x80\x80\x80"\n', b'"\xed\xa0\x80"\n', b'"\xf4\x90\x80\x80"\n',
                 b'"x\x00"\n', b"{}{}\n", b"[" * 32 + b"]" * 32 + b"\n",
                 b"[" + b"0," * 3000 + b"0]\n", b"x" * 80000 + rpc(7, "ping")]
    bad_request = [b"[]\n", b"{}\n", rpc(None, "ping"), rpc(True, "ping"),
                   rpc(1.5, "ping"), rpc("a"*257, "ping")]
    rows = exchange(command, bad_lines + bad_request + [
        b'{"jsonrpc":"2.0","method":"ping","id":"\\ud83d\\ude42"}\n',
        rpc(2**53-1, "ping"), rpc(-1, "ping"), b'{"id":123'])
    assert len(rows) == len(bad_lines) + len(bad_request) + 3
    assert all(r["id"] is None and r["error"]["code"] == -32700 for r in rows[:len(bad_lines)])
    assert all(r["error"]["code"] == -32600 for r in rows[len(bad_lines):-3])
    assert [r["id"] for r in rows[-3:]] == ["🙂", 2**53-1, -1]
    print("MCP dual protocol, privacy, framing, EOF and recovery PASS")


def verify_image(encoded):
    png = base64.b64decode(encoded, validate=True)
    assert len(encoded) == 262596
    assert png.startswith(b"\x89PNG\r\n\x1a\n")
    pos = 8
    chunks = []
    while pos < len(png):
        length, = struct.unpack_from(">I", png, pos)
        kind = png[pos + 4:pos + 8]
        body = png[pos + 8:pos + 8 + length]
        crc, = struct.unpack_from(">I", png, pos + 8 + length)
        assert crc == zlib.crc32(kind + body)
        chunks.append((kind, body))
        pos += length + 12
    assert pos == len(png) and [k for k, _ in chunks] == [b"IHDR", b"IDAT", b"IEND"]
    assert chunks[0][1] == struct.pack(">IIBBBBB", 256, 256, 8, 2, 0, 0, 0)
    assert chunks[2][1] == b""
    decoder = zlib.decompressobj()
    pixels = decoder.decompress(chunks[1][1], 256 * 769 + 1)
    assert decoder.eof and not decoder.unused_data and not decoder.unconsumed_tail
    expected = bytearray()
    for y in range(256):
        expected.append(0)
        for x in range(256):
            expected.extend((x ^ y, y, x))
    assert pixels == expected


def resources(exe):
    ready = note("notifications/initialized")
    for modern in [False, True]:
        start, params = ([], {"_meta": META}) if modern else ([initialize(), ready], {})
        trim = 0 if modern else 1
        read = lambda i, **p: rpc(i + 30, "resources/read", uri=URIS[i], **p, **params)
        frames = [rpc(1, "resources/list", **params), rpc(2, "resources/templates/list", **params)]
        frames += [rpc(3, "resources/read", uri="file:///DO_NOT_ECHO", **params),
                   rpc(4, "resources/read", uri=URIS[4] + "?q=DO_NOT_ECHO", **params),
                   rpc(5, "resources/read", **params), read(4, id="DO_NOT_ECHO"),
                   rpc(6, "resources/list", cursor="DO_NOT_ECHO", **params),
                   rpc(7, "tools/call", name=NAMES[4], arguments={"id": "DO_NOT_ECHO"}, **params),
                   wire({"jsonrpc": "2.0", "method": "resources/read", "params": {"uri": URIS[4], **params}}),
                   wire({"jsonrpc": "2.0", "method": "tools/call", "params": {"name": NAMES[4], **params}})]
        rows = exchange([exe, "noreads"], start + frames)[trim:]
        assert len(rows) == 8
        resources = rows[0]["result"]["resources"]
        assert [(r["name"], r["uri"], r["mimeType"]) for r in resources] == [
            (name, uri, "image/png" if uri == URIS[5] else "application/json") for name, uri in zip(NAMES, URIS)]
        assert rows[1]["result"]["resourceTemplates"] == []
        assert [r["error"]["code"] for r in rows[2:7]] == [-32002, -32002, -32602, -32602, -32602]
        assert rows[-1]["result"]["isError"]
        pairs = [part for i in range(4) for part in (call(i, **params), read(i))]
        rows = exchange([exe, "live"], start + pairs + [call(4, **params), read(4)])[trim:]
        assert len(rows) == 10
        for i in range(4):
            value = tool_value(rows[2*i]["result"], i)
            payload = rows[2*i+1]["result"]
            if modern:
                assert payload["cacheScope"] == "private" and payload["ttlMs"] == 0
            item, = payload["contents"]
            assert item["uri"] == URIS[i] and item["mimeType"] == "application/json"
            assert json.loads(item["text"]) == value
        assert rows[-2]["result"]["isError"] and rows[-1]["error"]["code"] == -32002
        expected = {"schemaVersion": 1, "text": "Daste sample 测试\nGuest prose."}
        rows = exchange([exe, "selection"], start + [call(4, **params), read(4)])[trim:]
        assert tool_value(rows[0]["result"], 4) == expected
        assert rows[1]["error"]["code"] == -32002
        rows = exchange([exe, "selection"], start + [read(4), call(4, **params)])[trim:]
        assert json.loads(rows[0]["result"]["contents"][0]["text"]) == expected
        assert rows[1]["result"]["isError"] and "structuredContent" not in rows[1]["result"]
        # Preview-only response ceiling. Do not raise the normal JSON request
        # budget, diagnostic output cap or enable a second representation.
        rows = exchange([exe, "image"], start + [call(5, **params), read(5)], max_line=288*1024)[trim:]
        image, = rows[0]["result"]["content"]
        assert set(image) == {"type", "mimeType", "data"} and image["type"] == "image" and image["mimeType"] == "image/png"
        assert rows[0]["result"]["structuredContent"] == {
            "schemaVersion": 1, "width": 256, "height": 256, "preview": True, "mimeType": "image/png"}
        assert rows[1]["error"]["code"] == -32002
        verify_image(image["data"])
        rows = exchange([exe, "image"], start + [read(5), call(5, **params)], max_line=288*1024)[trim:]
        assert rows[0]["result"]["contents"] == [{"uri": URIS[5], "mimeType": "image/png", "blob": image["data"]}]
        assert rows[1]["result"]["isError"]
        rows = exchange([exe, "noreads"], start + [
            rpc(8, "tools/call", name=NAMES[5], arguments={"region": "DO_NOT_ECHO"}, **params),
            read(5, screen="DO_NOT_ECHO"), read(5, path="DO_NOT_ECHO"),
            rpc(9, "resources/read", uri="daste://screenshot/current", **params)])[trim:]
        assert rows[0]["result"]["isError"] and [r["error"]["code"] for r in rows[1:]] == [-32602, -32602, -32002]
    print("MCP shared tool/resource values, closed URIs and one-shot synthetic confirmation PASS")


def snapshot(command, mode, hosted=False):
    ready = note("notifications/initialized")
    rows = exchange(command, [initialize(), ready, call(1), call(2), call(3)], hosted=hosted)
    assert [r["id"] for r in rows] == [1, 11, 12, 13]
    status = tool_value(rows[1]["result"], 1)
    if mode in ("live", "unknown"):
        if status["bridge"] != "live" and hosted:
            return False
        assert status["bridge"] == "live" and status["host"] == "running"
        health = tool_value(rows[2]["result"], 2)
        perf = tool_value(rows[3]["result"], 3)
        assert all(0 <= d["ageMs"] <= 2500 for d in (status, health, perf))
        assert set(health) == (FIELDS[2] if health["syncKnown"] else
                               {"schemaVersion", "ageMs", "listener", "listenerRestarts", "syncKnown"})
        assert set(perf) == (FIELDS[3] if perf["processKnown"] else
                             {"schemaVersion", "ageMs", "uptimeSeconds", "processKnown"})
        if hosted:
            assert health["listener"] == "running" and status["trayVisible"] is True
            marker = Path(command[0]).with_name("Daste-version.txt").read_text(encoding="ascii").strip()
            assert status["hostVersion"] > 0 and marker == f'DASTE-STANDALONE {status["hostVersion"]}'
            assert perf["processKnown"] and perf["handles"] > 0 and perf["privateMiB"] > 0
        else:
            assert health["listener"] == "paused" and health["listenerRestarts"] == 1
            assert perf["uptimeSeconds"] == 123
            assert health["syncKnown"] == perf["processKnown"] == (mode == "live")
    else:
        expected = "unavailable" if mode in ("absent", "disabled") else mode
        assert status == {"schemaVersion": 1, "bridge": expected}
        assert all(r["result"]["isError"] and "structuredContent" not in r["result"] for r in rows[2:])
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["fixture", "packaged", "live", "disabled"])
    ap.add_argument("executable", type=Path)
    a = ap.parse_args()
    exe = str(a.executable.resolve(strict=True))
    if a.mode == "fixture":
        protocol([exe, "noreads"])
        resources(exe)
        # Mixed valid/malformed stream, single process, no host or extra replies.
        mixed = [part for i in range(1024) for part in
                 (b'{"partial":\n', rpc(i, "ping"), note("tools/call"))]
        rows = exchange([exe, "noreads"], mixed)
        assert len(rows) == 2048
        for i in range(1024):
            assert rows[2*i]["error"]["code"] == -32700
            assert rows[2*i+1] == {"jsonrpc": "2.0", "id": i, "result": {}}
        for mode in ("live", "unknown", "absent", "stale", "denied", "invalid"):
            assert snapshot([exe, mode], mode)
    elif a.mode == "packaged":
        protocol([exe, "--mcp-stdio"])
        if os.environ.get("GITHUB_ACTIONS") == "true" and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted":
            assert snapshot([exe, "--mcp-stdio"], "absent", hosted=True)
        for args in (["--mcp-stdio", "--fresh"], ["--mcp-diagnostics", "--mcp-stdio"],
                     ["--mcp-stdio=x"], ["--mcp-stdio", "--profile-dir", "bad"]):
            result = subprocess.run([exe, *args], input=b"", capture_output=True, timeout=8)
            assert result.returncode == 64 and not result.stdout and not result.stderr
    else:
        if os.name != "nt" or os.environ.get("GITHUB_ACTIONS") != "true" or \
           os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted" or os.environ.get("DASTE_CI_BINARY_PARITY") != "1":
            raise RuntimeError("Requires the hosted, synthetic Windows replay")
        deadline = time.monotonic() + 12
        while not snapshot([exe, "--mcp-stdio"], a.mode, hosted=True):
            if time.monotonic() >= deadline:
                raise RuntimeError("No live opt-in kernel snapshot")
            time.sleep(0.25)
    print("MCP", a.mode, "PASS")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Assertions required; do not use python -O")
    main()
