"""Match the installed Daste.exe to its private MSVC debug symbols, without loading either.

https://learn.microsoft.com/windows/win32/debug/pe-format#the-debug-section
https://llvm.org/docs/PDB/MsfFile.html and https://llvm.org/docs/PDB/PdbStream.html
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import uuid


def require(condition, message):
    if not condition:
        raise ValueError(message)


def pe_identity(data):
    """Read the x64 image's CodeView record, not an arbitrary RSDS string."""
    pe, = struct.unpack_from("<I", data, 0x3c)
    require(data[:2] == b"MZ" and data[pe:pe+4] == b"PE\0\0", "bad PE header")
    machine, count, _, _, _, size, _ = struct.unpack_from("<HHIIIHH", data, pe+4)
    opt = pe + 24
    require(machine == 0x8664 and data[opt:opt+2] == b"\x0b\x02", "expected x64 PE32+")
    require(size >= 112 + 7*8 and struct.unpack_from("<I", data, opt+108)[0] >= 7,
            "missing debug directory")
    sections = [struct.unpack_from("<III", data, opt+size+i*40+12) for i in range(count)]

    def offset(rva, length):
        for start, raw_size, raw in sections:
            delta = rva - start
            if 0 <= delta and delta+length <= raw_size and raw+delta+length <= len(data):
                return raw + delta
        raise ValueError("unmapped debug directory RVA")

    rva, length = struct.unpack_from("<II", data, opt+112+6*8)
    require(rva and 0 < length <= 28*256 and length % 28 == 0, "invalid debug directory")
    first = offset(rva, length)
    records = []
    for index in range(first, first+length, 28):
        kind, size, address, pos = struct.unpack_from("<IIII", data, index+12)
        if kind != 2:  # IMAGE_DEBUG_TYPE_CODEVIEW
            continue
        require(size >= 25 and pos+size <= len(data) and data[pos:pos+4] == b"RSDS",
                "invalid CodeView data")
        require(not address or offset(address, size) == pos, "inconsistent CodeView offsets")
        records.append(struct.unpack_from("<16sI", data, pos+4))
    require(len(records) == 1, "expected one CodeView identity")
    return records[0]


def pdb_identity(data):
    """MSF 7: locate stream 1 via the directory; GUID is little-endian on disk."""
    require(data.startswith(b"Microsoft C/C++ MSF 7.00\r\n\x1aDS\0\0\0"), "not an MSF 7 PDB")
    page, _, count, size, _, table = struct.unpack_from("<6I", data, 32)
    require(page in (512, 1024, 2048, 4096, 8192, 16384, 32768) and count*page == len(data),
            "invalid MSF file size")

    def pages(length):
        return 0 if length == 0xffffffff else (length+page-1)//page

    def block(index):
        require(0 < index < count, "MSF block outside file")
        return data[index*page:(index+1)*page]

    require(size >= 20 and 0 < pages(size) <= page//4, "invalid MSF directory size")
    indices = struct.unpack_from(f"<{pages(size)}I", block(table))
    directory = b"".join(block(i) for i in indices)[:size]
    streams, = struct.unpack_from("<I", directory)
    require(4 <= streams <= (size-4)//4, "invalid MSF stream count")
    lengths = struct.unpack_from(f"<{streams}I", directory, 4)
    blocks = [pages(n) for n in lengths]
    pos = 4*(streams+1)
    require(pos+4*sum(blocks) == size, "truncated MSF directory")
    seen = {0, table, *indices}
    require(len(seen) == len(indices)+2, "overlapping MSF directory blocks")
    headers = {}
    for index, n in enumerate(blocks):
        for i in range(n):
            number, = struct.unpack_from("<I", directory, pos)
            pos += 4
            require(number < count and number not in seen, "invalid or repeated PDB stream block")
            seen.add(number)
            if i == 0 and index in (1, 3):
                headers[index] = block(number)
    require(blocks[1] and lengths[1] >= 28 and blocks[3] and lengths[3] >= 64,
            "missing PDB info or DBI stream")
    age, guid = struct.unpack_from("<I16s", headers[1], 8)
    flags, machine = struct.unpack_from("<HH", headers[3], 56)
    require(machine == 0x8664 and not flags & 2, "expected unstripped x64 debug symbols")
    require(age > 0 and any(guid), "empty PDB identity")
    return guid, age


def verify(exe, pdb):
    guid, age = pe_identity(exe)
    require((guid, age) == pdb_identity(pdb), "EXE/PDB GUID or age mismatch")
    return {"guid": str(uuid.UUID(bytes_le=guid)), "age": age,
            "exe_sha256": hashlib.sha256(exe).hexdigest(),
            "pdb_sha256": hashlib.sha256(pdb).hexdigest()}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("pdb", type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.exe.read_bytes(), args.pdb.read_bytes()), sort_keys=True))
    except (ValueError, OSError, struct.error) as exc:
        parser.error(str(exc))
