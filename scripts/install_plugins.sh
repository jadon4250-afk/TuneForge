#!/bin/bash
# Installs Tuneforge (Audio Unit + VST3) into your plug-in folders. Double-click to run.
cd "$(dirname "$0")"
SRC="${1:-.}"
pause() { [ -z "$1" ] && { read -n1 -r -p "Press any key to close..."; echo; }; }
find_bundle() { find "$SRC" -maxdepth 3 -type d -name "$1" -prune 2>/dev/null | head -n 1; }

AU="$(find_bundle 'Tuneforge.component')"
VST="$(find_bundle 'Tuneforge.vst3')"
if [ -z "$AU" ] && [ -z "$VST" ]; then
  echo "Couldn't find Tuneforge.component or Tuneforge.vst3 next to this script."
  pause "$1"; exit 1
fi

install_one() {
  local bundle="$1" dest="$2" name
  [ -n "$bundle" ] || return 0
  name="$(basename "$bundle")"
  mkdir -p "$dest"
  rm -rf "${dest:?}/$name"
  cp -R "$bundle" "$dest/"
  xattr -dr com.apple.quarantine "$dest/$name" 2>/dev/null || true
  codesign --force --deep --sign - "$dest/$name" >/dev/null 2>&1 || true
  echo "Installed $name -> $dest"
}
install_one "$AU"  "$HOME/Library/Audio/Plug-Ins/Components"
install_one "$VST" "$HOME/Library/Audio/Plug-Ins/VST3"
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo
if auval -a 2>/dev/null | grep -q "Tuneforge"; then
  echo "Audio Unit registered. Open Logic or GarageBand and find it under Audio Units > Tuneforge."
else
  echo "Installed. If Logic doesn't list it: Logic Pro > Settings > Plug-in Manager > Reset & Rescan Selection."
fi
pause "$1"
