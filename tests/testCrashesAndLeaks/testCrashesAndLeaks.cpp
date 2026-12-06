// Integration tests for crashes and leaks in trik-desktop-gamepad.
// Reproduces the 4 CRITICAL (unchecked dynamic_cast -> null deref) and
// 1 MAJOR (QTranslator accumulation) issues found in code review.
// Tests must pass AFTER the fixes are applied; they SEGFAULT before.

#include <QtTest>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtWidgets/QPushButton>

#include "standardStrategy.h"
#include "accelerateStrategy.h"
#include "gamepadForm.h"

class TestCrashesAndLeaks : public QObject
{
    Q_OBJECT

private slots:
    // ---- Strategy null-deref tests ----

    // StandardStrategy::processEvent with a non-QKeyEvent (QMouseEvent)
    // must not crash and must emit 0 signals.
    void standardStrategy_nonKeyEvent_noCrash()
    {
        StandardStrategy strategy;
        QSignalSpy spy(&strategy, &Strategy::commandPrepared);

        QMouseEvent mouseEvent(QEvent::MouseButtonPress, QPointF(0, 0),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        strategy.processEvent(&mouseEvent);

        QCOMPARE(spy.size(), 0);
    }

    // AccelerateStrategy::processEvent with a non-QKeyEvent (QMouseEvent)
    // must not crash and must emit 0 signals.
    void accelerateStrategy_nonKeyEvent_noCrash()
    {
        AccelerateStrategy strategy(10, this);
        QSignalSpy spy(&strategy, &Strategy::commandPrepared);

        QMouseEvent mouseEvent(QEvent::MouseButtonPress, QPointF(0, 0),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        strategy.processEvent(&mouseEvent);

        QCOMPARE(spy.size(), 0);
    }

    // ---- GamepadForm eventFilter null-deref test ----

    // eventFilter with a non-QKeyEvent (QMouseEvent) must not crash
    // and must return false (event not handled).
    void eventFilter_nonKeyEvent_noCrash()
    {
        GamepadForm form;
        QObject *obj = &form;

        QMouseEvent mouseEvent(QEvent::MouseButtonPress, QPointF(0, 0),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        bool result = obj->eventFilter(&form, &mouseEvent);

        QVERIFY(!result);
    }

    // ---- handleButtonPress/Release null-deref tests ----

    // handleButtonPress with a non-QPushButton QWidget must not crash.
    void handleButtonPress_nonPushButton_noCrash()
    {
        GamepadForm form;
        QWidget widget;

        bool invoked = QMetaObject::invokeMethod(&form, "handleButtonPress",
            Qt::DirectConnection, Q_ARG(QWidget*, &widget));
        QVERIFY(invoked);
    }

    // handleButtonRelease with a non-QPushButton QWidget must not crash.
    void handleButtonRelease_nonPushButton_noCrash()
    {
        GamepadForm form;
        QWidget widget;

        bool invoked = QMetaObject::invokeMethod(&form, "handleButtonRelease",
            Qt::DirectConnection, Q_ARG(QWidget*, &widget));
        QVERIFY(invoked);
    }

    // ---- QTranslator accumulation test ----

    // changeLanguage must delete the old translator before creating a new one.
    // After 5 calls, the count of QTranslator children must be at most
    // (initial count + 1).
    void changeLanguage_noAccumulation()
    {
        GamepadForm form;

        int initialCount = form.findChildren<QTranslator*>().size();

        QMetaObject::invokeMethod(&form, "changeLanguage",
            Qt::DirectConnection, Q_ARG(QString, "i18n/trikDesktopGamepad_en"));
        QMetaObject::invokeMethod(&form, "changeLanguage",
            Qt::DirectConnection, Q_ARG(QString, "i18n/trikDesktopGamepad_ru"));
        QMetaObject::invokeMethod(&form, "changeLanguage",
            Qt::DirectConnection, Q_ARG(QString, "i18n/trikDesktopGamepad_fr"));
        QMetaObject::invokeMethod(&form, "changeLanguage",
            Qt::DirectConnection, Q_ARG(QString, "i18n/trikDesktopGamepad_de"));
        QMetaObject::invokeMethod(&form, "changeLanguage",
            Qt::DirectConnection, Q_ARG(QString, "i18n/trikDesktopGamepad_es"));

        int translatorCount = form.findChildren<QTranslator*>().size();

        // Before fix: each call leaks the old translator → count grows unbounded
        // After fix: old translator is deleted → count ≤ initialCount + 1
        QVERIFY2(translatorCount <= initialCount + 1,
            qPrintable(QString("Translator count %1 exceeds initial %2 + 1")
                .arg(translatorCount).arg(initialCount)));
    }
};

QTEST_MAIN(TestCrashesAndLeaks)
#include "testCrashesAndLeaks.moc"
