#ifndef INDIGO_STUBS_H
#define INDIGO_STUBS_H

#include <QByteArray>
#include <QStringList>
#include <indigo/indigo_service_discovery.h>

extern void (*stub_discover_callback)(indigo_service_discovery_event event, const char *name, uint32_t interface_index);
extern QByteArray stub_resolved_host;
extern int stub_resolved_port;
QStringList stub_errors();
void stub_clear_errors();
extern bool stub_duplicated;
extern int stub_disconnects;
extern int stub_connect_delay_ms;
extern int stub_disconnect_delay_ms;
#include <QList>
#include <QAtomicInt>
#include <indigo/indigo_bus.h>
extern QList<indigo_result> stub_connect_results;
extern QAtomicInt stub_connects;
extern QAtomicInt stub_connect_in_main;

#endif
