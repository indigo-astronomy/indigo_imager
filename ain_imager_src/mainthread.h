// Copyright (c) 2026 Rumen G.Bogdanovski
// All rights reserved.
//
// You can use this software under the terms of 'INDIGO Astronomy
// open-source license' (see LICENSE.md).
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHORS 'AS IS' AND ANY EXPRESS
// OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
// GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
// WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
// NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
// SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#ifndef _MAINTHREAD_H
#define _MAINTHREAD_H

#include <QCoreApplication>
#include <QThread>
#include <QElapsedTimer>
#include <atomic>
#include <functional>
#include <indigo/indigo_bus.h>

static inline bool is_main_thread() {
	QCoreApplication *app = QCoreApplication::instance();
	return !app || QThread::currentThread() == app->thread();
}

// The widgets and the models of AIN are changed only in the main thread. A call from another thread
// is logged, the tests look for it.
static inline bool in_main_thread(const char *where) {
	if (!is_main_thread()) {
		indigo_error("AIN: %s is called outside the main thread", where);
		return false;
	}
	return true;
}

// Waits in the main thread until done() is true, at most timeout_ms. The calls posted to the receiver meanwhile are
// dropped: a thread blocked on a signal of a blocking connection to the receiver goes on, it does not wait for the
// main thread that waits for it.
static inline bool wait_dropping_calls(QObject *receiver, std::function<bool()> done, int timeout_ms) {
	QElapsedTimer timer;
	timer.start();
	while (!done()) {
		QCoreApplication::removePostedEvents(receiver, QEvent::MetaCall);
		if (timer.elapsed() > timeout_ms) return false;
		QThread::msleep(10);
	}
	QCoreApplication::removePostedEvents(receiver, QEvent::MetaCall);
	return true;
}

// Set as AIN exits: a worker that waits for a property gives up, the exit does not wait for it. Inline, not static:
// one flag for the whole program.
inline std::atomic<bool> &ain_exiting() {
	static std::atomic<bool> exiting(false);
	return exiting;
}

#endif /* _MAINTHREAD_H */
