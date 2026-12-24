// The parts of INDIGO the service model uses: the discovery keeps its callback for the test, a connection is refused.

#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include <QByteArray>
#include <QCoreApplication>
#include <QThread>
#include <QMutex>
#include <QStringList>
#include <indigo/indigo_bus.h>
#include <indigo/indigo_client.h>
#include <indigo/indigo_service_discovery.h>
#include "conf.h"
#include "indigo_stubs.h"

char config_path[PATH_LEN] = "/nonexistent";

void (*stub_discover_callback)(indigo_service_discovery_event event, const char *name, uint32_t interface_index) = nullptr;
QByteArray stub_resolved_host = "192.0.2.7";
int stub_resolved_port = 7624;

static QMutex errors_mutex;
static QStringList errors;

QStringList stub_errors() {
	QMutexLocker lock(&errors_mutex);
	return errors;
}

void stub_clear_errors() {
	QMutexLocker lock(&errors_mutex);
	errors.clear();
}

indigo_result indigo_start_service_browser(void (*callback)(indigo_service_discovery_event event, const char *name, uint32_t interface_index)) {
	stub_discover_callback = callback;
	return INDIGO_OK;
}

void indigo_stop_service_browser(void) {
	stub_discover_callback = nullptr;
}

// as Avahi does, the host comes in the thread of the discovery
indigo_result indigo_resolve_service(const char *name, uint32_t interface_index, void (*callback)(const char *name, uint32_t interface_index, const char *host, int port)) {
	callback(name, interface_index, stub_resolved_host.constData(), stub_resolved_port);
	return INDIGO_OK;
}

bool stub_duplicated = false;
int stub_disconnects = 0;
int stub_connect_delay_ms = 0;
int stub_disconnect_delay_ms = 0;
QList<indigo_result> stub_connect_results;
QAtomicInt stub_connects = 0;
QAtomicInt stub_connect_in_main = 0;
static indigo_server_entry connected_entry;
static indigo_server_entry own_entry;
static bool *own_state = nullptr;

static bool in_main() {
	return QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread();
}

// a connection is refused; with stub_duplicated the server is connected already and, as INDIGO does, its entry is given
// back; with stub_connect_results the results of the next connects, INDIGO_OK connects, after stub_connect_delay_ms
indigo_result indigo_connect_server(const char *name, const char *host, int port, indigo_server_entry **server, bool *connection_state) {
	(void)name; (void)host; (void)port;
	if (in_main()) stub_connect_in_main++;
	if (stub_duplicated) {
		if (server) *server = &connected_entry;
		return INDIGO_DUPLICATED;
	}
	if (stub_connect_results.isEmpty()) return INDIGO_FAILED;
	stub_connects++;
	QThread::msleep(stub_connect_delay_ms);
	indigo_result result = stub_connect_results.takeFirst();
	if (server) *server = result == INDIGO_OK ? &own_entry : &connected_entry;
	if (result == INDIGO_OK && connection_state) {
		own_state = connection_state;
		*connection_state = true;
	}
	return result;
}

indigo_result indigo_disconnect_server(indigo_server_entry *server) {
	if (server == &connected_entry) stub_disconnects++;
	if (in_main()) stub_connect_in_main++;
	if (server == &own_entry) {
		QThread::msleep(stub_disconnect_delay_ms);
		if (own_state) *own_state = false;
	}
	return INDIGO_OK;
}

void indigo_usleep(long delay) {
	usleep(delay);
}

void indigo_debug(const char *format, ...) {
	(void)format;
}

void indigo_error(const char *format, ...) {
	char message[1024];
	va_list args;
	va_start(args, format);
	vsnprintf(message, sizeof(message), format, args);
	va_end(args);
	QMutexLocker lock(&errors_mutex);
	errors.append(QString(message));
}
