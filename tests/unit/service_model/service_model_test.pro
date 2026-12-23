# Unit test of the service discovery of ain_imager: the callbacks of the discovery run in its thread, the model of
# the servers is changed in the main thread. The discovery and the connections of INDIGO are stubs.
QT += core network
CONFIG += c++11 console
CONFIG -= app_bundle
TARGET = service_model_test
TEMPLATE = app

ROOT = $$PWD/../../..
SRC = $$ROOT/ain_imager_src

SOURCES += \
	service_model_test.cpp \
	indigo_stubs.cpp \
	$$SRC/qservicemodel.cpp \
	$$SRC/qindigoservice.cpp

HEADERS += \
	$$SRC/qservicemodel.h \
	$$SRC/logger.h

INCLUDEPATH += $$SRC $$ROOT/common_src $$ROOT/indigo/indigo_libs $$ROOT/external $$ROOT/external/libraw $$ROOT/external/lz4 $$ROOT/external/libjpeg $$ROOT/object_data
