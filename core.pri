# 公共核心库配置：被 app/app.pro 与 tests/tests.pro 共同包含。
# 所有路径都基于本文件所在目录（$$PWD），保证子目录工程中引用一致。

QT += core network
HEADERS += $$PWD/src/core/StorageSpace.h $$PWD/src/core/VolumeCleanup.h
SOURCES += $$PWD/src/core/StorageSpace.cpp $$PWD/src/core/VolumeCleanup.cpp
win32: LIBS += -lpowrprof
SOURCES += $$PWD/src/core/StorageActions.cpp
HEADERS += $$PWD/src/core/StorageActions.h
HEADERS += $$PWD/src/core/ExtraCleanRules.h
SOURCES += $$PWD/src/core/ExtraCleanRules.cpp
HEADERS += $$PWD/src/core/AppCacheRules.h
SOURCES += $$PWD/src/core/AppCacheRules.cpp
HEADERS += $$PWD/src/core/ReleaseClient.h
SOURCES += $$PWD/src/core/ReleaseClient.cpp
HEADERS += $$PWD/src/core/ShortcutResidue.h
SOURCES += $$PWD/src/core/ShortcutResidue.cpp

CONFIG += c++17
CONFIG -= precompile_header

INCLUDEPATH += $$PWD/src

DEFINES += UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0601 WINVER=0x0601

win32: LIBS += -lole32 -loleaut32 -luuid -luser32 -ladvapi32 -lshell32 -lgdi32

HEADERS += \
    $$PWD/src/core/AppResidue.h \
    $$PWD/src/core/Uninstaller.h \
    $$PWD/src/core/LargeFiles.h \
    $$PWD/src/core/Format.h \
    $$PWD/src/core/CleanModels.h \
    $$PWD/src/core/CleanRules.h \
    $$PWD/src/core/FileSafety.h \
    $$PWD/src/core/FileScanner.h \
    $$PWD/src/core/CleanEngine.h \
    $$PWD/src/core/AppConfig.h \
    $$PWD/src/core/CleanHistory.h \
    $$PWD/src/core/RegistryModels.h \
    $$PWD/src/core/RegistryScanner.h \
    $$PWD/src/core/RegistryCleaner.h \
    $$PWD/src/core/HardwareModels.h \
    $$PWD/src/core/WmiClient.h \
    $$PWD/src/core/EdidParser.h \
    $$PWD/src/core/SystemMetrics.h \
    $$PWD/src/core/HardwareCollector.h

SOURCES += \
    $$PWD/src/core/AppResidue.cpp \
    $$PWD/src/core/Uninstaller.cpp \
    $$PWD/src/core/LargeFiles.cpp \
    $$PWD/src/core/Format.cpp \
    $$PWD/src/core/CleanModels.cpp \
    $$PWD/src/core/CleanRules.cpp \
    $$PWD/src/core/FileSafety.cpp \
    $$PWD/src/core/FileScanner.cpp \
    $$PWD/src/core/CleanEngine.cpp \
    $$PWD/src/core/AppConfig.cpp \
    $$PWD/src/core/CleanHistory.cpp \
    $$PWD/src/core/RegistryModels.cpp \
    $$PWD/src/core/RegistryScanner.cpp \
    $$PWD/src/core/RegistryCleaner.cpp \
    $$PWD/src/core/HardwareModels.cpp \
    $$PWD/src/core/WmiClient.cpp \
    $$PWD/src/core/EdidParser.cpp \
    $$PWD/src/core/SystemMetrics.cpp \
    $$PWD/src/core/HardwareCollector.cpp
