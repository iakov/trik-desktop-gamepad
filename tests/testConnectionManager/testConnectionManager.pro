QT += testlib network
CONFIG += testcase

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
