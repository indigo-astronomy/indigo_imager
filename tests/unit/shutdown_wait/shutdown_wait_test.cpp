// The exit of ain_imager waits for the INDIGO client to stop and for the workers to end while it drops the calls
// posted to the window: a thread blocked on a signal of a blocking connection to the window goes on, the main
// thread, which no longer runs its event loop, does not wait for it forever.

#include <stdio.h>
#include <atomic>
#include <thread>
#include <QCoreApplication>
#include <QElapsedTimer>
#include "mainthread.h"
#include "shutdown_wait_test.h"

static int passed = 0;
static int failed = 0;

static void check(bool ok, const char *what) {
	if (ok) {
		passed++;
	} else {
		failed++;
		printf("FAIL  %s\n", what);
	}
}

int main(int argc, char **argv) {
	QCoreApplication app(argc, argv);
	Sender sender;
	Receiver window;
	QObject::connect(&sender, &Sender::changed, &window, &Receiver::on_changed, Qt::BlockingQueuedConnection);

	// a thread of the client blocked on a signal to the window, the main thread waits for it without its event loop
	std::atomic<bool> done(false);
	std::thread client([&]() {
		emit sender.changed(1);
		done = true;
	});
	QThread::msleep(200);
	check(!done, "the thread waits for the main thread to take its signal");
	QElapsedTimer timer;
	timer.start();
	bool ended = wait_dropping_calls(&window, [&]() { return done.load(); }, 3000);
	client.join();
	check(ended, "the wait drops the call and the thread goes on");
	check(timer.elapsed() < 1000, "at once, not after the time out");
	check(window.calls == 0, "the dropped call does not reach the window");

	// a thread that sends many signals while the main thread waits
	done = false;
	std::thread busy([&]() {
		for (int i = 0; i < 200; i++) emit sender.changed(i);
		done = true;
	});
	ended = wait_dropping_calls(&window, [&]() { return done.load(); }, 5000);
	busy.join();
	check(ended, "a thread sending many signals ends while the main thread waits");
	check(window.calls == 0, "none of them reaches the window");

	// several threads at once, as the threads of the servers of the client
	std::atomic<int> running(4);
	std::vector<std::thread> servers;
	for (int t = 0; t < 4; t++) {
		servers.emplace_back([&]() {
			for (int i = 0; i < 50; i++) emit sender.changed(i);
			running--;
		});
	}
	ended = wait_dropping_calls(&window, [&]() { return running.load() == 0; }, 5000);
	for (std::thread &server : servers) server.join();
	check(ended, "the threads of several servers end while the main thread waits");

	// the wait ends after its time when the task does not end
	timer.restart();
	ended = wait_dropping_calls(&window, []() { return false; }, 300);
	check(!ended, "a task that does not end is left after the time");
	check(timer.elapsed() >= 300 && timer.elapsed() < 1500, "the wait takes its time and not much more");

	// only the calls to the window are dropped
	Receiver other;
	QMetaObject::invokeMethod(&other, "on_changed", Qt::QueuedConnection, Q_ARG(int, 7));
	QMetaObject::invokeMethod(&window, "on_changed", Qt::QueuedConnection, Q_ARG(int, 7));
	check(wait_dropping_calls(&window, []() { return true; }, 100), "a task that ended is not waited for");
	QCoreApplication::processEvents();
	check(other.calls == 1, "a call to another object is kept");
	check(window.calls == 0, "a call to the window is dropped");

	// with the signal disconnected first, as at the exit, a thread sends to nobody and does not block
	QObject::disconnect(&sender, nullptr, &window, nullptr);
	done = false;
	std::thread after([&]() {
		emit sender.changed(2);
		done = true;
	});
	after.join();
	check(done, "after the disconnection a signal does not block");

	printf("%d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
