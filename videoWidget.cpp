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

#include "videoWidget.h"

#include <QDateTime>
#include <QFontMetrics>
#include <QPainter>

VideoWidget::VideoWidget(QWidget *parent)
	: QWidget(parent)
{
	setMinimumSize(320, 240);

	mNoVideoPixmap = QPixmap(":/images/noVideoSign.png");

	mLoadingMovie = new QMovie(":/images/loading.gif", QByteArray(), this);
	mLoadingLabel = new QLabel(this);
	mLoadingLabel->setMovie(mLoadingMovie);
	mLoadingLabel->setAlignment(Qt::AlignCenter);
	mLoadingLabel->setVisible(false);

	connect(mLoadingMovie, &QMovie::frameChanged, this, [this](int) { mLoadingLabel->update(); });
}

QSize VideoWidget::minimumSizeHint() const
{
	return QSize(320, 240);
}

QImage VideoWidget::lastFrame() const
{
	return mCurrentFrame;
}

void VideoWidget::showFrame(const QImage &frame)
{
	mCurrentFrame = frame;
	updateFps();
	update();
	Q_EMIT frameUpdated();
}

void VideoWidget::setStatus(VideoStatus status)
{
	mStatus = status;
	switch (status) {
	case VideoStatus::LOADING:
	case VideoStatus::RECONNECTING:
		mLoadingLabel->setVisible(true);
		mLoadingMovie->start();
		break;
	default:
		mLoadingMovie->stop();
		mLoadingLabel->setVisible(false);
		break;
	}
	update();
}

void VideoWidget::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event);
	QPainter painter(this);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);

	painter.fillRect(rect(), Qt::black);

	switch (mStatus) {
	case VideoStatus::PLAYING:
		if (!mCurrentFrame.isNull()) {
			const QSize scaled = mCurrentFrame.size().scaled(size(), Qt::KeepAspectRatio);
			const int x = (width() - scaled.width()) / 2;
			const int y = (height() - scaled.height()) / 2;
			painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
			painter.drawImage(QRect(QPoint(x, y), scaled), mCurrentFrame);
		}
		break;
	case VideoStatus::UNAVAILABLE:
		if (!mNoVideoPixmap.isNull()) {
			QPixmap scaled = mNoVideoPixmap.scaled(size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
			int x = (width() - scaled.width()) / 2;
			int y = (height() - scaled.height()) / 2;
			painter.drawPixmap(x, y, scaled);
		}
		break;
	case VideoStatus::DISABLED:
		if (!mNoVideoPixmap.isNull()) {
			painter.setOpacity(0.5);
			QPixmap scaled = mNoVideoPixmap.scaled(size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
			int x = (width() - scaled.width()) / 2;
			int y = (height() - scaled.height()) / 2;
			painter.drawPixmap(x, y, scaled);
			painter.setOpacity(1.0);
		}
		break;
	case VideoStatus::LOADING:
	case VideoStatus::RECONNECTING:
		// Spinner is handled by QLabel overlay
		break;
	}

	drawFpsCounter(painter);
}

void VideoWidget::updateFps()
{
	qint64 now = QDateTime::currentMSecsSinceEpoch();
	mFrameTimestamps.append(now);

	while (mFrameTimestamps.size() > 1 && mFrameTimestamps.first() < now - 1000) {
		mFrameTimestamps.removeFirst();
	}
	if (mFrameTimestamps.size() > 30) {
		mFrameTimestamps.removeFirst();
	}

	if (mFrameTimestamps.size() >= 2) {
		qint64 elapsed = mFrameTimestamps.last() - mFrameTimestamps.first();
		if (elapsed > 0) {
			mFps = (mFrameTimestamps.size() - 1) * 1000.0 / elapsed;
		}
	}
}

void VideoWidget::drawFpsCounter(QPainter &painter)
{
	if (mStatus != VideoStatus::PLAYING) {
		return;
	}

	QString fpsText = QString("FPS: %1").arg(mFps, 0, 'f', 1);

	QFont font = painter.font();
	font.setPointSize(10);
	painter.setFont(font);

	QFontMetrics fm(font);
	int textWidth = fm.horizontalAdvance(fpsText);
	int textHeight = fm.height();

	int padding = 6;
	int pillWidth = textWidth + padding * 2;
	int pillHeight = textHeight + padding;
	int pillX = width() - pillWidth - 8;
	int pillY = height() - pillHeight - 8;

	painter.setPen(Qt::NoPen);
	painter.setBrush(QColor(0, 0, 0, 160));
	painter.drawRoundedRect(pillX, pillY, pillWidth, pillHeight, 4, 4);

	painter.setPen(Qt::white);
	painter.drawText(pillX + padding, pillY + fm.ascent() + padding / 2, fpsText);
}
