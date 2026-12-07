/* Copyright 2017 Konstantin Batoev.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * This file was modified by Konstantin Batoev to make it comply with the requirements of trikRuntime
 * project. See git revision history for detailed changes. */

#include <QNetworkProxy>
#include "connectionManager.h"

ConnectionManager::ConnectionManager(QObject *parent)
	: QObject(parent)
{
	mKeepaliveTimer = new QTimer(this);
	mSocket = new QTcpSocket(this);
	connect(mSocket, &QTcpSocket::stateChanged, this, [this](QAbstractSocket::SocketState state) {
		mIsConnected.store(state == QTcpSocket::ConnectedState);
		Q_EMIT stateChanged(state);
	});
	connect(mKeepaliveTimer, &QTimer::timeout, this, [this]() { write("keepalive 4000\n"); });
}

ConnectionManager::~ConnectionManager()
{
}

void ConnectionManager::init()
{
}

bool ConnectionManager::isConnected() const
{
	return mIsConnected.load();
}

void ConnectionManager::write(const QString &data)
{
	if (!mIsConnected.load()) {
		Q_EMIT dataWasWritten(-1);
		return;
	}

	qint64 result = mSocket->write(data.toLatin1());
	Q_EMIT dataWasWritten(result);
}

void ConnectionManager::reset()
{
	if (mKeepaliveTimer) {
		mKeepaliveTimer->stop();
	}
	if (mSocket) {
		mSocket->disconnectFromHost();
	}
	Q_EMIT dataWasWritten(-1); // simulate disconnect
}

void ConnectionManager::reconnectToHost()
{
	reset();
	mSocket->setProxy(QNetworkProxy::NoProxy);

	disconnect(mSocket, &QTcpSocket::connected, this, nullptr);
	disconnect(mSocket, &QTcpSocket::errorOccurred, this, nullptr);

	QString ip;
	quint16 port {};
	{
		QMutexLocker locker(&mGamepadParamsMutex);
		ip = mGamepadIp;
		port = mGamepadPort;
	}

	auto *timeoutTimer = new QTimer(this);
	timeoutTimer->setSingleShot(true);
	constexpr auto timeout = 3 * 1000;
	timeoutTimer->start(timeout);

	connect(timeoutTimer, &QTimer::timeout, this, [this, timeoutTimer]() {
		timeoutTimer->deleteLater();
		if (mSocket->state() != QTcpSocket::ConnectedState) {
			mSocket->abort();
			Q_EMIT connectionFailed();
		}
	});

	connect(mSocket, &QTcpSocket::connected, this, [this, timeoutTimer]() {
		timeoutTimer->deleteLater();
		mKeepaliveTimer->start(3000);
	});

	connect(mSocket, &QTcpSocket::errorOccurred, this, [this, timeoutTimer](QAbstractSocket::SocketError) {
		timeoutTimer->deleteLater();
		mSocket->abort();
		Q_EMIT connectionFailed();
	});

	mSocket->connectToHost(ip, port);
	mKeepaliveTimer->stop();
}

void ConnectionManager::setGamepadParams(const QString &ip, quint16 port)
{
	QMutexLocker locker(&mGamepadParamsMutex);
	mGamepadIp = ip;
	mGamepadPort = port;
}
