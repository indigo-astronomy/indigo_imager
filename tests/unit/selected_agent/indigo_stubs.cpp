// The logging of INDIGO, the check of the main thread logs with it.

#include <stdarg.h>
#include <stdio.h>
#include <QMutex>
#include <QStringList>
#include <indigo/indigo_bus.h>

static QMutex errors_mutex;
QStringList stub_errors;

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
	stub_errors.append(QString(message));
}
