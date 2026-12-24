// The service discovery of ain_imager: Avahi and Bonjour call its callbacks in their own thread, the model of the
// servers and the list of the servers it feeds are changed only in the main thread.

#include <stdio.h>
#include <thread>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <functional>
#include "qservicemodel.h"
#include "qindigoservice.h"
#include "indigo_stubs.h"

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

struct Seen {
	int added = 0;
	int removed = 0;
	int outside_main = 0;
	QString name;
	QString host;
	int port = 0;
	bool is_auto = false;
};

// a discovery event, sent from a thread of its own as the discovery does
static void discover(indigo_service_discovery_event event, const char *name, uint32_t interface_index) {
	std::thread thread([=]() { stub_discover_callback(event, name, interface_index); });
	thread.join();
}

static void drain() {
	for (int i = 0; i < 5; i++) QCoreApplication::processEvents();
}

static bool wait_until(std::function<bool()> done, int timeout_ms) {
	QElapsedTimer timer;
	timer.start();
	while (!done()) {
		if (timer.elapsed() > timeout_ms) return false;
		QCoreApplication::processEvents();
		QThread::msleep(10);
	}
	return true;
}

static bool no_thread_errors() {
	for (const QString &error : stub_errors()) {
		if (error.contains("outside the main thread")) return false;
	}
	return true;
}

int main(int argc, char **argv) {
	QCoreApplication app(argc, argv);
	QServiceModel &model = QServiceModel::instance();
	check(stub_discover_callback != nullptr, "the model starts the discovery");
	check(model.rowCount(QModelIndex()) == 0, "no servers before the discovery finds one");

	Seen seen;
	QThread *main_thread = QThread::currentThread();
	QObject::connect(&model, &QServiceModel::serviceAdded, [&](QString name, QString host, int port, bool is_auto, bool) {
		seen.added++;
		if (QThread::currentThread() != main_thread) seen.outside_main++;
		seen.name = name;
		seen.host = host;
		seen.port = port;
		seen.is_auto = is_auto;
	});
	QObject::connect(&model, &QServiceModel::serviceRemoved, [&](QString name) {
		seen.removed++;
		if (QThread::currentThread() != main_thread) seen.outside_main++;
		seen.name = name;
	});

	// a server on another host
	stub_clear_errors();
	stub_resolved_host = "192.0.2.7";
	stub_resolved_port = 7625;
	discover(INDIGO_SERVICE_ADDED, "remote", 3);
	check(model.rowCount(QModelIndex()) == 0, "a found server is not added in the thread of the discovery");
	check(seen.added == 0, "the list of the servers is not told in the thread of the discovery");
	drain();
	check(model.rowCount(QModelIndex()) == 1, "the found server is added in the main thread");
	check(seen.added == 1, "the list of the servers is told once");
	check(seen.outside_main == 0, "and in the main thread");
	check(seen.name == "remote" && seen.host == "192.0.2.7" && seen.port == 7625, "with the name, the host and the port the discovery resolved");
	check(seen.is_auto, "as a found server, not a manual one");
	check(no_thread_errors(), "no change of the model outside the main thread is logged");

	// a server of this computer, found on the loopback interface, is kept as localhost
	stub_resolved_host = "myhost.local";
	stub_resolved_port = 7624;
	discover(INDIGO_SERVICE_ADDED, "local", 1);
	drain();
	check(model.rowCount(QModelIndex()) == 2, "a server on the loopback interface is added");
	check(seen.added == 2 && seen.name == "local" && seen.host == "localhost", "as localhost");

	// the same server found again on another interface stays localhost
	stub_resolved_host = "192.0.2.8";
	discover(INDIGO_SERVICE_ADDED, "local", 3);
	drain();
	check(model.rowCount(QModelIndex()) == 2, "a server found again is not added twice");
	check(seen.host == "localhost", "a local server found on the network stays localhost");
	discover(INDIGO_SERVICE_REMOVED, "local", 3);
	drain();
	check(seen.removed == 0, "a local server is not removed when it leaves another interface");
	discover(INDIGO_SERVICE_REMOVED, "local", 1);
	check(seen.removed == 0, "a server that left is not removed in the thread of the discovery");
	drain();
	check(seen.removed == 1 && seen.name == "local", "it is removed in the main thread when it leaves the loopback interface");

	discover(INDIGO_SERVICE_REMOVED, "remote", 3);
	drain();
	check(seen.removed == 2 && seen.name == "remote", "a server on another host is removed when it leaves");
	check(seen.outside_main == 0, "the list of the servers is always told in the main thread");
	check(no_thread_errors(), "no change of the model outside the main thread is logged at all");

	// many events at once from the thread of the discovery, while the main thread is busy elsewhere
	std::thread burst([]() {
		char name[32];
		for (int i = 0; i < 200; i++) {
			snprintf(name, sizeof(name), "server%d", i % 10);
			stub_discover_callback(i % 3 == 2 ? INDIGO_SERVICE_REMOVED : INDIGO_SERVICE_ADDED, name, 3);
		}
	});
	burst.join();
	drain();
	check(seen.outside_main == 0, "a burst of events reaches the list in the main thread");
	check(no_thread_errors(), "and changes the model only in the main thread");
	check(model.rowCount(QModelIndex()) == 12, "the servers of the burst are added once each");

	// the check itself: a change of the model from another thread is logged
	stub_clear_errors();
	std::thread wrong([&model]() { model.removeServiceKeepLocalhost("nothing", 3); });
	wrong.join();
	check(!no_thread_errors(), "a change of the model from another thread is logged");

	// a server that is connected already, e.g. one in the list that the discovery finds too: its second service
	// fails to connect and its disconnect leaves the connection of the first alone
	stub_duplicated = true;
	{
		QIndigoService duplicate("vega", "127.0.0.1", 7624);
		check(!duplicate.connect(), "a second service of a connected server does not connect");
		check(!duplicate.connected(), "and is not connected");
		duplicate.disconnect();
		check(stub_disconnects == 0, "its disconnect does not close the connection of the server");
	}
	check(stub_disconnects == 0, "nor does its removal");
	stub_duplicated = false;

	// the connects and the disconnects of the discovery wait for INDIGO, whose thread waits for the main thread:
	// they are made in a worker, the main thread goes on
	bool slow_connected = false;
	int slow_changes = 0;
	QObject::connect(&model, &QServiceModel::serviceConnectionChange, [&](QString name, bool is_connected) {
		if (name != "slow") return;
		slow_connected = is_connected;
		slow_changes++;
	});
	stub_connect_in_main = 0;
	stub_connect_delay_ms = 300;
	stub_disconnect_delay_ms = 300;
	stub_connect_results = { INDIGO_OK };
	QElapsedTimer timer;
	timer.start();
	discover(INDIGO_SERVICE_ADDED, "slow", 3);
	drain();
	check(timer.elapsed() < 200, "a server found is connected without the main thread waiting for it");
	check(wait_until([&]() { return slow_connected; }, 3000), "it is connected");
	check(slow_changes >= 1, "the list of the servers is told at once");

	// it leaves and comes back at once, e.g. it is restarted: the old connection still closes, INDIGO says the
	// server is connected already, the connect is tried again until it connects
	stub_connects = 0;
	stub_connect_results = { INDIGO_DUPLICATED, INDIGO_DUPLICATED, INDIGO_OK };
	timer.restart();
	discover(INDIGO_SERVICE_REMOVED, "slow", 3);
	discover(INDIGO_SERVICE_ADDED, "slow", 3);
	drain();
	check(timer.elapsed() < 200, "its disconnect does not make the main thread wait either");
	check(wait_until([&]() { return slow_connected && stub_connects == 3; }, 5000), "a server that left and came back is connected again, also when the old connection still closed");
	check(stub_connect_in_main == 0, "no connect or disconnect is made in the main thread");
	stub_connect_delay_ms = 0;
	stub_disconnect_delay_ms = 0;
	stub_connect_results.clear();

	printf("%d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
