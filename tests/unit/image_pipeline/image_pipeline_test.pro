# Unit test of the image pipeline of common_src: loading FITS, XISF, INDIGO RAW, JPEG, DSLR RAW and the
# formats of Qt, debayering, stretching, image statistics, SNR, the image inspector and live stacking.
# The test images are made in memory. Runs without a server and without a display (offscreen).
QT += core gui widgets concurrent
CONFIG += c++11 console
CONFIG -= app_bundle
TARGET = image_pipeline_test
TEMPLATE = app

ROOT = $$PWD/../../..
COMMON = $$ROOT/common_src

SOURCES += \
	image_pipeline_test.cpp \
	$$COMMON/imagepreview.cpp \
	$$COMMON/stretcher.cpp \
	$$COMMON/image_stats.cpp \
	$$COMMON/snr_calculator.cpp \
	$$COMMON/star_measure.cpp \
	$$COMMON/image_inspector.cpp \
	$$COMMON/image_inspector_overlay.cpp \
	$$COMMON/imageviewer.cpp \
	$$COMMON/snr_overlay.cpp \
	$$COMMON/antialiaseditems.cpp \
	$$COMMON/live_stacker.cpp \
	$$COMMON/utils.cpp \
	$$COMMON/coordconv.c \
	$$COMMON/fits.c \
	$$COMMON/xisf.c \
	$$COMMON/xml.c \
	$$COMMON/dslr_raw.c

HEADERS += $$COMMON/image_inspector_overlay.h $$COMMON/imageviewer.h $$COMMON/snr_overlay.h $$COMMON/antialiaseditems.h

INCLUDEPATH += $$COMMON $$ROOT/ain_imager_src $$ROOT/indigo/indigo_libs $$ROOT/external $$ROOT/external/libraw \
	$$ROOT/external/lz4 $$ROOT/external/libjpeg

INDIGO_LIB_DIR = $$ROOT/indigo/build/lib
LIBS += -L$$ROOT/external/libraw/lib -L$$ROOT/external/lz4 -L$$ROOT/external/libjpeg/.libs -L$$INDIGO_LIB_DIR
LIBS += -lraw -lz -lindigo_client -ljpeg -l:liblz4.a
QMAKE_RPATHDIR += $$INDIGO_LIB_DIR
