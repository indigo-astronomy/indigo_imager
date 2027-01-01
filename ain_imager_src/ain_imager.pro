QT += core gui widgets network concurrent multimedia
CONFIG += c++11 debug app_bundle

unix:mac {
	CONFIG += app_bundle
	ICON=$$PWD/../resource/appicon.icns
}

QMAKE_CXXFLAGS += -O3 -g
QMAKE_CXXFLAGS_RELEASE += -O3

OBJECTS_DIR=object
MOC_DIR=moc

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Refer to the documentation for the
# deprecated API to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS QZEROCONF_STATIC

# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
	$$PWD/main.cpp \
	$$PWD/changeproperty.cpp \
	$$PWD/qservicemodel.cpp \
	$$PWD/capture_tab.cpp \
	$$PWD/focuser_tab.cpp \
	$$PWD/guider_tab.cpp \
	$$PWD/telescope_tab.cpp \
	$$PWD/customobject.cpp \
	$$PWD/customobjectmodel.cpp \
	$$PWD/qaddcustomobject.cpp \
	$$PWD/filenametemplatedlg.cpp \
	$$PWD/solver_tab.cpp \
	$$PWD/imagerwindow.cpp \
	$$PWD/qindigoservice.cpp \
	$$PWD/indigoclient.cpp \
	$$PWD/qindigoservers.cpp \
	$$PWD/propertycache.cpp \
	$$PWD/handlepropertychange.cpp \
	$$PWD/focusgraph.cpp \
	$$PWD/blobpreview.cpp \
	$$PWD/sequence_tab.cpp \
	$$PWD/syncutils.cpp \
	$$PWD/qconfigdialog.cpp \
	$$PWD/sequencer/SelectObject.cpp \
	$$PWD/sequencer/IndigoSequence.cpp \
	$$PWD/sequencer/IndigoSequenceItem.cpp \
	$$PWD/sequencer/SequenceItemModel.cpp \
	$$PWD/sequencer/IndigoSequenceParser.cpp \
	$$PWD/sequencer/SexagesimalConverter.cpp \
	$$PWD/sequencer/QLineEditSG.cpp \
	$$PWD/scheduler/SchedulerTask.cpp \
	$$PWD/scheduler/SchedulerOrbit.cpp \
	$$PWD/scheduler/SchedulerOrbitSearch.cpp \
	$$PWD/scheduler/SchedulerOrbitEditor.cpp \
	$$PWD/scheduler/SchedulerTaskForm.cpp \
	$$PWD/scheduler/SchedulerProjectField.cpp \
	$$PWD/scheduler/SchedulerTaskEditor.cpp \
	$$PWD/scheduler/SchedulerWidget.cpp \
	$$PWD/scheduler/SchedulerHours.cpp \
	$$PWD/scheduler/SchedulerAccounting.cpp \
	$$PWD/scheduler/SchedulerFilterField.cpp \
	$$PWD/scheduler/SchedulerUsageBar.cpp \
	$$PWD/scheduler/SchedulerValueTile.cpp \
	$$PWD/scheduler/SchedulerTable.cpp \
	$$PWD/scheduler/SchedulerProjectModels.cpp \
	$$PWD/scheduler/SchedulerSemesterStrip.cpp \
	$$PWD/scheduler/SchedulerAccountingDialogs.cpp \
	$$PWD/scheduler/SchedulerProjectButtons.cpp \
	$$PWD/scheduler/SchedulerHoursWindow.cpp \
	$$PWD/scheduler/SchedulerProjectsPage.cpp \
	$$PWD/scheduler/SchedulerAltitudeChart.cpp \
	$$PWD/scheduler_tab.cpp \
	$$PWD/PolarAlignmentWidget/PolarAlignmentWidget.cpp \
	$$PWD/../external/DomeView/DomeView.cpp \
	$$PWD/../external/RotatorView/RotatorView.cpp \
	$$PWD/../common_src/coordconv.c \
	$$PWD/../object_data/indigo_cat_data.c \
	$$PWD/../common_src/utils.cpp \
	$$PWD/../common_src/imagepreview.cpp \
	$$PWD/../common_src/imageviewer.cpp \
	$$PWD/../common_src/live_stacker.cpp \
	$$PWD/../common_src/antialiaseditems.cpp \
	$$PWD/../common_src/fits.c \
	$$PWD/../common_src/xisf.c \
	$$PWD/../common_src/xml.c \
	$$PWD/../common_src/stretcher.cpp \
	$$PWD/../common_src/image_stats.cpp \
	$$PWD/../common_src/dslr_raw.c \
	$$PWD/../common_src/snr_calculator.cpp \
	$$PWD/../common_src/star_measure.cpp \
	$$PWD/../common_src/snr_overlay.cpp \
	$$PWD/../common_src/image_inspector.cpp \
	$$PWD/../common_src/image_inspector_overlay.cpp \
	$$PWD/../common_src/balancebar.cpp \
	$$PWD/../external/simpleplot/simpleplot.cpp

RESOURCES += \
	$$PWD/../resource/fonts.qrc \
	$$PWD/../resource/ain_imager.qrc \
	$$PWD/../qdarkstyle/style.qrc

# Additional import path used to resolve QML modules in Qt Creator\'s code model
QML_IMPORT_PATH =

# Additional import path used to resolve QML modules just for Qt Quick Designer
QML_DESIGNER_IMPORT_PATH =

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /usr/bin
!isEmpty(target.path): INSTALLS += target

HEADERS += \
	$$PWD/qservicemodel.h \
	$$PWD/imagerwindow.h \
	$$PWD/qindigoservice.h \
	$$PWD/indigoclient.h \
	$$PWD/propertycache.h \
	$$PWD/mainthread.h \
	$$PWD/selectedagent.h \
	$$PWD/customobject.h \
	$$PWD/customobjectmodel.h \
	$$PWD/qaddcustomobject.h \
	$$PWD/filenametemplatedlg.h \
	$$PWD/qindigoservers.h \
	$$PWD/logger.h \
	$$PWD/focusgraph.h \
	$$PWD/conf.h \
	$$PWD/widget_state.h \
	$$PWD/exposureprogress.h \
	$$PWD/blobpreview.h \
	$$PWD/syncutils.h \
	$$PWD/downloadname.h \
	$$PWD/qconfigdialog.h \
	$$PWD/sequencer/SelectObject.h \
	$$PWD/sequencer/IndigoSequence.h \
	$$PWD/sequencer/IndigoSequenceItem.h \
	$$PWD/sequencer/SequenceItemModel.h \
	$$PWD/sequencer/IndigoSequenceParser.h \
	$$PWD/sequencer/SexagesimalConverter.h \
	$$PWD/sequencer/QLineEditSG.h \
	$$PWD/sequencer/RateSpinBox.h \
	$$PWD/scheduler/SchedulerTask.h \
	$$PWD/scheduler/SchedulerOrbitSearch.h \
	$$PWD/scheduler/SchedulerOrbitEditor.h \
	$$PWD/scheduler/SchedulerTaskForm.h \
	$$PWD/scheduler/SchedulerProjectField.h \
	$$PWD/scheduler/SchedulerTaskEditor.h \
	$$PWD/scheduler/SchedulerWidget.h \
	$$PWD/scheduler/SchedulerHours.h \
	$$PWD/scheduler/SchedulerAccounting.h \
	$$PWD/scheduler/SchedulerFilterField.h \
	$$PWD/scheduler/SchedulerUsageBar.h \
	$$PWD/scheduler/SchedulerValueTile.h \
	$$PWD/scheduler/SchedulerTable.h \
	$$PWD/scheduler/SchedulerProjectModels.h \
	$$PWD/scheduler/SchedulerSemesterStrip.h \
	$$PWD/scheduler/SchedulerAccountingDialogs.h \
	$$PWD/scheduler/SchedulerButton.h \
	$$PWD/scheduler/SchedulerProjectButtons.h \
	$$PWD/scheduler/SchedulerHoursWindow.h \
	$$PWD/scheduler/SchedulerProjectsPage.h \
	$$PWD/scheduler/SchedulerLed.h \
	$$PWD/scheduler/SchedulerAltitudeChart.h \
	$$PWD/scheduler/SchedulerOrbit.h \
	$$PWD/scheduler/SchedulerProperty.h \
	$$PWD/PolarAlignmentWidget/PolarAlignmentWidget.h \
	$$PWD/../external/DomeView/DomeView.h \
	$$PWD/../external/RotatorView/RotatorView.h \
	$$PWD/../common_src/version.h \
	$$PWD/../object_data/indigo_cat_data.h \
	$$PWD/../common_src/utils.h \
	$$PWD/../common_src/image_preview_lut.h \
	$$PWD/../common_src/imagepreview.h \
	$$PWD/../common_src/imageviewer.h \
	$$PWD/../common_src/live_stacker.h \
	$$PWD/../common_src/antialiaseditems.h \
	$$PWD/../common_src/fits.h \
	$$PWD/../common_src/xisf.h \
	$$PWD/../common_src/xml.h \
	$$PWD/../common_src/pixelformat.h \
	$$PWD/../external/simpleplot/simpleplot.h \
	$$PWD/../common_src/coordconv.h \
	$$PWD/../common_src/stretcher.h \
	$$PWD/../common_src/image_stats.h \
	$$PWD/../common_src/snr_calculator.h \
	$$PWD/../common_src/star_measure.h \
	$$PWD/../common_src/snr_overlay.h \
	$$PWD/../common_src/image_inspector_overlay.h \
	$$PWD/../common_src/image_inspector.h \
	$$PWD/../common_src/balancebar.h

INCLUDEPATH += \
	"$$PWD/../indigo/indigo_libs" \
	"$$PWD/../external" \
	"$$PWD/../external/libraw/" \
	"$$PWD/../external/lz4/" \
	"$$PWD/../common_src" \
	"$$PWD/../object_data" \
	"$$PWD/../ain_imager_src" \
	"$$PWD/../ain_imager_src/sequencer" \
	"$$PWD/../ain_imager_src/scheduler"

unix:!mac | win32 {
	LIBS += -L"$$PWD/../external/libraw/lib" -L"$$PWD/../external/lz4" -lraw -lz
}

unix {
	INCLUDEPATH += "$$PWD/../external/libjpeg"
}

INDIGO_LIB_DIR = $$PWD/../indigo/build/lib
INDIGO_FLAVOR = $$(AIN_INDIGO_FLAVOR)

unix:mac {
	LIBS += -L"$$PWD/../external/libraw/lib" -L"$$PWD/../external/lz4" -lraw -lz
	LIBS += -L"$$PWD/../external/libjpeg/.libs" -L"$$INDIGO_LIB_DIR"
	exists($$INDIGO_LIB_DIR/libindigo_client.dylib) | exists($$INDIGO_LIB_DIR/libindigo_client.a) {
		LIBS += -lindigo_client
	} else {
		INDIGO_SYS = $$system(ls /usr/local/lib /usr/lib /opt/homebrew/lib 2>/dev/null | grep -q libindigo_client && echo yes || echo no)
		contains(INDIGO_SYS, yes) {
			LIBS += -lindigo_client
		} else {
			LIBS += -lindigo
		}
	}
	LIBS += -ljpeg -llz4
}

unix:!mac {
	LIBS += -L"$$PWD/../external/libjpeg/.libs" -L"$$INDIGO_LIB_DIR"
	# AIN_INDIGO_FLAVOR=indigo3 forces linking against the INDIGO 3 client library.
	equals(INDIGO_FLAVOR, indigo3) {
		LIBS += -lindigo_client -ljpeg -l:liblz4.a
	} else {
		exists($$INDIGO_LIB_DIR/libindigo_client.so) | exists($$INDIGO_LIB_DIR/libindigo_client.a) {
			LIBS += -lindigo_client -ljpeg -l:liblz4.a
		} else {
			INDIGO_SYS = $$system(ls /usr/local/lib /usr/lib /lib /usr/lib64 /usr/lib/x86_64-linux-gnu 2>/dev/null | grep -q libindigo_client && echo yes || echo no)
			contains(INDIGO_SYS, yes) {
				LIBS += -lindigo_client -ljpeg -l:liblz4.a
			} else {
				LIBS += -lindigo -ljpeg -l:liblz4.a
			}
		}
	}
}

DISTFILES += \
	$$PWD/README.md \
	$$PWD/LICENCE.md

win32 {
	DEFINES += INDIGO_WINDOWS
	INCLUDEPATH += "$$PWD/../external/indigo_sdk/include"
	LIBS += -llz4 "$$PWD/../external/indigo_sdk/lib/libindigo_client.lib" -lws2_32
}
