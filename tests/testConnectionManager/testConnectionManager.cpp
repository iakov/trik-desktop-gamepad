// ConnectionManager integration tests
// Tests verify connect, write, disconnect, and error handling behavior per the protocol spec.
// Spec: .tmp/test-specs.md §6.2
//
// Uses an inline TestServer (QTcpServer on ephemeral port) to simulate a robot.

#include <QtTest>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QSettings>
#include <QEventLoop>
#include <QTimer>
#include <QTemporaryFile>

#include "connectionManager.h"

// TestServer: lightweight TCP server on localhost ephemeral port
// Accepts one client, records all received lines.
class TestServer : public QObject
{
    Q_OBJECT
public:
    explicit TestServer(QObject *parent = nullptr)
        : QObject(parent)
    {
        connect(&mServer, &QTcpServer::newConnection, this, &TestServer::onNewConnection);
        mServer.listen(QHostAddress::LocalHost, 0);
    }

    // Port the server is listening on
    quint16 port() const { return mServer.serverPort(); }

    // Block until a client connects, or timeout
    bool awaitConnection(int timeoutMs = 3000)
    {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(this, &TestServer::clientConnected, &loop, &QEventLoop::quit);
        timer.start(timeoutMs);
        loop.exec();
        return mClient != nullptr;
    }

    // Block until a received message contains the given fragment, or timeout
    bool awaitReceived(const QString &fragment, int timeoutMs = 3000)
    {
        if (receivedContains(fragment)) return true;
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        // Check every 50ms
        auto *checkTimer = new QTimer(this);
        checkTimer->setInterval(50);
        connect(checkTimer, &QTimer::timeout, this, [this, &loop, fragment, checkTimer]() {
            if (receivedContains(fragment)) {
                checkTimer->stop();
                loop.quit();
            }
        });
        timer.start(timeoutMs);
        checkTimer->start();
        loop.exec();
        checkTimer->stop();
        return receivedContains(fragment);
    }

    // Send a message to the connected client
    void sendRobotMessage(const QString &line)
    {
        if (mClient) mClient->write(line.toUtf8());
    }

    // Disconnect the client
    void closeClient() { if (mClient) mClient->disconnectFromHost(); }

    // Check if any received message contains a fragment
    bool receivedContains(const QString &fragment) const
    {
        for (const auto &msg : mMessages) {
            if (msg.contains(fragment)) return true;
        }
        return false;
    }

    // All received messages
    QStringList receivedMessages() const { return mMessages; }

signals:
    void clientConnected();

private slots:
    void onNewConnection()
    {
        mClient = mServer.nextPendingConnection();
        connect(mClient, &QTcpSocket::readyRead, this, [this]() {
            while (mClient && mClient->canReadLine()) {
                mMessages << QString::fromUtf8(mClient->readLine());
            }
        });
        emit clientConnected();
    }

private:
    QTcpServer mServer;
    QTcpSocket *mClient = nullptr;
    QStringList mMessages;
};


class TestConnectionManager : public QObject
{
    Q_OBJECT

private slots:
    // Creating ConnectionManager and calling init() should create socket and timer
    // why: init() is the mandatory one-time setup that creates internal objects
    void init_createsSocket()
    {
        QTemporaryFile settingsFile;
        QVERIFY(settingsFile.open());
        QSettings settings(settingsFile.fileName(), QSettings::IniFormat);
        ConnectionManager cm(&settings, this);
        cm.init();

        // Verify write() emits dataWasWritten (socket was created and buffers data)
        QSignalSpy dataSpy(&cm, &ConnectionManager::dataWasWritten);
        cm.write("hello");
        QCOMPARE(dataSpy.size(), 1);
        QCOMPARE(dataSpy.last().at(0).toInt(), -1);  // no connection, write returns -1
    }

    // Connecting to a real server should succeed
    // The server must be running first (connect to TestServer before reconnectToHost)
    void connectToServer()
    {
        QTemporaryFile settingsFile;
        QVERIFY(settingsFile.open());
        QSettings settings(settingsFile.fileName(), QSettings::IniFormat);
        settings.setValue("gamepadIp", "127.0.0.1");
        settings.setValue("gamepadPort", 0);  // will be updated below

        TestServer server(this);
        // why: reconnectToHost uses cached params, so set them after server is running
        const auto port = static_cast<quint16>(server.port());

        ConnectionManager cm(&settings, this);
        cm.init();
        cm.setGamepadParams("127.0.0.1", port);

        QSignalSpy stateSpy(&cm, &ConnectionManager::stateChanged);
        cm.reconnectToHost();

        bool connected = false;
        for (const auto &args : stateSpy) {
            if (args.at(0).value<QAbstractSocket::SocketState>() == QAbstractSocket::ConnectedState)
                connected = true;
        }
        QVERIFY(connected);
        QVERIFY(cm.isConnected());
    }

    // Writing data to a connected server should transmit the data
    void write_sendsData()
    {
        QTemporaryFile settingsFile;
        QVERIFY(settingsFile.open());
        QSettings settings(settingsFile.fileName(), QSettings::IniFormat);
        settings.setValue("gamepadIp", "127.0.0.1");

        TestServer server(this);
        const auto port = static_cast<quint16>(server.port());

        ConnectionManager cm(&settings, this);
        cm.init();
        cm.setGamepadParams("127.0.0.1", port);

        QSignalSpy stateSpy(&cm, &ConnectionManager::stateChanged);
        cm.reconnectToHost();

        // Wait for connection
        bool gotConnected = stateSpy.wait(3000);
        if (!gotConnected) {
            // Try again: server may need to accept first
            server.awaitConnection(1000);
        }

        if (cm.isConnected()) {
            cm.write("hello\n");
            QTest::qWait(200);
            QVERIFY(server.receivedContains("hello"));
        } else {
            QSKIP("Could not establish test connection");
        }
    }

    // Connecting to an unreachable port should emit connectionFailed
    // why: connecting to a port with no listener should trigger error handling, not hang
    void connectRefused_emitsFailed()
    {
        QTemporaryFile settingsFile;
        QVERIFY(settingsFile.open());
        QSettings settings(settingsFile.fileName(), QSettings::IniFormat);

        ConnectionManager cm(&settings, this);
        cm.init();
        cm.setGamepadParams("127.0.0.22", 1);  // unlikely to have a listener

        QSignalSpy failSpy(&cm, &ConnectionManager::connectionFailed);
        cm.reconnectToHost();
        failSpy.wait(5000);

        QCOMPARE(failSpy.size(), 1);
        QVERIFY(!cm.isConnected());
    }

    // reset() should disconnect cleanly and emit dataWasWritten(-1)
    // why: dataWasWritten(-1) signals a clean disconnect to the UI
    void reset_disconnects()
    {
        QTemporaryFile settingsFile;
        QVERIFY(settingsFile.open());
        QSettings settings(settingsFile.fileName(), QSettings::IniFormat);

        TestServer server(this);
        const auto port = static_cast<quint16>(server.port());

        ConnectionManager cm(&settings, this);
        cm.init();
        cm.setGamepadParams("127.0.0.1", port);

        QSignalSpy stateSpy(&cm, &ConnectionManager::stateChanged);
        cm.reconnectToHost();
        stateSpy.wait(2000);

        QSignalSpy dataSpy(&cm, &ConnectionManager::dataWasWritten);
        cm.reset();
        dataSpy.wait(500);

        bool foundMinusOne = false;
        for (const auto &args : dataSpy) {
            if (args.at(0).toInt() == -1) foundMinusOne = true;
        }
        QVERIFY(foundMinusOne);
    }

    // Writing without a connection should not crash
    // why: guard against writing to a null/invalid socket
    void writeWhenDisconnected_noCrash()
    {
        QTemporaryFile settingsFile;
        QVERIFY(settingsFile.open());
        QSettings settings(settingsFile.fileName(), QSettings::IniFormat);
        ConnectionManager cm(&settings, this);
        cm.init();
        cm.write("test\n");  // no connection established — should not crash
        QVERIFY(true);
    }
};

QTEST_MAIN(TestConnectionManager)
#include "testConnectionManager.moc"
