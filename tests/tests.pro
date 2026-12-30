# 核心逻辑自动化测试（控制台程序）：qmake && mingw32-make
QT -= gui
TEMPLATE = app
TARGET = core_tests
DEFINES += CLOUDCLEAN_TESTS
CONFIG += console
CONFIG -= app_bundle

include(../core.pri)

DESTDIR = $$PWD/../bin
OBJECTS_DIR = $$PWD/../build/tests/obj
MOC_DIR = $$PWD/../build/tests/moc
RCC_DIR = $$PWD/../build/tests/rcc

SOURCES += $$PWD/test_core.cpp
