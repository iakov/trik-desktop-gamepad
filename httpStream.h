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

#pragma once

#include <QBuffer>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

class HttpStream : public QObject
{
	Q_OBJECT
	Q_DISABLE_COPY(HttpStream)

public:
	explicit HttpStream(QObject *parent = nullptr);
	~HttpStream() override;

	void connectToHost(const QString &host, quint16 port);
	void abort();
	void close();
	bool isConnected() const;
	QIODevice *body() const;

signals:
	void connected();
	void disconnected();
	void error(const QString &message);
	void responseHeadParsed(int statusCode, const QString &contentType, const QString &boundary);
	void bodyReady();

private Q_SLOTS:
	void onConnected();
	void onDisconnected();
	void onReadyRead();
	void onError(QAbstractSocket::SocketError socketError);
	void onTimeout();

private:
	void parseResponseHead(const QByteArray &data);
	void sendHttpGetRequest();

	QTcpSocket *mSocket {}; // Has ownership
	QTimer *mTimeoutTimer {}; // Has ownership
	QString mHost;
	quint16 mPort {};
	QByteArray mBuffer;
	QByteArray mBodyData; // Owned — value member, managed by QBuffer
	QBuffer *mBodyBuffer; // Does not have ownership — wraps mBodyData
	bool mHeadParsed {false};
	int mStatusCode {};
	QString mContentType;
	QString mBoundary;
	static const int CONNECT_TIMEOUT_MS = 4000;
};
