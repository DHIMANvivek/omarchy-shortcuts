QT += core gui qml quick quickcontrols2 concurrent

CONFIG += c++17 release link_pkgconfig
PKGCONFIG += xkbcommon
TARGET = tweaks
TEMPLATE = app

HEADERS += \
    src/runner.h \
    src/schema.h \
    src/store.h \
    src/luagen.h \
    src/controls.h \
    src/applier.h \
    src/keynames.h \
    src/backend.h \
    src/shapelock.h \
    src/network.h \
    src/cli.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/runner.cpp \
    src/schema.cpp \
    src/store.cpp \
    src/luagen.cpp \
    src/controls.cpp \
    src/applier.cpp \
    src/keynames.cpp \
    src/backend.cpp \
    src/shapelock.cpp \
    src/network.cpp \
    src/cli.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
