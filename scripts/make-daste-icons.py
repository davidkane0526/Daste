"""Generate original Daste clipboard-card ICO files using the standard library."""
from pathlib import Path
import math, struct, zlib

def png_chunk(kind, data):
    return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)

def render(n, state):
    accent={"normal":(68,113,222),"paused":(113,124,145),"error":(204,127,50)}[state]
    def rr(x,y,l,t,r,b,rad):
        px=max(l+rad-x,0,x-(r-rad));py=max(t+rad-y,0,y-(b-rad))
        return l<=x<=r and t<=y<=b and px*px+py*py<=rad*rad
    def pixel(x,y):
        if not rr(x,y,2,2,62,62,14):return (0,0,0,0)
        col=(*accent,255)
        if rr(x,y,13,13,43,49,5):col=(170,195,249,255)
        if rr(x,y,23,18,52,53,5):col=(250,252,255,255)
        if rr(x,y,29,27,45,30,1.2) or rr(x,y,29,34,45,37,1.2) or rr(x,y,29,41,40,44,1.2):col=(*accent,255)
        return col
    raw=bytearray()
    for y in range(n):
        raw.append(0)
        for x in range(n):
            samples=[pixel((x+(i+.5)/3)*64/n,(y+(j+.5)/3)*64/n) for j in range(3) for i in range(3)]
            alpha=sum(p[3] for p in samples)
            raw.extend([round(sum(p[k]*p[3] for p in samples)/alpha) if alpha else 0 for k in range(3)]+[round(alpha/9)])
    return b"\x89PNG\r\n\x1a\n"+png_chunk(b"IHDR",struct.pack(">IIBBBBB",n,n,8,6,0,0,0))+png_chunk(b"IDAT",zlib.compress(raw,9))+png_chunk(b"IEND",b"")

def icon(path,state):
    sizes=[16,24,32,48,64,128,256]
    images=[render(n,state) for n in sizes]
    offset=6+16*len(sizes)
    table=bytearray(struct.pack("<HHH",0,1,len(sizes)))
    for n,b in zip(sizes,images):
        table.extend(struct.pack("<BBBBHHII",n%256,n%256,0,0,1,32,len(b),offset));offset+=len(b)
    Path(path).write_bytes(table+b"".join(images))

if __name__=="__main__":
    import sys
    if len(sys.argv)==3 and sys.argv[1]=="--standalone":
        icon(Path(sys.argv[2]),"normal")
        sys.exit(0)
    root=Path(sys.argv[1])
    for name,state in [("Ditto2.ico","normal"),("Ditto2_NoCopyCb.ico","paused"),("Ditto2_NoDb.ico","error")]:
        target=root/"res"/name
        if not target.is_file():raise ValueError("Pinned resource missing")
        icon(target,state)
