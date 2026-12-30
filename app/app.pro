# 云净清理桌面程序（Qt Widgets + QtSvg）
QT += core gui widgets svg

TEMPLATE = app
TARGET = CloudClean
RC_ICONS = $$PWD/../assets/cloudclean.ico
VERSION = 1.10.0
QMAKE_TARGET_PRODUCT = CloudClean
QMAKE_TARGET_DESCRIPTION = CloudClean for Windows
CONFIG += c++17
CONFIG -= app_bundle

include(../core.pri)
include(../ui.pri)

DESTDIR = $$PWD/../bin
OBJECTS_DIR = $$PWD/../build/app/obj
MOC_DIR = $$PWD/../build/app/moc
RCC_DIR = $$PWD/../build/app/rcc

INCLUDEPATH += $$PWD/../src

SOURCES += $$PWD/../src/main.cpp

# 避免 debug/release 的翻译资源相互覆盖。
CONFIG(debug, debug|release): RCC_DIR = $$RCC_DIR/debug
