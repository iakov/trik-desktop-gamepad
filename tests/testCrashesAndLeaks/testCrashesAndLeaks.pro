QT += testlib gui widgets network multimedia multimediawidgets
CONFIG += testcase

# Apple removed AGL from macOS 26 (Tahoe) SDK.
macx: QMAKE_LIBS_OPENGL = -framework OpenGL
macx: LIBS -= -framework AGL
INCLUDEPATH += $$PWD/../.. $$PWD/../../thirdparty/SingleApplication
SOURCES += testCrashesAndLeaks.cpp \
    ../../gamepadForm.cpp \
    ../../connectForm.cpp \
    ../../connectionManager.cpp \
    ../../standardStrategy.cpp \
    ../../accelerateStrategy.cpp \
    ../../strategy.cpp
HEADERS += \
    ../../gamepadForm.h \
    ../../connectForm.h \
    ../../connectionManager.h \
    ../../standardStrategy.h \
    ../../accelerateStrategy.h \
    ../../strategy.h
FORMS += \
    ../../gamepadForm.ui \
    ../../connectForm.ui
RESOURCES += \
    ../../images.qrc \
    ../../fonts.qrc
