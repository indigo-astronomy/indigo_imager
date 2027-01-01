# Unit tests of the project time accounting of the Scheduler tab: its data, each of its widgets, the Scheduler view
# with it, and the memory they take. A fake agent answers the requests. Runs without a display (offscreen).
QT += core gui widgets testlib network concurrent
CONFIG += c++11 console
CONFIG -= app_bundle
TARGET = scheduler_accounting_test
TEMPLATE = app

ROOT = $$PWD/../../..
SRC = $$ROOT/ain_imager_src

SOURCES += \
	main.cpp \
	fake_agent.cpp \
	test_data.cpp \
	test_widgets.cpp \
	test_projects.cpp \
	test_scheduler_view.cpp \
	test_memory.cpp \
	$$PWD/../scheduler_task/select_object_stub.cpp \
	$$SRC/scheduler/SchedulerHours.cpp \
	$$SRC/scheduler/SchedulerAccounting.cpp \
	$$SRC/scheduler/SchedulerFilterField.cpp \
	$$SRC/scheduler/SchedulerUsageBar.cpp \
	$$SRC/scheduler/SchedulerValueTile.cpp \
	$$SRC/scheduler/SchedulerTable.cpp \
	$$SRC/scheduler/SchedulerProjectModels.cpp \
	$$SRC/scheduler/SchedulerSemesterStrip.cpp \
	$$SRC/scheduler/SchedulerAccountingDialogs.cpp \
	$$SRC/scheduler/SchedulerProjectButtons.cpp \
	$$SRC/scheduler/SchedulerHoursWindow.cpp \
	$$SRC/scheduler/SchedulerProjectsPage.cpp \
	$$SRC/scheduler/SchedulerWidget.cpp \
	$$SRC/scheduler/SchedulerTask.cpp \
	$$SRC/scheduler/SchedulerOrbit.cpp \
	$$SRC/scheduler/SchedulerOrbitSearch.cpp \
	$$SRC/scheduler/SchedulerOrbitEditor.cpp \
	$$SRC/scheduler/SchedulerTaskForm.cpp \
	$$SRC/scheduler/SchedulerProjectField.cpp \
	$$SRC/scheduler/SchedulerTaskEditor.cpp \
	$$SRC/scheduler/SchedulerAltitudeChart.cpp \
	$$SRC/sequencer/IndigoSequence.cpp \
	$$SRC/sequencer/IndigoSequenceItem.cpp \
	$$SRC/sequencer/IndigoSequenceParser.cpp \
	$$SRC/sequencer/SequenceItemModel.cpp \
	$$SRC/sequencer/SexagesimalConverter.cpp \
	$$SRC/sequencer/QLineEditSG.cpp

HEADERS += \
	check.h \
	fake_agent.h \
	$$SRC/scheduler/SchedulerHours.h \
	$$SRC/scheduler/SchedulerAccounting.h \
	$$SRC/scheduler/SchedulerFilterField.h \
	$$SRC/scheduler/SchedulerUsageBar.h \
	$$SRC/scheduler/SchedulerValueTile.h \
	$$SRC/scheduler/SchedulerTable.h \
	$$SRC/scheduler/SchedulerProjectModels.h \
	$$SRC/scheduler/SchedulerSemesterStrip.h \
	$$SRC/scheduler/SchedulerAccountingDialogs.h \
	$$SRC/scheduler/SchedulerButton.h \
	$$SRC/scheduler/SchedulerProjectButtons.h \
	$$SRC/scheduler/SchedulerHoursWindow.h \
	$$SRC/scheduler/SchedulerProjectsPage.h \
	$$SRC/scheduler/SchedulerWidget.h \
	$$SRC/scheduler/SchedulerLed.h \
	$$SRC/scheduler/SchedulerProperty.h \
	$$SRC/scheduler/SchedulerTask.h \
	$$SRC/scheduler/SchedulerTaskForm.h \
	$$SRC/scheduler/SchedulerProjectField.h \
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

RESOURCES += $$ROOT/resource/ain_imager.qrc $$ROOT/qdarkstyle/style.qrc

INCLUDEPATH += $$SRC $$SRC/sequencer $$SRC/scheduler $$ROOT/object_data $$ROOT/common_src $$ROOT/indigo/indigo_libs
