#!/usr/bin/env bash
# 编译云净清理的全部目标（桌面程序 + 核心测试 + GUI 测试）。
# 默认使用本机 Qt 6.12.0（D:/software/Qt_online），可通过环境变量覆盖：
#   QT_BIN=/path/to/Qt/6.12.0/mingw_64/bin  MINGW_BIN=/path/to/mingw/bin  bash scripts/build.sh
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QT_BIN="${QT_BIN:-/d/software/Qt_online/6.12.0/mingw_64/bin}"
MINGW_BIN="${MINGW_BIN:-/d/software/Qt_online/Tools/mingw1310_64/bin}"
export PATH="$MINGW_BIN:$QT_BIN:$PATH"

cd "$ROOT"
# 构建中间目录（删除 build/ 后 qmake 不会自动重建，这里显式创建）
mkdir -p build/app/obj build/app/moc build/app/rcc \
         build/tests/obj build/tests/moc build/tests/rcc \
         build/gui_tests/obj build/gui_tests/moc build/gui_tests/rcc
qmake CloudClean.pro
# 逐个子工程重新生成 Makefile 与 object_script（顶层 make 在所有 Makefile 已存在时不会重复执行 qmake）
(cd app && qmake app.pro)
(cd tests && qmake tests.pro)
(cd tests/gui && qmake gui_tests.pro)
mingw32-make -j4
powershell.exe -NoProfile -File scripts/build-updater.ps1

echo
echo "构建完成："
ls -la bin/CloudClean.exe bin/core_tests.exe bin/gui_tests.exe 2>/dev/null || ls -la bin/
