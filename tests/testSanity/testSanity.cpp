#include <QtTest>

class TestSanity : public QObject
{
    Q_OBJECT
private slots:
    void testSanity() { QVERIFY(true); }
};

QTEST_MAIN(TestSanity)
#include "testSanity.moc"
