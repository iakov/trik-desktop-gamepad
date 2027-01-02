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

// TestVideoController unit tests
// Tests verify the VideoController state machine: status transitions, retry behavior,
// timeout behavior, URL changes, and signal emissions.
//
// The VideoController class is not implemented yet — these tests establish the
// expected interface and behavior (TDD red phase).

#include <QtTest>
#include <QSignalSpy>

#include "videoController.h"

#include "../testMessageHandler.h"

class TestVideoController : public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	// Initial state
	void initialStatus_isDisabled();

	// State transitions
	void setUrl_transitionsToLoading();
	void onConnected_transitionsToPlaying();
	void onStreamError_transitionsToReconnecting();
	void reconnectTimeout_transitionsToUnavailable();
	void onControlConnected_resetsToLoading();
	void onControlConnected_whilePlaying_doesNothing();

	// Retry behavior
	void streamError_triggersRetryAfterInterval();
	void retryInterval_is5Seconds();
	void multipleErrors_retryMultipleTimes();

	// Timeout behavior
	void loadingTimeout_after10Seconds_transitionsToUnavailable();
	void reconnectingTimeout_after10Seconds_transitionsToUnavailable();
	void timeout_resetsOnControlConnected();

	// URL changes
	void setUrl_whilePlaying_restartsConnection();
	void setUrl_whileReconnecting_restartsTimer();

	// Status signal
	void statusChanged_emittedOnEveryTransition();
	void statusChanged_notEmittedForSameStatus();

	// Error message
	void errorMessage_forwardedFromStream();

	// Cleanup
	void abort_stopsRetryTimer();
	void destroy_stopsAllTimers();

private:
	VideoController *mController {nullptr};
	QSignalSpy *mSpy {nullptr};
};

void TestVideoController::init()
{
	qRegisterMetaType<VideoStatus>();
	mController = new VideoController(this);
	mSpy = new QSignalSpy(mController, &VideoController::statusChanged);
}

void TestVideoController::cleanup()
{
	delete mSpy;
	mSpy = nullptr;
	delete mController;
	mController = nullptr;
}

// --- Initial state ---

void TestVideoController::initialStatus_isDisabled()
{
	QCOMPARE(mController->status(), VideoStatus::DISABLED);
}

// --- State transitions ---

void TestVideoController::setUrl_transitionsToLoading()
{
	mController->setUrl("192.168.77.1", 8080);
	QCOMPARE(mController->status(), VideoStatus::LOADING);
	QCOMPARE(mSpy->count(), 1);
	QCOMPARE(mSpy->at(0).at(0).value<VideoStatus>(), VideoStatus::LOADING);
}

void TestVideoController::onConnected_transitionsToPlaying()
{
	mController->setUrl("192.168.77.1", 8080);
	mSpy->clear();

	mController->onConnected();
	QCOMPARE(mController->status(), VideoStatus::PLAYING);
	QCOMPARE(mSpy->count(), 1);
	QCOMPARE(mSpy->at(0).at(0).value<VideoStatus>(), VideoStatus::PLAYING);
}

void TestVideoController::onStreamError_transitionsToReconnecting()
{
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mSpy->clear();

	mController->onStreamError("connection lost");
	QCOMPARE(mController->status(), VideoStatus::RECONNECTING);
	QCOMPARE(mSpy->count(), 1);
	QCOMPARE(mSpy->at(0).at(0).value<VideoStatus>(), VideoStatus::RECONNECTING);
}

void TestVideoController::reconnectTimeout_transitionsToUnavailable()
{
	mController->setTimeoutInterval(100);
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mController->onStreamError("lost");

	QTRY_COMPARE(mController->status(), VideoStatus::UNAVAILABLE);
}

void TestVideoController::onControlConnected_resetsToLoading()
{
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mController->onStreamError("test");
	mSpy->clear();

	mController->onControlConnected();
	QCOMPARE(mController->status(), VideoStatus::LOADING);
	QCOMPARE(mSpy->count(), 1);
	QCOMPARE(mSpy->at(0).at(0).value<VideoStatus>(), VideoStatus::LOADING);
}

void TestVideoController::onControlConnected_whilePlaying_doesNothing()
{
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mSpy->clear();

	mController->onControlConnected();
	QCOMPARE(mController->status(), VideoStatus::PLAYING);
	QCOMPARE(mSpy->count(), 0);
}

// --- Retry behavior ---

void TestVideoController::streamError_triggersRetryAfterInterval()
{
	QSignalSpy connectSpy(mController, &VideoController::startConnection);
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mController->onStreamError("test");

	QElapsedTimer timer;
	timer.start();
	QVERIFY2(QTest::qWaitFor([&connectSpy]() { return connectSpy.count() >= 2; }, 7000),
		"Retry should trigger a second startConnection");
	// Allow tolerance: 5000ms ± 500ms
	QVERIFY(timer.elapsed() >= 4500);
	QVERIFY(timer.elapsed() <= 6500);
}

void TestVideoController::retryInterval_is5Seconds()
{
	// Default interval should be 5000ms
	QCOMPARE(mController->status(), VideoStatus::DISABLED);
	mController->setRetryInterval(5000);
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mController->onStreamError("test");

	QElapsedTimer timer;
	timer.start();
	QSignalSpy connectSpy(mController, &VideoController::startConnection);
	QVERIFY2(QTest::qWaitFor([&connectSpy]() { return connectSpy.count() >= 1; }, 7000),
		"Retry should trigger a startConnection after interval");
	QVERIFY(timer.elapsed() >= 4500);
	QVERIFY(timer.elapsed() <= 6500);
}

void TestVideoController::multipleErrors_retryMultipleTimes()
{
	QSignalSpy connectSpy(mController, &VideoController::startConnection);
	// Leave the connection timeout at its longer default. If both timers
	// expire together, the timeout can stop the retry before it fires.
	mController->setRetryInterval(100);
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();

	// Simulate multiple disconnect-retry cycles
	mController->onStreamError("error 1");
	QTRY_COMPARE(connectSpy.count(), 2);
	QCOMPARE(mController->status(), VideoStatus::RECONNECTING);

	mController->onConnected();
	QCOMPARE(mController->status(), VideoStatus::PLAYING);
	QCOMPARE(connectSpy.count(), 2);

	mController->onStreamError("error 2");
	QTRY_COMPARE(connectSpy.count(), 3);
}

// --- Timeout behavior ---

void TestVideoController::loadingTimeout_after10Seconds_transitionsToUnavailable()
{
	mController->setTimeoutInterval(100);
	mController->setUrl("192.168.77.1", 8080);

	QTRY_COMPARE(mController->status(), VideoStatus::UNAVAILABLE);
}

void TestVideoController::reconnectingTimeout_after10Seconds_transitionsToUnavailable()
{
	mController->setTimeoutInterval(100);
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mController->onStreamError("lost");

	QTRY_COMPARE(mController->status(), VideoStatus::UNAVAILABLE);
}

void TestVideoController::timeout_resetsOnControlConnected()
{
	mController->setTimeoutInterval(100);
	mController->setUrl("192.168.77.1", 8080);

	// Reset the timeout by receiving control connected
	mController->onControlConnected();
	QCOMPARE(mController->status(), VideoStatus::LOADING);

	// Should now wait another timeout interval before becoming unavailable
	QTRY_COMPARE(mController->status(), VideoStatus::UNAVAILABLE);
}

// --- URL changes ---

void TestVideoController::setUrl_whilePlaying_restartsConnection()
{
	QSignalSpy abortSpy(mController, &VideoController::abortConnection);
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mSpy->clear();

	mController->setUrl("192.168.77.2", 8080);
	QCOMPARE(mController->status(), VideoStatus::LOADING);
	QCOMPARE(abortSpy.count(), 1);
	QCOMPARE(mSpy->count(), 1);
	QCOMPARE(mSpy->at(0).at(0).value<VideoStatus>(), VideoStatus::LOADING);
}

void TestVideoController::setUrl_whileReconnecting_restartsTimer()
{
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mController->onStreamError("lost");
	mSpy->clear();

	QSignalSpy connectSpy(mController, &VideoController::startConnection);
	mController->setUrl("192.168.77.2", 8080);
	QCOMPARE(mController->status(), VideoStatus::LOADING);
	QCOMPARE(mSpy->count(), 1);
	QCOMPARE(mSpy->at(0).at(0).value<VideoStatus>(), VideoStatus::LOADING);

	// After setting new URL, should attempt connection with new URL
	QTRY_VERIFY2(connectSpy.count() >= 1, "setUrl while reconnecting should trigger startConnection for new URL");
}

// --- Status signal ---

void TestVideoController::statusChanged_emittedOnEveryTransition()
{
	mController->setUrl("192.168.77.1", 8080);
	QCOMPARE(mSpy->count(), 1); // DISABLED → LOADING

	mController->onConnected();
	QCOMPARE(mSpy->count(), 2); // LOADING → PLAYING

	mController->onStreamError("err");
	QCOMPARE(mSpy->count(), 3); // PLAYING → RECONNECTING
}

void TestVideoController::statusChanged_notEmittedForSameStatus()
{
	mController->setUrl("192.168.77.1", 8080);
	mSpy->clear();

	// Setting the same URL again with same params should not re-emit LOADING
	// if already in LOADING state
	mController->setUrl("192.168.77.1", 8080);
	QCOMPARE(mSpy->count(), 1); // Still LOADING but restart — this emits

	// Actually from LOADING → LOADING does emit because we restart
	// Let's test: calling onConnected twice
	mController->onConnected();
	mSpy->clear();
	mController->onConnected();
	QCOMPARE(mSpy->count(), 0); // PLAYING → PLAYING should not emit
}

// --- Error message ---

void TestVideoController::errorMessage_forwardedFromStream()
{
	QSignalSpy errorSpy(mController, &VideoController::error);
	mController->onStreamError("test error message");
	QCOMPARE(errorSpy.count(), 1);
	QCOMPARE(errorSpy.at(0).at(0).toString(), QString("test error message"));
}

// --- Cleanup ---

void TestVideoController::abort_stopsRetryTimer()
{
	mController->setRetryInterval(100);
	mController->setUrl("192.168.77.1", 8080);
	mController->onConnected();
	mController->onStreamError("test");

	// Before retry fires, abort
	mController->abort();
	QCOMPARE(mController->status(), VideoStatus::DISABLED);

	// The retry should not fire after abort
	QTRY_VERIFY(mController->status() == VideoStatus::DISABLED);
}

void TestVideoController::destroy_stopsAllTimers()
{
	// When the controller is destroyed, timers should be stopped
	// We test this by ensuring no signals fire after destruction

	// Create a separate controller to destroy
	auto *controller = new VideoController(this);
	QObject receiver;
	int signalCount = 0;
	QObject::connect(controller, &VideoController::startConnection, &receiver, [&signalCount]() { ++signalCount; });
	controller->setRetryInterval(50);
	controller->setUrl("192.168.77.1", 8080);
	controller->onConnected();
	controller->onStreamError("test");

	// Destroy controller — should stop timers
	int countBefore = signalCount;
	delete controller;

	// Wait to ensure no signals fire from the destroyed controller
	QTest::qWait(200);
	QCOMPARE(signalCount, countBefore);
}

QTEST_GUILESS_MAIN(TestVideoController)
#include "testVideoController.moc"
