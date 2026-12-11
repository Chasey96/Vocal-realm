#!/bin/bash
# Builds Vocal Realm on your own Mac (needs Xcode Command Line Tools and CMake).
#   xcode-select --install
#   brew install cmake
set -e
cd "$(dirname "$0")/.."
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target VocalRealm_VST3 VocalRealm_AU -j 8
A=build/VocalRealm_artefacts/Release
mkdir -p dist
rm -rf "dist/Vocal Realm.vst3" "dist/Vocal Realm.component"
cp -R "$A/VST3/Vocal Realm.vst3" "$A/AU/Vocal Realm.component" dist/
cp "mac/Install Vocal Realm.command" dist/
bash "dist/Install Vocal Realm.command"
