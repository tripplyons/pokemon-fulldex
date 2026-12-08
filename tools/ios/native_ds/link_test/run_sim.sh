#!/bin/bash
# Native DS on iOS, linking test (GitHub's Mac): builds the stand-in FullDex (host.c) with Xcode, the test game
# libraries with plain LLVM and no Apple SDK as a player's PC would (build_game.sh), puts them in the app's
# Frameworks, and runs it in the simulator. Also links the device versions (not run). Exit 0 when both load.
# usage: run_sim.sh <llvm bin dir(s)> [arm64|x86_64]   (the simulator's; the device versions are arm64)
set -euo pipefail
LLVM="$1"; ARCH="${2:-arm64}"; CLANG="${LLVM%%:*}/clang"; D="$(cd "$(dirname "$0")" && pwd)"; W="$PWD/ndslink"; APP="$W/NdsLinkTest.app"
rm -rf "$W"; mkdir -p "$APP/Frameworks" "$W/device"
export PATH="$LLVM:$PATH"
plist() { # name id type platform
cat <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>$1</string><key>CFBundleIdentifier</key><string>$2</string>
<key>CFBundleName</key><string>$1</string><key>CFBundlePackageType</key><string>$3</string>
<key>CFBundleInfoDictionaryVersion</key><string>6.0</string><key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string><key>CFBundleSupportedPlatforms</key><array><string>$4</string></array>
<key>MinimumOSVersion</key><string>15.0</string><key>UIDeviceFamily</key><array><integer>1</integer><integer>2</integer></array>
</dict></plist>
P
}
echo "== toolchains"; xcodebuild -version | sed -n 1p; "$CLANG" --version | sed -n 1p
echo "== host (Xcode)"
xcrun --sdk iphonesimulator clang -target $ARCH-apple-ios15.0-simulator -O2 "$D/host.c" -o "$APP/ndslinktest"
strip -x "$APP/ndslinktest"
plist ndslinktest io.github.mamesj.ndslinktest APPL iPhoneSimulator > "$APP/Info.plist"
echo "== games (LLVM, no SDK)"
bash "$D/build_game.sh" "$CLANG" "$APP/ndslinktest" $ARCH-apple-ios14.0-simulator "$W/sim"
for n in game_bundle game_lookup; do
  cp -R "$W/sim/$n.framework" "$APP/Frameworks/"
  plist $n io.github.mamesj.ndslinktest.$n FMWK iPhoneSimulator > "$APP/Frameworks/$n.framework/Info.plist"
  codesign --force --sign - "$APP/Frameworks/$n.framework"
done
codesign --force --sign - "$APP"
echo "== device versions (link only)"
xcrun --sdk iphoneos clang -target arm64-apple-ios15.0 -O2 "$D/host.c" -o "$W/device/ndslinktest"
bash "$D/build_game.sh" "$CLANG" "$W/device/ndslinktest" arm64-apple-ios14.0 "$W/device"
for f in "$W"/device/*.framework/* "$APP"/Frameworks/*.framework/game_*; do
  [ -f "$f" ] || continue; echo "-- $f"; otool -hv "$f" | tail -1; otool -l "$f" | grep -A4 -E "LC_BUILD_VERSION" | grep -E "platform|minos" | tr -s ' '
done
echo "== simulator"
UDID=$(xcrun simctl list devices available -j | python3 -c '
import json,sys
d=json.load(sys.stdin)["devices"]
c=[x["udid"] for k,v in sorted(d.items(),reverse=True) if "iOS" in k for x in v if x["name"].startswith("iPhone")]
print(c[0])')
xcrun simctl boot "$UDID" || true
xcrun simctl bootstatus "$UDID" -b
xcrun simctl install "$UDID" "$APP"
DATA=$(xcrun simctl get_app_container "$UDID" io.github.mamesj.ndslinktest data)
mkdir -p "$DATA/Documents"; rm -f "$DATA/Documents/ndslinktest.txt"
xcrun simctl launch --terminate-running-process "$UDID" io.github.mamesj.ndslinktest || true
for i in $(seq 1 60); do
  grep -q "native-ds-link-test:" "$DATA/Documents/ndslinktest.txt" 2>/dev/null && break
  sleep 2
done
cp "$DATA/Documents/ndslinktest.txt" "$W/console.log" 2>/dev/null || echo "(no result file: it did not get that far)" > "$W/console.log"
cat "$W/console.log"
xcrun simctl spawn "$UDID" log show --last 3m --style compact --predicate 'process == "ndslinktest"' 2>/dev/null | tail -40 || true
xcrun simctl shutdown "$UDID" || true
grep -q "native-ds-link-test: 0 failed" "$W/console.log"
