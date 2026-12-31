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

#include <QImage>
#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>

#include "httpStream.h"
#include "mjpegParser.h"

enum class VideoStatus { DISABLED, LOADING, PLAYING, RECONNECTING, UNAVAILABLE };

Q_DECLARE_METATYPE(VideoStatus)

class VideoController : public QObject
{
	Q_OBJECT
	Q_DISABLE_COPY(VideoController)

public:
	explicit VideoController(QObject *parent = nullptr);
	~VideoController() override;

	VideoStatus status() const;
	void setUrl(const QString &host, quint16 port);
	void setRetryInterval(int ms);
	void setTimeoutInterval(int ms);
	void startStream();
	void onConnected();
	void onStreamError(const QString &message);
	void onControlConnected();
	void abort();

signals:
	void statusChanged(VideoStatus status);
	void error(const QString &message);
	void startConnection();
	void abortConnection();
	void frameReady(const QImage &frame);

private slots:
	void onRetryTimeout();
	void onTimeoutTimeout();
	void onHttpConnected();
	void onHttpError(const QString &message);
	void onResponseHeadParsed(int statusCode, const QString &contentType, const QString &boundary);
	void onBodyReady();
	void onFrameData(const QByteArray &jpegData);

private:
	void setStatus(VideoStatus newStatus);
	void decodeLatestFrame();
	void resetFrames();

	VideoStatus mStatus {VideoStatus::DISABLED};
	QTimer *mRetryTimer; // Has ownership
	QTimer *mTimeoutTimer; // Has ownership
	HttpStream *mHttpStream {}; // Has ownership
	MjpegParser *mParser {}; // Has ownership
	QThread mDecodeThread;
	QObject *mDecoder {};
	QByteArray mPendingFrame;
	bool mDecodeBusy {};
	bool mDiscardDecode {};
	QString mHost;
	quint16 mPort {};
	int mRetryInterval {5000};
	int mTimeoutInterval {10000};
};
