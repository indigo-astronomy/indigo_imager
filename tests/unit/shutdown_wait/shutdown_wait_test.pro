# Unit test of the wait of ain_imager at its exit: it waits for the threads of the INDIGO client and the workers while
# it drops the calls they post to the window, a thread blocked on a signal to the window goes on.
QT += core
CONFIG += c++11 console
CONFIG -= app_bundle
TARGET = shutdown_wait_test
TEMPLATE = app

ROOT = $$PWD/../../..
SRC = $$ROOT/ain_imager_src

SOURCES += shutdown_wait_test.cpp indigo_stubs.cpp
HEADERS += shutdown_wait_test.h $$SRC/mainthread.h

INCLUDEPATH += $$SRC $$ROOT/indigo/indigo_libs
