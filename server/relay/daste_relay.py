#!/usr/bin/env python3
"""Daste relay: a blind TCP rendezvous for two Daste devices.

Both computers dial out to this server. After an HMAC-authenticated
preamble, the relay joins the two sockets and copies bytes in both
directions. The bytes are Daste's own mutually pinned TLS session, so the
relay never sees clipboard plaintext and cannot impersonate a device.

Protocol (ASCII lines, LF terminated, before pairing):
  client -> relay  DASTE-RELAY/1
  relay  -> client NONCE <64 lowercase hex>
  client -> relay  <L|C> <room: 64 hex> <mac: 64 hex>
       mac = HMAC-SHA256(key, "DASTE-RELAY/1|" + nonce + "|" + role + "|" + room)
       key = the 64-character access key as ASCII bytes
  relay  -> client "." keepalive bytes while a listener (L) waits
  relay  -> both   PAIRED          then raw bytes in both directions

A connector (C) waits up to CONNECT_WAIT seconds for the listener of its
room. A newer listener for the same room replaces an older one.
Standard library only (Python 3.8+).
"""
import argparse
import asyncio
import hashlib
import hmac
import logging
import os
import re
import secrets
import signal
import sys
import time

MAGIC = b"DASTE-RELAY/1"
HEX64 = re.compile(rb"^[0-9a-f]{64}$")
HANDSHAKE_TIMEOUT = 10.0
CONNECT_WAIT = 3.0
KEEPALIVE = 20.0
IDLE_TIMEOUT = 600.0
MAX_CONNECTIONS = 256
MAX_PER_ADDRESS = 32
LINE_LIMIT = 200
CHUNK = 64 * 1024

log = logging.getLogger("daste-relay")


def mac_for(key: bytes, nonce: str, role: str, room: str) -> str:
    message = ("DASTE-RELAY/1|" + nonce + "|" + role + "|" + room).encode("ascii")
    return hmac.new(key, message, hashlib.sha256).hexdigest()


def load_key(path: str) -> bytes:
    with open(path, "rb") as f:
        key = f.read().strip()
    if not HEX64.match(key):
        raise ValueError("access key must be 64 lowercase hex characters")
    return key


class Waiting:
    def __init__(self, writer, reader):
        self.writer = writer
        self.reader = reader
        self.partner = asyncio.get_running_loop().create_future()
        self.closed = None


class Relay:
    def __init__(self, key: bytes):
        self.key = key
        self.rooms = {}
        self.arrivals = {}
        self.active = 0
        self.per_address = {}
        self.pairs = 0

    async def handle(self, reader, writer):
        peer = writer.get_extra_info("peername")
        address = peer[0] if peer else "?"
        if self.active >= MAX_CONNECTIONS or self.per_address.get(address, 0) >= MAX_PER_ADDRESS:
            writer.close()
            return
        self.active += 1
        self.per_address[address] = self.per_address.get(address, 0) + 1
        handed_off = False
        try:
            handed_off = await self.session(reader, writer, address)
        except (asyncio.TimeoutError, ConnectionError, asyncio.IncompleteReadError, ValueError):
            pass
        except Exception:  # never let one client stop the relay
            log.exception("unexpected error")
        finally:
            self.active -= 1
            left = self.per_address.get(address, 1) - 1
            if left:
                self.per_address[address] = left
            else:
                self.per_address.pop(address, None)
            if not handed_off:
                writer.close()

    async def readline(self, reader):
        line = await reader.readuntil(b"\n")
        if len(line) > LINE_LIMIT:
            raise ValueError("line too long")
        return line[:-1]

    async def session(self, reader, writer, address):
        end = time.monotonic() + HANDSHAKE_TIMEOUT
        left = lambda: max(0.1, end - time.monotonic())
        if await asyncio.wait_for(self.readline(reader), left()) != MAGIC:
            return False
        nonce = secrets.token_hex(32)
        writer.write(b"NONCE " + nonce.encode() + b"\n")
        await asyncio.wait_for(writer.drain(), left())
        parts = (await asyncio.wait_for(self.readline(reader), left())).split(b" ")
        if len(parts) != 3 or parts[0] not in (b"L", b"C") or not HEX64.match(parts[1]) or not HEX64.match(parts[2]):
            return False
        role, room, mac = (p.decode("ascii") for p in parts)
        if not hmac.compare_digest(mac_for(self.key, nonce, role, room), mac):
            log.warning("rejected bad access key from %s", address)
            writer.write(b"DENIED\n")
            await asyncio.wait_for(writer.drain(), left())
            return False
        # Dot is the existing keepalive token; old clients already skip it.
        writer.write(b".")
        await asyncio.wait_for(writer.drain(), left())
        if role == "L":
            return await self.listen(reader, writer, room, address)
        return await self.connect(reader, writer, room, address)

    async def listen(self, reader, writer, room, address):
        old = self.rooms.get(room)
        if old and not old.partner.done():
            old.partner.cancel()
        mine = Waiting(writer, reader)
        self.rooms[room] = mine
        arrived = self.arrivals.get(room)
        if arrived and not arrived.done():
            arrived.set_result(None)
        log.info("listener waiting room=%s from %s", room[:8], address)
        closed = mine.closed = asyncio.ensure_future(reader.read(1))  # silent until PAIRED
        try:
            while True:
                done, _ = await asyncio.wait({mine.partner, closed}, timeout=KEEPALIVE,
                                             return_when=asyncio.FIRST_COMPLETED)
                if mine.partner in done:
                    if mine.partner.cancelled():
                        return False  # replaced by a newer listener
                    return True  # the connector side owns both sockets now
                if closed in done:
                    return False  # closed, or spoke out of turn
                writer.write(b".")
                await asyncio.wait_for(writer.drain(), KEEPALIVE)
        finally:
            if closed.done() and not closed.cancelled():
                closed.exception()  # retrieve; a reset here is ordinary
            elif not closed.done():
                closed.cancel()
                try:
                    await closed
                except (asyncio.CancelledError, Exception):
                    pass
            if self.rooms.get(room) is mine:
                del self.rooms[room]

    async def connect(self, reader, writer, room, address):
        end = time.monotonic() + CONNECT_WAIT
        while True:
            listener = self.rooms.get(room)
            if listener and not listener.partner.done() and not (listener.closed and listener.closed.done()):
                break
            remaining = end - time.monotonic()
            if remaining <= 0:
                writer.write(b"NO_PEER\n")
                await writer.drain()
                return False
            arrived = self.arrivals.get(room)
            if arrived is None or arrived.done():
                arrived = asyncio.get_running_loop().create_future()
                self.arrivals[room] = arrived
            try:
                await asyncio.wait_for(asyncio.shield(arrived), remaining)
            except asyncio.TimeoutError:
                writer.write(b"NO_PEER\n")
                await writer.drain()
                return False
            finally:
                if self.arrivals.get(room) is arrived and arrived.done():
                    del self.arrivals[room]
        del self.rooms[room]
        listener.partner.set_result(None)
        if listener.closed is not None and not listener.closed.done():
            listener.closed.cancel()
            try:
                await listener.closed
            except (asyncio.CancelledError, Exception):
                pass
        self.pairs += 1
        log.info("paired room=%s connector %s (total pairs %d)", room[:8], address, self.pairs)
        for w in (listener.writer, writer):
            w.write(b"PAIRED\n")
        try:
            await asyncio.gather(listener.writer.drain(), writer.drain())
            await asyncio.gather(
                pipe(reader, listener.writer),
                pipe(listener.reader, writer),
            )
        finally:
            listener.writer.close()
            writer.close()
        return True


async def pipe(reader, writer):
    try:
        while True:
            data = await asyncio.wait_for(reader.read(CHUNK), IDLE_TIMEOUT)
            if not data:
                break
            writer.write(data)
            await writer.drain()
    except (asyncio.TimeoutError, ConnectionError):
        pass
    finally:
        try:
            writer.close()
        except Exception:
            pass


async def serve(host, port, key, ready=None, test_stop_file=None):
    relay = Relay(key)
    # Keep both sockets tracked even after a listener hands ownership to
    # its connector. Newer asyncio versions wait for accepted transports
    # in Server.wait_closed(), not just the listening socket.
    clients = set()
    tasks = set()
    stopping = False

    async def run_client(reader, writer):
        try:
            await relay.handle(reader, writer)
            await writer.wait_closed()
        except (ConnectionError, OSError):
            pass
        finally:
            clients.discard(writer)
            writer.close()

    def accepted(reader, writer):
        if stopping:
            writer.transport.abort()
            return
        clients.add(writer)
        task = asyncio.create_task(run_client(reader, writer))
        tasks.add(task)
        task.add_done_callback(tasks.discard)

    # Reuse only for isolated loopback restart fixtures, never public listeners.
    server = await asyncio.start_server(accepted, host, port, limit=LINE_LIMIT * 2,
                                        reuse_address=True if test_stop_file else None)
    bound = server.sockets[0].getsockname()[1]
    log.info("Daste relay listening on %s:%d", host, bound)
    if ready is not None:
        ready(bound)
    stop = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig in (getattr(signal, "SIGINT", None), getattr(signal, "SIGTERM", None)):
        if sig is not None:
            try:
                loop.add_signal_handler(sig, stop.set)
            except (NotImplementedError, RuntimeError):
                pass
    try:
        if test_stop_file:
            while not stop.is_set() and not os.path.exists(test_stop_file):
                await asyncio.sleep(0.05)
        else:
            await stop.wait()
    finally:
        # Stop accepting first, then abort every active transport (including
        # idle paired streams), then cancel handlers. Waiting for server
        # closure before closing clients deadlocks on Python 3.13+.
        stopping = True
        server.close()
        for writer in tuple(clients):
            writer.transport.abort()
        pending = tuple(tasks)
        for task in pending:
            task.cancel()
        if pending:
            await asyncio.gather(*pending, return_exceptions=True)
        await server.wait_closed()


def main(argv=None):
    parser = argparse.ArgumentParser(description="Daste relay server")
    parser.add_argument("--host", default="0.0.0.0", help="address to listen on (default 0.0.0.0)")
    parser.add_argument("--port", type=int, default=7443, help="TCP port (default 7443)")
    parser.add_argument("--key-file", default="/etc/daste-relay/key", help="file holding the 64-hex access key")
    parser.add_argument("--new-key", action="store_true", help="print a new random access key and exit")
    parser.add_argument("--port-file", help="write the bound port here once listening (tests)")
    parser.add_argument("--test-stop-file", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    if args.test_stop_file and (args.host != "127.0.0.1" or not args.port_file):
        parser.error("test shutdown is restricted to loopback with a readiness file")
    if args.new_key:
        print(secrets.token_hex(32))
        return 0
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    try:
        key = load_key(args.key_file)
    except (OSError, ValueError) as error:
        print("Cannot read access key: %s" % error, file=sys.stderr)
        return 2

    def ready(port):
        if args.port_file:
            tmp = args.port_file + ".tmp"
            with open(tmp, "w") as f:
                f.write(str(port))
            os.replace(tmp, args.port_file)

    try:
        asyncio.run(serve(args.host, args.port, key, ready, args.test_stop_file))
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
