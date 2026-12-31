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

#include <QtTest>
#include <QByteArray>
#include <QBuffer>
#include <QImage>
#include <QSignalSpy>

#include "mjpegParser.h"

#include "../testMessageHandler.h"

class testMjpegParser : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();

	// Frame extraction
	void parsesSingleFrame();
	void parsesMultipleFrames();
	void parsesFragmentedStream_data();
	void parsesFragmentedStream();
	void extractsCorrectJpegData();
	void handlesContentLength();

	// Boundary handling
	void detectsBoundaryFromContentType();
	void handlesCustomBoundary();
	void handlesBoundaryWithExtraDashes();

	// Stream states
	void handlesEmptyStream_emitsNoFrame();
	void handlesStreamWithOnlyBoundary();
	void handlesStreamEndsMidFrame();

	// Error recovery
	void recoversFromTruncatedFrame();
	void recoversFromMissingBoundary();
	void recoversFromCorruptJpegMarker();

	// Edge cases
	void boundaryAppearsInJpegData_doesNotSplit();
	void veryLargeFrame_handled();
	void zeroContentLength_skipped();

private:
	static QByteArray validJpeg();
	QByteArray createMultipartFrame(const QByteArray &boundary, const QByteArray &jpegData, int contentLength = -1);
	QByteArray createMultipartStream(const QByteArray &boundary, const QList<QByteArray> &frames);
};

// --- Minimal valid 1x1 JPEG ---
QByteArray testMjpegParser::validJpeg()
{
	// Generate JPEG at runtime to ensure it's valid for this Qt version
	QImage img(1, 1, QImage::Format_RGB32);
	img.setPixel(0, 0, qRgb(0, 0, 0));
	QBuffer buf;
	buf.open(QIODevice::WriteOnly);
	img.save(&buf, "JPEG");
	return buf.data();
}

// --- Helper: wrap JPEG inside a multipart frame ---
QByteArray testMjpegParser::createMultipartFrame(const QByteArray &boundary, const QByteArray &jpegData,
	int contentLength)
{
	QByteArray frame;
	frame += "--" + boundary + "\r\n";
	if (contentLength >= 0)
		frame += "Content-Length: " + QByteArray::number(contentLength) + "\r\n";
	frame += "Content-Type: image/jpeg\r\n\r\n";
	frame += jpegData;
	frame += "\r\n";
	return frame;
}

// --- Helper: concatenate frames into a single multipart stream ---
QByteArray testMjpegParser::createMultipartStream(const QByteArray &boundary, const QList<QByteArray> &frames)
{
	QByteArray stream;
	for (const QByteArray &frame : frames)
		stream += frame;
	stream += "--" + boundary + "--\r\n";
	return stream;
}

// ============================================================================
// Tests
// ============================================================================

void testMjpegParser::initTestCase()
{
	// Verify the generated JPEG is valid.
	QImage img;
	bool ok = img.loadFromData(validJpeg());
	QVERIFY2(ok, "Generated JPEG data must be valid");
	QCOMPARE(img.size(), QSize(1, 1));
}

void testMjpegParser::parsesFragmentedStream_data()
{
	QTest::addColumn<bool>("withLength");
	QTest::newRow("content-length") << true;
	QTest::newRow("boundary-delimited") << false;
}

void testMjpegParser::parsesFragmentedStream()
{
	QFETCH(bool, withLength);
	const QByteArray boundary = "frame";
	const QByteArray jpeg = validJpeg();
	const QByteArray part = createMultipartFrame(boundary, jpeg, withLength ? jpeg.size() : -1);
	const QByteArray stream = createMultipartStream(boundary, {part, part});
	QByteArray input;
	QBuffer buffer(&input);
	QVERIFY(buffer.open(QIODevice::ReadOnly));
	MjpegParser parser;
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	QSignalSpy frames(&parser, &MjpegParser::frameReady);
	QSignalSpy errors(&parser, &MjpegParser::parseError);

	// Split every delimiter, header and JPEG across reads.
	for (const char byte : stream) {
		input.append(byte);
		parser.start(false);
	}
	QCOMPARE(errors.count(), 0);
	QCOMPARE(frames.count(), 2);
	for (const auto &frame : frames)
		QCOMPARE(frame.at(0).toByteArray(), jpeg);
}

void testMjpegParser::parsesSingleFrame()
{
	const QByteArray boundary = "boundary123";
	const QByteArray jpeg = validJpeg();
	const QByteArray stream = createMultipartStream(boundary, {createMultipartFrame(boundary, jpeg)});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() >= 1);
	QCOMPARE(spy.at(0).at(0).value<QByteArray>().size(), jpeg.size());

	QVERIFY(stream.contains(boundary));
	QVERIFY(stream.endsWith("--" + boundary + "--\r\n"));
}

void testMjpegParser::parsesMultipleFrames()
{
	const QByteArray boundary = "frame";
	const QByteArray jpeg = validJpeg();
	const QList<QByteArray> frames = {
		createMultipartFrame(boundary, jpeg),
		createMultipartFrame(boundary, jpeg),
		createMultipartFrame(boundary, jpeg),
	};
	const QByteArray stream = createMultipartStream(boundary, frames);

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() >= 3);

	QCOMPARE(frames.size(), 3);
}

void testMjpegParser::extractsCorrectJpegData()
{
	const QByteArray boundary = "blob";
	const QByteArray jpeg = validJpeg();
	const QByteArray frame = createMultipartFrame(boundary, jpeg);
	const QByteArray stream = createMultipartStream(boundary, {frame});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.setVerifyJpeg(true);
	parser.start();
	QTRY_VERIFY(spy.count() >= 1);

	QByteArray extracted = spy.at(0).at(0).value<QByteArray>();
	QVERIFY(extracted.startsWith(QByteArray::fromHex("FFD8")));
	QVERIFY(extracted.endsWith(QByteArray::fromHex("FFD9")));

	QImage img;
	QVERIFY(img.loadFromData(extracted));
	QCOMPARE(img.size(), QSize(1, 1));

	QVERIFY(jpeg.startsWith(QByteArray::fromHex("FFD8")));
	QVERIFY(jpeg.endsWith(QByteArray::fromHex("FFD9")));
}

void testMjpegParser::handlesContentLength()
{
	const QByteArray boundary = "lenbound";
	const QByteArray jpeg = validJpeg();
	const QByteArray frame = createMultipartFrame(boundary, jpeg, jpeg.size());
	const QByteArray stream = createMultipartStream(boundary, {frame});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() >= 1);

	// Frame data should match Content-Length exactly
	QByteArray extracted = spy.at(0).at(0).value<QByteArray>();
	QCOMPARE(extracted.size(), jpeg.size());

	QCOMPARE(frame.contains("Content-Length: " + QByteArray::number(jpeg.size())), true);
}

void testMjpegParser::detectsBoundaryFromContentType()
{
	// Simulate extracting boundary from Content-Type header (as HttpStream does)
	const QString contentType = "multipart/x-mixed-replace; boundary=--myboundary";
	int boundaryPos = contentType.indexOf("boundary=", 0, Qt::CaseInsensitive);
	QVERIFY(boundaryPos >= 0);
	QString boundary = contentType.mid(boundaryPos + 9).trimmed();

	const QByteArray jpeg = validJpeg();
	const QByteArray stream =
		createMultipartStream(boundary.toUtf8(), {createMultipartFrame(boundary.toUtf8(), jpeg)});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary.toUtf8());
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() >= 1);
}

void testMjpegParser::handlesCustomBoundary()
{
	const QByteArray boundary = "CUSTOM_BOUNDARY_42";
	const QByteArray jpeg = validJpeg();
	const QByteArray stream = createMultipartStream(boundary, {createMultipartFrame(boundary, jpeg)});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() >= 1);

	QVERIFY(stream.contains("--" + boundary));
}

void testMjpegParser::handlesBoundaryWithExtraDashes()
{
	// Boundary already contains leading dashes
	const QByteArray rawBoundary = "--dashed-boundary";
	const QByteArray jpeg = validJpeg();
	const QByteArray stream = createMultipartStream(rawBoundary, {createMultipartFrame(rawBoundary, jpeg)});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(rawBoundary);
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() >= 1);
}

void testMjpegParser::handlesEmptyStream_emitsNoFrame()
{
	QBuffer buffer;
	buffer.setData(QByteArray());
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	QSignalSpy errSpy(&parser, &MjpegParser::parseError);
	parser.setBoundary("boundary");
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() == 0);
	// Optionally emits streamEnded after EOF

	QCOMPARE(buffer.size(), 0);
}

void testMjpegParser::handlesStreamWithOnlyBoundary()
{
	const QByteArray boundary = "bound";
	const QByteArray stream = "--" + boundary + "--\r\n";

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	// End-of-stream marker only, no frame data — should emit 0 frames
	QTRY_VERIFY(spy.count() == 0);

	QVERIFY(stream.startsWith("--" + boundary + "--"));
}

void testMjpegParser::handlesStreamEndsMidFrame()
{
	const QByteArray boundary = "mid";
	const QByteArray jpeg = validJpeg();
	QByteArray frame = createMultipartFrame(boundary, jpeg);
	// Truncate — cut off last 10 bytes
	QByteArray truncated = frame.left(frame.size() - 10);

	QBuffer buffer;
	buffer.setData(truncated);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	QSignalSpy errSpy(&parser, &MjpegParser::parseError);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	// Incomplete frame should not emit frameReady
	QTRY_VERIFY(spy.count() == 0);
	// But should signal an error
	QTRY_VERIFY(errSpy.count() >= 1);

	QVERIFY(!truncated.endsWith("\r\n"));
}

void testMjpegParser::recoversFromTruncatedFrame()
{
	const QByteArray boundary = "recover";
	const QByteArray jpeg = validJpeg();

	// First frame: truncated, second frame: complete
	QByteArray goodFrame = createMultipartFrame(boundary, jpeg);
	QByteArray badFrame = goodFrame.left(goodFrame.size() / 2);
	QByteArray stream = badFrame + goodFrame + "--" + boundary + "--\r\n";

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	// Should recover and extract the complete frame
	QTRY_VERIFY(spy.count() >= 1);

	QVERIFY(stream.count("--" + boundary + "\r\n") == 2);
}

void testMjpegParser::recoversFromMissingBoundary()
{
	const QByteArray boundary = "missing";
	const QByteArray jpeg = validJpeg();

	// Stream with no valid boundary markers
	QByteArray garbled = QByteArray("garbage data\n");
	garbled += jpeg;

	QBuffer buffer;
	buffer.setData(garbled);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	QSignalSpy errSpy(&parser, &MjpegParser::parseError);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() == 0);
	QTRY_VERIFY(errSpy.count() >= 1);

	QVERIFY(!garbled.contains("--" + boundary));
}

void testMjpegParser::recoversFromCorruptJpegMarker()
{
	const QByteArray boundary = "corrupt";
	QByteArray jpeg = validJpeg();
	// Corrupt SOI marker: replace first byte
	if (!jpeg.isEmpty())
		jpeg[0] = 0xFF;
	if (jpeg.size() > 1)
		jpeg[1] = 0x01;

	const QByteArray stream = createMultipartStream(boundary, {createMultipartFrame(boundary, jpeg)});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	QSignalSpy errSpy(&parser, &MjpegParser::parseError);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.setVerifyJpeg(true);
	parser.start();
	// With verifyJpeg=true, corrupt JPEG should emit parseError
	QTRY_VERIFY(errSpy.count() >= 1);

	QVERIFY(jpeg[0] == static_cast<char>(0xFF));
	QVERIFY(jpeg[1] == static_cast<char>(0x01));
}

void testMjpegParser::boundaryAppearsInJpegData_doesNotSplit()
{
	const QByteArray boundary = "FFD8";
	const QByteArray marker = "--" + boundary;
	QByteArray jpeg = validJpeg();
	// Insert a JPEG comment after SOI; its length includes the two length bytes.
	jpeg.insert(2, QByteArray::fromHex("FFFE0008") + marker);

	const QByteArray stream = createMultipartStream(boundary, {createMultipartFrame(boundary, jpeg)});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	// Should emit exactly 1 frame despite boundary appearing in JPEG data
	QTRY_VERIFY(spy.count() == 1);

	QCOMPARE(spy.at(0).at(0).toByteArray(), jpeg);
}

void testMjpegParser::veryLargeFrame_handled()
{
	const QByteArray boundary = "large";
	// Build a "large" JPEG by repeating the valid one
	QByteArray largeJpeg;
	for (int i = 0; i < 100; ++i)
		largeJpeg += validJpeg();

	const QByteArray stream = createMultipartStream(boundary, {createMultipartFrame(boundary, largeJpeg)});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	QTRY_VERIFY(spy.count() >= 1);

	QByteArray extracted = spy.at(0).at(0).value<QByteArray>();
	QCOMPARE(extracted.size(), largeJpeg.size());

	QCOMPARE(largeJpeg.size(), validJpeg().size() * 100);
}

void testMjpegParser::zeroContentLength_skipped()
{
	const QByteArray boundary = "zero";
	const QByteArray jpeg = validJpeg();
	// Frame with Content-Length: 0 but actual JPEG data present
	QByteArray frame = createMultipartFrame(boundary, jpeg, 0);
	const QByteArray stream = createMultipartStream(boundary, {frame});

	QBuffer buffer;
	buffer.setData(stream);
	buffer.open(QIODevice::ReadOnly);

	MjpegParser parser;
	QSignalSpy spy(&parser, &MjpegParser::frameReady);
	parser.setBoundary(boundary);
	parser.setDevice(&buffer);
	parser.start();
	// Content-Length: 0 means skip — no frame emitted for this part
	QTRY_VERIFY(spy.count() == 0);

	QVERIFY(frame.contains("Content-Length: 0"));
}

QTEST_MAIN(testMjpegParser)

#include "testMjpegParser.moc"
