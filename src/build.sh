#!/bin/sh
set -eu
cd "$(dirname "$0")"
app="${1:-../versions/1.2.12-81}/Forte Control.app/Contents"
mkdir -p "$app/MacOS" "$app/Resources"
cat > "$app/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>ForteControl</string>
<key>CFBundleName</key><string>Forte Control</string>
<key>CFBundleIdentifier</key><string>local.forte.control2026</string>
<key>CFBundleVersion</key><string>81</string>
<key>CFBundleShortVersionString</key><string>1.2.12</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleIconFile</key><string>AppIcon.icns</string>
<key>NSAudioCaptureUsageDescription</key><string>Analyze measures Mac output when you select Out.</string>
<key>NSMicrophoneUsageDescription</key><string>Analyze uses Forte inputs 1 and 2 while the Analyze tab is open.</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
</dict></plist>
PLIST
cp ../LICENSE AppIcon.icns Wordmark.png Inter.ttf Inter-OFL.txt "$app/Resources/"
clang -arch x86_64 -arch arm64 -O2 -Wall -fobjc-arc -mmacosx-version-min=14.0 Control.m -framework Cocoa -framework CoreText -framework IOKit -framework CoreAudio -framework AudioToolbox -framework AVFoundation -framework Accelerate -o "$app/MacOS/ForteControl"
codesign --force --sign - "$app/.."
