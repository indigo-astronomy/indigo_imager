#!/bin/bash
# Stress test of the Scheduler tab, not a case of run_tests.sh: it takes about half an hour.
# The case runs in its own network namespace and HOME as the cases of run_tests.sh do.
#
# usage: run_stress.sh [rounds]   rounds of filling the task list to 1024 tasks and emptying it, 4 by default
#
# environment as for run_tests.sh: INDIGO_ROOT, AIN_BIN
# the work directory with the logs of AIN and of the server is kept and printed

STRESS_DIR=$(cd "$(dirname "$0")" && pwd)
TESTS_DIR=$(dirname "$STRESS_DIR")
ROOT_DIR=$(dirname "$TESTS_DIR")
export STRESS_DIR TESTS_DIR ROOT_DIR
export INDIGO_ROOT=${INDIGO_ROOT:-$ROOT_DIR/indigo}
export AIN_BIN=${AIN_BIN:-$ROOT_DIR/ain_imager_src/ain_imager}
export BUILD_DIR=$TESTS_DIR/build
export AIN_TEST_REAL_HOME=$HOME
export STRESS_ROUNDS=${1:-4}

[ -x "$AIN_BIN" ] || { echo "no ain_imager at $AIN_BIN, build it first" >&2; exit 2; }
[ -x "$INDIGO_ROOT/build/bin/indigo_server" ] || { echo "no INDIGO build in $INDIGO_ROOT, set INDIGO_ROOT" >&2; exit 2; }
make -s -C "$TESTS_DIR" all INDIGO_ROOT="$INDIGO_ROOT" >&2 || { echo "can not build the test helpers" >&2; exit 2; }
# without an isolated network AIN would discover and change real servers
unshare -rn true 2>/dev/null || { echo "can not create a network namespace: unshare -rn is required" >&2; exit 2; }

export CASE_DIR=$(mktemp -d "${TMPDIR:-/tmp}/ain_stress.XXXXXX")
mkdir -p "$CASE_DIR/home"
echo "work: $CASE_DIR"
SECONDS=0
unshare -rn bash -c '. "$TESTS_DIR/lib/common.sh"; . "$STRESS_DIR/stress_case.sh"'
status=$?
echo "exit $status after $SECONDS s, logs: $CASE_DIR"
exit $status
