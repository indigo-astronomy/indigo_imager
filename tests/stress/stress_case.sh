# Stress of the Scheduler tab: the task list filled to the limit of the agent and emptied several times,
# a burst and a paced pump, a run of many short tasks with one-off urgent tasks, a reconnection with a full list.
PUMP=$STRESS_DIR/pump.py
ROUNDS=${STRESS_ROUNDS:-4}

sched() {
	ain_do sched_dump
	tac "$CASE_DIR/ain.out" | sed '/^SCHED_DUMP/q' | tac | grep '^SCHED '
}
sched_has() { sched | grep -qF "$1"; }
rows_are() { [ "$(rows)" = "$1" ]; }
rows() { sched | grep -c '^SCHED SchedulerTasks #'; }
agent_tasks() { prop list "Scheduler Agent.AGENT_SCHEDULER_TASKS" -t 3 | grep -oE 'AGENT_SCHEDULER_TASKS\.[0-9]+' | sort -u | wc -l; }
rss() { awk '/VmRSS/{print $2}' /proc/$AIN_PID/status; }
cpu() { awk '{print $14 + $15}' /proc/$AIN_PID/stat; }
alive() { kill -0 "$AIN_PID" 2>/dev/null; }
latency() {	# ms of a round trip through the event loop of AIN
	local t=$(date +%s%N)
	ain_do sync
	echo $(( ($(date +%s%N) - t) / 1000000 ))
}
stat_line() {	# label
	echo "STAT $1: rss=$(rss) kB cpu_ticks=$(cpu) latency=$(latency) ms rows=$(rows) agent=$(agent_tasks)"
}
ui_churn() {	# switch the tabs of the scheduler and of the window while the list changes
	local i
	for i in $(seq 1 ${1:-5}); do
		ain_do tab "Night plan"; ain_do tab History; ain_do tab Tasks
		ain_do tab Capture; ain_do tab Scheduler
	done
}
agent_has() { [ "$(agent_tasks)" = "$1" ]; }
full_rows() { [ "$(rows)" = 1024 ]; }
no_rows() { [ "$(rows)" = 0 ]; }

services local:$PORT
make_config
set_saved_scheduler 1
start_server indigo_agent_scripting indigo_agent_imager indigo_agent_mount indigo_agent_scheduler indigo_ccd_simulator indigo_mount_simulator
start_ain
check "the Scheduler tab is shown" wait_for 20 scheduler_tab_shown
ain_do tab Scheduler
check "the scheduler is found" wait_for 20 sched_has "SCHED SchedulerState"
# a site where it is midnight now, the tasks can run
LON=$(python3 -c "import time; h = time.gmtime().tm_hour + time.gmtime().tm_min / 60; l = -h * 15; print(round(l + 360 if l < -180 else l, 1))")
prop_set "Mount Agent.GEOGRAPHIC_COORDINATES.LATITUDE=42.7;LONGITUDE=$LON"
stat_line "start"
RSS0=$(rss)

for round in $(seq 1 $ROUNDS); do
	section "round $round: fill the list to the limit"
	[ $((round % 2)) = 1 ] && pace=burst || pace=paced
	out=$(python3 -I "$PUMP" $PORT add 1100 "R${round}_" $pace)
	echo "$out"
	secs=$(sed -n 's/^ADDED [0-9]* [0-9]* //p' <<< "$out")
	check "the agent stores 1024 tasks, the pump took ${secs}s ($pace)" wait_for 60 agent_has 1024
	check "and rejects the rest" wait_for 600 log_has "at most 1024 tasks can be stored"
	check "AIN is alive" alive
	t0=$SECONDS
	check "AIN lists all of them" wait_for 600 full_rows
	echo "    AIN showed the full list $((SECONDS - t0)) s after the pump ended"
	ui_churn 3
	check "the tiles count them" sched_has "Tasks=1024"
	stat_line "round $round full"
	section "round $round: delete all"
	prop_set "Scheduler Agent.AGENT_SCHEDULER_TASK_COMMAND.DELETE_ALL=ON"
	t0=$SECONDS
	check "AIN lists none" wait_for 600 no_rows
	echo "    AIN showed the empty list after $((SECONDS - t0)) s"
	check "the tiles count none" sched_has "Tasks=0"
	stat_line "round $round empty"
done
RSS1=$(rss)
echo "RSS growth over $ROUNDS rounds: $((RSS1 - RSS0)) kB"

section "the list emptied one by one"
python3 -I "$PUMP" $PORT add 200 "Del_" burst
check "AIN lists 200" wait_for 60 rows_are 200
python3 -I "$PUMP" $PORT delete 200 "Del_"
check "AIN lists none after 200 single deletes" wait_for 60 no_rows
stat_line "single deletes"

section "a night of short tasks with one-off urgent tasks"
python3 -I "$PUMP" $PORT add 300 "Run_" burst
prop_set "Scheduler Agent.AGENT_START_PROCESS.START=ON"
check "the scheduler starts" wait_for 30 sched_has "SCHED SchedulerState Running"
for i in $(seq 1 6); do
	python3 -I "$PUMP" $PORT urgent 5 "Urgent${i}_" paced
	ui_churn 2
	ain_do tab History
	sleep 20
	stat_line "run $i"
	check "AIN is alive" alive
done
sched | grep -E "SchedulerState|SchedulerNow|SchedulerNext|SchedulerTonight|SchedulerCounts" | sed 's/^/    /'
prop_set "Scheduler Agent.AGENT_ABORT_PROCESS.ABORT=ON"

section "a reconnection with a full list"
python3 -I "$PUMP" $PORT add 1100 "Re_" burst
check "AIN lists the full list" wait_for 120 full_rows
ain_do tab Tasks
stop_server
check "AIN survives the server going away" alive
start_server indigo_agent_scripting indigo_agent_imager indigo_agent_mount indigo_agent_scheduler indigo_ccd_simulator indigo_mount_simulator
check "AIN lists the full list again after the reconnection" wait_for 180 full_rows
stat_line "reconnected"

section "the log"
check "AIN is alive at the end" alive
grep -iE "segfault|assert|qt_assert|fatal|abort|warning" "$CASE_DIR/ain.log" | sort | uniq -c | sort -rn | head -20
finish_case
