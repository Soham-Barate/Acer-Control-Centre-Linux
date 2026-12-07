QT += core gui widgets dbus svg svgwidgets concurrent testlib
CONFIG += c++20 warn_on testcase
TARGET = acer-cc-tests
target.CONFIG += no_default_install

INCLUDEPATH += $$PWD/../src
LIBS += -L$$OUT_PWD/../src/lib -lacercc

SOURCES += \
    test_main.cpp

RESOURCES += \
    ../assets/resources.qrc
