#!/usr/bin/env bash
set -euo pipefail

app=stage/bin
cp node.exe "$MINGW_PREFIX"/bin/{magick,ffmpeg,ffprobe}.exe "$app"
# Copy Qt's dynamic QML imports and plug-ins as well as native imports.
qtpaths=$(command -v qtpaths6 || command -v qtpaths)
plugins=$(cygpath -u "$("$qtpaths" --query QT_INSTALL_PLUGINS)")
qml=$(cygpath -u "$("$qtpaths" --query QT_INSTALL_QML)")
mkdir -p "$app"/{plugins,qml}
for plugin in platforms styles imageformats iconengines multimedia tls networkinformation sqldrivers; do
  if [[ -d "$plugins/$plugin" ]]; then cp -r "$plugins/$plugin" "$app/plugins"; fi
done
cp -r "$qml"/{Qt,QtCore,QtNetwork,QtMultimedia,QtQuick,QtQml} "$app/qml"
printf '[Paths]\nPlugins=plugins\nQmlImports=qml\n' >"$app/qt.conf"
python packaging/windows-dlls.py
mkdir -p dist
export OMARCHY_LOOK_SCREENSHOT="$(cygpath -m "$PWD/windows.png")"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1
PATH=/usr/bin:/c/Windows/System32 "$app/feather-desktop.exe"
test -s windows.png
python -m zipfile -c dist/Feather-windows-x86_64.zip stage/bin stage/share
