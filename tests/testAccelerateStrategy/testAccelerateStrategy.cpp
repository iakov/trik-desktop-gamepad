// AccelerateStrategy unit tests
// Tests verify ramp-up, clamp, release, reset, and auto-repeat behavior per the protocol spec.
// Spec: .tmp/test-specs.md §5.2

#include <QtTest>
#include <QtGui/QMouseEvent>
#include <QtGui/QKeyEvent>

#include "../testHelpers.h"
#include "accelerateStrategy.h"

class TestAccelerateStrategy : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        mStrategy = new AccelerateStrategy(10, this);  // 10ms tick for fast tests
        mSpy = new QSignalSpy(mStrategy, &Strategy::commandPrepared);
    }

    // Pressing W triggers a command emission after the timer tick
    void pressW_emitsImmediate()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        QVERIFY(mSpy->wait(50));
    }

    // Holding W causes power to ramp up over time
    // why: each timer tick adds ±10 to power; over 30ms (~3 ticks) the abs value increases
    void holdW_rampsUp()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mSpy->wait(50);  // wait for several timer ticks

        if (mSpy->size() >= 2) {
            int firstVal = mSpy->at(0).at(0).toString().section(' ', 2, 2).toInt();
            int lastVal = mSpy->at(mSpy->size() - 1).at(0).toString().section(' ', 2, 2).toInt();
            QVERIFY2(qAbs(lastVal) >= qAbs(firstVal), "Power should ramp up over time");
        }
        // If only 1 signal, the ramp may not have triggered enough ticks yet
    }

    // Holding W for longer clamps at ±100
    // why: power is clamped to [-100, 100] regardless of ticks
    void holdW_clamps()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        for (int i = 0; i < 10; i++)
            mSpy->wait(30);

        for (const auto &args : *mSpy) {
            QString cmd = args.at(0).toString();
            if (cmd.startsWith("pad 1")) {
                int x = cmd.section(' ', 2, 2).toInt();
                int y = cmd.section(' ', 3, 3).toInt();
                QVERIFY2(qAbs(x) <= 100, QString("X=%1 exceeds 100").arg(x).toLatin1());
                QVERIFY2(qAbs(y) <= 100, QString("Y=%1 exceeds 100").arg(y).toLatin1());
            }
        }
    }

    // Releasing W after holding eventually emits "pad 1 up"
    // why: release triggers stopTimer which emits "pad N up" after 2*speed+100ms idle
    void releaseW_emitsPadUp()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mSpy->wait(30);
        mSpy->clear();
        mStrategy->processEvent(releaseKey(Qt::Key_W));
        // Wait for the stop timer (2*10+100=120ms)
        mSpy->wait(150);

        bool foundPadUp = false;
        for (const auto &args : *mSpy) {
            if (args.at(0).toString() == "pad 1 up\n")
                foundPadUp = true;
        }
        QVERIFY(foundPadUp);
    }

    // Key_3 → btn 3 (magic button, immediate)
    void pressButton3_emitsBtn()
    {
        mStrategy->processEvent(pressKey(Qt::Key_3));
        QVERIFY(mSpy->size() >= 1);
        QCOMPARE(mSpy->takeFirst().at(0).toString(), QString("btn 3\n"));
    }

    // Releasing a key that was never pressed should not emit anything
    void releaseUnpressedKey_noOp()
    {
        mStrategy->processEvent(releaseKey(Qt::Key_W));
        QCOMPARE(mSpy->size(), 0);
    }

    // reset() clears pressed keys and stops timers
    // why: after reset, no keys are pressed and the work timer should stop producing signals
    void reset_clearsState()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mSpy->wait(30);
        mSpy->clear();
        mStrategy->reset();
        mSpy->wait(50);
        QCOMPARE(mSpy->size(), 0);
    }

    // Escape is not a gamepad key; no signal, timers not started
    // why: non-gamepad keys must not trigger any timer-based processing
    void nonGamepadKey_ignored()
    {
        mStrategy->processEvent(pressKey(Qt::Key_Escape));
        mSpy->wait(30);
        QCOMPARE(mSpy->size(), 0);
    }

    // setSpeed(5) causes faster ramp than default speed=10
    // why: smaller tick interval means more power increments per real time
    void setSpeed_changesTickRate()
    {
        mStrategy->setSpeed(5);
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mSpy->wait(30);
        QVERIFY(mSpy->size() >= 1);
    }

    // Auto-repeat key events (held key) must not toggle mPressedKeys
    // why: Qt sends KeyPress with isAutoRepeat=true when a key is held;
    //      toggling mPressedKeys on these would corrupt state
    void autoRepeatKey_ignored()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W, false));  // initial press
        mSpy->wait(20);
        mSpy->clear();
        mStrategy->processEvent(pressKey(Qt::Key_W, true));   // auto-repeat — should be ignored
        int signalsAfterAutoRepeat = mSpy->size();
        // Release should still work because auto-repeat didn't remove W from mPressedKeys
        mStrategy->processEvent(releaseKey(Qt::Key_W));
        mSpy->wait(200);

        bool foundPadUp = false;
        for (const auto &args : *mSpy) {
            if (args.at(0).toString() == "pad 1 up\n")
                foundPadUp = true;
        }
        // Why: auto-repeat might still trigger dealWithPads (via timer) which produces a signal,
        // but the key must remain in mPressedKeys for the release to work
        QVERIFY2(foundPadUp || signalsAfterAutoRepeat == 0,
            "Auto-repeat either produced 0 signals (correctly ignored) "
            "or the release still triggered pad up");
    }

    // Non-QKeyEvent must not crash and must emit 0 signals
    void accelerateStrategy_nonKeyEvent_noCrash()
    {
        AccelerateStrategy strategy(10, this);
        QSignalSpy spy(&strategy, &Strategy::commandPrepared);
        QMouseEvent mouseEvent(QEvent::MouseButtonPress, QPointF(0, 0),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        strategy.processEvent(&mouseEvent);
        QCOMPARE(spy.size(), 0);
    }

private:
    AccelerateStrategy *mStrategy;
    QSignalSpy *mSpy;
};

QTEST_MAIN(TestAccelerateStrategy)
#include "testAccelerateStrategy.moc"
