QT += testlib gui
CONFIG += testcase

# Apple removed AGL from macOS 26 (Tahoe) SDK.
macx: QMAKE_LIBS_OPENGL = -framework OpenGL
macx: LIBS -= -framework AGL

INCLUDEPATH += $$PWD/../.. $$PWD/../../thirdparty/SingleApplication

SOURCES += \
    testAccelerateStrategy.cpp \
    ../../standardStrategy.cpp \
    ../../accelerateStrategy.cpp \
    ../../strategy.cpp

HEADERS += \
    ../../standardStrategy.h \
    ../../accelerateStrategy.h \
    ../../strategy.h
