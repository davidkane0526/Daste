import importlib.util
from pathlib import Path
import sqlite3
import sys
import tempfile

spec = importlib.util.spec_from_file_location('snapshot', sys.argv[1])
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
with tempfile.TemporaryDirectory() as root:
    root = Path(root)
    source = root / 'source.db'
    dest = root / 'copy.db'
    db = sqlite3.connect(source)
    db.execute('PRAGMA journal_mode=WAL')
    db.execute('PRAGMA wal_autocheckpoint=0')
    db.executescript("CREATE TABLE Main(lID INTEGER PRIMARY KEY,mText TEXT,bIsGroup INTEGER); CREATE TABLE Data(lParentID INTEGER,strClipBoardFormat TEXT,ooData BLOB); CREATE TABLE Types(TypeText TEXT); INSERT INTO Main VALUES(1,'fixture',0); INSERT INTO Data VALUES(1,'CF_TEXT',X'0102');")
    assert Path(str(source)+'-wal').exists()
    module.migrate_snapshot(source, dest, sys.argv[2])
    with sqlite3.connect(dest) as copy:
        assert copy.execute('SELECT * FROM Main').fetchall() == [(1,'fixture',0)]
        assert copy.execute('SELECT ooData FROM Data').fetchall() == [(bytes([1,2]),)]
        assert copy.execute('SELECT version FROM dk_schema_version').fetchall() == [(1,)]
    copy.close()
    assert db.execute("SELECT name FROM sqlite_master WHERE name LIKE 'dk_%'").fetchall() == []
    try:
        module.migrate_snapshot(source, dest, sys.argv[2])
    except FileExistsError:
        pass
    else:
        raise AssertionError('existing destination overwritten')
    failed = root / 'failed.db'
    invalid = root / 'invalid.sql'
    invalid.write_text('BEGIN; CREATE TABLE dk_invalid(x); SELECT * FROM missing; COMMIT;')
    try:
        module.migrate_snapshot(source, failed, invalid)
    except sqlite3.Error:
        pass
    else:
        raise AssertionError('invalid migration accepted')
    assert not failed.exists()
    try:
        module.migrate_snapshot(dest, failed, sys.argv[2])
    except ValueError:
        pass
    else:
        raise AssertionError('existing Daste schema accepted')
    assert not failed.exists()
    db.close()
print('snapshot fixture: PASS')
