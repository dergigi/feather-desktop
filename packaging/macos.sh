#!/usr/bin/env bash
set -euo pipefail
app="$PWD/stage/Feather.app"
mv stage/feather-desktop.app "$app"
bin="$app/Contents/MacOS"
resources="$app/Contents/Resources"
mkdir -p "$resources" Feather.iconset dist
for size in 16 32 128 256 512; do
  for scale in 1 2; do
    suffix=""
    if [[ $scale == 2 ]]; then suffix=@2x; fi
    magick -background none -size "$((size*scale))x$((size*scale))" share/feather-desktop.svg \
      "Feather.iconset/icon_${size}x${size}${suffix}.png"
  done
done
iconutil -c icns Feather.iconset -o "$resources/Feather.icns"
cp -R stage/share/feather-desktop/bridge stage/share/licenses stage/bin/feather-setup-translation "$resources"
for tool in node magick ffmpeg ffprobe; do cp -L "$(command -v "$tool")" "$bin/$tool"; done
"$(brew --prefix qtbase)/bin/macdeployqt" "$app" -qmldir="$PWD/src" \
  -executable="$bin/magick" -executable="$bin/ffmpeg" -executable="$bin/ffprobe" -no-codesign
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software OMARCHY_LOOK_SCREENSHOT="$PWD/macos.png"
"$bin/feather-desktop"
test -s macos.png
ditto -c -k --keepParent "$app" dist/Feather-macos-arm64.zip
