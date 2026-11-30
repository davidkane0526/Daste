"""Create and migrate a new offline snapshot; never modify the source database."""
import argparse
import os
from pathlib import Path
import sqlite3
import time


def migrate_snapshot(source, destination, migration):
    source = Path(source).resolve(strict=True)
    destination = Path(destination).absolute()
    if not source.is_file():
        raise ValueError('Source must be a regular file')
    sql = Path(migration).read_text(encoding='utf-8')
    fd = os.open(destination, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    os.close(fd)
    src = dst = None
    success = False
    try:
        src = sqlite3.connect(source.as_uri() + '?mode=ro', uri=True, timeout=1)
        dst = sqlite3.connect(destination, timeout=1)
        deadline = time.monotonic() + 60

        def progress(status, remaining, total):
            if time.monotonic() >= deadline:
                raise TimeoutError('Snapshot deadline exceeded')

        src.backup(dst, pages=128, progress=progress, sleep=0.05)
        src.close()
        src = None
        required = {'Main': {'lID', 'mText', 'bIsGroup'},
                    'Data': {'lParentID', 'strClipBoardFormat', 'ooData'},
                    'Types': {'TypeText'}}
        for name, columns in required.items():
            actual = {row[1] for row in dst.execute(f'PRAGMA table_info({name})')}
            if not columns <= actual:
                raise ValueError('Unsupported Ditto schema')
        if dst.execute("SELECT 1 FROM sqlite_master WHERE lower(name) GLOB 'dk_*' LIMIT 1").fetchone():
            raise ValueError('Existing Daste schema; upgrade path not supported')
        if dst.execute('PRAGMA quick_check').fetchall() != [('ok',)]:
            raise ValueError('Snapshot integrity check failed')
        dst.execute('PRAGMA foreign_keys=ON')
        dst.executescript(sql)
        if dst.execute('SELECT version FROM dk_schema_version').fetchall() != [(1,)]:
            raise ValueError('Unexpected migration version')
        if dst.execute('PRAGMA foreign_key_check').fetchone():
            raise ValueError('Foreign key check failed')
        if dst.execute('PRAGMA quick_check').fetchall() != [('ok',)]:
            raise ValueError('Migrated snapshot integrity check failed')
        dst.close()
        dst = None
        success = True
    finally:
        if src is not None:
            src.close()
        if dst is not None:
            dst.rollback()
            dst.close()
        if not success:
            destination.unlink(missing_ok=True)
    return destination


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source')
    parser.add_argument('destination', help='New file in a private directory; must not exist')
    args = parser.parse_args()
    migration = Path(__file__).resolve().parents[1] / 'DK/Storage/migrations/001.sql'
    try:
        migrate_snapshot(args.source, args.destination, migration)
    except Exception:
        parser.exit(1, 'Snapshot migration failed; source not modified.\n')
    print('Snapshot migrated; source not modified. Keep the original as backup.')
