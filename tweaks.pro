QT += core gui qml quick quickcontrols2 concurrent

CONFIG += c++17 release link_pkgconfig
PKGCONFIG += xkbcommon
TARGET = tweaks
TEMPLATE = app

# The one place the version lives. bin/release changes it; the app, the
# release tarball and every package read it from here.
VERSION = 0.1.0
DEFINES += TWEAKS_VERSION=\\\"$$VERSION\\\"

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

# make install [INSTALL_ROOT=<staging dir>], with qmake6 PREFIX=/usr for packages.
isEmpty(PREFIX): PREFIX = /usr/local

target.path = $$PREFIX/bin

desktop.files = $$PWD/data/tweaks.desktop
desktop.path = $$PREFIX/share/applications

icon.files = $$PWD/data/tweaks.svg
icon.path = $$PREFIX/share/icons/hicolor/scalable/apps

license.files = $$PWD/LICENSE
license.path = $$PREFIX/share/licenses/omarchy-tweaks

INSTALLS += target desktop icon license
