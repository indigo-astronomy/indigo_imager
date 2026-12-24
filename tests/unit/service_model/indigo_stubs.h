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

#endif
