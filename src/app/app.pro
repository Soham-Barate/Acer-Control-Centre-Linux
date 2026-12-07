QT += core gui widgets dbus svg svgwidgets concurrent
CONFIG += c++20 warn_on
TARGET = acer-control-center

INCLUDEPATH += $$PWD/..
LIBS += -L$$OUT_PWD/../lib -lacercc

SOURCES += \
    main.cpp

RESOURCES += \
    ../../assets/resources.qrc

isEmpty(PREFIX) {
    PREFIX = /usr
}

target.path = $$PREFIX/bin
desktop.files = ../../assets/acer-control-center.desktop
desktop.path = $$PREFIX/share/applications
icon.files = ../../assets/acer-control-center.svg
icon.path = $$PREFIX/share/icons/hicolor/scalable/apps

INSTALLS += target desktop icon
