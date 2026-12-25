#!/bin/bash
# A poor man's profile of the AIN of a running stress test: samples of its main thread with gdb, counted by
# the first frame of the scheduler code, the painting or the event loop (g_poll: idle).
#
# usage: sample.sh [count]   20 samples by default
AIN=
for pid in $(pgrep -x ain_imager); do
	tr '\0' '\n' < /proc/$pid/environ 2>/dev/null | grep -q '^AIN_CMD=.*/ain_stress\.' && AIN=$pid
done
[ -n "$AIN" ] || { echo "no AIN of a stress test runs" >&2; exit 1; }
for i in $(seq 1 ${1:-20}); do
	timeout 20 gdb -p "$AIN" -batch -ex "thread 1" -ex "bt 60" 2>/dev/null | grep -E "^#" |
		grep -oE "(Scheduler[A-Za-z]*::[A-Za-z_]+|fillList|view_rows|table_rows|g_poll|ImagerWindow::[a-z_A-Z]+|QWidgetPrivate::drawWidget)" | head -1
done | sort | uniq -c | sort -rn
