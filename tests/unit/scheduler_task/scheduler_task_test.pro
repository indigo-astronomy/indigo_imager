# Unit test of the scheduler task editor: header parsing, the header form and
# loading tasks into the visual editor. Runs without a display (offscreen).
QT += core gui widgets testlib network concurrent
CONFIG += c++11 console
CONFIG -= app_bundle
TARGET = scheduler_task_test
TEMPLATE = app

ROOT = $$PWD/../../..
SRC = $$ROOT/ain_imager_src

SOURCES += \
	scheduler_task_test.cpp \
	select_object_stub.cpp \
	$$SRC/scheduler/SchedulerTask.cpp \
	$$SRC/scheduler/SchedulerOrbit.cpp \
	$$SRC/scheduler/SchedulerOrbitSearch.cpp \
	$$SRC/scheduler/SchedulerOrbitEditor.cpp \
	$$SRC/scheduler/SchedulerTaskForm.cpp \
	$$SRC/scheduler/SchedulerProjectField.cpp \
	$$SRC/scheduler/SchedulerAccounting.cpp \
	$$SRC/scheduler/SchedulerHours.cpp \
	$$SRC/scheduler/SchedulerTaskEditor.cpp \
	$$SRC/scheduler/SchedulerAltitudeChart.cpp \
	$$SRC/sequencer/IndigoSequence.cpp \
	$$SRC/sequencer/IndigoSequenceItem.cpp \
	$$SRC/sequencer/IndigoSequenceParser.cpp \
	$$SRC/sequencer/SequenceItemModel.cpp \
	$$SRC/sequencer/SexagesimalConverter.cpp \
	$$SRC/sequencer/QLineEditSG.cpp

HEADERS += \
	$$SRC/scheduler/SchedulerTask.h \
	$$SRC/scheduler/SchedulerTaskForm.h \
	$$SRC/scheduler/SchedulerProjectField.h \
	$$SRC/scheduler/SchedulerAccounting.h \
	$$SRC/scheduler/SchedulerHours.h \
	$$SRC/scheduler/SchedulerTaskEditor.h \
	$$SRC/scheduler/SchedulerAltitudeChart.h \
	$$SRC/scheduler/SchedulerOrbit.h \
	$$SRC/scheduler/SchedulerOrbitSearch.h \
	$$SRC/scheduler/SchedulerOrbitEditor.h \
	$$SRC/sequencer/IndigoSequence.h \
	$$SRC/sequencer/IndigoSequenceItem.h \
	$$SRC/sequencer/IndigoSequenceParser.h \
	$$SRC/sequencer/SequenceItemModel.h \
	$$SRC/sequencer/QLineEditSG.h \
	$$SRC/sequencer/RateSpinBox.h \
	$$SRC/sequencer/SelectObject.h

INCLUDEPATH += $$SRC $$SRC/sequencer $$SRC/scheduler $$ROOT/object_data $$ROOT/common_src $$ROOT/indigo/indigo_libs
DEFINES += SCHEDULER_GUIDE=\\\"$$ROOT/indigo/indigo_docs/INDIGO_SCHEDULER_GUIDE.md\\\"
