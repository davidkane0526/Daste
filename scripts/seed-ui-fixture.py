"""Seed a fresh disposable GitHub Windows runner database only."""
import os, sqlite3, struct, sys, time, zlib
from pathlib import Path

def seed(folder,extra=0,boards=False,visual=False):
    if not 0<=extra<=100: raise ValueError('Invalid fixture size')
    root=Path(os.environ["RUNNER_TEMP"]).resolve()
    folder=Path(folder).resolve()
    if folder.parent!=root or not folder.name.startswith("daste-panel-smoke-") or not (folder/"portable").is_file():
        raise ValueError("Expected disposable runner profile")
    files=list(folder.glob("Ditto*.db"))
    if len(files)!=1 or files[0].is_symlink():
        raise ValueError("Expected one fresh local Ditto database")
    db=sqlite3.connect(files[0].as_uri()+"?mode=rw",uri=True)
    try:
        with db:
            if db.execute("SELECT count(*) FROM Main").fetchone()[0] or db.execute("SELECT count(*) FROM Data").fetchone()[0]:
                raise ValueError("Expected empty database; refusing to capture unexpected history")
            now=int(time.time())
            def clip(text,fmt,payload,favorite=False):
                row=db.execute("INSERT INTO Main(lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,globalShortCut,lastPasteDate,stickyClipOrder,stickyClipGroupOrder,MoveToGroupShortCut,GlobalMoveToGroupShortCut) VALUES(?,?,0,?,?,0,-1,'',?,0,0,?,-2147483647,-2147483647,0,0)",(now,text,now if favorite else 0,zlib.crc32(payload),now+db.execute("SELECT count(*) FROM Main").fetchone()[0],now))
                db.execute("INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(?,?,?)",(row.lastrowid,fmt,payload))
                return row.lastrowid
            def text(s,favorite=False):clip(s,"CF_UNICODETEXT",(s+"\0").encode("utf-16-le"),favorite)
            text("Design notes\nA native clipboard history built for Windows.")
            text("Meeting notes\nReview the experiment and export figures.",True)
            text("https://example.org/research")
            w,h=120,72
            pixels=bytearray()
            for y in range(h):
                for x in range(w):pixels.extend((min(255,80+x),min(255,90+y*2),min(255,200-x),255))
            dib=struct.pack("<IiiHHIIiiII",40,w,h,1,32,0,len(pixels),0,0,0,0)+pixels
            clip("Illustration - synthetic sample","CF_DIB",dib)
            text("Hello from Daste\nClipboard history, organized at a glance.")
            text("Project checklist\nNative UI\nImage previews\nKeyboard navigation")
            for i in range(extra):
                if i==0 and boards:
                    paths="C:\\DasteFixture\\example.txt\0C:\\DasteFixture\\report.pdf\0\0"
                    drop=struct.pack("<IiiII",20,0,0,0,1)+paths.encode("utf-16-le")
                    clip("Synthetic file preview","CF_HDROP",drop)
                elif visual and i==1: text("def average(values):\n    return sum(values) / len(values)")
                elif visual and i==2: text("\u7814\u7a76\u7b14\u8bb0\n\u53cc\u901a\u9053 PMU \u6d4b\u8bd5\uff0c\u4fdd\u7559\u539f\u59cb\u6570\u636e\u3002")
                elif visual and i==3:
                    clip("Synthetic HTML reading preview","HTML Format",b"Version:1.0\r\n<!--StartFragment--><h2>Research notes</h2><p>First &amp; second<br>Next line</p><ul><li>List item</li></ul><!--EndFragment-->\0")
                elif visual and i==4:
                    rich=br"{\rtf1\ansi{\fonttbl{\f0\fswiss Arial;}}{\colortbl;\red210\green45\blue60;}\pard\f0\fs28 \b Styled heading\b0\par\cf1 Original color\cf0\par Plain paragraph}"+b"\0"
                    ident=clip("Synthetic RTF document preview","Rich Text Format",rich)
                    db.execute("INSERT INTO Data(lParentID,strClipBoardFormat,ooData) VALUES(?,?,?)",(ident,"CF_UNICODETEXT",("Plain fallback sentinel\0").encode("utf-16-le")))
                else: text("Synthetic page record %03d"%i)
            assert db.execute("SELECT count(*) FROM Main").fetchone()[0]==6+extra
            if visual:
                # Put diverse REAL stored fixture formats on first page without adding records.
                # Keep all original sort keys unique, move chosen fixtures to the front.
                chosen=[]
                for prefix in ("Illustration - synthetic sample","https://example.org/research","def average(","\u7814\u7a76\u7b14\u8bb0","Synthetic file preview","Design notes"):
                    row=db.execute("SELECT lID FROM Main WHERE mText LIKE ? AND bIsGroup=0",(prefix+"%",)).fetchone()
                    if row: chosen.append(row[0])
                ids=[r[0] for r in db.execute("SELECT lID FROM Main WHERE bIsGroup=0 ORDER BY clipOrder DESC,lID DESC")]
                ranked=chosen+[x for x in ids if x not in chosen]
                assert len(ranked)==len(set(ranked))==6+extra
                for rank,ident in enumerate(reversed(ranked)):
                    db.execute("UPDATE Main SET clipOrder=? WHERE lID=?",(now+rank,ident))
            if boards:
                for name in ("A Research", "Z Empty"):
                    group=db.execute("INSERT INTO Main(lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,globalShortCut,lastPasteDate,stickyClipOrder,stickyClipGroupOrder,MoveToGroupShortCut,GlobalMoveToGroupShortCut) VALUES(?,?,0,0,0,1,-1,'',?,0,0,?,-2147483647,-2147483647,0,0)",(now,name,now,now)).lastrowid
                    if name=="A Research":
                        changed=db.execute("UPDATE Main SET lParentID=?,clipGroupOrder=1 WHERE mText LIKE 'Meeting notes%' AND bIsGroup=0",(group,)).rowcount
                        assert changed==1
                assert db.execute("SELECT count(*) FROM Main WHERE bIsGroup=1").fetchone()[0]==2
    finally:
        db.close()

def pin_existing(folder):
    root=Path(os.environ["RUNNER_TEMP"]).resolve()
    folder=Path(folder).resolve()
    if folder.parent!=root or not folder.name.startswith("daste-panel-smoke-") or not (folder/"portable").is_file():raise ValueError("Disposable fixture only")
    files=list(folder.glob("Ditto*.db"))
    if len(files)!=1 or files[0].is_symlink():raise ValueError("Expected one disposable DB")
    with sqlite3.connect(files[0].as_uri()+"?mode=rw",uri=True) as db:
        count=db.execute("SELECT count(*) FROM Main WHERE bIsGroup=0").fetchone()[0]
        if not 60<=count<=61:raise ValueError("Unexpected fixture record count")
        if db.execute("SELECT count(*) FROM Main WHERE stickyClipOrder<>-2147483647 AND bIsGroup=0").fetchone()[0]:raise ValueError("Unexpected existing pin")
        changed=db.execute("UPDATE Main SET stickyClipOrder=100 WHERE bIsGroup=0 AND mText LIKE 'Design notes%'").rowcount
        if changed!=1:raise ValueError("Expected one fixture pin")
    print(count)

def pin_second(folder):
    root=Path(os.environ["RUNNER_TEMP"]).resolve()
    folder=Path(folder).resolve()
    if folder.parent!=root or not folder.name.startswith("daste-panel-smoke-") or not (folder/"portable").is_file():raise ValueError("Disposable fixture only")
    files=list(folder.glob("Ditto*.db"))
    if len(files)!=1 or files[0].is_symlink():raise ValueError("Expected one disposable DB")
    with sqlite3.connect(files[0].as_uri()+"?mode=rw",uri=True) as db:
        if db.execute("SELECT count(*) FROM Main WHERE stickyClipOrder<>-2147483647 AND bIsGroup=0").fetchone()[0]!=1:raise ValueError("Expected original single fixture pin")
        changed=db.execute("UPDATE Main SET stickyClipOrder=200 WHERE bIsGroup=0 AND lParentID=-1 AND mText LIKE 'Hello from Daste%'").rowcount
        if changed!=1:raise ValueError("Expected second root fixture pin")

def preview_failure_fixture(folder,ident,token,mode):
    root=Path(os.environ["RUNNER_TEMP"]).resolve()
    folder=Path(folder).resolve()
    if folder.parent!=root or not folder.name.startswith("daste-panel-smoke-") or not (folder/"portable").is_file():raise ValueError("Disposable fixture only")
    if not token.startswith("Daste-live-fixture-") or len(token)!=len("Daste-live-fixture-")+32 or any(c not in "0123456789abcdef" for c in token[-32:]):raise ValueError("Invalid synthetic edit token")
    files=list(folder.glob("Ditto*.db"))
    if len(files)!=1 or files[0].is_symlink() or ident<=0:raise ValueError("Expected one disposable DB and positive clip id")
    original=(token+"-edited"+"\0").encode("utf-16-le")
    changed=(token+"-external"+"\0").encode("utf-16-le")
    with sqlite3.connect(files[0].as_uri()+"?mode=rw",uri=True,timeout=5) as db:
        row=db.execute("SELECT mText,CRC FROM Main WHERE lID=? AND bIsGroup=0",(ident,)).fetchone()
        if not row or row[0]!=token+"-edited":raise ValueError("Not the isolated edited clip")
        data=db.execute("SELECT lID,ooData FROM Data WHERE lParentID=? AND strClipBoardFormat='CF_UNICODETEXT'",(ident,)).fetchall()
        if len(data)!=1 or data[0][1]!=(changed if mode=="restore-conflict" else original):raise ValueError("Unexpected synthetic payload")
        if db.execute("SELECT count(*) FROM Main WHERE mText=?",( "[Daste backup] "+token+"-edited",)).fetchone()[0]:raise ValueError("Failed overwrite left an unexpected recovery row")
        if mode=="conflict":
            db.execute("UPDATE Data SET ooData=? WHERE lID=?",(changed,data[0][0]))
        elif mode=="restore-conflict":
            db.execute("UPDATE Data SET ooData=? WHERE lID=?",(original,data[0][0]))
        elif mode=="arm-rollback":
            # Abort after the recovery copy and source delete, during actual
            # replacement of this record only. No production fault switch.
            db.execute("CREATE TRIGGER daste_fixture_reject_preview BEFORE INSERT ON Data WHEN NEW.lParentID="+str(int(ident))+" BEGIN SELECT RAISE(ABORT,'synthetic overwrite failure'); END")
        elif mode=="verify-rollback":
            if not db.execute("SELECT 1 FROM sqlite_master WHERE type='trigger' AND name='daste_fixture_reject_preview'").fetchone():raise ValueError("Fault trigger missing")
            db.execute("DROP TRIGGER daste_fixture_reject_preview")
        else:raise ValueError("Unknown failure fixture mode")
        if db.execute("SELECT CRC FROM Main WHERE lID=?",(ident,)).fetchone()[0]!=row[1]:raise ValueError("Unexpected CRC mutation")
    print("PASS: isolated preview failure fixture "+mode)

def cleanup_preview_edit(folder,ident,token,backup):
    root=Path(os.environ["RUNNER_TEMP"]).resolve()
    folder=Path(folder).resolve()
    if folder.parent!=root or not folder.name.startswith("daste-panel-smoke-") or not (folder/"portable").is_file():raise ValueError("Disposable fixture only")
    if not token.startswith("Daste-live-fixture-") or len(token)!=len("Daste-live-fixture-")+32 or any(c not in "0123456789abcdef" for c in token[-32:]):raise ValueError("Invalid synthetic edit token")
    files=list(folder.glob("Ditto*.db"))
    if len(files)!=1 or files[0].is_symlink():raise ValueError("Expected one disposable DB")
    with sqlite3.connect(files[0].as_uri()+"?mode=rw",uri=True) as db:
        original=db.execute("SELECT lID FROM Main WHERE bIsGroup=0 AND mText=?",(token,)).fetchall()
        edited=db.execute("SELECT lID FROM Main WHERE bIsGroup=0 AND mText=?",(token+"-overwritten",)).fetchall()
        recovered=db.execute("SELECT lID,lDontAutoDelete,stickyClipOrder,lShortCut FROM Main WHERE bIsGroup=0 AND mText=?",("[Daste backup] "+token+"-edited",)).fetchall()
        if len(original)!=1 or edited!=[(ident,)] or len(recovered)!=1 or recovered[0][0]!=backup or recovered[0][1]<=0 or recovered[0][2]!=-2147483647 or recovered[0][3]!=0 or len({original[0][0],ident,backup})!=3:raise ValueError("Original, edited and recovery identities mismatch")
        for clip_id,value in ((original[0][0],token),(ident,token+"-overwritten"),(backup,token+"-edited")):
            rows=db.execute("SELECT ooData FROM Data WHERE lParentID=? AND strClipBoardFormat='CF_UNICODETEXT'",(clip_id,)).fetchall()
            if len(rows)!=1 or rows[0][0].decode("utf-16-le").rstrip("\x00")!=value:raise ValueError("Saved Unicode payload does not match expected text")
        hidden=db.execute("SELECT lID FROM Main WHERE bIsGroup=0 AND mText=?",(token+"-hidden",)).fetchall()
        if len(hidden)!=1 or hidden[0][0] in {original[0][0],ident,backup}:raise ValueError("Hidden capture identity mismatch")
        hidden_id=hidden[0][0]
        rows=db.execute("SELECT ooData FROM Data WHERE lParentID=? AND strClipBoardFormat='CF_UNICODETEXT'",(hidden_id,)).fetchall()
        if len(rows)!=1 or rows[0][0].decode("utf-16-le").rstrip("\x00")!=token+"-hidden":raise ValueError("Hidden capture payload mismatch")
        for clip_id,desc in ((ident,token+"-overwritten"),(backup,"[Daste backup] "+token+"-edited"),(hidden_id,token+"-hidden")):
            db.execute("DELETE FROM Data WHERE lParentID=?",(clip_id,))
            if db.execute("DELETE FROM Main WHERE lID=? AND mText=?",(clip_id,desc)).rowcount!=1:raise ValueError("Could not remove isolated test record")
    print("PASS: original, overwritten and protected recovery Unicode payloads verified; only synthetic new records removed")

if __name__=="__main__":
    if len(sys.argv)>2 and sys.argv[2]=="--cleanup-preview-edit":cleanup_preview_edit(sys.argv[1],int(sys.argv[3]),sys.argv[4],int(sys.argv[5]))
    elif len(sys.argv)>2 and sys.argv[2]=="--preview-failure":preview_failure_fixture(sys.argv[1],int(sys.argv[3]),sys.argv[4],sys.argv[5])
    elif len(sys.argv)>2 and sys.argv[2]=="--pin-second":pin_second(sys.argv[1])
    elif len(sys.argv)>2 and sys.argv[2]=="--pin-existing":pin_existing(sys.argv[1])
    else:seed(sys.argv[1],int(sys.argv[2]) if len(sys.argv)>2 else 0,len(sys.argv)>3 and sys.argv[3]=="boards",len(sys.argv)>4 and sys.argv[4]=="visual")
