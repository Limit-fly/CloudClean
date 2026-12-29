# GUI 自动化冒烟测试（QtTest）：真实构造主窗口，通过鼠标事件点击树节点与按钮，
# 在临时沙盒中验证“展开文件夹 → 勾选/取消 → 一键清理 → 确认弹窗 → 结果弹窗 → 历史记录”整条链路。
QT += core gui widgets svg testlib

TEMPLATE = app
TARGET = gui_tests
CONFIG += console c++17
CONFIG -= app_bundle

include(../../core.pri)
include(../../ui.pri)

DESTDIR = $$PWD/../../bin
OBJECTS_DIR = $$PWD/../../build/gui_tests/obj
MOC_DIR = $$PWD/../../build/gui_tests/moc
RCC_DIR = $$PWD/../../build/gui_tests/rcc

INCLUDEPATH += $$PWD/../../src

SOURCES += $$PWD/test_gui.cpp

# 避免 debug/release 的翻译资源相互覆盖。
CONFIG(debug, debug|release): RCC_DIR = $$RCC_DIR/debug
