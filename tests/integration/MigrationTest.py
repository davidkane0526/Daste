import pathlib
import sqlite3
import sys
import tempfile

sql = pathlib.Path(sys.argv[1]).read_text(encoding='utf-8')
with tempfile.TemporaryDirectory() as root:
    path = pathlib.Path(root) / 'fixture.db'
    db = sqlite3.connect(path)
    db.executescript("CREATE TABLE Main(lID INTEGER PRIMARY KEY,mText TEXT); INSERT INTO Main VALUES(1,'fixture'); CREATE TABLE Data(lParentID INTEGER,ooData BLOB); INSERT INTO Data VALUES(1,X'0102'); CREATE TABLE Types(TypeText TEXT);")
    db.execute('PRAGMA foreign_keys=ON')
    db.executescript(sql)
    db.executescript(sql)
    assert db.execute('SELECT version FROM dk_schema_version').fetchall() == [(1,)]
    assert db.execute('SELECT * FROM Main').fetchall() == [(1,'fixture')]
    assert db.execute('SELECT * FROM Data').fetchall() == [(1,b'\x01\x02')]
    db.execute("INSERT INTO dk_devices VALUES('peer','Fixture','fingerprint',0)")
    db.execute("INSERT INTO dk_sync_events VALUES('event','origin',1,'clip',4,1)")
    db.execute("INSERT INTO dk_sync_outbox(peer_id,event_uuid) VALUES('peer','event')")
    db.commit()
    db.close()
    db = sqlite3.connect(path)
    db.execute('PRAGMA foreign_keys=ON')
    assert db.execute('SELECT peer_id,event_uuid FROM dk_sync_outbox').fetchall() == [('peer','event')]
    for statement in ["INSERT INTO dk_sync_events VALUES('other','origin',1,'clip',4,2)", "INSERT INTO dk_sync_outbox(peer_id,event_uuid) VALUES('peer','missing')"]:
        try:
            db.execute(statement)
        except sqlite3.IntegrityError:
            db.rollback()
        else:
            raise AssertionError('invalid row accepted')
    db.close()
    db = sqlite3.connect(':memory:')
    try:
        db.executescript(sql.replace('COMMIT;', 'SELECT * FROM missing_table; COMMIT;'))
    except sqlite3.OperationalError:
        db.rollback()
    else:
        raise AssertionError('expected migration failure')
    assert db.execute("SELECT name FROM sqlite_master WHERE name LIKE 'dk_%'").fetchall() == []
    db.close()
print('migration fixture: PASS')
