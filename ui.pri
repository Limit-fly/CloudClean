# 界面层源码清单（不含 main.cpp）：桌面程序 app.pro 与 GUI 自动化测试 gui_tests.pro 共用。

QT += concurrent
HEADERS += $$PWD/src/ui/CleanupDialogs.h $$PWD/src/ui/StoragePanel.h
SOURCES += $$PWD/src/ui/CleanupDialogs.cpp $$PWD/src/ui/StoragePanel.cpp
HEADERS += $$PWD/src/ui/widgets/ControlStyle.h
HEADERS += $$PWD/src/ui/widgets/DialogHeading.h
SOURCES += $$PWD/src/ui/widgets/ControlStyle.cpp
HEADERS += $$PWD/src/app/WorkPools.h $$PWD/src/workers/WorkerLifetime.h
HEADERS += $$PWD/src/app/ControlRules.h
HEADERS += $$PWD/src/ui/widgets/ContextMenus.h
HEADERS += $$PWD/src/ui/widgets/FieldControls.h
SOURCES += $$PWD/src/ui/widgets/FieldControls.cpp
SOURCES += $$PWD/src/ui/widgets/ContextMenus.cpp
win32:LIBS += -lmsi -ldwmapi
HEADERS += $$PWD/src/ui/InstallDetails.h
SOURCES += $$PWD/src/ui/InstallDetails.cpp
HEADERS += $$PWD/src/ui/widgets/SceneRaster.h
SOURCES += $$PWD/src/ui/widgets/SceneRaster.cpp
HEADERS += $$PWD/src/ui/SceneControls.h
SOURCES += $$PWD/src/ui/SceneControls.cpp
HEADERS += $$PWD/src/app/SceneStyle.h
SOURCES += $$PWD/src/app/SceneStyle.cpp
HEADERS += $$PWD/src/ui/widgets/WindowScene.h
SOURCES += $$PWD/src/ui/widgets/WindowScene.cpp
HEADERS += $$PWD/src/ui/widgets/ThemeCanvas.h
SOURCES += $$PWD/src/ui/widgets/ThemeCanvas.cpp
HEADERS += $$PWD/src/ui/AppearanceDialog.h
SOURCES += $$PWD/src/ui/AppearanceDialog.cpp
HEADERS += $$PWD/src/core/UpdateJob.h
SOURCES += $$PWD/src/core/UpdateJob.cpp
RESOURCES += $$PWD/assets/cloudclean.qrc

HEADERS += $$PWD/src/ui/widgets/ArtworkLayers.h
SOURCES += $$PWD/src/ui/widgets/ArtworkLayers.cpp
HEADERS += $$PWD/src/ui/widgets/ArtworkMotion.h
SOURCES += $$PWD/src/ui/widgets/ArtworkMotion.cpp
HEADERS += $$PWD/src/ui/widgets/MoonMotion.h
SOURCES += $$PWD/src/ui/widgets/MoonMotion.cpp
HEADERS += $$PWD/src/ui/widgets/FrostMotion.h
SOURCES += $$PWD/src/ui/widgets/FrostMotion.cpp
HEADERS += $$PWD/src/ui/widgets/VillageMotion.h
SOURCES += $$PWD/src/ui/widgets/VillageMotion.cpp
HEADERS += $$PWD/src/ui/widgets/TeamMotion.h
SOURCES += $$PWD/src/ui/widgets/TeamMotion.cpp
HEADERS += $$PWD/src/ui/widgets/PortraitMotion.h
SOURCES += $$PWD/src/ui/widgets/PortraitMotion.cpp
HEADERS += $$PWD/src/ui/widgets/BondMotion.h
SOURCES += $$PWD/src/ui/widgets/BondMotion.cpp
HEADERS += $$PWD/src/ui/widgets/VoyageMotion.h
SOURCES += $$PWD/src/ui/widgets/VoyageMotion.cpp
HEADERS += $$PWD/src/app/Artwork.h
SOURCES += $$PWD/src/app/Artwork.cpp
HEADERS += $$PWD/src/ui/UpdatePanel.h
SOURCES += $$PWD/src/ui/UpdatePanel.cpp
HEADERS += $$PWD/src/ui/RemovalDialog.h
SOURCES += $$PWD/src/ui/RemovalDialog.cpp
HEADERS += $$PWD/src/ui/DiskUsageView.h
SOURCES += $$PWD/src/ui/DiskUsageView.cpp
CONFIG += lrelease embed_translations
TRANSLATIONS += $$PWD/i18n/cloudclean_en.ts

HEADERS += $$PWD/src/ui/widgets/UninstallIcons.h
SOURCES += $$PWD/src/ui/widgets/UninstallIcons.cpp
HEADERS += $$PWD/src/ui/widgets/UninstallSelection.h
SOURCES += $$PWD/src/ui/widgets/UninstallSelection.cpp
HEADERS += $$PWD/src/ui/ToolsPages.h
SOURCES += $$PWD/src/ui/ToolsPages.cpp

HEADERS += \
    $$PWD/src/app/AppPages.h \
    $$PWD/src/app/Theme.h \
    $$PWD/src/app/IconProvider.h \
    $$PWD/src/app/TitleBar.h \
    $$PWD/src/app/Sidebar.h \
    $$PWD/src/app/MainWindow.h \
    $$PWD/src/ui/widgets/UsageBar.h \
    $$PWD/src/ui/widgets/BusyIndicator.h \
    $$PWD/src/ui/widgets/MessageDialog.h \
    $$PWD/src/ui/widgets/CheckDelegate.h \
    $$PWD/src/ui/CleanPage.h \
    $$PWD/src/ui/RegistryPage.h \
    $$PWD/src/ui/HardwareContent.h \
    $$PWD/src/ui/HardwareDetailWidget.h \
    $$PWD/src/ui/HardwareOverviewWidget.h \
    $$PWD/src/ui/HardwarePage.h \
    $$PWD/src/ui/HistoryPage.h \
    $$PWD/src/ui/AboutPage.h \
    $$PWD/src/workers/CleanScanWorker.h \
    $$PWD/src/workers/CleanWorker.h \
    $$PWD/src/workers/RegistryScanWorker.h \
    $$PWD/src/workers/RegistryCleanWorker.h \
    $$PWD/src/workers/HardwareWorker.h

SOURCES += \
    $$PWD/src/app/Theme.cpp \
    $$PWD/src/app/IconProvider.cpp \
    $$PWD/src/app/TitleBar.cpp \
    $$PWD/src/app/Sidebar.cpp \
    $$PWD/src/app/MainWindow.cpp \
    $$PWD/src/ui/widgets/UsageBar.cpp \
    $$PWD/src/ui/widgets/BusyIndicator.cpp \
    $$PWD/src/ui/widgets/MessageDialog.cpp \
    $$PWD/src/ui/widgets/CheckDelegate.cpp \
    $$PWD/src/ui/CleanPage.cpp \
    $$PWD/src/ui/RegistryPage.cpp \
    $$PWD/src/ui/HardwareContent.cpp \
    $$PWD/src/ui/HardwareDetailWidget.cpp \
    $$PWD/src/ui/HardwareOverviewWidget.cpp \
    $$PWD/src/ui/HardwarePage.cpp \
    $$PWD/src/ui/HistoryPage.cpp \
    $$PWD/src/ui/AboutPage.cpp \
    $$PWD/src/workers/CleanScanWorker.cpp \
    $$PWD/src/workers/CleanWorker.cpp \
    $$PWD/src/workers/RegistryScanWorker.cpp \
    $$PWD/src/workers/RegistryCleanWorker.cpp \
    $$PWD/src/workers/HardwareWorker.cpp
