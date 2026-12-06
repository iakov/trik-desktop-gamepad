QT += testlib gui widgets network multimedia multimediawidgets
CONFIG += testcase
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
