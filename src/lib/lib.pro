TEMPLATE = lib
QT += core gui widgets dbus svg svgwidgets concurrent
CONFIG += c++20 staticlib warn_on
TARGET = acercc

INCLUDEPATH += $$PWD/..

HEADERS += \
    ../core/AppConfig.h \
    ../core/AppLogger.h \
    ../core/HardwareCapabilities.h \
    ../monitoring/TelemetryModels.h \
    ../monitoring/SystemMonitor.h \
    ../gpu/GpuManager.h \
    ../rgb/RgbController.h \
    ../power/PowerProfileManager.h \
    ../cooling/CoolingManager.h \
    ../cooling/FanController.h \
    ../battery/BatteryController.h \
    ../ui/Theme.h \
    ../ui/Widgets.h \
    ../ui/Pages.h \
    ../ui/MainWindow.h

SOURCES += \
    ../core/AppConfig.cpp \
    ../core/AppLogger.cpp \
    ../core/HardwareCapabilities.cpp \
    ../monitoring/SystemMonitor.cpp \
    ../gpu/GpuManager.cpp \
    ../rgb/RgbController.cpp \
    ../power/PowerProfileManager.cpp \
    ../cooling/CoolingManager.cpp \
    ../cooling/FanController.cpp \
    ../battery/BatteryController.cpp \
    ../ui/Widgets.cpp \
    ../ui/Pages.cpp \
    ../ui/MainWindow.cpp
