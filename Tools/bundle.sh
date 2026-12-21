#!/bin/sh
# Assemble a fresh bundle. Sign only after copying all metadata and notices.
set -eu
cd "$(dirname "$0")/.."
case "$1" in
    app|studio-tests) ext=app;       plist=AppInfo ;;
    au)   ext=component; plist=AUInfo ;;
    vst3) ext=vst3;      plist=VSTInfo ;;
    *) echo 'Usage: Tools/bundle.sh app|au|vst3|studio-tests' >&2; exit 2 ;;
esac

info=Resources/$plist.plist
plutil -lint "$info"
exe=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$info")
dest="Build/Jade Dizi.$ext"
stage=$(mktemp -d Build/mac/bundle.XXXXXXXX)
trap 'rm -rf "$stage"' EXIT
bundle="$stage/Jade Dizi.$ext"
res="$bundle/Contents/Resources"
mkdir -p "$bundle/Contents/MacOS" "$res"
cp "$info" "$bundle/Contents/Info.plist"
if [ "$1" = studio-tests ]; then
    dest="Build/mac/StudioTests.app"
    /usr/libexec/PlistBuddy -c 'Set :CFBundleIdentifier audio.jade.JadeDizi.SourceR2.Tests' "$bundle/Contents/Info.plist"
fi
cp "Build/mac/$1" "$bundle/Contents/MacOS/$exe"
cp LICENSE THIRD_PARTY_NOTICES.md "$res/"
for language in zh-Hans en ja ko; do
    strings="Resources/$language.lproj/Localizable.strings"
    plutil -lint "$strings"
    mkdir -p "$res/$language.lproj"
    cp "$strings" "$res/$language.lproj/"
done
case "$1" in
    app|studio-tests)
        cp Build/mac/Jade.icns "$res/"
        ;;
    vst3)
        cp Resources/moduleinfo.json "$res/"
        mkdir -p "$res/Snapshots"
        cp Resources/Panel.png "$res/Snapshots/EFAFFFA1BA2950ADA016043A0C4E2FFC_snapshot_2.0x.png"
        cp ThirdParty/VST3/pluginterfaces/LICENSE.txt "$res/VST3-MIT.txt"
        ;;
esac
codesign --force --sign - --timestamp=none "$bundle"
codesign --verify --strict "$bundle"
if [ "$1" != studio-tests ]; then
    for arch in arm64 x86_64; do
        lipo "$bundle/Contents/MacOS/$exe" -verify_arch "$arch"
    done
fi
if [ -e "$dest" ] || [ -L "$dest" ]; then mv "$dest" "$stage/previous"; fi
if ! mv "$bundle" "$dest"; then
    if [ -e "$stage/previous" ]; then mv "$stage/previous" "$dest"; fi
    exit 1
fi
printf '%s\n' "$dest"
