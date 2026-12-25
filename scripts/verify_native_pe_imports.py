"""Dependency gate for the independent x64 PE: inspect normal and delay imports."""
import pathlib
import struct
import sys

def imports(path):
    data = pathlib.Path(path).read_bytes()
    def u16(p): return struct.unpack_from("<H", data, p)[0]
    def u32(p): return struct.unpack_from("<I", data, p)[0]
    def u64(p): return struct.unpack_from("<Q", data, p)[0]
    if data[:2] != b"MZ": raise ValueError("not PE")
    pe = u32(0x3c)
    if data[pe:pe+4] != b"PE\0\0" or u16(pe+4) != 0x8664:
        raise ValueError("expected x64 PE")
    nsec, optsize = u16(pe+6), u16(pe+20)
    opt = pe+24
    if u16(opt) != 0x20b: raise ValueError("not PE32+")
    imagebase = u64(opt+24)
    dirs = u32(opt+108)
    if dirs < 14 or optsize < 112+14*8: raise ValueError("truncated PE directories")
    sec = opt+optsize
    sections = [(u32(sec+i*40+12), u32(sec+i*40+16), u32(sec+i*40+20)) for i in range(nsec)]
    def offset(rva, count=1):
        for start, size, raw in sections:
            if start <= rva and rva-start+count <= size and raw+rva-start+count <= len(data):
                return raw+rva-start
        raise ValueError(f"unmapped PE RVA {rva:#x}")
    def name(rva):
        pos = offset(rva)
        end = data.find(b"\0",pos,min(pos+260,len(data)))
        if end < 0: raise ValueError("unterminated DLL name")
        return data[pos:end].decode("ascii").lower()
    result=set()
    for entry, stride, field in ((1,20,12),(13,32,4)):
        rva,size=struct.unpack_from("<II",data,opt+112+entry*8)
        if not rva and not size: continue
        if not rva or size < stride or size>1_000_000: raise ValueError("invalid import directory")
        terminated=False
        for i in range(0,size-stride+1,stride):
            at=offset(rva+i,stride)
            record=data[at:at+stride]
            if not any(record):
                terminated=True
                break
            dll=u32(at+field)
            if entry==13 and not (u32(at)&1): dll-=imagebase
            result.add(name(dll))
        if not terminated: raise ValueError("unterminated import descriptor table")
    if not result: raise ValueError("empty PE import set")
    return sorted(result)

if __name__=="__main__":
    names=imports(sys.argv[1])
    print("Direct PE DLL imports:",", ".join(names))
    if {"winsqlite3.dll", "sqlite3.dll", "sqlite3_d.dll", "sqlite3d.dll"}.intersection(names):
        raise SystemExit("Daste must link SQLite statically")
    forbidden=[n for n in names if n.startswith(("mfc","mfcm","ditto","microsoft.windowsappruntime","dasteacrylicbridge","microsoft.ui.composition","microsoft.windowsappsdk")) or n in {"focus.dll","icu_loader.dll","dittoutil.dll"}]
    if forbidden: raise SystemExit("Forbidden compatibility/SDK imports: "+", ".join(forbidden))
