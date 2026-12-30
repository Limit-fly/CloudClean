# Previous-version test host for the GitHub-hosted lab
QT += core network gui widgets svg concurrent
TEMPLATE = app
TARGET = CloudClean
VERSION = 1.3.99
CONFIG += console c++17
RC_ICONS = $$PWD/../../assets/cloudclean.ico
DEFINES += UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0601
DESTDIR = $$PWD/../../build/upgrade-client
OBJECTS_DIR = $$DESTDIR/obj
MOC_DIR = $$DESTDIR/moc
SRC = $$PWD/../../src
INCLUDEPATH += $$SRC
SOURCES += $$PWD/driver.cpp $$SRC/core/ReleaseClient.cpp $$SRC/core/UpdateJob.cpp $$SRC/core/FileSafety.cpp
SOURCES += $$SRC/ui/UpdatePanel.cpp $$SRC/ui/widgets/MessageDialog.cpp $$SRC/ui/widgets/ContextMenus.cpp $$SRC/app/Theme.cpp $$SRC/app/SceneStyle.cpp $$SRC/app/IconProvider.cpp
HEADERS += $$SRC/core/ReleaseClient.h $$SRC/core/UpdateJob.h $$SRC/ui/UpdatePanel.h $$SRC/ui/widgets/MessageDialog.h $$SRC/ui/widgets/ContextMenus.h
