# Windows hosted test runner only
QT -= gui
TEMPLATE = app
TARGET = storage_lab
CONFIG += console
include(../../core.pri)
DESTDIR = $$PWD/../../bin
OBJECTS_DIR = $$PWD/../../build/storage_lab/obj
MOC_DIR = $$PWD/../../build/storage_lab/moc
SOURCES += $$PWD/main.cpp
