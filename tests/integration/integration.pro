QT -= gui
TEMPLATE = app
TARGET = removal_integration
CONFIG += console
include(../../core.pri)
DESTDIR = $$PWD/../../bin
OBJECTS_DIR = $$PWD/../../build/integration/obj
SOURCES += $$PWD/removal.cpp
