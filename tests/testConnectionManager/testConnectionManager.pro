QT += testlib network
CONFIG += testcase

# Apple removed AGL from macOS 26 (Tahoe) SDK.
macx: QMAKE_LIBS_OPENGL = -framework OpenGL
macx: LIBS -= -framework AGL

INCLUDEPATH += $$PWD/../..

SOURCES += \
    testConnectionManager.cpp \
    ../../connectionManager.cpp

HEADERS += \
    ../../connectionManager.h
