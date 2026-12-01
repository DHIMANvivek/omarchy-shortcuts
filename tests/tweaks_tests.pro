QT += core gui quick quickcontrols2 testlib concurrent
CONFIG += c++17 testcase link_pkgconfig
PKGCONFIG += xkbcommon
TARGET = tweaks_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/runner.h ../src/schema.h ../src/store.h ../src/luagen.h ../src/controls.h \
           ../src/applier.h ../src/keynames.h ../src/backend.h ../src/shapelock.h ../src/network.h ../src/theme.h ../src/translator.h
RESOURCES += ../src/resources.qrc
SOURCES += tweaks_tests.cpp ../src/runner.cpp ../src/schema.cpp ../src/store.cpp ../src/luagen.cpp \
           ../src/controls.cpp ../src/applier.cpp ../src/keynames.cpp ../src/backend.cpp ../src/shapelock.cpp ../src/network.cpp \
           ../src/theme.cpp ../src/translator.cpp
