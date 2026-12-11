#!/bin/bash
# Builds Tuneforge on this Mac and installs it. Double-click to run.
# First build downloads JUCE and takes about 5-10 minutes.
set -e
cd "$(dirname "$0")"
export PATH="/Applications/CMake.app/Contents/bin:/opt/homebrew/bin:/usr/local/bin:$PATH"
pause() { read -n1 -r -p "Press any key to close..."; echo; }
trap 'echo; echo "Build failed. Copy the error above and send it to Claude."; pause' ERR

if ! xcode-select -p >/dev/null 2>&1; then
  echo "Apple's Command Line Tools are needed. An installer window will open."
  echo "When it finishes, double-click this file again."
  xcode-select --install || true
  pause; exit 0
fi
if ! command -v cmake >/dev/null 2>&1; then
  if command -v brew >/dev/null 2>&1; then
    brew install cmake
  else
    echo "CMake is needed: download the macOS .dmg from cmake.org, drag CMake into"
    echo "Applications, then double-click this file again."
    open "https://cmake.org/download/"
    pause; exit 0
  fi
fi

echo "== Configuring (downloads JUCE the first time) =="
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" -DTUNEFORGE_COPY_AFTER_BUILD=OFF
echo "== Building =="
cmake --build build --config Release --parallel "$(sysctl -n hw.ncpu)"
echo "== Installing =="
bash scripts/install_plugins.sh "$PWD/build/Tuneforge_artefacts/Release"
echo
echo "All done! A standalone app is in build/Tuneforge_artefacts/Release/Standalone."
pause
