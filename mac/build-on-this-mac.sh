#!/bin/bash
# Builds and installs Vocal Realm (VST3 + AU) on this Mac. Safe to run again to update.
#
#   bash <(curl -fsSL https://raw.githubusercontent.com/Chasey96/Vocal-realm/main/mac/build-on-this-mac.sh)
#
set -e
TOOLS="$HOME/.vocal-realm-tools"
SRC="$HOME/.vocal-realm-tools/src"
CMAKE_VERSION=3.31.6
mkdir -p "$TOOLS"

echo ""
echo "== Vocal Realm: build on this Mac =="

# 1. Apple's command line tools (compiler + git)
if ! xcode-select -p >/dev/null 2>&1 || ! command -v clang++ >/dev/null 2>&1; then
    echo ""
    echo "Apple's Command Line Tools are needed. A window will pop up: click Install and wait for it to finish."
    xcode-select --install || true
    echo "When that install is done, run this same command again."
    exit 1
fi

# 2. CMake (downloaded into a private folder, nothing installed system-wide)
CMAKE="$TOOLS/cmake-$CMAKE_VERSION-macos-universal/CMake.app/Contents/bin/cmake"
if [ ! -x "$CMAKE" ]; then
    echo "Downloading CMake $CMAKE_VERSION..."
    curl -fL --progress-bar -o "$TOOLS/cmake.tar.gz" \
        "https://github.com/Kitware/CMake/releases/download/v$CMAKE_VERSION/cmake-$CMAKE_VERSION-macos-universal.tar.gz"
    tar -xzf "$TOOLS/cmake.tar.gz" -C "$TOOLS"
    rm -f "$TOOLS/cmake.tar.gz"
fi

# 3. Latest Vocal Realm code
if [ -d "$SRC/.git" ]; then
    echo "Updating Vocal Realm code..."
    git -C "$SRC" fetch --depth 1 origin main
    git -C "$SRC" reset --hard origin/main
else
    echo "Downloading Vocal Realm code..."
    git clone --depth 1 https://github.com/Chasey96/Vocal-realm.git "$SRC"
fi
cd "$SRC"

# 4. Build (universal: Apple Silicon + Intel). First build takes about 10 minutes.
echo "Building (this takes a while the first time)..."
"$CMAKE" -B build -DCMAKE_BUILD_TYPE=Release -DVR_UPDATE_REPO=Chasey96/Vocal-realm > build-config.log 2>&1 \
    || { echo "Setup failed. Details: $SRC/build-config.log"; tail -20 build-config.log; exit 1; }
"$CMAKE" --build build --config Release --target VocalRealm_VST3 VocalRealm_AU -j "$(sysctl -n hw.ncpu)" > build.log 2>&1 \
    || { echo "Build failed. Details: $SRC/build.log"; grep -E "error" build.log | head -20; exit 1; }

# 5. Install for this user
A="build/VocalRealm_artefacts/Release"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
AU="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3" "$AU"
rm -rf "$VST3/Vocal Realm.vst3" "$AU/Vocal Realm.component"
cp -R "$A/VST3/Vocal Realm.vst3" "$VST3/"
cp -R "$A/AU/Vocal Realm.component" "$AU/"
codesign --force --deep -s - "$VST3/Vocal Realm.vst3" "$AU/Vocal Realm.component" >/dev/null 2>&1 || true
xattr -dr com.apple.quarantine "$VST3/Vocal Realm.vst3" "$AU/Vocal Realm.component" 2>/dev/null || true
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo ""
echo "Checking the Audio Unit with Apple's validator..."
if auval -v aufx VRlm Chsy > "$SRC/auval.log" 2>&1; then
    echo "  AU validation PASSED"
else
    echo "  AU validation reported a problem (details: $SRC/auval.log)"
    tail -5 "$SRC/auval.log"
fi

echo ""
echo "Vocal Realm is installed:"
echo "  VST3: $VST3/Vocal Realm.vst3"
echo "  AU:   $AU/Vocal Realm.component"
echo "Restart your DAW (or rescan plugins) and look under Chasey Ent."
