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

#include <QObject>
#include <QByteArray>
#include <QIODevice>

class MjpegParser : public QObject
{
	Q_OBJECT
	Q_DISABLE_COPY(MjpegParser)

public:
	explicit MjpegParser(QObject *parent = nullptr);

	void setBoundary(const QByteArray &boundary);
	void setDevice(QIODevice *device);
	void setVerifyJpeg(bool verify);
	void start(bool endOfStream = true);
	void reset();

signals:
	void frameReady(const QByteArray &jpegData);
	void parseError(const QString &message);

private:
	int findNextBoundary(int startPos) const;
	int findNextDataBoundary(int startPos) const;
	int parseContentLength(const QByteArray &headers) const;

	QByteArray mBoundary;
	QIODevice *mDevice {}; // Does not have ownership
	QByteArray mBuffer;
	bool mVerifyJpeg {};
};
