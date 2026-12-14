#!/usr/bin/env bash
set -euo pipefail

app=stage/bin
cp node.exe "$MINGW_PREFIX"/bin/{magick,ffmpeg,ffprobe}.exe "$app"
# Copy Qt's dynamic QML imports and plug-ins as well as native imports.
qtpaths=$(command -v qtpaths6 || command -v qtpaths)
plugins=$(cygpath -u "$("$qtpaths" --query QT_INSTALL_PLUGINS)")
qml=$(cygpath -u "$("$qtpaths" --query QT_INSTALL_QML)")
mkdir -p "$app"/{plugins,qml,coders}
cp "$MINGW_PREFIX"/lib/ImageMagick-*/modules-*/coders/{png,jpeg,gif,webp,info}.{dll,la} "$app/coders/"
cp -r "$MINGW_PREFIX/etc/ImageMagick-7" "$app/magick-config"
cp "$MINGW_PREFIX"/bin/libssl-*.dll "$app/"
cp -r "$MINGW_PREFIX/share/licenses" stage/share/licenses/msys2
cp secp256k1-0.6.0/COPYING stage/share/licenses/secp256k1.txt
curl -fsSL --retry 3 "https://raw.githubusercontent.com/nodejs/node/$(./node.exe -v | tr -d '\r')/LICENSE" -o stage/share/licenses/node.txt
pacman -Q >stage/share/licenses/packages.txt
for plugin in platforms styles imageformats iconengines multimedia tls networkinformation sqldrivers; do
  if [[ -d "$plugins/$plugin" ]]; then cp -r "$plugins/$plugin" "$app/plugins"; fi
done
cp -r "$qml"/{QML,Qt,QtCore,QtNetwork,QtMultimedia,QtQuick,QtQml} "$app/qml"
printf '[Paths]\nPlugins=plugins\nQmlImports=qml\n' >"$app/qt.conf"
python packaging/windows-dlls.py
mkdir -p dist
export OMARCHY_LOOK_SCREENSHOT="$(cygpath -m "$PWD/windows.png")"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1
(
  export PATH=/usr/bin:/c/Windows/System32
  "$app/node.exe" stage/share/feather-desktop/bridge/main.js </dev/null
  "$app/ffmpeg.exe" -version
  "$app/feather-desktop.exe"
  test -s windows.png
  export MAGICK_CODER_MODULE_PATH="$(cygpath -am "$app/coders")"
  export MAGICK_CONFIGURE_PATH="$(cygpath -am "$app/magick-config")"
  "$app/magick.exe" identify -debug module windows.png
)
test -s windows.png
python -m zipfile -c dist/Feather-windows-x86_64.zip stage/bin stage/share
