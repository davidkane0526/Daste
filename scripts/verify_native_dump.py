"""Check Daste's disposable Windows crash fixtures without printing dump data."""
from pathlib import Path
import re
import struct
import sys


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def verify(log, dump, codes, source, worker=False):
    # MINIDUMP_HEADER and MINIDUMP_DIRECTORY use little-endian 32-bit RVAs.
    require(len(dump) >= 32 and dump[:4] == b"MDMP", "invalid minidump signature")
    count, directory = struct.unpack_from("<II", dump, 8)
    require(0 < count <= (len(dump) - directory) // 12, "invalid stream directory")
    streams = {}
    for index in range(count):
        kind, size, offset = struct.unpack_from("<III", dump, directory + 12 * index)
        if kind in (3, 6):  # ThreadListStream, ExceptionStream
            require(kind not in streams and size <= len(dump) - offset, "invalid stream range")
            streams[kind] = memoryview(dump)[offset:offset + size]
    require(3 in streams and 6 in streams, "missing thread or exception stream")
    exception = streams[6]
    require(len(exception) >= 168, "truncated exception record")
    tid, actual = struct.unpack_from("<I4xI", exception)
    require(actual in codes, "wrong exception code")
    code = actual
    require(struct.unpack_from("<Q", exception, 24)[0] != 0, "missing fault address")
    size, offset = struct.unpack_from("<II", exception, 160)
    require(0 < size <= len(dump) - offset and offset > 0, "missing exception context")
    threads = streams[3]
    require(len(threads) >= 4, "truncated thread count")
    total = struct.unpack_from("<I", threads)[0]
    require(0 < total <= (len(threads) - 4) // 48, "invalid thread list")
    require(any(struct.unpack_from("<I", threads, 4 + 48 * n)[0] == tid for n in range(total)),
            "faulting thread not listed")
    startup = re.search(r" tid=(\d+) startup(?:_alpha)? ", log)
    require(startup and f" tid={tid} unhandled_exception code={code:#010x}" in log,
            "missing or inconsistent exception log")
    require("minidump_written code=0x00000000" in log and "fault_module=" in log
            and " rva=0x" in log, "missing write result or fault location")
    if source:
        require(f"source_commit={source}" in log, "wrong source commit")
    if code == 0xc0000005 or worker:
        require(tid != int(startup[1]) and f" tid={tid} diagnostic_worker_started " in log,
                "worker failure reported on wrong thread")
    else:
        require(tid == int(startup[1]), "wrong main thread")
    if code == 0xe000da57:
        require(f" tid={tid} cpp_terminate " in log, "missing C++ termination event")


if __name__ == "__main__":
    try:
        verify(Path(sys.argv[1]).read_text(encoding="utf-8"), Path(sys.argv[2]).read_bytes(),
               {int(c, 0) for c in sys.argv[3].split(",")}, sys.argv[4],
               len(sys.argv) > 5 and sys.argv[5] == "worker")
    except (ValueError, OSError, IndexError, struct.error) as error:
        sys.exit(f"Diagnostic verification failed: {error}")
