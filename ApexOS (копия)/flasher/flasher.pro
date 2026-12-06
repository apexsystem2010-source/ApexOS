QT += core gui widgets
CONFIG += c++17 release warn_on
TARGET = apexos-flasher
TEMPLATE = app

SOURCES += \
    src/main.cpp \
    src/devices.cpp \
    src/flashjob.cpp \
    src/mainwindow.cpp \
    src/selftest.cpp

HEADERS += \
    src/devices.h \
    src/flashjob.h \
    src/mainwindow.h
