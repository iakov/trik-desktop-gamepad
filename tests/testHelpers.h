#pragma once
#include <QtGui/QKeyEvent>

inline QKeyEvent *pressKey(Qt::Key key, bool autorep = false) {
    return new QKeyEvent(QEvent::KeyPress, key, Qt::NoModifier, {}, autorep);
}

inline QKeyEvent *releaseKey(Qt::Key key) {
    return new QKeyEvent(QEvent::KeyRelease, key, Qt::NoModifier);
}
