# Settings > Enable scheduler: the Scheduler tab is shown only while it is on, turning it on
# loads the Scheduler Agent on the connected servers, turning it off never unloads it.

dump_lines() {	# the lines of a new dump of the main window
	ain_do dump
	tac "$CASE_DIR/ain.out" | sed '/^DUMP$/q' | tac
}

dump_has() {	# text, a line of a new dump contains it
	dump_lines | grep -qF "$1"
}

tab_state() {	# tab name: on, or hidden(...)
	dump_lines | grep '^TABS ' | tr ' ' '\n' | grep "^$1:" | cut -d: -f2-
}

tab_shown() {
	equals "$(tab_state Scheduler)" on
}

tab_hidden() {	# the tab is invisible where Qt can hide it and always disabled, so its shortcut is off
	tab_state Scheduler | grep -qE '^hidden\((visible=0,)?enabled=0\)$'
}

menu_checked() {	# 0 or 1
	dump_has "MENU Enable scheduler checked=$1"
}

equals_saved() {
	equals "$(saved_scheduler)" "$1"
}

sched() {	# the SCHED lines of a new dump of the Scheduler tab
	ain_do sched_dump
	tac "$CASE_DIR/ain.out" | sed '/^SCHED_DUMP/q' | tac | grep '^SCHED '
}

sched_has() {
	sched | grep -qF "$1"
}

new_output() {	# lines of ain.out after the given line count
	tail -n +"$(($1 + 1))" "$CASE_DIR/ain.out"
}

agent_absent() {
	! agent_present "$1"
}

agent_state() {
	state_of 'Scheduler Agent.AGENT_SCHEDULER_STATE'
}

cat > "$CASE_DIR/long.task" <<'EOF'
// @task Long

var sequence = new Sequence(scheduler_task.name);
sequence.wait(120);
sequence.start();
EOF

# ---------------------------------------------------------------------------
section "a new configuration has the scheduler off"
rm -rf "$HOME"
services local:$PORT
make_config
check "the saved switch is off" equals_saved 0
start_server
start_ain
check "the other agents are loaded" wait_for 20 driver_is imager ON
check "and the Scripting Agent" wait_for 20 driver_is scripting ON
sleep 2
check "the Scheduler Agent is not loaded" driver_is scheduler OFF
check "the menu item is not checked" menu_checked 0
check "the Scheduler tab is hidden" tab_hidden
check "the other tabs are shown" equals "$(tab_state Capture)$(tab_state Sequence)$(tab_state Focus)$(tab_state Guide)$(tab_state Telescope)$(tab_state Solver)" onononononon
check "the scheduler view is not shown" dump_has "VIEWER scheduler=0"
ain_do tab Scheduler
check "the hidden tab can not be selected" grep -qx "HIDDEN tab Scheduler" "$CASE_DIR/ain.out"
check "the selected tab is unchanged" dump_has "CURRENT Capture"
ain_do tab Sequence
ain_do tool_key ctrl+tab
check "Ctrl+Tab from Sequence skips the hidden tab" dump_has "CURRENT Focus"
ain_do tool_key ctrl+shift+tab
check "and Ctrl+Shift+Tab back from Focus" dump_has "CURRENT Sequence"
ain_do tab Capture

# ---------------------------------------------------------------------------
section "turned on"
ain_do click Enable scheduler
check "the Scheduler Agent is loaded on the connected server" wait_for 15 driver_is scheduler ON
check "the switch is saved" wait_for 5 equals_saved 1
check "the menu item is checked" menu_checked 1
check "the Scheduler tab is shown" tab_shown
order=$(dump_lines | grep '^TABS ' | sed 's/^TABS //; s/:[^ ]*//g')
check "the tab order is unchanged" equals "$order" "Capture Sequence Scheduler Focus Guide Telescope Solver"
ain_do tab Sequence
ain_do tool_key ctrl+tab
check "Ctrl+Tab from Sequence reaches the shown tab" dump_has "CURRENT Scheduler"
ain_do tab Scheduler
check "the tab can be selected" dump_has "CURRENT Scheduler"
check "and shows the scheduler view" dump_has "VIEWER scheduler=1"
check "the agent is found" wait_for 20 sched_has "SCHED SchedulerState Not started"

# ---------------------------------------------------------------------------
section "turned on again while the agent is loaded"
ain_do click Enable scheduler
check "turned off" wait_for 5 equals_saved 0
before=$(wc -l < "$CASE_DIR/server.log")
ain_do click Enable scheduler
check "and on" wait_for 5 equals_saved 1
sleep 2
check "the agent is not loaded twice" bash -c "! tail -n +$((before + 1)) '$CASE_DIR/server.log' | grep -qi 'indigo_agent_scheduler.*\(loaded\|attach\)'"
check "the agent is still there" agent_present "Scheduler Agent"

# ---------------------------------------------------------------------------
section "turned off while the Scheduler tab is selected"
ain_do tab Scheduler
ain_do click Enable scheduler
check "the switch is saved" wait_for 5 equals_saved 0
check "the menu item is not checked" menu_checked 0
check "the Scheduler tab is hidden" tab_hidden
check "the Sequence tab is selected instead" dump_has "CURRENT Sequence"
check "the scheduler view is not shown" dump_has "VIEWER scheduler=0"
sleep 2
check "the Scheduler Agent stays loaded" driver_is scheduler ON
check "nothing was said about a running scheduler" log_lacks "keeps running"

# ---------------------------------------------------------------------------
section "turned off while the scheduler runs"
ain_do click Enable scheduler
check "the tab is shown again" tab_shown
ain_do tab Scheduler
ain_do sched_click New
ain_do sched_open "$CASE_DIR/long.task"
ain_do sched_click Submit
check "a long task is stored" wait_for 10 sched_has "| Long | PLANNED"
ain_do sched_click Start
check "it runs" wait_for 30 sched_has "SCHED SchedulerCurrent Running: Long"
ain_do click Enable scheduler
check "the tab is hidden" tab_hidden
check "the log says the scheduler keeps running" wait_for 5 log_has "The scheduler keeps running on 'Scheduler Agent @ local', only its tab is hidden"
sleep 2
check "the scheduler still runs in the agent" equals "$(agent_state)" BUSY
check "the agent stays loaded" driver_is scheduler ON
check "the hidden view still follows the agent" sched_has "SCHED SchedulerCurrent Running: Long"
ain_do tab Sequence
mark=$(wc -l < "$CASE_DIR/ain.out")
ain_do button Run
check "Run in the Sequence tab is refused, pointing to Settings" bash -c "tail -n +$((mark + 1)) '$CASE_DIR/ain.out' | grep -qF \"WARNING The running sequence is the task 'Long' of the scheduler.  Enable the scheduler in Settings to stop or abort it in the Scheduler tab.\""
check "the scheduler task still runs" sched_has "SCHED SchedulerCurrent Running: Long"
prop_set "Scheduler Agent.AGENT_ABORT_PROCESS.ABORT=ON"
check "an abort from another client is followed" wait_for 30 sched_has "SCHED SchedulerState Stopped"

# ---------------------------------------------------------------------------
section "a restart keeps the switch off"
stop_ain
check "the saved switch is off" equals_saved 0
start_ain
sleep 3
check "the Scheduler tab is hidden at the start" tab_hidden
check "the menu item is not checked" menu_checked 0
check "the agent loaded on the server is left alone" driver_is scheduler ON
stop_ain
stop_server

# ---------------------------------------------------------------------------
section "a restart with the switch on loads the agent at the connection"
set_saved_scheduler 1
start_server
start_ain
check "the Scheduler Agent is loaded" wait_for 20 driver_is scheduler ON
check "the Scheduler tab is shown at the start" tab_shown
check "the menu item is checked" menu_checked 1
ain_do tab Scheduler
check "the agent is found" wait_for 20 sched_has "SCHED SchedulerState"
stop_ain
stop_server

# ---------------------------------------------------------------------------
section "a server started with drivers on its command line"
# it lists only those drivers, the agent is loaded by name as the other agents
start_server indigo_agent_scripting indigo_ccd_simulator
set_saved_scheduler 0
start_ain
check "the server is connected" wait_for 20 driver_is scripting ON
sleep 2
check "the Scheduler Agent is not loaded while the scheduler is off" agent_absent "Scheduler Agent"
ain_do click Enable scheduler
check "the switch is saved" wait_for 5 equals_saved 1
check "turned on, the agent is loaded by name" wait_for 15 agent_present "Scheduler Agent"
ain_do tab Scheduler
check "the agent is found" wait_for 20 sched_has "SCHED SchedulerState Not started"
stop_ain
stop_server

# ---------------------------------------------------------------------------
section "a server started with drivers on its command line, the switch on"
start_server indigo_agent_scripting indigo_ccd_simulator
start_ain
check "the agent is loaded by name at the connection" wait_for 20 agent_present "Scheduler Agent"
check "the Scheduler tab is shown" tab_shown
stop_ain
stop_server

finish_case
