#include <QtTest>
#include <QSignalSpy>
#include "../testHelpers.h"
#include "standardStrategy.h"

class TestSanity : public QObject
{
    Q_OBJECT
private slots:
    // Smoke test: instantiate a core object (StandardStrategy) and verify it processes events
    void testSanity()
    {
        StandardStrategy strategy;
        QSignalSpy spy(&strategy, &Strategy::commandPrepared);
        strategy.processEvent(pressKey(Qt::Key_W));
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.last().at(0).toString(), QString("pad 1 0 100 \n"));
    }
};

QTEST_MAIN(TestSanity)
#include "testSanity.moc"
