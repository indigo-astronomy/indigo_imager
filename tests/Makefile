# AIN solver agent tests - see README.md
#
#   make              build the test helpers
#   make test         run all cases
#   make test-quick   run the cases that need neither indexes nor long sequences
#   make test-unit    run the unit tests, they need no server and no display
#   make test-memory the memory of the project time accounting, in the unit test and in AIN
#   make coverage     run the cases and the scheduler and image pipeline unit tests with coverage builds, see COVERAGE.md
#   make list         list the cases
#   make clean        remove the helpers
#
# make test CASES="menu_switch 80" runs selected cases, make coverage CASES=... too.

ROOT_DIR := $(abspath ..)
INDIGO_ROOT ?= $(ROOT_DIR)/indigo
BUILD_DIR := build
QUICK_CASES := startup_load menu_switch switch_failures sequencer_script scheduler

QT_FLAGS := $(shell pkg-config --cflags Qt5Widgets)
QT_LIBS := $(shell pkg-config --libs Qt5Widgets)
AIN_INCLUDES := -I$(ROOT_DIR)/ain_imager_src -I$(ROOT_DIR)/common_src -I$(INDIGO_ROOT)/indigo_libs -I$(ROOT_DIR)/external -I$(ROOT_DIR)/external/libraw -I$(ROOT_DIR)/external/lz4 -I$(ROOT_DIR)/external/libjpeg -I$(ROOT_DIR)/object_data

HELPERS := $(BUILD_DIR)/ain_harness.so $(BUILD_DIR)/conf_offset
UNIT_TESTS := $(BUILD_DIR)/wcs_file_test $(BUILD_DIR)/download_name_test $(BUILD_DIR)/exposure_progress_test $(BUILD_DIR)/scheduler_task_test $(BUILD_DIR)/scheduler_accounting_test $(BUILD_DIR)/image_pipeline_test $(BUILD_DIR)/service_model_test $(BUILD_DIR)/selected_agent_test $(BUILD_DIR)/shutdown_wait_test unit/shared_buffers_test.sh

QTCORE_FLAGS := $(shell pkg-config --cflags Qt5Core)
QTCORE_LIBS := $(shell pkg-config --libs Qt5Core)
PLATESOLVER_INCLUDES := -I$(ROOT_DIR)/ain_platesolver_src -I$(ROOT_DIR)/common_src -I$(ROOT_DIR)/external/indigo_solver -I$(INDIGO_ROOT)/indigo_libs

all: $(HELPERS)

$(BUILD_DIR)/ain_harness.so: harness/ain_harness.cpp
	@mkdir -p $(BUILD_DIR)
	$(CXX) -shared -fPIC -O1 -std=gnu++11 -Wall $< -o $@ $(QT_FLAGS) $(QT_LIBS)

$(BUILD_DIR)/conf_offset: harness/conf_offset.cpp $(ROOT_DIR)/ain_imager_src/conf.h
	@mkdir -p $(BUILD_DIR)
	$(CXX) -fPIC -std=gnu++11 $< -o $@ $(AIN_INCLUDES) $(QT_FLAGS) $(QT_LIBS)

$(BUILD_DIR)/wcs_file_test: unit/wcs_file_test.cpp $(ROOT_DIR)/ain_platesolver_src/wcsfile.cpp $(ROOT_DIR)/ain_platesolver_src/wcsfile.h $(ROOT_DIR)/ain_platesolver_src/solverengine.h $(ROOT_DIR)/common_src/coordconv.c
	@mkdir -p $(BUILD_DIR)
	$(CC) -c -fPIC -O1 $(ROOT_DIR)/common_src/coordconv.c -o $(BUILD_DIR)/coordconv.o -I$(ROOT_DIR)/common_src
	$(CXX) -fPIC -O1 -std=gnu++11 -Wall unit/wcs_file_test.cpp $(ROOT_DIR)/ain_platesolver_src/wcsfile.cpp $(BUILD_DIR)/coordconv.o -o $@ $(PLATESOLVER_INCLUDES) $(QTCORE_FLAGS) $(QTCORE_LIBS)

$(BUILD_DIR)/download_name_test: unit/download_name_test.cpp $(ROOT_DIR)/ain_imager_src/downloadname.h
	@mkdir -p $(BUILD_DIR)
	$(CXX) -fPIC -O1 -std=gnu++11 -Wall unit/download_name_test.cpp -o $@ -I$(ROOT_DIR)/ain_imager_src $(QTCORE_FLAGS) $(QTCORE_LIBS)

$(BUILD_DIR)/exposure_progress_test: unit/exposure_progress_test.cpp $(ROOT_DIR)/ain_imager_src/exposureprogress.h
	@mkdir -p $(BUILD_DIR)
	$(CXX) -fPIC -O1 -std=gnu++11 -Wall unit/exposure_progress_test.cpp -o $@ -I$(ROOT_DIR)/ain_imager_src -I$(INDIGO_ROOT)/indigo_libs $(QTCORE_FLAGS) $(QTCORE_LIBS)

# the scheduler task editor test links widgets of ain_imager and is built with qmake
SCHEDULER_TASK_SOURCES := $(wildcard unit/scheduler_task/*.cpp unit/scheduler_task/*.pro $(ROOT_DIR)/ain_imager_src/scheduler/* $(ROOT_DIR)/ain_imager_src/sequencer/*)

$(BUILD_DIR)/scheduler_task_test: $(SCHEDULER_TASK_SOURCES)
	@mkdir -p $(BUILD_DIR)/scheduler_task
	cd $(BUILD_DIR)/scheduler_task && qmake $(abspath unit/scheduler_task/scheduler_task_test.pro) && $(MAKE)
	cp $(BUILD_DIR)/scheduler_task/scheduler_task_test $@

# the test of the widgets of the project time accounting links the scheduler of ain_imager and is built with qmake
SCHEDULER_ACCOUNTING_SOURCES := $(wildcard unit/scheduler_accounting/* $(ROOT_DIR)/ain_imager_src/scheduler/* $(ROOT_DIR)/ain_imager_src/sequencer/*)

$(BUILD_DIR)/scheduler_accounting_test: $(SCHEDULER_ACCOUNTING_SOURCES)
	@mkdir -p $(BUILD_DIR)/scheduler_accounting
	cd $(BUILD_DIR)/scheduler_accounting && qmake $(abspath unit/scheduler_accounting/scheduler_accounting_test.pro) && $(MAKE)
	cp $(BUILD_DIR)/scheduler_accounting/scheduler_accounting_test $@

# the image pipeline test links the image code of common_src and is built with qmake
IMAGE_PIPELINE_SOURCES := $(wildcard unit/image_pipeline/*.cpp unit/image_pipeline/*.pro $(ROOT_DIR)/common_src/*)

$(BUILD_DIR)/image_pipeline_test: $(IMAGE_PIPELINE_SOURCES)
	@mkdir -p $(BUILD_DIR)/image_pipeline
	cd $(BUILD_DIR)/image_pipeline && qmake $(abspath unit/image_pipeline/image_pipeline_test.pro) && $(MAKE)
	cp $(BUILD_DIR)/image_pipeline/image_pipeline_test $@

# the service model test links the service discovery of ain_imager with stubs of INDIGO and is built with qmake
SERVICE_MODEL_SOURCES := $(wildcard unit/service_model/*) $(ROOT_DIR)/ain_imager_src/qservicemodel.cpp $(ROOT_DIR)/ain_imager_src/qservicemodel.h $(ROOT_DIR)/ain_imager_src/qindigoservice.cpp $(ROOT_DIR)/ain_imager_src/qindigoservice.h $(ROOT_DIR)/ain_imager_src/mainthread.h

$(BUILD_DIR)/service_model_test: $(SERVICE_MODEL_SOURCES)
	@mkdir -p $(BUILD_DIR)/service_model
	cd $(BUILD_DIR)/service_model && qmake $(abspath unit/service_model/service_model_test.pro) && $(MAKE)
	cp $(BUILD_DIR)/service_model/service_model_test $@

# the selected agent test links the copy of the choice of an agent combo box of ain_imager and is built with qmake
SELECTED_AGENT_SOURCES := $(wildcard unit/selected_agent/*) $(ROOT_DIR)/ain_imager_src/selectedagent.h $(ROOT_DIR)/ain_imager_src/mainthread.h

$(BUILD_DIR)/selected_agent_test: $(SELECTED_AGENT_SOURCES)
	@mkdir -p $(BUILD_DIR)/selected_agent
	cd $(BUILD_DIR)/selected_agent && qmake $(abspath unit/selected_agent/selected_agent_test.pro) && $(MAKE)
	cp $(BUILD_DIR)/selected_agent/selected_agent_test $@

# the shutdown wait test links the wait of ain_imager at its exit and is built with qmake
SHUTDOWN_WAIT_SOURCES := $(wildcard unit/shutdown_wait/*) $(ROOT_DIR)/ain_imager_src/mainthread.h

$(BUILD_DIR)/shutdown_wait_test: $(SHUTDOWN_WAIT_SOURCES)
	@mkdir -p $(BUILD_DIR)/shutdown_wait
	cd $(BUILD_DIR)/shutdown_wait && qmake $(abspath unit/shutdown_wait/shutdown_wait_test.pro) && $(MAKE)
	cp $(BUILD_DIR)/shutdown_wait/shutdown_wait_test $@

test-unit: $(UNIT_TESTS)
	@for test in $(UNIT_TESTS); do echo "=== $$(basename $$test)"; $$test || exit 1; done

test-memory: all $(BUILD_DIR)/scheduler_accounting_test
	$(BUILD_DIR)/scheduler_accounting_test memory
	INDIGO_ROOT="$(INDIGO_ROOT)" ./run_tests.sh scheduler_memory

test: all
	INDIGO_ROOT="$(INDIGO_ROOT)" ./run_tests.sh $(CASES)

test-quick: all
	INDIGO_ROOT="$(INDIGO_ROOT)" ./run_tests.sh $(QUICK_CASES)

# ain_imager, the scheduler and the image pipeline unit tests built out of the tree with --coverage, the report
# in build/coverage;
# the report is written also when a case fails, make fails then
COVERAGE_DIR := $(BUILD_DIR)/coverage
COVERAGE_FLAGS := "QMAKE_CXXFLAGS+=--coverage -O0" "QMAKE_CFLAGS+=--coverage -O0" "QMAKE_LFLAGS+=--coverage"

coverage: all
	@mkdir -p $(COVERAGE_DIR)/ain $(COVERAGE_DIR)/scheduler_task $(COVERAGE_DIR)/scheduler_accounting $(COVERAGE_DIR)/image_pipeline
	cd $(COVERAGE_DIR)/ain && qmake $(ROOT_DIR)/ain_imager_src/ain_imager.pro $(COVERAGE_FLAGS) "SOURCES+=$(abspath coverage/gcov_sigterm.c)" && $(MAKE)
	cd $(COVERAGE_DIR)/scheduler_task && qmake $(abspath unit/scheduler_task/scheduler_task_test.pro) $(COVERAGE_FLAGS) && $(MAKE)
	cd $(COVERAGE_DIR)/scheduler_accounting && qmake $(abspath unit/scheduler_accounting/scheduler_accounting_test.pro) $(COVERAGE_FLAGS) && $(MAKE)
	cd $(COVERAGE_DIR)/image_pipeline && qmake $(abspath unit/image_pipeline/image_pipeline_test.pro) $(COVERAGE_FLAGS) && $(MAKE)
	find $(COVERAGE_DIR) -name '*.gcda' -delete
	status=0; \
	QT_QPA_PLATFORM=offscreen $(COVERAGE_DIR)/scheduler_task/scheduler_task_test || status=1; \
	$(COVERAGE_DIR)/scheduler_accounting/scheduler_accounting_test || status=1; \
	$(COVERAGE_DIR)/image_pipeline/image_pipeline_test || status=1; \
	INDIGO_ROOT="$(INDIGO_ROOT)" AIN_BIN=$(abspath $(COVERAGE_DIR)/ain/ain_imager) ./run_tests.sh $(CASES) || status=1; \
	python3 coverage/coverage_report.py $(COVERAGE_DIR) $(COVERAGE_DIR)/ain/object $(COVERAGE_DIR)/scheduler_task $(COVERAGE_DIR)/scheduler_accounting $(COVERAGE_DIR)/image_pipeline || status=1; \
	echo "report: $(COVERAGE_DIR)/coverage.txt, the functions and lines not run: $(COVERAGE_DIR)/coverage.json"; \
	exit $$status

list:
	@./run_tests.sh -l

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all test test-quick test-unit test-memory coverage list clean
