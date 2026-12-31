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

#include "mjpegParser.h"

MjpegParser::MjpegParser(QObject *parent)
	: QObject(parent)
{
}

void MjpegParser::setBoundary(const QByteArray &boundary)
{
	mBoundary = boundary;
}

void MjpegParser::setDevice(QIODevice *device)
{
	if (mDevice != device)
		reset();
	mDevice = device;
}

void MjpegParser::setVerifyJpeg(bool verify)
{
	mVerifyJpeg = verify;
}

void MjpegParser::reset()
{
	mBuffer.clear();
}

void MjpegParser::start(bool endOfStream)
{
	if (!mDevice || mBoundary.isEmpty())
		return;

	static constexpr int maxHeaderBytes = 16 * 1024;
	static constexpr int maxFrameBytes = 8 * 1024 * 1024;
	mBuffer.append(mDevice->readAll());
	int pos = 0;
	const QByteArray boundaryMarker = "--" + mBoundary;
	bool foundAnyBoundary = false;

	while (pos < mBuffer.size()) {
		int boundaryPos = mBuffer.indexOf(boundaryMarker, pos);
		if (boundaryPos < 0) {
			if (endOfStream && !foundAnyBoundary)
				Q_EMIT parseError("No valid boundary found");
			// A boundary and its preceding CRLF can span two reads.
			pos = qMax(pos, static_cast<int>(mBuffer.size() - boundaryMarker.size() - 1));
			break;
		}

		foundAnyBoundary = true;

		// Boundary must be at start of buffer or preceded by \r\n
		if (boundaryPos > 0 && mBuffer.mid(boundaryPos - 2, 2) != "\r\n") {
			pos = boundaryPos + 1;
			continue;
		}

		int afterMarker = boundaryPos + boundaryMarker.size();

		// Check for closing boundary --{boundary}--
		bool isClosing = false;
		if (afterMarker + 1 < mBuffer.size() && mBuffer.mid(afterMarker, 2) == "--") {
			isClosing = true;
			afterMarker += 2;
		}

		// Skip \r\n after boundary line
		if (afterMarker < mBuffer.size() && mBuffer.mid(afterMarker, 2) == "\r\n")
			afterMarker += 2;
		else if (afterMarker < mBuffer.size() && mBuffer.at(afterMarker) == '\n')
			afterMarker += 1;

		if (isClosing) {
			pos = mBuffer.size();
			break;
		}

		// Parse headers
		int headersEnd = mBuffer.indexOf("\r\n\r\n", afterMarker);
		if (headersEnd - afterMarker > maxHeaderBytes) {
			Q_EMIT parseError("Frame headers exceed size limit");
			pos = afterMarker;
			continue;
		}
		if (headersEnd < 0) {
			if (!endOfStream && mBuffer.size() - afterMarker <= maxHeaderBytes) {
				pos = boundaryPos;
				break;
			}
			Q_EMIT parseError("Incomplete frame headers");
			pos = afterMarker;
			continue;
		}

		QByteArray headerSection = mBuffer.mid(afterMarker, headersEnd - afterMarker);
		int contentLength = parseContentLength(headerSection);

		int dataStart = headersEnd + 4;

		if (contentLength == 0) {
			pos = dataStart;
			continue;
		}

		QByteArray jpegData;

		if (contentLength > 0) {
			// Use Content-Length to determine frame boundaries
			if (contentLength > maxFrameBytes || contentLength > mBuffer.size() - dataStart) {
				if (!endOfStream && contentLength <= maxFrameBytes) {
					pos = boundaryPos;
					break;
				}
				Q_EMIT parseError("Incomplete frame data");
				const int next = findNextBoundary(dataStart);
				pos = next >= 0 ? next : dataStart;
				continue;
			}
			jpegData = mBuffer.mid(dataStart, contentLength);
			pos = dataStart + contentLength;
			// Skip trailing \r\n
			if (pos < mBuffer.size() && mBuffer.mid(pos, 2) == "\r\n")
				pos += 2;
		} else {
			// No Content-Length - find next boundary to determine frame end
			int nextBoundary = -1;
			if (endOfStream) {
				nextBoundary = findNextDataBoundary(dataStart);
			} else {
				const auto lineStart = mBuffer.indexOf("\r\n" + boundaryMarker, dataStart);
				if (lineStart >= 0)
					nextBoundary = lineStart + 2;
			}
			if (nextBoundary < 0) {
				if (!endOfStream && mBuffer.size() - dataStart <= maxFrameBytes) {
					pos = boundaryPos;
					break;
				}
				Q_EMIT parseError("Incomplete frame (no closing boundary)");
				pos = dataStart;
				continue;
			}
			if (nextBoundary - dataStart > maxFrameBytes) {
				Q_EMIT parseError("Frame exceeds size limit");
				pos = nextBoundary;
				continue;
			}
			jpegData = mBuffer.mid(dataStart, nextBoundary - dataStart);
			// Remove trailing \r\n before next boundary
			if (jpegData.endsWith("\r\n"))
				jpegData.chop(2);
			pos = nextBoundary;
		}

		if (!jpegData.isEmpty()) {
			if (mVerifyJpeg) {
				static const QByteArray jpegStart = QByteArray::fromHex("FFD8");
				static const QByteArray jpegEnd = QByteArray::fromHex("FFD9");
				if (jpegData.startsWith(jpegStart) && jpegData.endsWith(jpegEnd)) {
					Q_EMIT frameReady(jpegData);
				} else {
					Q_EMIT parseError("Corrupt JPEG data");
				}
			} else {
				Q_EMIT frameReady(jpegData);
			}
		}
	}
	if (endOfStream)
		reset();
	else if (pos > 0)
		mBuffer.remove(0, pos);
}

int MjpegParser::findNextBoundary(int startPos) const
{
	const QByteArray boundaryMarker = "--" + mBoundary;
	int pos = startPos;

	while (pos < mBuffer.size()) {
		int idx = mBuffer.indexOf(boundaryMarker, pos);
		if (idx < 0)
			return -1;

		// Accept any occurrence (for recovery from truncated data)
		return idx;
	}

	return -1;
}

int MjpegParser::findNextDataBoundary(int startPos) const
{
	const QByteArray boundaryMarker = "--" + mBoundary;
	const QByteArray lineBoundary = "\r\n" + boundaryMarker;

	// First try standard \r\n-prefixed boundary
	int idx = mBuffer.indexOf(lineBoundary, startPos);
	if (idx >= 0)
		return idx + 2; // Skip the \r\n prefix, return position of --{boundary}

	// Try closing boundary --{boundary}--
	idx = mBuffer.indexOf(boundaryMarker + "--", startPos);
	if (idx >= 0) {
		// Verify it's a valid boundary position
		if (idx == 0 || mBuffer.mid(idx - 2, 2) == "\r\n")
			return idx;
	}

	// For recovery: try bare boundary marker
	idx = mBuffer.indexOf(boundaryMarker, startPos);
	if (idx >= 0)
		return idx;

	return -1;
}

int MjpegParser::parseContentLength(const QByteArray &headers) const
{
	int clPos = headers.indexOf("Content-Length:");
	if (clPos < 0)
		return -1;

	int valueStart = clPos + 15;
	// Skip spaces
	while (valueStart < headers.size() && headers.at(valueStart) == ' ')
		valueStart++;

	int valueEnd = valueStart;
	while (valueEnd < headers.size() && headers.at(valueEnd) != '\r' && headers.at(valueEnd) != '\n')
		valueEnd++;

	QByteArray valueStr = headers.mid(valueStart, valueEnd - valueStart);
	return valueStr.toInt();
}
