"""Use only synthetic snapshots in a temporary directory."""
from contextlib import closing
from pathlib import Path
import sqlite3
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from verify_native_import import verify


def execute(path, sql):
    with closing(sqlite3.connect(path)) as db:
        db.executescript(sql)


class ImportCheck(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.old = Path(tmp.name) / "old #1.db"
        self.new = Path(tmp.name) / "new #1.db"
        execute(self.old, """
            CREATE TABLE Main(lID PRIMARY KEY,mText,lDate,bIsGroup,lParentID,lDontAutoDelete,
                clipOrder,clipGroupOrder,stickyClipOrder,stickyClipGroupOrder,CRC,
                lastPasteDate,QuickPasteText,lShortCut,globalShortCut);
            INSERT INTO Main VALUES (10,'分组',1,1,-1,0,1,1,NULL,NULL,0,NULL,NULL,0,0),
                (30,'标题',2,0,10,1,3,4,5,6,9,7,'alias',577,1);
            CREATE TABLE Data(lID PRIMARY KEY,lParentID,strClipBoardFormat,ooData);
            INSERT INTO Data VALUES(50,30,'custom',X'00FF');
            CREATE TABLE CopyBuffers(lID PRIMARY KEY,lClipID,lCopyBuffer);
            INSERT INTO CopyBuffers VALUES(1,30,0),(2,10,0),(3,999,0);
        """)
        execute(self.new, """
            PRAGMA application_id=0x44415354;
            PRAGMA user_version=2;
            CREATE TABLE clips(id PRIMARY KEY,legacy_id,origin,title,captured_ms,is_group,parent_legacy,
                parent_id,favorite,rank,group_rank,pin,group_pin,legacy_crc);
            INSERT INTO clips VALUES(1,10,1,'分组',1000,1,-1,0,0,1,1,-2147483647,-2147483647,0),
                (2,30,1,'标题',2000,0,10,1,1,3,4,5,6,9);
            CREATE TABLE imported_formats(clip_id,ordinal,format_name,bytes);
            INSERT INTO imported_formats VALUES(2,50,'custom',X'00FF');
            CREATE TABLE native_history_shortcuts(clip_id,action,code,global_scope);
            INSERT INTO native_history_shortcuts VALUES(2,0,577,1);
            CREATE TABLE native_clip_usage(clip_id,last_paste_ms,quick_paste);
            INSERT INTO native_clip_usage VALUES(2,7000,'alias');
            CREATE TABLE native_copy_buffers(slot,clip_id);
            INSERT INTO native_copy_buffers VALUES(0,2);
        """)

    def test_equal_and_unchanged(self):
        original = self.old.read_bytes(), self.new.read_bytes()
        result = verify(self.old, self.new)
        self.assertTrue(result["matched"], result)
        self.assertNotIn("alias", str(result))
        self.assertEqual(original, (self.old.read_bytes(), self.new.read_bytes()))

    def test_utf16_and_pending_deletes(self):
        source = self.old.with_name("旧库.db")
        with closing(sqlite3.connect(self.old)) as db:
            execute(source, "PRAGMA encoding='UTF-16le';" + "\n".join(db.iterdump()))
        execute(source, """
            CREATE TABLE MainDeletes(clipID INTEGER, modifiedDate);
            INSERT INTO MainDeletes(clipID) VALUES(30),(40),(40),(NULL);
            INSERT INTO Data VALUES(51,40,'deleted',X'01');
        """)
        result = verify(source, self.new)
        self.assertTrue(result["matched"], result)
        self.assertEqual((result["formats"], result["pending_delete_formats"]), (1, 1))
        execute(self.new, "UPDATE imported_formats SET bytes=X'00FE'")
        self.assertEqual(verify(source, self.new)["differences"]["missing_or_changed_formats"], 1)
        execute(source, "INSERT INTO Data VALUES(52,999,'orphan',X'FF')")
        self.assertEqual(verify(source, self.new)["differences"]["missing_or_changed_formats"], 2)

    def test_same_size_corruption(self):
        execute(self.new, """
            UPDATE imported_formats SET bytes=X'00FE';
            UPDATE native_clip_usage SET quick_paste='Alias';
            UPDATE native_history_shortcuts SET global_scope=0;
            DELETE FROM native_copy_buffers;
        """)
        result = verify(self.old, self.new)
        self.assertFalse(result["matched"])
        self.assertEqual(sum(result["differences"].values()), 4)

    def test_ambiguous_snapshot(self):
        execute(self.new, "UPDATE clips SET legacy_id=NULL WHERE id=2")
        with self.assertRaises(ValueError):
            verify(self.old, self.new)
        with self.assertRaises(ValueError):
            verify(self.old, self.old)
        Path(str(self.old) + "-wal").touch()
        with self.assertRaises(ValueError):
            verify(self.old, self.new)


if __name__ == "__main__":
    unittest.main()
