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
curl -fsSL --retry 3 "https://raw.githubusercontent.com/nodejs/node/$("$bin/node" -v)/LICENSE" -o "$resources/licenses/node.txt"
brew list --versions >"$resources/licenses/packages.txt"
for pkg in "$(brew --prefix)"/opt/*; do
  for notice in "$pkg"/{LICENSE,LICENCE,COPYING,NOTICE}*; do
    if [[ -f $notice ]]; then
      cp -L "$notice" "$resources/licenses/$(basename "$pkg")-$(basename "$notice")"
    fi
  done
done
mkdir -p "$resources/coders"
# libltdl looks up the coder by its libtool descriptor. Resolve the
# actual module from dlname, which varies between Homebrew releases.
for format in png jpeg gif webp info; do
  descriptor=$(find -L "$(brew --prefix imagemagick)/lib" -name "$format.la" -print -quit)
  module=$(sed -n "s/^dlname='\(.*\)'/\1/p" "$descriptor")
  echo "$descriptor -> $module"
  cp -L "$(dirname "$descriptor")/$module" "$resources/coders/"
  sed "s/^libdir=.*/libdir=''/" "$descriptor" >"$resources/coders/$format.la"
done
"$(brew --prefix qtbase)/bin/macdeployqt" "$app" -qmldir="$PWD/src" \
  -executable="$bin/magick" -executable="$bin/ffmpeg" -executable="$bin/ffprobe" -no-codesign
python3 packaging/macos-libs.py "$app" "$(brew --prefix)"
# Files under Resources are sealed as data by --deep. Sign the actual
# Mach-O modules after install_name_tool changes their library paths.
for module in "$resources"/coders/*; do
  if [[ $module != *.la ]]; then codesign --force --sign - "$module"; fi
done
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"
export QT_QPA_PLATFORM=cocoa QT_QUICK_BACKEND=software OMARCHY_LOOK_SCREENSHOT="$PWD/macos.png"
"$bin/node" "$resources/bridge/main.js" </dev/null
"$bin/ffmpeg" -version
"$bin/feather-desktop"
MAGICK_CODER_MODULE_PATH="$resources/coders" "$bin/magick" identify -debug module macos.png
test -s macos.png
ditto -c -k --keepParent "$app" dist/Feather-macos-arm64.zip
