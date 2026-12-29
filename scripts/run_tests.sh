#!/usr/bin/env bash
# 运行自动化测试并生成 Markdown 报告：
#   docs/test_report_core.md  核心逻辑测试
#   docs/test_report_gui.md   GUI 冒烟测试
set -eo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QT_BIN="${QT_BIN:-/d/software/Qt_online/6.12.0/mingw_64/bin}"
export PATH="$QT_BIN:$PATH"

cd "$ROOT"
echo "== 核心逻辑测试 =="
./bin/core_tests.exe --report "$ROOT/docs/test_report_core.md" | grep -E "TOTAL|\[FAIL\]"
echo "== GUI 冒烟测试 =="
./bin/gui_tests.exe --report "$ROOT/docs/test_report_gui.md" | grep -E "TOTAL|\[FAIL\]"
echo "报告已更新：docs/test_report_core.md、docs/test_report_gui.md"
