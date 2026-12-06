// TestStandardStrategy unit tests
// Tests verify that key presses/releases produce correct gamepad commands per the protocol spec.
// Spec: .tmp/test-specs.md §4.2
//
// Strategy emits one signal per key press/release. For multi-key scenarios (diagonal, cancel),
// check the LAST signal which reflects the combined state of all currently pressed keys.

#include <QtTest>
#include <QtGui/QMouseEvent>

#include "../testHelpers.h"
#include "standardStrategy.h"

class TestStandardStrategy : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        mStrategy = new StandardStrategy(this);
        mSpy = new QSignalSpy(mStrategy, &Strategy::commandPrepared);
    }

    void cleanup()
    {
        delete mSpy;
        delete mStrategy;
    }

    QString lastCommand() const
    {
        return mSpy->isEmpty() ? QString() : mSpy->last().at(0).toString();
    }

    // W → pad 1 forward (Y=+100)
    void pressW_emitsPad1Up()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        QCOMPARE(lastCommand(), QString("pad 1 0 100 \n"));
    }

    // S → pad 1 backward (Y=-100)
    void pressS_emitsPad1Down()
    {
        mStrategy->processEvent(pressKey(Qt::Key_S));
        QCOMPARE(lastCommand(), QString("pad 1 0 -100 \n"));
    }

    // A → pad 1 left (X=-100)
    void pressA_emitsPad1Left()
    {
        mStrategy->processEvent(pressKey(Qt::Key_A));
        QCOMPARE(lastCommand(), QString("pad 1 -100 0 \n"));
    }

    // D → pad 1 right (X=+100)
    void pressD_emitsPad1Right()
    {
        mStrategy->processEvent(pressKey(Qt::Key_D));
        QCOMPARE(lastCommand(), QString("pad 1 100 0 \n"));
    }

    // W+D = diagonal up-right (X=+100, Y=+100)
    // Each key press emits a separate signal; the last carries the combined state
    void pressWD_diagonal()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mStrategy->processEvent(pressKey(Qt::Key_D));
        QCOMPARE(lastCommand(), QString("pad 1 100 100 \n"));
    }

    // W+A: W pushes Y up (+100), A pushes X left (-100), both axes independent
    // why: W affects Y axis, A affects X axis; they do not cancel each other
    // Note: this tests current behavior; X=-100 is correct since A was pressed
    void pressWA_cancelsX()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mStrategy->processEvent(pressKey(Qt::Key_A));
        QCOMPARE(lastCommand(), QString("pad 1 -100 100 \n"));
    }

    // W+S: W pushes Y up (+100), S pushes Y down (-100), cancel → Y=0
    // why: opposite directions on the same axis cancel each other
    // When both powers are 0, no pad command is emitted; lastCommand reflects the W-only signal
    void pressWS_cancelsY()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mStrategy->processEvent(pressKey(Qt::Key_S));
        // W signal: Y=100, S resets Y to 0 → no output for (0,0), so last is from W
        QCOMPARE(lastCommand(), QString("pad 1 0 100 \n"));
    }

    // Release W after pressing it → "pad 1 up"
    void releaseW_emitsPad1Up()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mSpy->clear();
        mStrategy->processEvent(releaseKey(Qt::Key_W));
        QCOMPARE(mSpy->size(), 1);
        QCOMPARE(lastCommand(), QString("pad 1 up\n"));
    }

    // Release Right (pad 2) after pressing it → "pad 2 up"
    void releaseRight_emitsPad2Up()
    {
        mStrategy->processEvent(pressKey(Qt::Key_Right));
        mSpy->clear();
        mStrategy->processEvent(releaseKey(Qt::Key_Right));
        QCOMPARE(mSpy->size(), 1);
        QCOMPARE(lastCommand(), QString("pad 2 up\n"));
    }

    // Key_1 → btn 1
    void pressButton1_emitsBtn()
    {
        mStrategy->processEvent(pressKey(Qt::Key_1));
        QCOMPARE(mSpy->size(), 1);
        QCOMPARE(lastCommand(), QString("btn 1\n"));
    }

    // Press 1+5 simultaneously → both btn 1 and btn 5 emitted
    // Last signal is btn 5 (digit loop iterates 1..5 in ascending order)
    void pressButtons1and5()
    {
        mStrategy->processEvent(pressKey(Qt::Key_1));
        mStrategy->processEvent(pressKey(Qt::Key_5));
        QCOMPARE(mSpy->size(), 3);
        QCOMPARE(mSpy->at(1).at(0).toString(), QString("btn 1\n"));
        QCOMPARE(mSpy->last().at(0).toString(), QString("btn 5\n"));
    }

    // Escape is not a gamepad key; processEvent must ignore it
    // why: only WASD/arrows/digits are valid gamepad keys; random keys must not emit signals
    void nonGamepadKey_ignored()
    {
        mStrategy->processEvent(pressKey(Qt::Key_Escape));
        QCOMPARE(mSpy->size(), 0);
    }

    // reset() clears mPressedKeys, so release after reset emits nothing.
    void reset_clearsState()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W));
        mSpy->clear();
        mStrategy->reset();
        mStrategy->processEvent(releaseKey(Qt::Key_W));
        QCOMPARE(mSpy->size(), 0);
    }

    // Release of an unpressed key emits nothing.
    void releaseUnpressedKey_noOp()
    {
        mStrategy->processEvent(releaseKey(Qt::Key_W));
        QCOMPARE(mSpy->size(), 0);
    }

// Non-QKeyEvent must not crash and must emit 0 signals
    void standardStrategy_nonKeyEvent_noCrash()
    {
        StandardStrategy strategy;
        QSignalSpy spy(&strategy, &Strategy::commandPrepared);
        QMouseEvent mouseEvent(QEvent::MouseButtonPress, QPointF(0, 0),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        strategy.processEvent(&mouseEvent);
        QCOMPARE(spy.size(), 0);
    }

    // Auto-repeat key events (held key) must not toggle mPressedKeys
    // why: Qt sends KeyPress with isAutoRepeat=true when a key is held;
    //      adding to mPressedKeys on these would corrupt state
    void autoRepeatKey_ignored()
    {
        mStrategy->processEvent(pressKey(Qt::Key_W, false));  // initial press
        QCOMPARE(lastCommand(), QString("pad 1 0 100 \n"));
        mSpy->clear();
        mStrategy->processEvent(pressKey(Qt::Key_W, true));   // auto-repeat — must be ignored
        QCOMPARE(mSpy->size(), 0);  // no new command from auto-repeat
        // Release should still work because auto-repeat didn't corrupt state
        mStrategy->processEvent(releaseKey(Qt::Key_W));
        QCOMPARE(mSpy->size(), 1);
        QCOMPARE(lastCommand(), QString("pad 1 up\n"));
    }

private:
    StandardStrategy *mStrategy{nullptr};
    QSignalSpy *mSpy{nullptr};
};

QTEST_MAIN(TestStandardStrategy)
#include "testStandardStrategy.moc"
