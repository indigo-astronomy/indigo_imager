# Unit test of SelectedAgent of ain_imager: the choice of an agent combo box, read by the workers from a copy.
QT += core gui widgets
CONFIG += c++11 console
CONFIG -= app_bundle
TARGET = selected_agent_test
TEMPLATE = app

ROOT = $$PWD/../../..
SRC = $$ROOT/ain_imager_src

SOURCES += selected_agent_test.cpp indigo_stubs.cpp
HEADERS += $$SRC/selectedagent.h $$SRC/mainthread.h

INCLUDEPATH += $$SRC $$ROOT/indigo/indigo_libs
