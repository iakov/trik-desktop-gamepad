QT += testlib network
CONFIG += testcase

# Apple removed AGL from macOS 26 (Tahoe) SDK.
macx: QMAKE_LIBS_OPENGL = -framework OpenGL

INCLUDEPATH += $$PWD/../..

SOURCES += \
    testConnectionManager.cpp \
    ../../connectionManager.cpp \
    ../../strategy.cpp \
    ../../standardStrategy.cpp \
    ../../accelerateStrategy.cpp

HEADERS += \
    ../../connectionManager.h \
    ../../strategy.h \
    ../../standardStrategy.h \
    ../../accelerateStrategy.h
