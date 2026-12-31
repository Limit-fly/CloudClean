# 云净清理桌面程序（Qt Widgets + QtSvg）
QT += core gui widgets svg

TEMPLATE = app
TARGET = CloudClean
RC_ICONS = $$PWD/../assets/cloudclean.ico
VERSION = 1.11.2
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

# qmake 只为 windres 生成了 .rc 依赖。图标内容变化而路径不变时，
# 也必须重编 Windows 资源，避免资源管理器与 Qt 标题栏显示不同图标。
win32-g++ {
    app_icon.target = $$clean_path($$OBJECTS_DIR/$${TARGET}_resource_res.o)
    app_icon.depends = $$RC_ICONS
    QMAKE_EXTRA_TARGETS += app_icon
}

INCLUDEPATH += $$PWD/../src

SOURCES += $$PWD/../src/main.cpp

# 避免 debug/release 的翻译资源相互覆盖。
CONFIG(debug, debug|release): RCC_DIR = $$RCC_DIR/debug
