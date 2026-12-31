/* Copyright 2026 Iakov Kirilenko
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
 * limitations under the License. */

#include "httpStream.h"

HttpStream::HttpStream(QObject *parent)
	: QObject(parent)
{
	mBodyBuffer = new QBuffer(&mBodyData, this);
}

HttpStream::~HttpStream()
{
	if (mTimeoutTimer)
		mTimeoutTimer->stop();
	if (mSocket)
		mSocket->abort();
}

void HttpStream::connectToHost(const QString &host, quint16 port)
{
	if (!mSocket) {
		mSocket = new QTcpSocket(this);
		mSocket->setReadBufferSize(256 * 1024);
		mTimeoutTimer = new QTimer(this);
		mTimeoutTimer->setSingleShot(true);
		connect(mSocket, &QTcpSocket::connected, this, &HttpStream::onConnected);
		connect(mSocket, &QTcpSocket::disconnected, this, &HttpStream::onDisconnected);
		connect(mSocket, &QTcpSocket::readyRead, this, &HttpStream::onReadyRead);
		connect(mSocket, &QTcpSocket::errorOccurred, this, &HttpStream::onError);
		connect(mTimeoutTimer, &QTimer::timeout, this, &HttpStream::onTimeout);
	}

	mHost = host;
	mPort = port;
	mHeadParsed = false;
	mBuffer.clear();
	mBodyData.clear();
	mBodyBuffer->close();
	mStatusCode = 0;
	mContentType.clear();
	mBoundary.clear();

	mTimeoutTimer->stop();
	mSocket->abort();

	mSocket->connectToHost(host, port);
	mTimeoutTimer->start(CONNECT_TIMEOUT_MS);
}

void HttpStream::abort()
{
	if (mTimeoutTimer)
		mTimeoutTimer->stop();
	if (mSocket)
		mSocket->abort();
}

void HttpStream::close()
{
	if (mTimeoutTimer)
		mTimeoutTimer->stop();
	if (mSocket)
		mSocket->disconnectFromHost();
}

bool HttpStream::isConnected() const
{
	return mSocket && mSocket->state() == QAbstractSocket::ConnectedState;
}

QIODevice *HttpStream::body() const
{
	return mBodyBuffer;
}

void HttpStream::onConnected()
{
	Q_EMIT connected();
	sendHttpGetRequest();
}

void HttpStream::onDisconnected()
{
	Q_EMIT disconnected();
}

void HttpStream::onReadyRead()
{
	QByteArray newData = mSocket->readAll();
	if (!mHeadParsed) {
		mBuffer.append(newData);
		int headerEnd = mBuffer.indexOf("\r\n\r\n");
		int termLen = 4;
		if (headerEnd == -1) {
			headerEnd = mBuffer.indexOf("\n\n");
			termLen = 2;
		}
		if (headerEnd != -1) {
			parseResponseHead(mBuffer.left(headerEnd));
			mHeadParsed = true;
			mTimeoutTimer->stop();

			mBodyData = mBuffer.mid(headerEnd + termLen);
			mBuffer.clear();
			mBodyBuffer->open(QIODevice::ReadOnly);

			if (mStatusCode == 200) {
				Q_EMIT responseHeadParsed(mStatusCode, mContentType, mBoundary);
				Q_EMIT bodyReady();
			} else {
				Q_EMIT error(QString("HTTP error: %1").arg(mStatusCode));
			}
		} else if (mBuffer.size() > 16 * 1024) {
			abort();
			Q_EMIT error(QStringLiteral("HTTP response headers exceed size limit"));
		}
	} else {
		if (mStatusCode != 200)
			return;
		// QBuffer advances its cursor but retains the bytes it has read.
		mBodyData.remove(0, static_cast<int>(mBodyBuffer->pos()));
		mBodyBuffer->seek(0);
		mBodyData.append(newData);
		Q_EMIT bodyReady();
	}
}

void HttpStream::onError(QAbstractSocket::SocketError socketError)
{
	mTimeoutTimer->stop();

	QString msg;
	switch (socketError) {
	case QAbstractSocket::ConnectionRefusedError:
		msg = "Connection refused";
		break;
	case QAbstractSocket::RemoteHostClosedError:
		msg = "Remote host closed connection";
		break;
	case QAbstractSocket::HostNotFoundError:
		msg = "Host not found";
		break;
	case QAbstractSocket::SocketTimeoutError:
		msg = "Socket timeout";
		break;
	case QAbstractSocket::NetworkError:
		msg = "Network error";
		break;
	default:
		msg = QString("Socket error: %1").arg(socketError);
		break;
	}
	Q_EMIT error(msg);
}

void HttpStream::onTimeout()
{
	Q_EMIT error("Connection timed out");
	mSocket->abort();
}

void HttpStream::parseResponseHead(const QByteArray &data)
{
	int firstLineEnd = data.indexOf("\r\n");
	if (firstLineEnd == -1) {
		return;
	}

	QByteArray statusLine = data.left(firstLineEnd);
	int spacePos = statusLine.indexOf(' ');
	if (spacePos == -1) {
		return;
	}
	int spacePos2 = statusLine.indexOf(' ', spacePos + 1);
	QByteArray codeStr = statusLine.mid(spacePos + 1, spacePos2 - spacePos - 1);
	mStatusCode = codeStr.toInt();

	int headerStart = firstLineEnd + 2;
	while (headerStart < data.size()) {
		int lineEnd = data.indexOf("\r\n", headerStart);
		if (lineEnd == -1) {
			lineEnd = data.size();
		}
		if (lineEnd == headerStart) {
			break;
		}

		QByteArray headerLine = data.mid(headerStart, lineEnd - headerStart);
		int colonPos = headerLine.indexOf(':');
		if (colonPos != -1) {
			QString name = QString::fromUtf8(headerLine.left(colonPos)).trimmed().toLower();
			QString value = QString::fromUtf8(headerLine.mid(colonPos + 1)).trimmed();

			if (name == "content-type") {
				mContentType = value;
				int boundaryPos = value.indexOf("boundary=", 0, Qt::CaseInsensitive);
				if (boundaryPos != -1) {
					mBoundary = value.mid(boundaryPos + 9).trimmed();
					if (mBoundary.startsWith('"') && mBoundary.endsWith('"')) {
						mBoundary = mBoundary.mid(1, mBoundary.length() - 2);
					}
				}
			}
		}

		headerStart = lineEnd + 2;
	}
}

void HttpStream::sendHttpGetRequest()
{
	QByteArray request = QString("GET /?action=stream HTTP/1.1\r\n"
				     "Host: %1:%2\r\n"
				     "Connection: close\r\n"
				     "\r\n")
	                             .arg(mHost)
	                             .arg(mPort)
	                             .toUtf8();
	mSocket->write(request);
}
