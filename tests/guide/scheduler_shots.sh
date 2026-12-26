# The screenshots of the Scheduler chapter of the users guide, run by ../guide_shots.sh with the
# helpers of the tests. A night with sample tasks: a few short ones finish and one fails, California
# runs long, the others are planned, M16 is not up tonight and the Horsehead is disabled. While
# California runs, the window and its parts are shot into $CASE_DIR/shots.

SHOTS=$CASE_DIR/shots

sched() {	# the SCHED lines of a new dump
	ain_do sched_dump
	tac "$CASE_DIR/ain.out" | sed '/^SCHED_DUMP/q' | tac | grep '^SCHED '
}

sched_has() {	# text, the SCHED lines contain it
	sched | grep -qF "$1"
}

task_row() {	# name, regex of the columns after the name: a row of the task list
	sched | grep -qE "^SCHED SchedulerTasks #[0-9]+ \| $1 \| $2"
}

hooks_set() {	# the startup and the shutdown hooks are set, the agent keeps them by task ID like "#15"
	local hook value
	for hook in STARTUP SHUTDOWN; do
		value=$(item 'Scheduler Agent.AGENT_SCHEDULER_HOOKS' $hook)
		[ -n "$value" ] && [ "$value" != '""' ] || return 1
	done
}

added() {	# name, the agent added the task
	ain_log | grep -qE "Task #[0-9]+ '$1' added"
}

shot() {	# widget or "window", file name without the folder
	if [ "$1" = window ]; then
		ain_do shot "$SHOTS/$2"
	else
		ain_do widget_shot "$1 $SHOTS/$2"
	fi
}

# task NAME TARGET PRIORITY DURATION [header lines...]: a task file of a target captured with the simulator;
# a duration of a few minutes or less is a short run of a few frames, a longer one runs until the shots are taken
task() {
	local name=$1 target=$2 priority=$3 duration=$4 file
	shift 4
	file="$CASE_DIR/$(echo "$name" | tr -c 'A-Za-z0-9\n' '_').task"
	{
		echo "// @task     $name"
		[ -n "$target" ] && echo "// @target   $target"
		echo "// @priority $priority"
		echo "// @duration $duration"
		local line
		for line in "$@"; do echo "// $line"; done
		echo
		echo "var sequence = new Sequence(scheduler_task.name);"
		if [ "$priority" = hook ]; then
			echo "sequence.wait(2);"
		else
			echo "sequence.select_imager_camera(\"${CAMERA:-$SIM_CAMERA}\");"
			echo "sequence.set_object_name(\"$name\");"
			if [ "$duration" -le 3 ]; then
				echo "sequence.capture_batch(3, 2);"
			else
				# frames of 30 s for the whole duration, so the run takes as long as its task says
				echo "sequence.capture_batch($((duration * 2)), 30);"
			fi
		fi
		echo "sequence.start();"
	} > "$file"
	echo "$file"
}

submit() {	# task file
	local name
	name=$(sed -n 's|^// @task *||p' "$1")
	ain_do sched_click New
	ain_do sched_open "$1"
	ain_do sched_click Submit
	check "$name is added" wait_for 10 added "$name"
}

rm -rf "$HOME"
services local:$PORT
make_config
set_saved_scheduler 1
start_server indigo_agent_scripting indigo_agent_imager indigo_agent_mount indigo_agent_scheduler indigo_ccd_simulator
start_ain
ain_do resize 1316 805
check "the Scheduler tab is shown" wait_for 20 scheduler_tab_shown
ain_do tab Scheduler
check "the scheduler is found" wait_for 20 sched_has "SCHED SchedulerState Not started"
prop_set "Mount Agent.GEOGRAPHIC_COORDINATES.LATITUDE=$SITE_LATITUDE;LONGITUDE=$SITE_LONGITUDE"
sleep 2

section "the tasks"
# short runs first, by their level in the high class; one of them fails, its camera is missing
TASKS=(
	"$(task "Pleiades" "03:47:24 +24:07:00" "high 70" 2)"
	"$(task "Soul Nebula" "02:51:36 +60:26:00" "high 68" 2)"
	"$(task "Elephant Trunk" "21:39:00 +57:30:00" "high 66" 2)"
	"$(CAMERA="Missing Camera" task "NGC 2264" "06:41:06 +09:53:00" "high 64" 2)"
	"$(task "M74" "01:36:41 +15:47:00" "high 62" 2)"
	"$(task "California" "04:03:18 +36:25:00" "high 50" 60)"
	"$(task "Jellyfish Nebula" "06:17:13 +22:31:00" "normal 50" 120)"
	"$(task "Rosette Ha" "06:33:45 +04:59:54" "normal 55" 50 "@repeat   2")"
	"$(task "Seagull Nebula" "07:05:00 -10:42:00" "normal 50" 90)"
	"$(task "M81 M82" "09:55:33 +69:03:55" "normal 50" 60)"
	"$(task "M64" "12:56:44 +21:40:58" "normal 50" 30)"
	"$(task "M101" "14:03:12 +54:20:56" "normal 50" 45)"
	"$(task "M16" "18:18:48 -13:47:00" "normal 50" 60)"
	"$(task "Horsehead" "05:40:59 -02:27:30" "normal 50" 60 "@enabled  no")"
	"$(task "Startup" "" hook 1)"
	"$(task "Shutdown" "" hook 1)"
)
for file in "${TASKS[@]}"; do
	submit "$file"
done
ain_do tab Tasks
ain_do sched_hook STARTUP Startup
ain_do sched_hook SHUTDOWN Shutdown
check "the hooks are set" wait_for 10 hooks_set

section "the night"
ain_do sched_click Start
check "the short tasks are done and California runs" wait_for 600 task_row California "RUNNING"
# the night goes on for WAIT_HOURS, the tasks run one after the other; the frames are of no use and
# are deleted as they come, the simulator would fill the disk with them in a few hours
end=$((SECONDS + ${WAIT_HOURS:-4} * 3600))
while [ $SECONDS -lt $end ]; do
	sleep 60
	find "$HOME" -name '*.fits' -delete 2>/dev/null
	printf '\r    %d min left ' $(((end - SECONDS) / 60))
done
echo
running() {	# a task runs
	sched | grep -qE '^SCHED SchedulerTasks #[0-9]+ \| [^|]+ \| RUNNING \|'
}
check "a task runs" wait_for 3600 running
# some frames of it, for its progress bars
sleep 240

section "the shots"
ain_do tab Tasks
shot window scheduler_main.png
shot SchedulerControl scheduler_control.png
shot SchedulerAltitudeChart scheduler_chart.png
shot SchedulerTabs scheduler_tasks.png
ain_do sched_menu "Jellyfish Nebula"
sleep 1
shot SchedulerTabs scheduler_task_menu.png
ain_do popup_close
ain_do tab "Night plan"
shot SchedulerTabs scheduler_plan.png
ain_do tab History
shot SchedulerTabs scheduler_history.png
ain_do tab Tasks
ain_do sched_edit "Jellyfish Nebula"
ain_do sched_page Steps
shot SchedulerTabs scheduler_editor_steps.png
ain_do sched_page Scheduling
shot SchedulerTabs scheduler_editor_scheduling.png
# a change that is not submitted: the bar over the task list
ain_do sched_click Repeat
ain_do sched_click "Back to Tasks, the editor keeps the task"
check "the bar about the changes is shown" wait_for 5 sched_has "SCHED UnsavedBar shown"
shot SchedulerTabs scheduler_unsaved_full.png
# the bar and the first cards, as in the guide
convert "$SHOTS/scheduler_unsaved_full.png" -crop x240+0+0 +repage "$SHOTS/scheduler_unsaved.png" && rm "$SHOTS/scheduler_unsaved_full.png"
check "every shot is taken" bash -c "[ \$(ls '$SHOTS'/scheduler_*.png | wc -l) = 10 ]"

section "the end"
ain_do answer Yes
ain_do sched_click Abort
stop_ain
finish_case
