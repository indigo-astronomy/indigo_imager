# The Scheduler tab: tasks are added from the editor, the scheduler runs them, the lists and the
# state follow the agent, and the task commands reach it.

sched() {	# the SCHED lines of a new dump
	ain_do sched_dump
	tac "$CASE_DIR/ain.out" | sed '/^SCHED_DUMP/q' | tac | grep '^SCHED '
}

sched_has() {	# text, the SCHED lines contain it
	sched | grep -qF "$1"
}

sched_has_all() {	# texts, the SCHED lines of one dump contain all of them
	local lines
	lines=$(sched)
	for text in "$@"; do
		grep -qF "$text" <<< "$lines" || return 1
	done
}

seq() {	# the SEQ lines of a new dump of the Sequence tab
	ain_do seq_dump
	tac "$CASE_DIR/ain.out" | sed '/^SEQ_DUMP/q' | tac | grep '^SEQ '
}

seq_has() {
	seq | grep -qF "$1"
}

sched_line() {	# text, a SCHED line is exactly it
	sched | grep -qxF "$1"
}

sched_match() {	# extended regular expression, a SCHED line matches it
	sched | grep -qE "$1"
}

drop_line_is() {	# editor, text: where the drop line of the steps is and its colour
	ain_do drop_line "$1"
	grep '^DROP_LINE' "$CASE_DIR/ain.out" | tail -1 | grep -qF "DROP_LINE $2"
}

state_is() {	# the whole text of the scheduler state, after its light
	sched_match "^SCHED SchedulerState .*$1\$"
}

sched_lacks() {
	! sched_has "$1"
}

task_status_y() {	# where the task progress starts in the window: the status above it keeps its height
	sched | sed -n 's/^SCHED SchedulerTaskStatusY //p'
}

task_row() {	# name, regex of the columns after the name: a row of the task list
	sched_match "^SCHED SchedulerTasks #[0-9]+ \| $1 \| $2"
}

form() {	# key, the FORM line of a new look at the field
	ain_do sched_form "$1"
	grep "^FORM $1 " "$CASE_DIR/ain.out" | tail -1
}
form_has() {	# key, text
	form "$1" | grep -qF "$2"
}
task_lacks() {	# name, the task list has no row of it
	! task_row "$1" ""
}

added() {	# name, the editor says Accepted, the answer of the agent with the task ID is in the log
	sched_has "SCHED SchedulerEditorStatus Accepted" && ain_log | grep -qE "Task #[0-9]+ '$1' added"
}

tasks_tile_is() {	# the tile of the tasks is the total of the agent without the hook tasks of the list
	local total hooks
	total=$(item 'Scheduler Agent.AGENT_SCHEDULER_STATE' TOTAL)
	hooks=$(sched | grep -cE '^SCHED SchedulerTasks #[0-9]+ \| [^|]* \| [^|]* \| [^|]*hook')
	sched_has "SCHED SchedulerCounts Tasks=$(( ${total%.*} - hooks )) "
}
plan_hooks() {	# the hook runs of the night plan
	sched | grep -cE '^SCHED SchedulerPlan [^|]*(\|[^|]*){4}\| hook \|'
}
has_plan_hooks() {
	[ "$(plan_hooks)" -gt 0 ]
}

hook_by_id() {	# item, the hook names a task by its ID
	item 'Scheduler Agent.AGENT_SCHEDULER_HOOKS' "$1" | grep -q '^"#'
}
hook_is() {	# item, value as indigo_prop_tool prints it
	equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_HOOKS' "$1")" "$2"
}

shown_percent() {	# the percentage of the Task bar of the panel, empty when it shows none
	sched | sed -n 's/^SCHED SchedulerProgress Task: \(Failed (\)\?\([0-9]*\)% complete.*/\2/p'
}

agent_percent() {	# AGENT_SCHEDULER_TASK_PROGRESS.PROGRESS as a whole number
	printf '%.0f' "$(item 'Scheduler Agent.AGENT_SCHEDULER_TASK_PROGRESS' PROGRESS)"
}

progress_follows_agent() {	# the Task bar shows the percentage of the agent, which is Busy
	[ "$(state_of 'Scheduler Agent.AGENT_SCHEDULER_TASK_PROGRESS')" = BUSY ] && equals "$(shown_percent)" "$(agent_percent)"
}

progress_between() {	# low high, the Task bar is between them, both left out
	local shown
	shown=$(shown_percent)
	[ -n "$shown" ] && [ "$shown" -gt "$1" ] && [ "$shown" -lt "$2" ]
}

progress_is() {	# percentage, the Task bar and the agent show it
	equals "$(agent_percent)" "$1" && equals "$(shown_percent)" "$1"
}

progress_above() {	# percentage, the Task bar and the agent are above it
	local shown
	shown=$(shown_percent)
	[ -n "$shown" ] && [ "$shown" -gt "$1" ] && progress_follows_agent
}

cat > "$CASE_DIR/test.task" <<'EOF'
// @task     Test
// @duration 1

var sequence = new Sequence(scheduler_task.name);
sequence.wait(4);
sequence.wait(4);
sequence.start();
EOF

cat > "$CASE_DIR/ain.js" <<'EOF'
var sequence = new Sequence("ain test");
sequence.wait(1);
sequence.wait(3);
sequence.start();
EOF

cat > "$CASE_DIR/capture.task" <<EOF
// @task Capture
// @folder M31

var sequence = new Sequence(scheduler_task.name);
sequence.select_imager_camera("$SIM_CAMERA");
sequence.set_object_name("M31");
sequence.capture_batch(2, 2);
sequence.start();
EOF

cat > "$CASE_DIR/long.task" <<'EOF'
// @task     Long
// @duration 1

var sequence = new Sequence(scheduler_task.name);
sequence.wait(120);
sequence.start();
EOF

# the restore defaults task: only setters, they go in front of every scheduled task
cat > "$CASE_DIR/defaults.task" <<'EOF'
// @task     Defaults
// @priority hook

var sequence = new Sequence(scheduler_task.name);
sequence.select_frame_type("Light");
sequence.set_file_template("%o_%F_%C_%E_%3S");
sequence.start();
EOF

# defaults that capture are refused by the agent
cat > "$CASE_DIR/baddefaults.task" <<'EOF'
// @task     Bad defaults
// @priority hook

var sequence = new Sequence(scheduler_task.name);
sequence.capture_batch(1, 1);
sequence.start();
EOF

# an ordinary task without the defaults
cat > "$CASE_DIR/nodefaults.task" <<'EOF'
// @task     Raw
// @defaults no
// @duration 1
// @window   2036-01-01 20:00 .. 2036-01-02 04:00

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

cat > "$CASE_DIR/later.task" <<'EOF'
// @task     Later
// @duration 1
// @window   2036-01-01 20:00 .. 2036-01-02 04:00

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

cat > "$CASE_DIR/standby.task" <<'EOF'
// @task     Standby
// @priority hook
// @duration 1

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

# near the pole: at the site of the chart (latitude 42.7) the target is above its 30 degrees
# all night, the plan has its run at any time the case runs
cat > "$CASE_DIR/m31.task" <<'EOF'
// @task     M31
// @target   00:42:44 +85:00:00
// @altitude > 30

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

# a far object at the north ecliptic pole (Dec +66.6): at the site of the chart it is up all night
cat > "$CASE_DIR/orbit.task" <<'EOF'
// @task     Orbit
// @orbit    a 1000 e 0 i 90 node 0 peri 90 M 0 epoch 2026-12-01.0

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

# the perihelion form the orbit search writes from JPL, dates with the fraction of the day, a hyperbolic comet
cat > "$CASE_DIR/comet.task" <<'EOF'
// @task     Comet
// @orbit    q 0.391174618 e 1.00019147 i 139.095375 node 21.698021 peri 308.597063 T 2024-09-27.865392 epoch 2026-12-23.0

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

cat > "$CASE_DIR/south.task" <<'EOF'
// @task     South
// @target   12:30:00 -80:00:00

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

# near the pole as M31 above, the plan has its run at any time the case runs
cat > "$CASE_DIR/sky.task" <<'EOF'
// @task         Sky
// @target       00:42:44 +85:00:00
// @transparency cirrus
// @sky          > 19.5
// @seeing       < 1.8
// @conditions   abort

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

cat > "$CASE_DIR/bad_seeing.task" <<'EOF'
// @task   BadSeeing
// @seeing < 7

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

cat > "$CASE_DIR/urgent.task" <<'EOF'
// @task Urgent

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

cat > "$CASE_DIR/flats.task" <<'EOF'
// @task     Flats
// @priority normal 40
// @twilight nautical
// @repeat   3

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

cat > "$CASE_DIR/code.task" <<'EOF'
// @task Code

var sequence = new Sequence(scheduler_task.name);
if (scheduler_task.run > 1) {
	sequence.wait(1);
}
sequence.start();
EOF

cat > "$CASE_DIR/bad.task" <<'EOF'
// @task  Bad
// @bogus 1

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

# a header line indented, one without the space after //, and code that keeps it in the text page
cat > "$CASE_DIR/colours.task" <<'EOF'
  // @task     Colours
// @priority normal
//@duration 5
var sequence = new Sequence(scheduler_task.name);
if (sequence) sequence.wait(1);
sequence.start();
EOF

cat > "$CASE_DIR/hook.task" <<'EOF'
// @task     Park
// @priority hook
// @duration 1

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF

rm -rf "$HOME"
services local:$PORT
make_config
set_saved_scheduler 1
start_server indigo_agent_scripting indigo_agent_imager indigo_agent_mount indigo_agent_scheduler indigo_ccd_simulator
start_ain
check "the Scheduler tab is shown" wait_for 20 scheduler_tab_shown
ain_do tab Scheduler

section "the agent is found"
check "the scheduler is selected and not started" wait_for 20 sched_has "SCHED SchedulerState Not started"
check "no task progress is shown" sched_has_all "SCHED SchedulerTaskStatus Idle" "SCHED SchedulerExposure Exposure: Idle" "SCHED SchedulerBatch Batch: Idle" "SCHED SchedulerProgress Task: Idle"
check "nothing runs, nothing is next" sched_has_all "SCHED SchedulerNow nothing runs" "SCHED SchedulerNext –"
check "nothing is planned tonight, the night of the site is shown" sched_match "^SCHED SchedulerTonight no runs planned( sunset [0-9]{2}:[0-9]{2}, sunrise [0-9]{2}:[0-9]{2} UTC)?$"
check "the tiles count the tasks of the list and the one-off tasks" sched_has "SCHED SchedulerCounts Tasks=0 Done=0 Failed=0 OneOffDone=0 OneOffFailed=0"
section_gaps() {	# the gaps above the titles of the sections of the control panel: 10 px as in the other tabs
	ain_do rows SchedulerControl
	tac "$CASE_DIR/ain.out" | awk '/^ROWS_END/{n++} n==1' | tac | grep '^ROW' |
		awk '{ title = $6 == "Task" ? $6 " " $7 : $6
			if ($5 == "QLabel" && $4 < 20 && (title == "Scheduler:" || title == "Task progress:" || title == "Tonight:")) printf "%s%s %d", (out++ ? ", " : ""), title, $2 - bottom
			if ($2 + $3 > bottom) bottom = $2 + $3 } END { print "" }'
}
check "the sections of the panel are 10 px apart" equals "$(section_gaps)" "Scheduler: 10, Task progress: 10, Tonight: 10"
y_agent=$(task_status_y)
check "the task progress has a place" test -n "$y_agent" -a "$y_agent" != "?"

section "a task from a file is added"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/test.task"
check "a task from a file is not in the scheduler" sched_has "SCHED EditorState Not in the scheduler"
check "it is shown in the visual editor" sched_has "SCHED EditorMode visual"
ain_do steps_menu SchedulerTaskEditor 1
check "the context menu of the steps draws the line where the new step lands, as the Sequence tab does" wait_for 5 drop_line_is SchedulerTaskEditor "before 1 height 2 colour #404040 beside #202020"
ain_do popup_close
check "the line goes with the menu" wait_for 5 drop_line_is SchedulerTaskEditor hidden
ain_do sched_click Submit
check "the scheduler accepts it, the answer has the task ID" wait_for 10 added Test
check "the task list shows it" wait_for 10 task_row Test "PLANNED \\|"
check "the editor now edits the stored task" sched_has "SCHED SchedulerEditorTitle Test"
check "and says it is the one in the scheduler" sched_has "SCHED EditorState Same as in the scheduler"
ain_do sched_page Text
ain_do sched_text
ain_do shot "$CASE_DIR/text.png"
ain_do tab Tasks
check "the stored task has the steps of the editor" grep -q '^SCHED_TEXT.*sequence.wait(4);' "$CASE_DIR/ain.out"
ain_do sched_page Steps
check "and is shown visually again" sched_has "SCHED EditorMode visual"

section "a rejected task"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/bad.task"
ain_do sched_click Submit
check "the editor says it is rejected" wait_for 10 sched_has "SCHED SchedulerEditorStatus Rejected"
check "the reason is in the log" wait_for 10 log_has "unknown key"
check "it is not stored" task_lacks Bad

section "a task with code besides steps"
ain_do sched_open "$CASE_DIR/code.task"
check "it is edited as text" sched_has "SCHED EditorMode text"
check "the status says it in a few words" sched_has "SCHED SchedulerEditorStatus Task can only be edited as text"
check "the log says why" wait_for 10 log_has "Task editor: Can not show the task as steps, edit it as text:"
check "and that the file is loaded" log_has "Task editor: Task loaded from $CASE_DIR/code.task"
ain_do sched_page Steps
check "the forms refuse it and say why" sched_has "SCHED EditorMode text"
check "the status is short" sched_has "SCHED SchedulerEditorStatus Task can only be edited as text"
check "the reason is in the log" wait_for 10 log_has "Task editor: Can not show the task as steps, edit it as text:"
ain_do sched_click Submit
check "it is stored" wait_for 10 task_row Code "PLANNED \\|"
ain_do tab Tasks
ain_do sched_select Code
ain_do answer Yes
ain_do sched_click "Delete the task; a running task is aborted first"
check "it is deleted" wait_for 10 task_lacks Code

section "the colours of the task text"
formats_line() {	# line: a SCHED_FORMATS line of a new look at the colours of the text is exactly it
	ain_do sched_formats
	tac "$CASE_DIR/ain.out" | awk '/^SCHED_FORMATS_END/{n++} n==1' | grep -qxF "$1"
}
ain_do sched_click New
ain_do sched_open "$CASE_DIR/colours.task"
check "a task with code is edited as text" wait_for 5 sched_has "SCHED EditorMode text"
check "an indented header line: the comment grey, the key bold orange, the value pale" formats_line "SCHED_FORMATS 1 2+3:#808080 5+5:#e0a060b 10+12:#e0d0a0"
check "a header line at the start" formats_line "SCHED_FORMATS 2 0+3:#808080 3+9:#e0a060b 12+7:#e0d0a0"
check "without the space after // it is only a comment" formats_line "SCHED_FORMATS 3 0+13:#808080"

section "the Sequence tab runs its own sequence"
ain_do tab Sequence
ain_do loadseq "$CASE_DIR/ain.js"
sleep 2
ain_do steps_menu SequenceEditor 1
check "the context menu of the Sequence tab draws the same line" wait_for 5 drop_line_is SequenceEditor "before 1 height 2 colour #404040 beside #202020"
ain_do popup_close
check "the line goes with the menu" wait_for 5 drop_line_is SequenceEditor hidden
ain_do button Run
check "it shows the progress of its run" wait_for 15 seq_has "SEQ SequenceSteps ok busy"
check "and the end of it" wait_for 15 seq_has "SEQ SequenceStatus Complete"
seq >/dev/null

section "the scheduler runs the task"
ain_do tab Scheduler
ain_do sched_edit Test
ain_do sched_page Scheduling
check "the editor shows the steps of the stored task" sched_has "SCHED EditorSteps idle idle"
check "no button is colored while the scheduler is stopped" wait_for 10 sched_has "SCHED SchedulerButtons []"
ain_do sched_click Start
check "the task runs, Start is in the color of a busy state" wait_for 30 sched_has_all "SCHED SchedulerNow Test" "SCHED SchedulerButtons [Start=busy]"
check "Now has the run, its times and the time left" wait_for 10 sched_match "^SCHED SchedulerNow Test #[0-9]+\\.1 [0-9]{2}:[0-9]{2} – [0-9]{2}:[0-9]{2} UTC, ([0-9]+m left|over by [0-9]+m)$"
check "the task progress stays where it was" equals "$(task_status_y)" "$y_agent"
check "the state of the agent says a task runs" wait_for 10 state_is "Running"
check "the editor shows it running and read only, the title has only the name" wait_for 10 sched_has_all "SCHED EditorState Running, read only" "SCHED SchedulerEditorTitle Test"
check "the editor switches to the steps" sched_has "SCHED EditorMode visual"
check "the first step is busy, the panel shows it" wait_for 10 sched_has_all "SCHED EditorSteps busy idle" "SCHED SchedulerTaskStatus In progress"
check "the second step is busy after the first is done, the panel shows it" wait_for 10 sched_has_all "SCHED EditorSteps ok busy" "SCHED SchedulerTaskStatus In progress"
check "the Task bar follows the time against the 1 min duration, not the half of the steps" wait_for 5 progress_between 0 50
seq > "$CASE_DIR/seq_running.txt"
check "the Sequence tab does not show the task of the scheduler" bash -c "! grep -qE 'busy|In progress|Sequence: [1-9]' '$CASE_DIR/seq_running.txt'"
ain_do shot "$CASE_DIR/running.png"
ain_do sched_deselect
check "Escape clears the selection, the running task is not highlighted unless selected" sched_has_all "SCHED SchedulerTasksSelected none" "| highlighted  |"
check "the history shows the run with its run ID" wait_for 30 sched_match "^SCHED SchedulerHistory [-0-9]+ \\| [-0-9T:Z]+ \\| [-0-9T:Z]+ \\| #[0-9]+\\.1 \\| Test \\| task \\| normal 50 \\| SUCCEEDED \\| 1/1 \\|"
check "the task is done, with its last run" wait_for 10 task_row Test "DONE \\| .* \\| #[0-9]+\\.1 SUCCEEDED \\|"
check "the tile of the done tasks counts it" wait_for 10 sched_has "SCHED SchedulerCounts Tasks=1 Done=1 Failed=0 OneOffDone=0 OneOffFailed=0"
check "the chart shows the finished run in green" sched_has "| ran Test:ok"
check "the editor allows edits again" wait_for 10 sched_lacks "Running, read only"
check "the panel shows the end of the task" sched_has_all "SCHED SchedulerTaskStatus Complete" "SCHED SchedulerProgress Task: 100% complete"
ain_do tab Tasks
check "the scheduler stops by itself" wait_for 15 sched_has "SCHED SchedulerState Stopped"
check "the panel still shows the end of the last task" sched_has "SCHED SchedulerTaskStatus Complete"

section "the editor takes the place of the task list"
check "the tabs are the lists and the setup, the editor is not one of them" sched_has "SCHED TabNames Tasks, Night plan, Projects, History, Hooks, Settings"
check "the Tasks tab shows the list" sched_has_all "SCHED TasksView list" "SCHED UnsavedBar hidden"
ain_do sched_edit Test
check "a double click on a task opens the editor in its place" sched_has_all "SCHED TasksView editor" "SCHED CurrentTab Tasks" "SCHED EditorBack Tasks | Back to Tasks, the editor keeps the task"
check "the toolbar says the task is the one in the scheduler" sched_has "SCHED EditorState Same as in the scheduler"
ain_do sched_page Steps
ain_do sched_step_set 0 7
check "an edit of a step marks it modified" wait_for 5 sched_has "SCHED EditorState Modified, not submitted"
ain_do sched_step_set 0 4
check "and the same value again unmarks it" wait_for 5 sched_has "SCHED EditorState Same as in the scheduler"
ain_do sched_step_delete 1
check "a deleted step is gone at once" sched_match '^SCHED EditorSteps idle$'
check "and marks the task modified" wait_for 5 sched_has "SCHED EditorState Modified, not submitted"
ain_do answer Yes
ain_do sched_edit Test
check "opened again, the stored task is the one in the scheduler" wait_for 5 sched_has_all "SCHED EditorState Same as in the scheduler" "SCHED EditorSteps idle idle"
ain_do sched_page Scheduling
ain_do sched_click Repeat
check "an edit of the scheduling marks it modified" wait_for 5 sched_has "SCHED EditorState Modified, not submitted"
ain_do sched_click "Back to Tasks, the editor keeps the task"
check "back shows the list" sched_has "SCHED TasksView list"
check "with a bar about the changes in the editor" sched_has "SCHED UnsavedBar shown | Task <b>Test</b> is changed but not submitted"
ain_do shot "$CASE_DIR/unsaved.png"
check "the bar is in the Tasks tab" sched_has "SCHED UnsavedBarTab Tasks"
ain_do tab "Night plan"
check "the night plan shows the same bar" sched_has_all "SCHED UnsavedBar shown | Task <b>Test</b> is changed but not submitted" "SCHED UnsavedBarTab Night plan"
ain_do tab History
check "and the history" sched_has_all "SCHED UnsavedBar shown | Task <b>Test</b> is changed but not submitted" "SCHED UnsavedBarTab History"
ain_do sched_click "Back to the editor and its changes"
check "its Edit opens the editor, back leads to the history" sched_has_all "SCHED TasksView editor" "SCHED CurrentTab Tasks" "SCHED UnsavedBar hidden" "SCHED EditorBack History | Back to History, the editor keeps the task"
ain_do sched_click "Back to History, the editor keeps the task"
check "the history has the bar again" sched_has_all "SCHED CurrentTab History" "SCHED UnsavedBar shown | Task <b>Test</b> is changed but not submitted" "SCHED UnsavedBarTab History"
ain_do tab Hooks
check "the hooks are no list, they have no bar" sched_has "SCHED UnsavedBar hidden"
ain_do tab Tasks
check "the Tasks tab has it again" sched_has_all "SCHED TasksView list" "SCHED UnsavedBar shown | Task <b>Test</b> is changed but not submitted" "SCHED UnsavedBarTab Tasks"
ain_do sched_click "Back to the editor and its changes"
check "the bar leads back to them" sched_has_all "SCHED TasksView editor" "SCHED UnsavedBar hidden" "SCHED EditorBack Tasks | Back to Tasks, the editor keeps the task"
ain_do tab "Night plan"
check "another tab has the bar also while the editor is open" sched_has_all "SCHED TasksView editor" "SCHED UnsavedBar shown | Task <b>Test</b> is changed but not submitted" "SCHED UnsavedBarTab Night plan"
ain_do tab Tasks
check "the Tasks tab still has the editor, without the bar" sched_has_all "SCHED TasksView editor" "SCHED UnsavedBar hidden"
ain_do tab History
check "the history has the bar too" sched_has_all "SCHED UnsavedBar shown | Task <b>Test</b> is changed but not submitted" "SCHED UnsavedBarTab History"
ain_do sched_click "Back to the editor and its changes"
check "its Edit leads to the open editor, back to the history" sched_has_all "SCHED TasksView editor" "SCHED CurrentTab Tasks" "SCHED UnsavedBar hidden" "SCHED EditorBack History | Back to History, the editor keeps the task"
ain_do sched_click "Back to History, the editor keeps the task"
ain_do tab Tasks
ain_do sched_click "Back to the editor and its changes"
check "and from the list back to the list" sched_has_all "SCHED TasksView editor" "SCHED EditorBack Tasks | Back to Tasks, the editor keeps the task"
ain_do sched_click Repeat
check "without the edit it is the one in the scheduler again" wait_for 5 sched_has "SCHED EditorState Same as in the scheduler"
ain_do tab Tasks
check "a click on the shown Tasks tab returns to the list" sched_has "SCHED TasksView list"
check "an editor without changes leaves no bar" sched_has "SCHED UnsavedBar hidden"
ain_do sched_edit Test
ain_do sched_page Scheduling
ain_do sched_click Repeat
ain_do sched_click "Back to Tasks, the editor keeps the task"
ain_do answer No
ain_do sched_click "Discard the changes, the editor shows the task as the scheduler has it"
check "discard asks first, No keeps the changes" sched_has_all "SCHED UnsavedBar shown | Task <b>Test</b> is changed but not submitted" "SCHED EditorState Modified, not submitted"
ain_do answer Yes
ain_do sched_click "Discard the changes, the editor shows the task as the scheduler has it"
check "Yes discards them, the bar is gone" wait_for 5 sched_has_all "SCHED UnsavedBar hidden" "SCHED EditorState Same as in the scheduler" "SCHED TasksView list"
ain_do tab History
ain_do sched_history_edit Test
check "a run in the history opens its task in the Tasks tab" sched_has_all "SCHED TasksView editor" "SCHED CurrentTab Tasks" "SCHED EditorBack History | Back to History, the editor keeps the task"
ain_do sched_click "Back to History, the editor keeps the task"
check "back returns to the history" sched_has_all "SCHED CurrentTab History" "SCHED TasksView list"
ain_do sched_history_edit Test
ain_do tab Tasks
check "the Tasks tab itself returns to its list, not to the history" sched_has_all "SCHED CurrentTab Tasks" "SCHED TasksView list"
ain_do tab History
ain_do tab Tasks
ain_do sched_click New
check "New on the list opens a new task" sched_has_all "SCHED TasksView editor" "SCHED EditorBack Tasks | Back to Tasks, the editor keeps the task" "SCHED SchedulerEditorTitle New task"
check "which is not in the scheduler, the title does not say it again" sched_has_all "SCHED EditorState Not in the scheduler" "SCHED SchedulerEditorTitle New task"
check "only the toolbar" bash -c "! grep -q 'SchedulerEditorTitle New task (' '$CASE_DIR/ain.out'"
ain_do tab Tasks

section "a task with exposures"
# the scheduler sets the folder of the task on the camera of the Imager Agent, which the run selects again
prop_set "Imager Agent.FILTER_CCD_LIST.$SIM_CAMERA=ON"
camera_has_subdir() {
	prop list 'Imager Agent.CCD_LOCAL_MODE' -t 1 | grep -q '\.SUBDIR = '
}
check "the Imager Agent has the subfolder of the camera" wait_for 10 camera_has_subdir
ain_do tab Settings
check "the base of the task folders is a subfolder of the folder of the Imager Agent" sched_has "SCHED SchedulerDataDir Base subfolder:  | scheduler/%-N"
base_is() {	# value as indigo_prop_tool prints it
	equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_DATA_DIR' BASE)" "$1"
}
ain_do set SchedulerDataDir scheduler/%-N
check "the base subfolder is sent" wait_for 10 base_is '"scheduler/%-N"'
check "and shown" wait_for 10 sched_has "SCHED SchedulerDataDir Base subfolder: scheduler/%-N | scheduler/%-N"
ain_do tab Tasks
ain_do sched_click New
ain_do sched_open "$CASE_DIR/capture.task"
ain_do sched_click Submit
check "the scheduler accepts it" wait_for 10 task_row Capture "PLANNED \\|"
ain_do sched_click Start
check "the task runs" wait_for 30 sched_has "SCHED SchedulerNow Capture"
check "the panel shows the exposure and the batch" wait_for 30 sched_has_all "SCHED SchedulerTaskStatus In progress" "seconds elapsed" "SCHED SchedulerBatch Batch: exposure" "of 2 complete"
ain_do shot "$CASE_DIR/exposure.png"
check "and the end of them" wait_for 30 sched_has_all "SCHED SchedulerTaskStatus Complete" "SCHED SchedulerExposure Exposure: Complete" "SCHED SchedulerBatch Batch: Complete" "SCHED SchedulerProgress Task: 100% complete"
check "the scheduler stops by itself" wait_for 15 sched_has "SCHED SchedulerState Stopped"
dots_are() {	# dot, text, count: the lines of the log of Ain with the dot of where the image is kept
	equals "$(grep -c "<b>$1</b></font> $2" "$CASE_DIR/ain.log")" "$3"
}
# the sequence saves on the server (BOTH) although Ain does not save images on the server
check "each frame saved on the server and by Ain has the dot of both places for the server" wait_for 10 dots_are ● 'Image saved remotely' 2
check "and for Ain" wait_for 10 dots_are ● 'Image saved locally' 2
check "none has a dot of one place alone" bash -c "! grep -q '<b>◉</b></font> Image saved' '$CASE_DIR/ain.log'"
task_frames_are() {	# count: the frames of the server in the folder of the task
	equals "$(find "$HOME/indigo_image_cache/scheduler" -path '*/M31/*' -type f 2>/dev/null | wc -l)" "$1"
}
check "the server saves the frames in the folder of the task under the base subfolder" wait_for 10 task_frames_are 2
camera_subdir_is() {	# value as indigo_prop_tool prints it
	equals "$(item 'Imager Agent.CCD_LOCAL_MODE' SUBDIR)" "$1"
}
check "the scheduler puts the subfolder of the camera back after the run" wait_for 10 camera_subdir_is '""'
ain_do tab Tasks
ain_do set SchedulerDataDir ""
check "the base subfolder is cleared" wait_for 10 base_is '""'
ain_do answer Yes
ain_do sched_select Capture
ain_do sched_click "Delete the task; a running task is aborted first"
check "it is deleted" wait_for 10 task_lacks Capture

section "edits while a task runs"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/long.task"
ain_do sched_click Submit
check "the long task is stored" wait_for 10 task_row Long "PLANNED \\|"
ain_do sched_click Start
check "it runs" wait_for 30 sched_has "SCHED SchedulerNow Long"
check "the editor shows it read only" wait_for 10 sched_has_all "SCHED EditorState Running, read only" "SCHED SchedulerEditorTitle Long"
check "all its pages can be shown" sched_has "SCHED EditorTabs Scheduling:on Steps:on Extra:on Text:on"
ain_do sched_page Text
check "its text is shown read only" sched_has_all "SCHED EditorMode text" "SCHED EditorText read only"
ain_do sched_page Steps
check "and its steps again" sched_has_all "SCHED EditorMode visual" "SCHED EditorSteps busy" "Running, read only"
check "the Task bar follows the agent during the one long step" wait_for 10 progress_above 2
ain_do sched_click New
check "a new task can be edited" sched_has "SCHED SchedulerEditorTitle New task"
ain_do sched_open "$CASE_DIR/standby.task"
ain_do sched_click Submit
check "a task from a file is uploaded" wait_for 10 task_row Standby "HOOK \\| hook \\|"
ain_do sched_page Scheduling
ain_do sched_click Duration
ain_do sched_click Submit
check "the stored task is edited" wait_for 10 sched_has "SCHED SchedulerEditorStatus Accepted"
ain_do sched_edit Standby
ain_do sched_page Text
ain_do sched_text
check "the scheduler has the edit" bash -c "grep '^SCHED_TEXT' '$CASE_DIR/ain.out' | tail -1 | grep 'Standby' | grep -qv 'duration'"
check "Submit was never disabled" bash -c "! grep -q '^DISABLED Submit' '$CASE_DIR/ain.out'"
check "the long task still runs" sched_has "SCHED SchedulerNow Long"
ain_do sched_edit Long
check "and is read only when shown again" wait_for 10 sched_has "SCHED EditorState Running, read only"
ain_do sched_click Submit
check "and can not be sent" bash -c "grep -q '^DISABLED Submit' '$CASE_DIR/ain.out'"
ain_do sched_click Pause
check "Pause pauses the scheduler" wait_for 10 sched_has "SCHED SchedulerState Paused"
check "Resume is in the color of a busy state during the pause" wait_for 10 sched_has "SCHED SchedulerButtons [Start=busy, Resume=busy]"
ain_do shot "$CASE_DIR/buttons.png"
check "through the standard pause of the agent" equals "$(item 'Scheduler Agent.AGENT_PAUSE_PROCESS' PAUSE_WAIT)" ON
scripting_paused() {
	equals "$(item 'Scripting Agent.AGENT_PAUSE_PROCESS' PAUSE_WAIT)" "$1"
}
check "the running task is paused in the Scripting Agent" wait_for 10 scripting_paused ON
paused_percent=$(agent_percent)
check "the Task bar shows the progress of the paused task" wait_for 5 progress_is "$paused_percent"
sleep 4
check "which stands still during the pause, as the agent leaves the pause out" progress_is "$paused_percent"
ain_do sched_click Resume
check "Resume resumes it" wait_for 10 state_is "Running"
check "and Pause has its color back" wait_for 10 sched_has "SCHED SchedulerButtons [Start=busy]"
check "and the agent and the Scripting Agent" wait_for 10 scripting_paused OFF
check "the Task bar moves again after the resume" wait_for 10 progress_above "$paused_percent"
check "the scheduler is not paused" equals "$(item 'Scheduler Agent.AGENT_PAUSE_PROCESS' PAUSE_WAIT)" OFF
ain_do sched_click "Let the running task finish, then run the shutdown hook and stop"
check "Stop waits for the running task" wait_for 10 sched_has "SCHED SchedulerState Stopping after the running task"
check "only Stop gets the color of a busy state, not Abort" wait_for 10 sched_has "SCHED SchedulerButtons [Start=busy, Stop=busy]"
check "through GRACEFUL_STOP of AGENT_ABORT_PROCESS" equals "$(item 'Scheduler Agent.AGENT_ABORT_PROCESS' GRACEFUL_STOP)" ON
check "which is busy during the stop" equals "$(state_of 'Scheduler Agent.AGENT_ABORT_PROCESS')" BUSY
check "the task still runs" sched_has "SCHED SchedulerNow Long"
ain_do sched_click Start
check "Start during the stop keeps the scheduler running" wait_for 10 state_is "Running"
check "Stop has its color back" wait_for 10 sched_has "SCHED SchedulerButtons [Start=busy]"
check "and ends the graceful stop" equals "$(item 'Scheduler Agent.AGENT_ABORT_PROCESS' GRACEFUL_STOP)" OFF
ain_do answer Yes
ain_do sched_click "Abort the running task at once, run the shutdown hook and stop"
check "the scheduler is aborted" wait_for 30 sched_has "SCHED SchedulerState Stopped"
ain_do tab Tasks
for task in Long Standby; do
	ain_do answer Yes
	ain_do sched_select $task
	ain_do sched_click "Delete the task; a running task is aborted first"
	check "$task is deleted" wait_for 10 task_lacks "$task"
done

section "task commands"
ain_do sched_select Test
ain_do sched_click Reset
check "reset queues the task again" wait_for 10 task_row Test "PLANNED \\|"

section "an edit of the stored task"
ain_do sched_edit Test
ain_do shot "$CASE_DIR/editor.png"
ain_do tab Steps
ain_do shot "$CASE_DIR/steps.png"
check "the steps have the header of the task in a card" sched_has "SCHED StepsHeader Test | @duration 1"
ain_do sched_header_click
check "a double click on the card opens the scheduling of the task" sched_has "SCHED EditorPage Scheduling"
ain_do tab Extra
ain_do shot "$CASE_DIR/extra.png"
ain_do tab Scheduling
ain_do sched_click Target
ain_do shot "$CASE_DIR/target.png"
ain_do sched_press "Select the object from the database; a task without a name, or named 'New task', gets the object name"
ain_do popup_shot "$CASE_DIR/search.png"
ain_do popup_close
ain_do sched_click Target
check "the object search has its frame" bash -c "grep '^POPUP frame' '$CASE_DIR/ain.out' | tail -1 | grep -qv 'frame [-0]'"
ain_do sched_click Repeat
ain_do answer No
ain_do sched_click New
check "a new task asks to discard the changes of the task by its name" bash -c "grep '^QUESTION' '$CASE_DIR/ain.out' | tail -1 | grep -qF \"Task 'Test' has changes\""
check "and keeps them when not agreed" sched_has "SCHED SchedulerEditorTitle Test"
ain_do sched_click Repeat
ain_do sched_click Submit
check "the edit is accepted" wait_for 10 sched_has "SCHED SchedulerEditorStatus Accepted"
ain_do sched_open "$CASE_DIR/test.task"
ain_do sched_click Submit
check "a file with the name of a stored task updates it" wait_for 10 sched_has "SCHED SchedulerEditorStatus Accepted"
check "and adds no other task" equals "$(sched | grep -cE '^SCHED SchedulerTasks #[0-9]+ \| Test \|')" 1
ain_do tab "Night plan"
ain_do shot "$CASE_DIR/plan.png"

section "hooks and settings"
ain_do tab Hooks
ain_do sched_hook IDLE Test
check "the hook is set by the task ID, a rename keeps it" wait_for 10 hook_is IDLE '"#1"'
check "the settings keep their values" equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_SETTINGS' IDLE_CHECK_INTERVAL)" 30
check "the night limit is kept" equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_NIGHT' NAUTICAL)" ON
check "the data switches are kept" equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_DATA' OBJECT)$(item 'Scheduler Agent.AGENT_SCHEDULER_DATA' FOLDER)" ONOFF
check "the page shows the settings of the agent" sched_has_all "SCHED Setting IDLE_CHECK_INTERVAL 30 on" "SCHED Setting SETTING_WEIGHT 1.0 on" "SCHED Setting VISIBILITY_FLIP_PENALTY 10 on" "SCHED Setting NIGHT_START_OFFSET 0 on" "SCHED SchedulerStrategy COMPACT on" "SCHED SchedulerSafetyMissing SAFE on" "SCHED Setting SAFE_DELAY 10.0 on" "SCHED Setting MIN_ALTITUDE 20 on" "SCHED Setting MAX_ALTITUDE 90 on" "SCHED Setting LOOKAHEAD_WEIGHT 1.0 on" "SCHED Setting LOOKAHEAD_NIGHTS 30 on"
check "every setting has its place" equals "$(sched | grep -c '^SCHED Setting ')" 16
data_is() {	# item, ON or OFF
	equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_DATA' "$1")" "$2"
}
check "the page shows the data switches of the agent" sched_has_all "SCHED Data OBJECT on" "SCHED Data FITS on" "SCHED Data FOLDER off" "SCHED Data PROJECT off"
ain_do toggle SchedulerData_PROJECT on
check "the folder per project is sent" wait_for 10 data_is PROJECT ON
check "and the other data switches are kept" equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_DATA' OBJECT)$(item 'Scheduler Agent.AGENT_SCHEDULER_DATA' FITS)$(item 'Scheduler Agent.AGENT_SCHEDULER_DATA' FOLDER)" ONONOFF
check "the page shows it" wait_for 10 sched_has "SCHED Data PROJECT on"
ain_do toggle SchedulerData_PROJECT off
check "and it is turned off again" wait_for 10 data_is PROJECT OFF
check "the sky conditions settings are shown with the values of the agent" sched_has_all "SCHED Setting CONDITIONS_HOLD 10.0 on" "SCHED Setting CONDITIONS_STALE 10 on"
check "the estimate overheads are not settings any more" sched_lacks "SCHED Setting FRAME_OVERHEAD"
setting_is() {	# item, value
	equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_SETTINGS' "$1")" "$2"
}
ain_do sched_setting IDLE_HOOK_DELAY 45
check "a setting is sent" wait_for 10 setting_is IDLE_HOOK_DELAY 45
check "and the other settings are kept" equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_SETTINGS' IDLE_CHECK_INTERVAL)" 30
check "the page shows the new value" wait_for 10 sched_has "SCHED Setting IDLE_HOOK_DELAY 45 on"
ain_do sched_setting IDLE_HOOK_DELAY 30
check "and it is set back" wait_for 10 setting_is IDLE_HOOK_DELAY 30
ain_do sched_setting LOOKAHEAD_NIGHTS 10
check "the lookahead nights are sent" wait_for 10 setting_is LOOKAHEAD_NIGHTS 10
ain_do sched_setting LOOKAHEAD_WEIGHT 0
check "the lookahead weight is sent" wait_for 10 setting_is LOOKAHEAD_WEIGHT 0
ain_do sched_setting LOOKAHEAD_NIGHTS 30
ain_do sched_setting LOOKAHEAD_WEIGHT 1
check "and they are set back" wait_for 10 sched_has_all "SCHED Setting LOOKAHEAD_WEIGHT 1.0 on" "SCHED Setting LOOKAHEAD_NIGHTS 30 on"
ain_do sched_setting CONDITIONS_HOLD 2.5
check "the sky conditions hold is sent" wait_for 10 setting_is CONDITIONS_HOLD 2.5
ain_do sched_setting CONDITIONS_STALE 30
check "the stale age is sent" wait_for 10 setting_is CONDITIONS_STALE 30
ain_do sched_setting CONDITIONS_HOLD 10
ain_do sched_setting CONDITIONS_STALE 10
check "and they are set back" wait_for 10 sched_has_all "SCHED Setting CONDITIONS_HOLD 10.0 on" "SCHED Setting CONDITIONS_STALE 10 on"
ain_do sched_setting MIN_ALTITUDE 35
check "the minimum altitude is sent" wait_for 10 setting_is MIN_ALTITUDE 35
check "the chart shows the new limit" wait_for 10 sched_has "| limits 35-90"
ain_do sched_setting MAX_ALTITUDE 80
check "the maximum altitude is sent" wait_for 10 setting_is MAX_ALTITUDE 80
check "the chart shows both limits" wait_for 10 sched_has "| limits 35-80"
ain_do sched_setting MIN_ALTITUDE 85
check "a minimum above the maximum is refused, the agent keeps its value" wait_for 10 sched_has "SCHED Setting MIN_ALTITUDE 35 on"
ain_do sched_setting MIN_ALTITUDE 20
ain_do sched_setting MAX_ALTITUDE 90
check "and they are set back" wait_for 10 sched_has "| limits 20-90"
duration_is() {	# item, value of AGENT_SCHEDULER_OPERATION_DURATIONS
	equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_OPERATION_DURATIONS' "$1")" "$2"
}
durations_are() {	# ITEM=value..., all of them in one read of AGENT_SCHEDULER_OPERATION_DURATIONS
	local values pair
	values=$(prop list 'Scheduler Agent.AGENT_SCHEDULER_OPERATION_DURATIONS' -t 1)
	for pair in "$@"; do
		grep -qE "\\.${pair%%=*} = ${pair#*=}\$" <<< "$values" || return 1
	done
}
check "the page has the estimate durations under their title" sched_has "SCHED DurationsTitle shown"
check "every operation duration and overhead of the agent is shown" equals "$(sched | grep -c '^SCHED Duration [A-Z_]* ')" 16
check "the overheads have their values and the labels of the agent" sched_has_all "SCHED Duration FRAME_OVERHEAD 1 on | Estimate overhead per frame (s):" "SCHED Duration OPERATION_OVERHEAD 1 on | Estimate overhead per operation (s):"
check "and so have the operations" sched_has_all "SCHED Duration FOCUS 180 on | Focus (s):" "SCHED Duration SLEW 60 on | Slew (s):" "SCHED Duration ROTATOR_GOTO 60 on | Rotator goto (s):"
ain_do sched_duration FRAME_OVERHEAD 5
check "an overhead is sent to the operation durations" wait_for 10 duration_is FRAME_OVERHEAD 5
check "and the other durations are kept" durations_are OPERATION_OVERHEAD=1 SLEW=60 FOCUS=180
check "the page shows the new value" wait_for 10 sched_has "SCHED Duration FRAME_OVERHEAD 5 on"
ain_do sched_duration OPERATION_OVERHEAD 7
check "the overhead per operation is sent" wait_for 10 duration_is OPERATION_OVERHEAD 7
ain_do sched_duration FOCUS 240
check "an operation duration is sent" wait_for 10 duration_is FOCUS 240
check "and the overheads are kept" durations_are FRAME_OVERHEAD=5 OPERATION_OVERHEAD=7
check "the settings are left alone" equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_SETTINGS' IDLE_CHECK_INTERVAL)" 30
ain_do sched_duration FRAME_OVERHEAD 1
ain_do sched_duration OPERATION_OVERHEAD 1
ain_do sched_duration FOCUS 180
check "and they are set back" wait_for 10 sched_has_all "SCHED Duration FRAME_OVERHEAD 1 on" "SCHED Duration OPERATION_OVERHEAD 1 on" "SCHED Duration FOCUS 180 on"
check "in the agent too" wait_for 10 duration_is FOCUS 180
ain_do sched_hook UNSAFE Test
check "a safety hook is set" wait_for 10 hook_is UNSAFE '"#1"'
check "and the other hooks are kept" wait_for 10 hook_is IDLE '"#1"'
rename_test() {	# from to: the task renamed in the editor, it keeps its ID
	ain_do sched_edit "$1"
	ain_do sched_page Scheduling
	ain_do sched_form_set task 0 "$2"
	ain_do sched_page Steps
	ain_do sched_click Submit
	wait_for 10 task_row "$2" ""
}
check "the task of the hooks is renamed" rename_test Test Renamed
ain_do tab Hooks
check "the Hooks page shows the new name" wait_for 10 sched_has_all "SCHED Hook IDLE Renamed" "SCHED Hook UNSAFE Renamed"
ain_do sched_hook UNSAFE ""
check "another hook is changed" wait_for 10 hook_is UNSAFE '""'
check "the hook of the renamed task keeps the task ID, a stale name is not sent" hook_is IDLE '"#1"'
check "the task is renamed back" rename_test Renamed Test
ain_do tab Hooks
ain_do sched_hook UNSAFE Test
check "the safety hook is set again" wait_for 10 hook_is UNSAFE '"#1"'
ain_do sched_hook UNSAFE ""
check "and it is cleared" wait_for 10 hook_is UNSAFE '""'
ain_do shot "$CASE_DIR/hooks.png"
ain_do tab Settings
strategy_is() {	# item that is on
	equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_STRATEGY' "$1")" ON
}
ain_do sched_choose SchedulerStrategy VISIBILITY
check "the best visibility strategy is sent" wait_for 10 strategy_is VISIBILITY
check "the page shows it" wait_for 10 sched_has "SCHED SchedulerStrategy VISIBILITY on"
ain_do sched_choose SchedulerStrategy COMPACT
check "and compact is set back" wait_for 10 strategy_is COMPACT
safety_missing_is() {	# item that is on
	equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_SAFETY_MISSING' "$1")" ON
}
ain_do sched_choose SchedulerSafetyMissing UNSAFE
check "missing safety information treated as unsafe is sent" wait_for 10 safety_missing_is UNSAFE
check "the page shows it" wait_for 10 sched_has "SCHED SchedulerSafetyMissing UNSAFE on"
ain_do sched_choose SchedulerSafetyMissing SAFE
check "and safe is set back" wait_for 10 safety_missing_is SAFE
ain_do shot "$CASE_DIR/settings.png"
check "the task list shows the hook" wait_for 10 task_row Test "HOOK \\| hook \\| hook idle \\|"
check "the Hooks page shows the task by its name" sched_has "SCHED Hook IDLE Test"
ain_do sched_hook IDLE ""
check "the hook is cleared" wait_for 10 task_row Test "PLANNED \\|  \\| normal 50 \\|"

section "the restore defaults task"
defaults_named() {	# the DEFAULTS item names a task by its ID
	[[ "$(item 'Scheduler Agent.AGENT_SCHEDULER_HOOKS' DEFAULTS)" =~ ^\"#[0-9]+\"$ ]]
}
ain_do tab Tasks
ain_do sched_click New
ain_do sched_open "$CASE_DIR/defaults.task"
check "the editor shows the setters as steps, not as text" wait_for 10 sched_has "SCHED EditorMode visual"
ain_do sched_click Submit
check "the task of the defaults is stored" wait_for 10 task_row Defaults "HOOK \\| hook \\| hook \\|"
ain_do tab Hooks
check "the Hooks page has the restore defaults task" sched_has "SCHED Hook DEFAULTS "
ain_do sched_hook DEFAULTS Defaults
check "it is set by the task ID" wait_for 10 defaults_named
check "the task list shows it" wait_for 10 task_row Defaults "HOOK \\| hook \\| hook defaults \\|"
check "the Hooks page shows it by its name" wait_for 10 sched_has "SCHED Hook DEFAULTS Defaults"
hooks_ok() {	# the defaults are valid and every hook names a task
	equals "$(state_of 'Scheduler Agent.AGENT_SCHEDULER_HOOKS')" OK
}
check "the agent accepts the setters" wait_for 15 hooks_ok
ain_do tab Tasks
ain_do sched_menu Defaults
ain_do popup_pick "Use as hook > Restore defaults"
check "the context menu clears it" wait_for 10 hook_is DEFAULTS '""'
ain_do sched_menu Defaults
ain_do popup_pick "Use as hook > Restore defaults"
check "and sets it again, a hook task needs no question" wait_for 10 defaults_named
ain_do tab Hooks
ain_do sched_hook DEFAULTS ""
check "the Hooks page clears it" wait_for 10 hook_is DEFAULTS '""'
ain_do tab Tasks
ain_do sched_click New
ain_do sched_open "$CASE_DIR/baddefaults.task"
ain_do sched_click Submit
check "a task that captures is stored" wait_for 10 task_row "Bad defaults" "HOOK \\|"
ain_do tab Hooks
ain_do sched_hook DEFAULTS "Bad defaults"
hooks_alert() {
	equals "$(state_of 'Scheduler Agent.AGENT_SCHEDULER_HOOKS')" ALERT
}
check "as the restore defaults task the agent refuses it" wait_for 15 hooks_alert
ain_do sched_hook DEFAULTS ""
check "cleared, the hooks are fine again" wait_for 10 hooks_ok
ain_do tab Tasks
ain_do sched_click New
ain_do sched_open "$CASE_DIR/nodefaults.task"
ain_do sched_click Submit
check "a task with @defaults no has the flag" wait_for 10 task_row Raw "[A-Z]+ \\| [a-z, ]*no defaults"
for name in Raw Defaults "Bad defaults"; do
	ain_do answer Yes
	ain_do sched_select "$name"
	ain_do sched_click "Delete the task; a running task is aborted first"
	check "$name is deleted" wait_for 10 task_lacks "$name"
done
ain_do tab History
ain_do shot "$CASE_DIR/history.png"
history_shown() {	# the IDs of the rows of the history the filter shows, separated by spaces
	local out
	out=$(sched)
	comm -23 <(echo "$out" | grep '^SCHED SchedulerHistory ' | awk -F ' \\| ' '{ print $4 }' | sort) <(echo "$out" | sed -n 's/^SCHED SchedulerHistoryHidden //p' | sort) | paste -sd ' '
}
history_names() {	# the names of the rows of the history the filter shows, each once, separated by spaces
	local out
	out=$(sched)
	echo "$out" | grep '^SCHED SchedulerHistory ' | awk -F ' \\| ' '{ print $4 "|" $5 }' | sort > "$CASE_DIR/history_rows"
	echo "$out" | sed -n 's/^SCHED SchedulerHistoryHidden //p' | sort > "$CASE_DIR/history_hidden"
	awk -F '|' 'NR == FNR { hidden[$0] = 1; next } !($1 in hidden) { print $2 }' "$CASE_DIR/history_hidden" "$CASE_DIR/history_rows" | sort -u | paste -sd ' '
}
TEST_ID=$(sched | grep '^SCHED SchedulerHistory ' | awk -F ' \\| ' '$5 == "Test" { print $4; exit }' | cut -d. -f1)
check "the history has a run of Test to filter" test -n "$TEST_ID"
ain_do sched_history_filter tes
check "a part of a name, ignoring case, shows only the runs of that task" equals "$(history_names)" Test
history_starts() {	# the IDs of all rows of the history that start with the text, separated by spaces
	sched | grep '^SCHED SchedulerHistory ' | awk -F ' \\| ' -v start="$1" 'index($4, start) == 1 { print $4 }' | sort | paste -sd ' '
}
ain_do sched_history_filter "#1"
check "a number shows the runs of every task whose ID starts with it" equals "$(history_shown)" "$(history_starts "#1")"
ain_do sched_history_filter "$TEST_ID."
check "with a dot only the runs of that task" equals "$(history_shown)" "$(history_starts "$TEST_ID.")"
ain_do sched_history_filter "$TEST_ID.1"
check "a run ID shows the runs that start with it" equals "$(history_shown)" "$(history_starts "$TEST_ID.1")"
ain_do shot "$CASE_DIR/history_filter.png"
ain_do sched_history_filter "no such task"
check "a filter nothing matches shows no row" equals "$(history_shown)" ""
ain_do sched_click "Clear the filter"
check "the clear button empties the filter and every row is shown" equals "$(sched | grep -c '^SCHED SchedulerHistoryHidden ')" 0
ain_do sched_history_click Test
check "a click on a run of the history does not select it" sched_has "SCHED SchedulerHistorySelected none"
ain_do sched_history_double_click Test
check "a double click opens its task in the editor" wait_for 5 sched_has "SCHED SchedulerEditorTitle Test"
check "in the Tasks tab" sched_has "SCHED CurrentTab Tasks"
ain_do tab Tasks
ain_do shot "$CASE_DIR/tasks.png"

section "delete"
ain_do answer Yes
ain_do sched_select Test
ain_do sched_click "Delete the task; a running task is aborted first"
check "the task is deleted" wait_for 10 task_lacks Test
ain_do sched_history_edit Test
check "its run in the history is not taken for an urgent task" bash -c "grep '^INFORMATION' '$CASE_DIR/ain.out' | tail -1 | grep -qF \"There is no task #1 'Test' any more, it was deleted after this run.\""

section "a hook task"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/hook.task"
ain_do sched_page Scheduling
ain_do shot "$CASE_DIR/hook.png"
check "it is shown in the visual editor" sched_has "SCHED EditorMode visual"
ain_do sched_click Submit
check "the scheduler accepts it" wait_for 10 added Park
check "the task list shows it as a hook" wait_for 10 task_row Park "HOOK \\| hook \\| hook"
check "its empty columns are empty, not '-'" sched_match '^SCHED SchedulerTasks #[0-9]+ \| Park \| HOOK \| hook \| hook[a-z ]* \|  \|  \| [^|]+ \|  \|  \|  \|  \| $'
ain_do tab Tasks
ain_do answer Yes
ain_do sched_select Park
ain_do sched_click "Delete the task; a running task is aborted first"
check "it is deleted" wait_for 10 task_lacks Park

row_tip() {	# list, task: the tooltip of its row
	ain_do sched_tip "$1 $2"
	tac "$CASE_DIR/ain.out" | sed -n 's/^SCHED_TIP //p;t;/^ERROR no scheduler row/q' | head -1
}
tip_has() {	# list, task, text
	row_tip "$1" "$2" | grep -qF "$3"
}
tip_lacks() {	# list, task, text: there is a tooltip, without the text
	local tip
	tip=$(row_tip "$1" "$2")
	[ -n "$tip" ] && ! echo "$tip" | grep -qF "$3"
}

section "the chart of the night"
prop_set "Mount Agent.GEOGRAPHIC_COORDINATES.LATITUDE=42.7;LONGITUDE=23.3"
check "it has the site of the Mount Agent" wait_for 10 sched_has "SCHED SchedulerChart site 42.7 23.3"
check "and the altitude limits of the agent" sched_has "| limits 20-90"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/m31.task"
ain_do sched_click Submit
check "the task is stored" wait_for 10 task_row M31 "PLANNED \\|"
ain_do tab Tasks
ain_do sched_select M31
rows_by_type() {	# "GROUP|NAME|TYPE" of every task of the list, in its order
	sched | awk -F ' \\| ' '
		/^SCHED SchedulerTasksGroup / { group = $0; sub(/^SCHED SchedulerTasksGroup /, "", group); sub(/ \([^)]*\)$/, "", group) }
		/^SCHED SchedulerTasks #/ { print group "|" $2 "|" $11 }'
}
type_group_has() {	# group, task name
	rows_by_type | grep -q "^$1|$2|"
}
grouped_by_type() {	# every task is in the group of its type and the groups are in order
	local rows
	rows=$(rows_by_type)
	[ -n "$rows" ] || return 1
	awk -F '|' '{ n = $3 == "radec" ? 1 : $3 == "orbit" ? 2 : 3; split("Coordinates,Orbital elements,No coordinates", g, ","); if ($1 != g[n] || n < last) exit 1; last = n }' <<< "$rows"
}
check "it shows the target of the task, the selected task over the others" wait_for 10 sched_has_all "| targets M31 |" "| highlighted M31"
check "and its run in the night plan" wait_for 10 sched_has "| runs M31 |"
check "the task list has its target type" sched_match '^SCHED SchedulerTasks #[0-9]+ \| M31 \| .* \| radec \|  \| [^|]*$'
check "so does its run, before its coordinates" sched_match '^SCHED SchedulerPlan .* \| M31 \| .* \| radec \| 00:42:44 \+85:00:00 \|'
check "the tooltip of the task says it as the task editor" tip_has SchedulerTasks M31 "<b>Target type:</b> coordinates"
check "and that of its run" tip_has SchedulerPlan M31 "<b>Target type:</b> coordinates"
check "the run is drawn at the target the agent gives for it" sched_match '\| positions M31:run(,|$)'
ain_do sched_click New
ain_do sched_open "$CASE_DIR/hook.task"
ain_do sched_click Submit
check "a hook task is stored" wait_for 10 task_row Park "HOOK \\| hook \\|"
check "it has no target type" tip_lacks SchedulerTasks Park "Target type"
ain_do tab Tasks
ain_do sched_combo State "Target type"
check "by target type the tasks are in the group of their type" grouped_by_type
check "M31 is with the coordinates" type_group_has "Coordinates" M31
check "a hook is without coordinates" type_group_has "No coordinates" Park
ain_do shot "$CASE_DIR/tasks_by_target.png"
ain_do sched_combo "Target type" State
check "the tile of the tasks leaves the hook task out" wait_for 10 tasks_tile_is
ain_do tab Hooks
ain_do sched_hook NIGHT_START Park
ain_do sched_hook NIGHT_END Park
check "the night hooks are set" wait_for 10 hook_by_id NIGHT_END
check "the night hooks are planned around the run" wait_for 10 has_plan_hooks
check "tonight counts the run of the task and the hook runs apart" sched_match "^SCHED SchedulerTonight 1 run, $(plan_hooks) hooks? planned, "
ain_do sched_hook NIGHT_START ""
ain_do sched_hook NIGHT_END ""
check "the night hooks are cleared" wait_for 10 hook_is NIGHT_END '""'
check "without the night hooks tonight counts the run alone" wait_for 10 sched_match "^SCHED SchedulerTonight 1 run planned, "
ain_do tab Tasks
ain_do answer Yes
ain_do sched_select Park
ain_do sched_click "Delete the task; a running task is aborted first"
check "the hook task is deleted" wait_for 10 task_lacks Park
ain_do sched_click New
ain_do sched_open "$CASE_DIR/south.task"
ain_do sched_click Submit
check "a task whose target never rises is stored as unreachable, its card has the reason" wait_for 10 task_row South "UNREACHABLE \\| unreachable \\| normal 50 \\| 0/1 \\| 0 \\| 0h01 estimated \\|  \\|  \\| radec \\|  \\| never rises above the horizon$"
check "the chart does not show it" sched_has "| targets M31 |"
ain_do tab Tasks
ain_do sched_select M31
check "a queued task keeps the colors of the chart" sched_has "| colors M31:idle"
check "the night plan selects its run" sched_has "SCHED SchedulerPlanSelected M31"
ain_do tab "Night plan"
ain_do sched_plan_select M31
check "a run selected in the night plan selects its task, the chart shows it" sched_has_all "SCHED SchedulerTasksSelected M31" "| highlighted M31"
ain_do sched_deselect plan
check "Escape in the night plan clears the selection of both lists and the chart" sched_has_all "SCHED SchedulerPlanSelected none" "SCHED SchedulerTasksSelected none" "| highlighted  |"
ain_do sched_select M31
ain_do tab Tasks
ain_do shot "$CASE_DIR/chart.png"
ain_do answer Yes
ain_do sched_click "Delete the task; a running task is aborted first"
check "a deleted task is not shown" wait_for 10 sched_has "| targets  |"
ain_do sched_click New
editor_text() {	# the text of the task in the editor, its lines joined by \n
	ain_do sched_page Text
	ain_do sched_text
	ain_do sched_page Scheduling
	grep '^SCHED_TEXT' "$CASE_DIR/ain.out" | tail -1
}
text_has() {	# regex, the text of the task in the editor matches it
	editor_text | grep -qE "$1"
}
text_lacks() {
	! editor_text | grep -qE "$1"
}
gone() {	# name: the widget is not there or not shown, a closed dialog
	ain_do widget "$1"
	grep -E "^(WIDGET $1 |ERROR no widget $1\$)" "$CASE_DIR/ain.out" | tail -1 | grep -qE "^ERROR|visible=0"
}
# the target by its coordinates or by its orbital elements, the orbit edited in the editor of the elements
ain_do sched_page Scheduling
check "the chooser is next to the task name" shows TaskField_position_kind "enabled=1 visible=1"
check "a new task is by its coordinates" shows TaskField_position_kind "current='coordinates' items=[coordinates | orbital elements]"
check "with the target and the motion" shows TaskField_target "visible=1"
check "and the motion" shows TaskField_motion "visible=1"
check "without the orbit" hidden TaskField_orbit
ain_do sched_form_set task 0 Elements
ain_do pick TaskField_position_kind "orbital elements"
check "the orbital elements show the orbit" shows TaskField_orbit "visible=1"
check "and hide the target" hidden TaskField_target
check "and the motion" hidden TaskField_motion
check "nothing is checked by the choice alone" form_has orbit "FORM orbit Orbit off"
ain_do toggle TaskField_orbit on
ain_do press_later TaskField_orbit_edit
check "the edit button opens the editor of the orbital elements" wait_for 5 shows SchedulerOrbitEditor "visible=1"
check "a new orbit says what to do" shows SchedulerOrbitEditor_status "text=Type the elements or find them by name."
check "OK waits for elements" shows SchedulerOrbitEditor_ok "enabled=0"
ain_do set SchedulerOrbitEditor_q 0.5
ain_do set SchedulerOrbitEditor_e 0.6
ain_do set SchedulerOrbitEditor_i 10
ain_do set SchedulerOrbitEditor_node 20
ain_do set SchedulerOrbitEditor_peri 30
check "the elements typed in the fields are the value of @orbit" shows SchedulerOrbitEditor_value "text=q 0.5 e 0.6 i 10 node 20 peri 30 T "
check "with the units in the fields" shows SchedulerOrbitEditor_q "value=0.5 AU"
check "a whole number has no decimal point" shows SchedulerOrbitEditor_i "value=10°"
ain_do set_locale SchedulerOrbitEditor_q bg_BG
check "with a decimal comma the trailing zeros go the same way" shows SchedulerOrbitEditor_q "value=0,5 AU"
ain_do set SchedulerOrbitEditor_q 2
check "and so does the comma of a whole number" shows SchedulerOrbitEditor_q "value=2 AU"
ain_do set SchedulerOrbitEditor_q 0.5
ain_do set_locale SchedulerOrbitEditor_q -
check "the locale of Ain has the point again" shows SchedulerOrbitEditor_q "value=0.5 AU"
check "the editor says what they are" shows SchedulerOrbitEditor_status "text=perihelion form: q 0.5 AU, e 0.6, i 10.0°"
check "OK takes them" shows SchedulerOrbitEditor_ok "enabled=1"
ain_do set SchedulerOrbitEditor_q 0
check "what the scheduler refuses is said" shows SchedulerOrbitEditor_status "text=Invalid orbital elements: the perihelion distance must be above 0 AU"
check "and OK waits" shows SchedulerOrbitEditor_ok "enabled=0"
ain_do set SchedulerOrbitEditor_q 0.5
ain_do pick SchedulerOrbitEditor_form "a and M, mean anomaly (asteroids)"
check "the mean anomaly form converts the elements" shows SchedulerOrbitEditor_value "text=a 1.25 e 0.6 i 10 node 20 peri 30 M 0 epoch "
check "it needs the epoch" shows SchedulerOrbitEditor_has_epoch "enabled=0 visible=1 text=Epoch of the elements checked=1"
ain_do pick SchedulerOrbitEditor_form "q and T, perihelion (comets)"
check "and back the perihelion form" shows SchedulerOrbitEditor_value "text=q 0.5 e 0.6 i 10 node 20 peri 30 T "
ain_do press_later SchedulerOrbitEditor_lookup
check "Find... opens the search of the elements by name" wait_for 5 shows SchedulerOrbitSearch "visible=1"
ain_do toggle SchedulerOrbitSearch_online off
ain_do type SchedulerOrbitSearch_name Eros
ain_do press SchedulerOrbitSearch_search
check "without JPL and element files it says what to do" shows SchedulerOrbitSearch_status "text=Nowhere to search: enable \"Online at JPL\" or choose files with \"Element files\"."
ain_do press SchedulerOrbitSearch_close
check "it closes" wait_for 5 gone SchedulerOrbitSearch
check "and the elements stay" shows SchedulerOrbitEditor_value "text=q 0.5 e 0.6 i 10 node 20 peri 30 T "
ain_do press SchedulerOrbitEditor_ok
check "OK closes the editor" wait_for 5 gone SchedulerOrbitEditor
check "the task gets the elements" form_has orbit "FORM orbit Orbit on enabled | q 0.5 e 0.6 i 10 node 20 peri 30 T "
check "they are written as @orbit" text_has "@orbit +q 0.5 e 0.6 i 10 node 20 peri 30 T 20[0-9][0-9]-"
check "the note under it says what they are" shows TaskField_orbit_info "text=perihelion form: q 0.5 AU"
ain_do pick TaskField_position_kind coordinates
check "the coordinates check the target instead of the orbit" form_has target "FORM target Target on"
check "the orbit is not written" text_lacks "@orbit"
check "the orbit is hidden" hidden TaskField_orbit
ain_do pick TaskField_position_kind "orbital elements"
check "back to the orbital elements the orbit keeps them" form_has orbit "FORM orbit Orbit on enabled | q 0.5 e 0.6 i 10 node 20 peri 30 T "
check "and the target is not written" text_lacks "@target"
ain_do sched_click Submit
check "the agent takes the elements of the editor" wait_for 10 added Elements
ain_do answer Yes
ain_do sched_select Elements
ain_do sched_click "Delete the task; a running task is aborted first"
check "it is deleted" wait_for 10 task_lacks Elements
ain_do sched_click New
check "the choice is not kept, the next new task is by its coordinates" shows TaskField_position_kind "current='coordinates'"
ain_do sched_open "$CASE_DIR/orbit.task"
check "a task with @orbit is shown by its orbital elements" shows TaskField_position_kind "current='orbital elements'"
check "the editor shows an @orbit task in the forms" sched_has "SCHED EditorMode visual"
check "with its elements" form_has orbit "FORM orbit Orbit on enabled | a 1000 e 0 i 90 node 0 peri 90 M 0 epoch 2026-12-01.0"
ain_do sched_click Submit
check "an @orbit task is stored" wait_for 10 task_row Orbit "PLANNED \\|"
check "it has no curve of the task, its run is drawn at the position of the orbit the agent gives for the run" wait_for 10 sched_has_all "| targets  |" "| runs Orbit |" "| positions Orbit:run"
check "its target type is the orbit" sched_match '^SCHED SchedulerTasks #[0-9]+ \| Orbit \| .* \| orbit \|  \| [^|]*$'
check "also of its run" sched_match '^SCHED SchedulerPlan .* \| Orbit \| .* \| orbit \| [0-9:]+ [+][0-9:]+ \|'
check "the tooltips say it as the task editor" tip_has SchedulerTasks Orbit "<b>Target type:</b> orbital elements"
check "of the run too" tip_has SchedulerPlan Orbit "<b>Target type:</b> orbital elements"
ain_do tab Tasks
ain_do sched_combo State "Target type"
check "by target type Orbit is with the orbital elements" type_group_has "Orbital elements" Orbit
check "and every task in the group of its type" grouped_by_type
ain_do sched_combo "Target type" State
ain_do answer Yes
ain_do sched_select Orbit
ain_do sched_click "Delete the task; a running task is aborted first"
check "it is deleted" wait_for 10 task_lacks Orbit
ain_do sched_click New
ain_do sched_open "$CASE_DIR/comet.task"
check "the elements the orbit search writes are shown" form_has orbit "FORM orbit Orbit on enabled | q 0.391174618 e 1.00019147"
ain_do sched_click Submit
check "and the agent takes them" wait_for 10 added Comet
ain_do answer Yes
ain_do sched_select Comet
ain_do sched_click "Delete the task; a running task is aborted first"
check "it is deleted" wait_for 10 task_lacks Comet
# the elements found by name in an element file of the Minor Planet Center: a new task gets the name of the object
echo "0012P         2024 04 21.2225  0.782051  0.954755  199.0392  255.8698   74.1364  20261221   5.0  6.0  12P/Pons-Brooks                                          MPEC 2026-TI5" > "$CASE_DIR/CometEls.txt"
find_pons() {	# the editor of the elements of the task is open: Pons is found in the file and used, OK
	ain_do press_later SchedulerOrbitEditor_lookup
	wait_for 5 shows SchedulerOrbitSearch "visible=1"
	ain_do toggle SchedulerOrbitSearch_online off
	ain_do next_file "$CASE_DIR/CometEls.txt"
	ain_do click "Choose files..."
	ain_do type SchedulerOrbitSearch_name pons
	ain_do press SchedulerOrbitSearch_search
	wait_for 10 shows SchedulerOrbitSearch_list "count=1"
	ain_do select SchedulerOrbitSearch_list Pons
	ain_do press SchedulerOrbitSearch_use
	wait_for 5 gone SchedulerOrbitSearch
	ain_do press SchedulerOrbitEditor_ok
	wait_for 5 gone SchedulerOrbitEditor
}
ain_do sched_click New
ain_do sched_page Scheduling
check "a new task is named as a new task" shows TaskField_task_0 "text=New task"
ain_do pick TaskField_position_kind "orbital elements"
ain_do toggle TaskField_orbit on
ain_do press_later TaskField_orbit_edit
wait_for 5 shows SchedulerOrbitEditor "visible=1"
find_pons
check "the elements found in the file are the orbit of the task" form_has orbit "FORM orbit Orbit on enabled | 0012P"
check "a new task gets the name of the object found" shows TaskField_task_0 "text=12P/Pons-Brooks"
ain_do sched_form_set task 0 My comet
ain_do press_later TaskField_orbit_edit
wait_for 5 shows SchedulerOrbitEditor "visible=1"
find_pons
check "a task with a name of its own keeps it" shows TaskField_task_0 "text=My comet"

section "sky condition constraints"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/sky.task"
ain_do sched_page Scheduling
check "the form shows the transparency" form_has transparency "FORM transparency Transparency on enabled | cirrus |"
check "the sky brightness" form_has sky "FORM sky Sky brightness on enabled | > 19.50 mag/arcsec² |"
check "the seeing" form_has seeing 'FORM seeing Seeing on enabled | < 1.80" |'
check "and what happens when the sky gets worse" form_has conditions "FORM conditions When the sky gets worse on enabled | abort |"
check "a field names its key" form_has seeing "| @seeing: Maximum seeing FWHM in arcseconds reported by the Auxiliary Agent,"
ain_do sched_click Submit
check "the agent accepts the task" wait_for 10 added Sky
check "it is stored" wait_for 10 task_row Sky "PLANNED \\|"
check "with its keys" text_has '@transparency cirrus\\n// @sky +> 19\.5\\n// @seeing +< 1\.8\\n// @conditions +abort\\n'
ain_do sched_form_set transparency 0 photometric
ain_do sched_form_set sky 0 21.25
ain_do sched_form_set seeing 0 1.2
ain_do sched_form_set conditions 0 continue
check "the form has the edits" form_has sky "| > 21.25 mag/arcsec² |"
check "the text has them" text_has '@transparency photometric\\n// @sky +> 21\.25\\n// @seeing +< 1\.2\\n// @conditions +continue\\n'
ain_do sched_click Submit
check "the edit is accepted" wait_for 10 sched_has "SCHED SchedulerEditorStatus Accepted"
ain_do sched_edit Sky
ain_do sched_page Scheduling
check "the stored task has the new transparency" wait_for 10 form_has transparency "on enabled | photometric |"
check "and the new sky brightness" form_has sky "on enabled | > 21.25 mag/arcsec² |"
check "and seeing" form_has seeing 'on enabled | < 1.20" |'
check "and goes on when the sky gets worse" form_has conditions "on enabled | continue |"
ain_do sched_click "Sky brightness"
ain_do sched_click Seeing
check "unchecked fields are off, their values disabled" form_has sky "FORM sky Sky brightness off enabled | > 21.25 mag/arcsec²(disabled) |"
check "and leave the text" text_lacks '@sky|@seeing'
check "the other keys stay" text_has '@transparency photometric\\n// @conditions +continue\\n'
ain_do sched_click Submit
check "the edit without them is accepted" wait_for 10 sched_has "SCHED SchedulerEditorStatus Accepted"
ain_do sched_edit Sky
ain_do sched_page Scheduling
check "the stored task has no sky brightness" wait_for 10 form_has sky "FORM sky Sky brightness off"
check "and no seeing" form_has seeing "FORM seeing Seeing off"
ain_do sched_click Transparency
ain_do sched_click "When the sky gets worse"
check "without the keys the task has the defaults of the agent" text_lacks '@transparency|@conditions|@sky|@seeing'
ain_do sched_click Seeing
check "a seeing checked again has the value it had, also after the text" form_has seeing 'FORM seeing Seeing on enabled | < 1.20" |'
ain_do sched_click Transparency
check "so does the transparency" form_has transparency "on enabled | photometric |"
ain_do sched_click "Sky brightness"
ain_do sched_click "When the sky gets worse"
check "and the reaction" form_has conditions "on enabled | continue |"
ain_do sched_click Priority
ain_do sched_combo normal hook
check "the task is made a hook" text_has '@priority +hook\\n'
for key in transparency sky seeing conditions; do
	check "a hook can not have @$key" form_has $key "on disabled |"
done
check "the text of the hook has none of them" text_lacks '@transparency|@sky|@seeing|@conditions'
ain_do sched_combo hook normal
check "another class gets them back" text_has '@transparency photometric\\n// @sky +> 21\.25\\n// @seeing +< 1\.2\\n// @conditions +continue\\n'
ain_do tab Tasks
ain_do sched_select Sky
ain_do answer Yes
ain_do sched_click "Delete the task; a running task is aborted first"
check "the task is deleted" wait_for 10 task_lacks Sky
check "the editor does not take it for stored any more, its title has the name in the task" wait_for 5 sched_has_all "SCHED EditorState Not in the scheduler" "SCHED SchedulerEditorTitle Sky"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/bad_seeing.task"
check "a limit the form can not show is edited as text" sched_has "SCHED EditorMode text"
ain_do sched_click Submit
check "the agent refuses a seeing out of its range" wait_for 10 sched_has "SCHED SchedulerEditorStatus Rejected"
check "the log says why" wait_for 10 log_has "'< arcsec' with arcsec 0-5"
check "it is not stored" task_lacks BadSeeing

section "the target goes to the steps"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/sky.task"
ain_do sched_page Scheduling
ain_do sched_click precise
check "a precise goto is added, the status says it in two words" sched_has "SCHED SchedulerEditorStatus Goto added"
check "the log has the whole note" wait_for 10 log_has "Task editor: Precise goto to the target added as the first step"
ain_do sched_click precise
check "the goto that is there is changed" sched_has "SCHED SchedulerEditorStatus Goto updated"
check "the log says it" wait_for 10 log_has "Task editor: The first goto now goes to the target"

section "the steps keep the name of the sequence variable"
cat > "$CASE_DIR/named.task" <<'EOF'
// @task   Named
// @target 00:42:44 +85:00:00
var task = new Sequence(scheduler_task.name);
task.wait(1);
task.start();
EOF
named_text() {	# the text of the task in the editor, from the Text page
	ain_do sched_page Text
	ain_do sched_text
	grep '^SCHED_TEXT' "$CASE_DIR/ain.out" | tail -1
}
ain_do sched_click New
ain_do sched_open "$CASE_DIR/named.task"
check "a task with another variable is shown as steps" sched_has "SCHED EditorMode visual"
ain_do sched_page Scheduling
ain_do sched_click precise
text=$(named_text)
check "the text made from the steps keeps the variable" grep -qF 'var task = new Sequence(scheduler_task.name);' <<< "$text"
check "the steps and the goto added for the target use it" grep -qE 'task\.precise_goto\(.*\\ntask\.wait\(1\);\\ntask\.start\(\);' <<< "$text"
check "nothing uses a sequence variable" bash -c '! grep -qF "sequence." <<< "$1"' _ "$text"
ain_do sched_page Steps
ain_do sched_click New
check "a new task names it sequence" grep -qF 'var sequence = new Sequence(' <<< "$(named_text)"
ain_do sched_page Steps

section "the steps keep the comments of the task"
cat > "$CASE_DIR/commented.task" <<'EOF'
// @task   Commented
//
// notes of the task
var sequence = new Sequence(scheduler_task.name);
// wait a bit
sequence.wait(1);
sequence.repeat(2, function() {
	// in the loop
	sequence.wait(1);
});
sequence.start();
// the end
EOF
commented_has() {	# the text of the editor, made from the steps, has the comments in their places
	# the dump has \n for the line ends, the tabs are kept
	named_text | grep -qF '//\n// notes of the task\nvar sequence = new Sequence(scheduler_task.name);\n// wait a bit\nsequence.wait(1);\nsequence.repeat(2, function() {\n'$'\t''// in the loop\n'$'\t''sequence.wait(1);\n});\nsequence.start();\n// the end'
}
ain_do sched_click New
ain_do sched_open "$CASE_DIR/commented.task"
check "a task with comments alone on their lines is shown as steps" sched_has "SCHED EditorMode visual"
ain_do sched_page Scheduling
check "the text made from the steps has the comments in their places" commented_has
ain_do sched_page Steps
ain_do sched_click Submit
check "the scheduler accepts it" wait_for 10 sched_has "SCHED SchedulerEditorStatus Accepted"
check "the stored task is the one in the editor, with the comments" wait_for 5 sched_has "SCHED EditorState Same as in the scheduler"
ain_do tab Tasks
ain_do sched_edit Commented
check "opened again from the scheduler it is shown as steps" wait_for 5 sched_has "SCHED EditorMode visual"
check "with the comments" commented_has
ain_do sched_page Steps
ain_do tab Tasks
ain_do sched_select Commented
ain_do sched_click "Delete the task; a running task is aborted first"
check "the task is deleted" wait_for 10 task_lacks Commented

section "a task made a hook by mistake"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/flats.task"
ain_do sched_page Scheduling
ain_do sched_combo normal hook
ain_do sched_page Text
ain_do sched_text
check "the text of the hook has no scheduling keys" bash -c "grep '^SCHED_TEXT' '$CASE_DIR/ain.out' | tail -1 | grep -v 'repeat' | grep -q 'priority hook'"
ain_do sched_page Scheduling
ain_do sched_combo hook normal
ain_do sched_page Text
ain_do sched_text
check "another class gets the keys and the level back" bash -c "grep '^SCHED_TEXT' '$CASE_DIR/ain.out' | tail -1 | grep -qF 'priority normal 40\\n// @twilight nautical\\n// @repeat   3'"

section "an urgent task is not stored"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/urgent.task"
check "a task from a file is not in the scheduler" sched_has_all "SCHED EditorState Not in the scheduler" "SCHED SchedulerEditorTitle Urgent"
check "the status says it is loaded, the log has the file" sched_has "SCHED SchedulerEditorStatus Task loaded"
check "the log has the file" wait_for 10 log_has "Task editor: Task loaded from $CASE_DIR/urgent.task"
ain_do answer Yes
ain_do sched_click "Submit one-off"
check "the urgent task is accepted, a submit clears the answer of the last one" wait_for 10 sched_has "SCHED SchedulerEditorStatus Accepted"
check "it is not taken for a stored task" sched_has_all "SCHED EditorState Not in the scheduler" "SCHED SchedulerEditorTitle Urgent"
check "it is queued as a one-off urgent run" task_row Urgent "PLANNED \\|  \\| urgent \\|"

section "commands for one task and for all tasks"
for task in One Two; do
	cat > "$CASE_DIR/$task.task" <<EOF
// @task     $task
// @duration 1

var sequence = new Sequence(scheduler_task.name);
sequence.wait(1);
sequence.start();
EOF
done
manage() {	# menu item of the Manage button, as the user picks it
	ain_do sched_press Manage
	ain_do popup_pick "$1"
}
last_question_is() {	# text, the last question asked has it
	grep '^QUESTION' "$CASE_DIR/ain.out" | tail -1 | grep -qF "$1"
}
task_count() {	# the rows of the task list
	sched | grep -cE '^SCHED SchedulerTasks #[0-9]+ \|'
}
planned_by_start() {	# the planned tasks of the task list are in the order of their start, the NEXT column
	sched | grep -E '^SCHED SchedulerTasks #[0-9]+ \| [^|]+ \| PLANNED \|' | awk -F ' \\| ' '{ print $9 }' | sort -c
}
groups_are() {	# the headers of the task list, separated by "|", empty when there are none
	[ "$(sched | sed -n 's/^SCHED SchedulerTasksGroup //p' | paste -sd '|')" = "$1" ]
}
hidden_are() {	# the names of the hidden tasks of the task list, of folded groups, separated by spaces
	[ "$(sched | sed -n 's/^SCHED SchedulerTasksHidden //p' | paste -sd ' ')" = "$1" ]
}
task_order_is() {	# extended regular expression, the names of the task list in its order, separated by spaces
	sched | grep -E '^SCHED SchedulerTasks #[0-9]+ \|' | awk -F ' \\| ' '{ print $2 }' | paste -sd ' ' | grep -qE "$1"
}
both_done() {
	task_row One "DONE \\|" && task_row Two "DONE \\|"
}
only_hook_left() {
	[ "$(task_count)" = 1 ] && task_row Park "HOOK \\| hook"
}
ain_do sched_click New
ain_do sched_open "$CASE_DIR/hook.task"
ain_do sched_click Submit
check "a hook task is stored" wait_for 10 task_row Park "HOOK \\| hook"
ain_do tab Tasks
tasks_before=$(task_count)
ain_do answer No
manage "Delete all tasks..."
check "Delete all asks first" last_question_is "Delete all tasks except the tasks used as hooks?"
sleep 2
check "No deletes nothing" equals "$(task_count)" "$tasks_before"
check "not the urgent task either" task_row Urgent "PLANNED \\|"
ain_do answer Yes
manage "Delete all tasks..."
check "Yes deletes every task, the urgent one too" wait_for 10 task_lacks Urgent
check "but the hook task" task_row Park "HOOK \\| hook"
check "which is the only one left" equals "$(task_count)" 1
check "the agent says how many were deleted and kept" wait_for 10 log_has "hook tasks kept: 1"
for task in One Two; do
	ain_do sched_click New
	ain_do sched_open "$CASE_DIR/$task.task"
	ain_do sched_click Submit
	check "$task is stored" wait_for 10 task_row $task "PLANNED \\|"
	ain_do tab Tasks
done
ain_do sched_click Start
check "both run and are done" wait_for 30 both_done
check "the scheduler stops by itself" wait_for 15 sched_has "SCHED SchedulerState Stopped"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/long.task"
ain_do sched_click Submit
check "Long is stored" wait_for 10 task_row Long "PLANNED \\|"
ain_do tab Tasks
ain_do sched_click Start
check "Long runs" wait_for 30 sched_has "SCHED SchedulerNow Long"
ain_do sched_menu One
ain_do popup_pick Reset
check "Reset of the context menu queues the task again" wait_for 10 task_row One "PLANNED \\|"
check "and only that task" task_row Two "DONE \\|"
ain_do answer No
manage "Reset all tasks..."
check "Reset all asks first" last_question_is "Reset the run and retry counters of all tasks?"
sleep 2
check "No resets nothing" task_row Two "DONE \\|"
ain_do answer Yes
manage "Reset all tasks..."
check "Yes resets the done tasks" wait_for 10 task_row Two "PLANNED \\|"
check "the running task is left alone" sched_has "SCHED SchedulerNow Long"
check "the agent says so" wait_for 10 log_has "'Long' is running and was not reset"
check "the tasks are ordered by state by default, as the bar says" sched_has_all "SCHED SchedulerTasksOrderLabel Order by" "SCHED SchedulerTasksOrder State | ID, State, Priority, Target type"
ain_do sched_combo State ID
check "ID is chosen" sched_has "SCHED SchedulerTasksOrder ID | ID, State, Priority, Target type"
check "by ID the tasks are in the order they were added" task_order_is '^Park One Two Long$'
ain_do sched_combo ID State
check "State is chosen again" sched_has "SCHED SchedulerTasksOrder State | ID, State, Priority, Target type"
check "by state the running task is first, the planned ones next and the hook task last" task_order_is '^Long (One Two|Two One) Park$'
check "the planned ones by their start" planned_by_start
check "by state the groups have headers with their counts, in order" groups_are 'Running & planned (3)|Hooks (1)'
ain_do sched_fold "Running & planned"
check "a click on a header folds its group" hidden_are 'Long One Two'
ain_do shot "$CASE_DIR/tasks_folded.png"
check "a folded group keeps its header and count" groups_are 'Running & planned (3)|Hooks (1)'
ain_do sched_combo State ID
ain_do sched_combo ID State
check "the group stays folded when the list is rebuilt" hidden_are 'Long One Two'
ain_do sched_fold "Running & planned"
check "a second click unfolds it" hidden_are ''
ain_do sched_select Two
ain_do sched_tasks_filter TWO
check "a filter shows only the tasks with the text in the name, ignoring case" hidden_are 'Long One Park'
check "the headers count the matches, a group without one has no header" groups_are 'Running & planned (1 of 3)'
check "the selected task stays selected when it passes the filter" sched_has "SCHED SchedulerTasksSelected Two |"
ain_do shot "$CASE_DIR/tasks_filter.png"
ain_do sched_tasks_filter one
check "a selected task hidden by the filter is no longer selected" sched_has "SCHED SchedulerTasksSelected none"
ain_do sched_tasks_filter "$(sched | awk -F ' \\| ' '/^SCHED SchedulerTasks #/ && $2 == "Park" { sub("SCHED SchedulerTasks ", "", $1); print $1 "." }')"
check "a task ID with a dot shows only that task" groups_are 'Hooks (1 of 1)'
ain_do sched_tasks_filter "#"
check "# alone shows every task" hidden_are ''
ain_do sched_tasks_filter "no such task"
check "a filter nothing matches shows no task and no header" groups_are ''
ain_do sched_click "Clear the filter"
check "the clear button shows every task" hidden_are ''
check "and the headers with their counts" groups_are 'Running & planned (3)|Hooks (1)'
ain_do sched_fold "Running & planned"
ain_do sched_tasks_filter two
check "the filter finds a task in a folded group" hidden_are 'Long One Park'
ain_do sched_combo State ID
check "by ID the filter stays" hidden_are 'Park One Long'
ain_do sched_combo ID State
check "and by state again" hidden_are 'Long One Park'
ain_do sched_fold "Running & planned"
check "a click on a header does not fold a filtered list" hidden_are 'Long One Park'
ain_do sched_click "Clear the filter"
check "the group is folded again when the filter is cleared" hidden_are 'Long One Two'
ain_do sched_fold "Running & planned"
check "and unfolds with a click" hidden_are ''
ain_do shot "$CASE_DIR/tasks_by_state.png"
ain_do sched_combo State ID
check "by ID again" task_order_is '^Park One Two Long$'
check "by ID there are no group headers" groups_are ''
ain_do shot "$CASE_DIR/tasks.png"
manage "Delete all tasks..."
check "Delete all is refused while the scheduler runs" wait_for 10 log_has "Tasks can be deleted all at once only while the scheduler is stopped"
check "the tasks are kept" sched_has_all "| One |" "| Two |" "| Long |" "| Park |"
ain_do sched_click "Abort the running task at once, run the shutdown hook and stop"
check "the scheduler is aborted" wait_for 30 sched_has "SCHED SchedulerState Stopped"
manage "Delete all tasks..."
check "once stopped, Delete all deletes the tasks but the hook task" wait_for 10 only_hook_left
ain_do sched_click New
ain_do sched_open "$CASE_DIR/One.task"
ain_do sched_click Submit
check "One is stored again" wait_for 10 task_row One "PLANNED \\|"
ain_do tab Tasks
ain_do sched_menu One
ain_do popup_pick Duplicate
check "Duplicate of the context menu opens a copy of the task in the editor" wait_for 5 sched_has "SCHED SchedulerEditorTitle One copy"
check "as a new task, not in the scheduler" sched_has "SCHED EditorState Not in the scheduler"
ain_do tab Tasks
ain_do sched_select One
ain_do answer Yes
ain_do sched_click Duplicate
check "the Duplicate button asks before the copy in the editor is dropped" last_question_is "has changes that are not submitted or saved"
check "and opens a copy too" sched_has "SCHED SchedulerEditorTitle One copy"
ain_do sched_click Submit
check "the copy is stored as a task of its own" wait_for 10 task_row "One copy" "PLANNED \\|"
check "the task is kept" task_row One "PLANNED \\|"
check "the editor now edits the copy" sched_has "SCHED EditorState Same as in the scheduler"
ain_do tab Tasks
ain_do answer Yes
manage "Delete all tasks..."
check "Delete all deletes them again" wait_for 10 only_hook_left
# stored in an order that is neither the one by priority nor by name; for a later night, so that all have the same state
for priority in "low 90" "normal 40" "high 10" "normal 100" "urgent" "normal 60"; do
	name="P ${priority}"
	printf '// @task     %s\n// @priority %s\n// @duration 1\n// @window   2036-01-01 20:00 .. 2036-01-02 04:00\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.wait(1);\nsequence.start();\n' "$name" "$priority" > "$CASE_DIR/priority.task"
	ain_do sched_click New
	ain_do sched_open "$CASE_DIR/priority.task"
	ain_do sched_click Submit
	check "a task with priority $priority is stored" wait_for 10 task_row "$name" "UNPLANNED \\| [^|]* \\| $priority \\|"
	ain_do tab Tasks
done
ain_do sched_combo ID Priority
check "Priority is chosen" sched_has "SCHED SchedulerTasksOrder Priority | ID, State, Priority, Target type"
check "by priority the groups are the classes, the urgent one first and the hooks last" groups_are 'Urgent (1)|High (1)|Normal (3)|Low (1)|Hooks (1)'
check "in a class the higher level is first, as a number" task_order_is '^P urgent P high 10 P normal 100 P normal 60 P normal 40 P low 90 Park$'
ain_do shot "$CASE_DIR/tasks_by_priority.png"
ain_do sched_fold Normal
check "a click on a class folds it" hidden_are 'P normal 100 P normal 60 P normal 40'
ain_do sched_fold Normal
ain_do sched_combo Priority ID
ain_do answer Yes
manage "Delete all tasks..."
check "the tasks with priorities are deleted" wait_for 10 only_hook_left

section "the scheduler waits for a task"
ain_do sched_click New
ain_do sched_open "$CASE_DIR/later.task"
ain_do sched_click Submit
check "a task for a later night is stored" wait_for 10 task_row Later "UNPLANNED \\| unplanned \\|"
ain_do tab Tasks
ain_do sched_click Start
check "the state says the scheduler waits" wait_for 30 state_is "Waiting for a task"
check "as the agent says" equals "$(item 'Scheduler Agent.AGENT_SCHEDULER_CURRENT' STATE)" '"WAITING"'
check "the reason is shown, nothing runs" sched_has "SCHED SchedulerNow waiting: "
ain_do sched_click "Abort the running task at once, run the shutdown hook and stop"
check "the scheduler is aborted" wait_for 30 sched_has "SCHED SchedulerState Stopped"

section "the running task is aborted, the scheduler goes on"
abort_task_disabled() {	# the Abort task button refuses a click
	local before
	before=$(grep -cxF "DISABLED Abort task" "$CASE_DIR/ain.out")
	ain_do sched_click "Abort task"
	[ "$(grep -cxF "DISABLED Abort task" "$CASE_DIR/ain.out")" -gt "$before" ]
}
abort_process_ok() {
	equals "$(state_of 'Scheduler Agent.AGENT_ABORT_PROCESS')" OK
}
long_aborted_runs() {	# the aborted runs of Long in the history
	sched | grep -cE "^SCHED SchedulerHistory .* \| Long \| task \| [^|]+ \| ABORTED \|"
}
more_aborted_runs() {	# count before
	[ "$(long_aborted_runs)" -gt "$1" ]
}
ain_do sched_click New
ain_do sched_open "$CASE_DIR/long.task"
ain_do sched_click Submit
check "Long is stored again" wait_for 10 task_row Long "PLANNED \\|"
ain_do tab Tasks
check "Abort task is disabled while the scheduler is stopped" abort_task_disabled
ain_do sched_click Start
check "Long runs" wait_for 30 sched_has "SCHED SchedulerNow Long"
check "the state says a task runs" wait_for 10 state_is "Running"
aborted_before=$(long_aborted_runs)
ain_do answer Yes
ain_do sched_click "Abort task"
check "Abort task asks first, naming the task" wait_for 5 last_question_is "Abort the running task 'Long'?"
check "the task is aborted and stays so" wait_for 30 task_row Long "ABORTED \\|"
check "through ABORT_TASK of the agent, which ends Ok" wait_for 10 abort_process_ok
check "the scheduler goes on and waits for the next task" wait_for 30 state_is "Waiting for a task"
check "it is still started" equals "$(state_of 'Scheduler Agent.AGENT_START_PROCESS')" BUSY
check "Abort task is disabled as no task runs" abort_task_disabled
check "the history has the aborted run" wait_for 10 more_aborted_runs "$aborted_before"
ain_do sched_menu Long
ain_do popup_pick Reset
check "Reset of the aborted task runs it again" wait_for 30 sched_has "SCHED SchedulerNow Long"
check "the state says a task runs again" wait_for 10 state_is "Running"
ain_do answer Yes
ain_do sched_menu Long
ain_do popup_pick Abort
check "Abort of the context menu of the running task aborts it" wait_for 30 task_row Long "ABORTED \\|"
check "the scheduler goes on again" wait_for 30 state_is "Waiting for a task"
ain_do sched_menu Long
ain_do popup_pick Reset
check "Long runs once more" wait_for 30 sched_has "SCHED SchedulerNow Long"
check "the state says it" wait_for 10 state_is "Running"
ain_do sched_click "Let the running task finish, then run the shutdown hook and stop"
check "Stop waits for it" wait_for 10 sched_has "SCHED SchedulerState Stopping after the running task"
ain_do answer Yes
ain_do sched_click "Abort task"
check "Abort task works during the stop" wait_for 30 task_row Long "ABORTED \\|"
check "and the scheduler stops normally" wait_for 30 state_is "Stopped"
check "the graceful stop has ended" wait_for 10 abort_process_ok
check "no button is colored after the stop" wait_for 10 sched_has "SCHED SchedulerButtons []"

section "the history is cleared from the Manage menu"
ain_do tab Tasks
history_rows() {	# the number of the rows of the history
	sched | grep -c '^SCHED SchedulerHistory '
}
history_empty() {
	[ "$(history_rows)" = 0 ]
}
check "the menu is enabled with an agent" sched_has "SCHED Manage on"
rows_before=$(history_rows)
check "the history has runs" test "$rows_before" -gt 0
ain_do answer No
manage "Clear history..."
check "it asks first and names the agent" last_question_is "Clear the history of 'Scheduler Agent"
sleep 2
check "No keeps the history" equals "$(history_rows)" "$rows_before"
ain_do answer Yes
manage "Clear history..."
check "Yes clears it" wait_for 10 history_empty
check "the tasks are kept" task_row Long "ABORTED \\|"

section "the status without an agent"
stop_server
check "the state says there is no agent" wait_for 20 sched_has "SCHED SchedulerState No scheduler agent"
check "the Manage menu is off" sched_has "SCHED Manage off"
check "every row is a dash" sched_has_all "SCHED SchedulerNow –" "SCHED SchedulerNext –" "SCHED SchedulerTonight –"
check "and every tile" sched_has "SCHED SchedulerCounts Tasks=– Done=– Failed=– OneOffDone=– OneOffFailed=–"
check "nothing moves, the task progress stays where it was" equals "$(task_status_y)" "$y_agent"

check "every task file was opened in the editor the user sees" bash -c "! grep -qE '^(HIDDEN open|ERROR no scheduler)' '$CASE_DIR/ain.out'"

stop_ain
stop_server
finish_case
