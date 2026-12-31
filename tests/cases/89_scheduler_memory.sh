# The memory of AIN with the project time accounting full, 256 projects with hours in 64 semesters: the heap in use does
# not grow while the hours change, the window and the dialogs open and close, and the agent goes and comes.

FILL="$TESTS_DIR/fake/fill_accounting.py"

heap() {	# KB in use, when all that was asked for has come
	sleep 1.5
	ain_do heap
	sed -n 's/^HEAP //p' "$CASE_DIR/ain.out" | tail -1
}
rss() {
	awk '/VmRSS/ { print $2 }' "/proc/$AIN_PID/status"
}
# the least growth of two parts after a warm up: a cache that fills late is no leak, a leak is in every part
grows_at_most() {	# KB a part, description, command...
	local limit=$1 what=$2 a b c least
	shift 2
	"$@"; a=$(heap)
	"$@"; b=$(heap)
	"$@"; c=$(heap)
	least=$((b - a < c - b ? b - a : c - b))
	echo "  $what: heap $a, $b, $c KB, RSS $(rss) KB"
	check "$what: the heap does not grow by more than $limit KB" test "$least" -le "$limit"
}
rows_are() {	# count of the rows of the Projects tab, with the total
	ain_do table SchedulerProjects
	equals "$(tac "$CASE_DIR/ain.out" | sed '/^TABLE SchedulerProjects columns/q' | grep -c '^TABLE SchedulerProjects row')" "$1"
}
change() {
	SEMESTER=S62 python3 -I "$FILL" $PORT change 100 >/dev/null
}
windows() {
	local i
	for i in 1 2 3 4 5; do
		ain_do press SchedulerShowHours
		ain_do press SchedulerHoursClose
	done
}
dialogs() {
	local i button
	for i in 1 2 3; do
		for button in New Edit Adjust; do
			ain_do press "SchedulerProject$button"
			ain_do press SchedulerDialogCancel
		done
	done
}
edits() {
	local i
	for i in 1 2 3 4 5 6; do ain_do table_edit SchedulerProjects P001 Hours $((i + 1)); done
}
reload() {
	prop_set "Server.DRIVERS.indigo_agent_scheduler=OFF"
	wait_for 20 rows_are 0
	prop_set "Server.DRIVERS.indigo_agent_scheduler=ON"
	wait_for 30 rows_are 257
}

services local:$PORT
make_config
set_saved_scheduler 1
start_server indigo_agent_scripting indigo_agent_scheduler
start_ain
wait_for 30 agent_present "Scheduler Agent"
ain_do resize 1400 900
ain_do tab Scheduler
wait_for 15 shows SchedulerProjectsPage visible=0
ain_do tab Projects
empty=$(heap)
check "the agent takes 256 projects with hours in 64 semesters" python3 -I "$FILL" $PORT 64 256
check "AIN shows them all" wait_for 20 rows_are 257
full=$(heap)
echo "  heap: $empty KB empty, $full KB full, RSS $(rss) KB"
# 36 MB of them are the 256 x 65 items of INDIGO, 2200 bytes each, in the property cache of AIN
check "they take less than 48 MB" test $((full - empty)) -lt 49152
ain_do table_select SchedulerProjects P001

grows_at_most 60 "100 changes of the hours by another client" change
grows_at_most 60 "6 values typed in the cell" edits
grows_at_most 60 "the window opened 5 times" windows
grows_at_most 60 "9 dialogs" dialogs
grows_at_most 400 "the agent goes and comes" reload
check "AIN still runs" kill -0 "$AIN_PID"
stop_ain
finish_case
