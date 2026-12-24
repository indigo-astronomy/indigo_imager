// The parts of INDIGO the service model uses: the discovery keeps its callback for the test, a connection is refused.

#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include <QByteArray>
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
static indigo_server_entry connected_entry;

// a connection is refused; with stub_duplicated the server is connected already and, as INDIGO does, its entry is given back
indigo_result indigo_connect_server(const char *name, const char *host, int port, indigo_server_entry **server, bool *connection_state) {
	(void)name; (void)host; (void)port; (void)connection_state;
	if (stub_duplicated) {
		if (server) *server = &connected_entry;
		return INDIGO_DUPLICATED;
	}
	return INDIGO_FAILED;
}

indigo_result indigo_disconnect_server(indigo_server_entry *server) {
	if (server == &connected_entry) stub_disconnects++;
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
