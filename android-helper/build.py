#!/usr/bin/env python3
"""Build dist/daste-clip.jar (one classes.dex) and its SHA-256.

With the Android SDK installed: python build.py   (uses ANDROID_HOME)
Without it: python build.py --android-jar android-all.jar --dx dalvik-dx.jar
"""
import argparse
import hashlib
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent
MIN_API = 30  # Android 11, the first version with wireless debugging


def newest(folder, pattern):
    """The match under the highest-numbered platform or build-tools version."""
    def key(path):
        return [int(n) for n in re.findall(r"\d+", path.relative_to(folder).parts[0])]
    return max(folder.glob(pattern), key=key, default=None)


def sdk_tools():
    home = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
    if not home:
        return None, None
    home = pathlib.Path(home)
    return newest(home / "platforms", "android-*/android.jar"), newest(home / "build-tools", "*/lib/d8.jar")


def tool(name):
    home = os.environ.get("JAVA_HOME")
    found = shutil.which(name, path=str(pathlib.Path(home) / "bin")) if home else shutil.which(name)
    if not found:
        sys.exit(f"{name} not found; install a JDK (17 or newer)")
    return found


def make_jar(sources, jar, android, d8, dx=None):
    with tempfile.TemporaryDirectory() as temp:
        classes = pathlib.Path(temp, "classes")
        dexed = pathlib.Path(temp, "dex")
        classes.mkdir()
        dexed.mkdir()
        subprocess.run([tool("javac"), "-encoding", "UTF-8", "--release", "8", "-Xlint:-options", "-g:source,lines",
                        "-cp", str(android), "-d", str(classes), *map(str, sources)], check=True)
        inputs = [str(p) for p in sorted(classes.rglob("*.class"))]
        if d8:
            command = [tool("java"), "-cp", str(d8), "com.android.tools.r8.D8", "--release", "--min-api", str(MIN_API),
                       "--lib", str(android), "--output", str(dexed), *inputs]
        else:
            command = [tool("java"), "-cp", str(dx), "com.android.dx.command.Main", "--dex",
                       f"--min-sdk-version={MIN_API}", f"--output={dexed / 'classes.dex'}", str(classes)]
        subprocess.run(command, check=True)
        with zipfile.ZipFile(jar, "w", zipfile.ZIP_DEFLATED) as out:
            entry = zipfile.ZipInfo("classes.dex", (1980, 1, 1, 0, 0, 0))  # same input, same jar
            entry.compress_type = zipfile.ZIP_DEFLATED
            out.writestr(entry, (dexed / "classes.dex").read_bytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--android-jar", type=pathlib.Path)
    parser.add_argument("--d8", type=pathlib.Path, help="d8.jar from the Android build tools")
    parser.add_argument("--dx", type=pathlib.Path, help="dalvik-dx jar, used instead of d8")
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "dist")
    args = parser.parse_args()
    sdk_jar, sdk_d8 = sdk_tools()
    android = args.android_jar or sdk_jar
    d8 = args.d8 or (None if args.dx else sdk_d8)
    if not android or not (d8 or args.dx):
        parser.error("set ANDROID_HOME, or pass --android-jar with --d8 or --dx")

    args.out.mkdir(parents=True, exist_ok=True)
    jar = args.out / "daste-clip.jar"
    make_jar(sorted((ROOT / "src").rglob("*.java")), jar, android, d8, args.dx)
    digest = hashlib.sha256(jar.read_bytes()).hexdigest()
    (args.out / "daste-clip.jar.sha256").write_text(f"{digest}  daste-clip.jar\n", encoding="ascii", newline="\n")
    print(f"{jar}  {jar.stat().st_size} bytes  {digest}")


if __name__ == "__main__":
    main()
