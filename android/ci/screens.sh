#!/usr/bin/env bash
# Runs inside the CI emulator: starts the real app once, then renders every
# screen at two widths and in dark mode, and copies the pictures out.
set -u
PKG=io.github.davidkane0526.daste
APK=android/app/build/outputs/apk/debug/app-debug.apk
TAPK=android/app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
mkdir -p shots
adb install -r -g "$APK"
adb install -r -g "$TAPK"
adb shell cmd locale set-app-locales "$PKG" --user 0 --locales zh-CN || true

# Smoke test: the real app starts and stays up.
adb logcat -c
adb shell am start -W -n "$PKG/daste.android.MainActivity"
sleep 5
adb shell screencap -p /sdcard/real.png && adb pull /sdcard/real.png shots/00_real_app_start.png
adb logcat -d -b crash > shots/crash.txt
if [ -z "$(adb shell pidof "$PKG")" ] || [ -s shots/crash.txt ]; then echo "APP CRASHED"; cat shots/crash.txt; status=1; else status=0; fi

run() {
  out=$(adb shell am instrument -w -e tag "$1" "$PKG.test/androidx.test.runner.AndroidJUnitRunner")
  echo "$out"
  echo "$out" | grep -q "^OK (" || status=1
}
run a411
adb shell wm size 1080x2160; adb shell wm density 480; sleep 3
run b360
adb shell cmd uimode night yes; sleep 3
run c360dark
adb shell cmd uimode night no; adb shell wm size reset; adb shell wm density reset

adb exec-out run-as "$PKG" tar cf - files/shots | tar xf - -C shots
ls -la shots shots/files/shots || true
exit $status
