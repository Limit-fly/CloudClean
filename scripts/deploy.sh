#!/usr/bin/env bash
# 把 bin/CloudClean.exe 打包为可独立分发的目录 dist/CloudClean（含 Qt 运行库与平台插件）。
# 先通过 qmake 和 mingw32-make 构建 release 版。
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QT_BIN="${QT_BIN:-/d/software/Qt_online/6.12.0/mingw_64/bin}"
MINGW_BIN="${MINGW_BIN:-/d/software/Qt_online/Tools/mingw1310_64/bin}"
export PATH="$QT_BIN:$MINGW_BIN:$PATH"

cd "$ROOT"
rm -rf dist/CloudClean
mkdir -p dist/CloudClean
powershell.exe -NoProfile -File scripts/build-updater.ps1
cp bin/CloudClean.exe bin/CloudClean.Update.exe dist/CloudClean/
windeployqt --release --no-translations --no-system-d3d-compiler --no-opengl-sw dist/CloudClean/CloudClean.exe
echo
echo "发布目录已生成：$ROOT/dist/CloudClean"
du -sh dist/CloudClean
