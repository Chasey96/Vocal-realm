#!/bin/bash
# Installs Vocal Realm (VST3 + AU) for the current user. Double-click to run.
cd "$(dirname "$0")"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
AU="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3" "$AU"
rm -rf "$VST3/Vocal Realm.vst3" "$AU/Vocal Realm.component"
cp -R "Vocal Realm.vst3" "$VST3/"
cp -R "Vocal Realm.component" "$AU/"
xattr -dr com.apple.quarantine "$VST3/Vocal Realm.vst3" "$AU/Vocal Realm.component" 2>/dev/null
codesign --force --deep -s - "$VST3/Vocal Realm.vst3" "$AU/Vocal Realm.component" 2>/dev/null
killall -9 AudioComponentRegistrar 2>/dev/null
echo ""
echo "Vocal Realm is installed."
echo "  VST3: $VST3/Vocal Realm.vst3"
echo "  AU:   $AU/Vocal Realm.component"
echo ""
echo "Restart your DAW and rescan plugins if it does not show up."
