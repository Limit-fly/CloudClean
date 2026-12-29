TEMPLATE = subdirs
CONFIG += ordered

# 三个构建目标：
#   app        桌面程序（bin/CloudClean.exe）
#   tests      核心逻辑自动化测试（bin/core_tests.exe）
#   gui_tests  GUI 自动化冒烟测试（bin/gui_tests.exe）
SUBDIRS = app tests gui_tests

# gui_tests 的 .pro 位于 tests/gui/ 子目录，用 .file 指定（不能与 .subdir 同时使用）。
gui_tests.file = tests/gui/gui_tests.pro
