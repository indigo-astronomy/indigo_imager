# The Scheduler Agent with the other agents: at the connection AIN loads the agents it needs, the
# saved solver agent and, with Load Scheduler Agent on, the Scheduler Agent. Switching the solver
# agent leaves the scheduler loaded and selected, also while it runs a task, and the agents keep
# the relations AIN sets. Simulators only, no solver indexes are needed.

BASE_AGENTS="imager guider mount config scripting"

related() {	# agent, related agent - ON
	equals "$(item "$1.FILTER_RELATED_AGENT_LIST" "$2")" ON
}

not_related() {
	! related "$@"
}

both_related() {	# agent, agent: each one relates the other
	related "$1" "$2" && related "$2" "$1"
}

state_is() {	# Device.PROPERTY, state
	equals "$(state_of "$1")" "$2"
}

tab_shown() {	# the Scheduler tab
	scheduler_tab_shown
}

tab_hidden() {
	! scheduler_tab_shown
}

sched() {	# the SCHED lines of a new dump of the Scheduler tab
	ain_do sched_dump
	tac "$CASE_DIR/ain.out" | sed '/^SCHED_DUMP/q' | tac | grep '^SCHED '
}

sched_has() {
	sched | grep -qF "$1"
}

check_base_agents() {	# the agents AIN loads on every server
	local agent
	for agent in $BASE_AGENTS; do
		check "the $agent agent is loaded" wait_for 20 driver_is "$agent" ON
	done
}

check_solver() {	# loaded solver driver, unloaded one, its agent
	check "$1 is loaded" wait_for 20 driver_is "$1" ON
	check "$2 is not loaded" wait_for 10 driver_is "$2" OFF
	check "$3 is related to the mount" wait_for 15 both_related "$3" "Mount Agent"
}

cat > "$CASE_DIR/long.task" <<'EOF'
// @task Long

var sequence = new Sequence(scheduler_task.name);
sequence.wait(120);
sequence.start();
EOF

startup() {	# title, Load Scheduler Agent 0 or 1, saved solver 0 Astrometry or 1 Platesolver, server drivers...
	local title=$1 scheduler=$2 solver=$3
	shift 3
	section "$title"
	rm -rf "$HOME"
	services local:$PORT
	make_config
	set_saved_scheduler "$scheduler"
	set_saved_agent "$solver"
	start_server "$@"
	start_ain
	check_base_agents
	if [ "$solver" = 0 ]; then
		check_solver astrometry platesolver "Astrometry Agent"
	else
		check_solver platesolver astrometry "Platesolver Agent"
	fi
	if [ "$scheduler" = 1 ]; then
		check "the Scheduler Agent is loaded" wait_for 20 agent_present "Scheduler Agent"
		check "the Scheduler tab is shown" wait_for 15 tab_shown
	else
		sleep 2
		check "the Scheduler Agent is not loaded" agent_absent "Scheduler Agent"
		check "the Scheduler tab is hidden" tab_hidden
	fi
	check "the saved solver is unchanged" equals "$(saved_agent)" "$solver"
	check "the saved scheduler switch is unchanged" equals "$(saved_scheduler)" "$scheduler"
	stop_ain
	stop_server
}

agent_absent() {
	! agent_present "$1"
}

startup "the scheduler on, Astrometry saved" 1 0
startup "the scheduler on, Platesolver saved" 1 1
startup "the scheduler off, Platesolver saved" 0 1
startup "the scheduler on, Platesolver saved, a server started with drivers on its command line" 1 1 indigo_agent_scripting indigo_ccd_simulator

# ---------------------------------------------------------------------------
section "a rig with the scheduler"
rm -rf "$HOME"
services local:$PORT
make_config
set_saved_scheduler 1
set_saved_agent 0
start_server
prop_set "Server.DRIVERS.indigo_ccd_simulator=ON;indigo_mount_simulator=ON"
check "the simulators are loaded" wait_for 15 agent_present "$SIM_MOUNT"
start_ain
check_base_agents
check_solver astrometry platesolver "Astrometry Agent"
check "the Scheduler Agent is loaded" wait_for 20 agent_present "Scheduler Agent"
prop_set "Imager Agent.FILTER_CCD_LIST.$SIM_CAMERA=ON"
prop_set "Mount Agent.FILTER_MOUNT_LIST.$SIM_MOUNT=ON"
ain_do tab Solver
ain_do source Imager Agent
check "the Solver tab source is related to Astrometry" wait_for 15 related "Astrometry Agent" "Imager Agent"
ain_do tab Scheduler
check "the scheduler is found" wait_for 20 sched_has "SCHED SchedulerState Not started"

# ---------------------------------------------------------------------------
section "the relations AIN sets when a preview starts"
ain_do tab Capture
ain_do button Preview
check "the imager and the mount are related" wait_for 15 both_related "Imager Agent" "Mount Agent"
check "the imager and the guider are related" wait_for 15 both_related "Imager Agent" "Guider Agent"
check "the guider and the mount are related" wait_for 15 both_related "Guider Agent" "Mount Agent"
check "the solver and the mount are related" both_related "Astrometry Agent" "Mount Agent"
ain_do button Preview
sleep 2

# ---------------------------------------------------------------------------
section "Platesolver with the scheduler loaded"
ain_do click INDIGO Solver
check_solver platesolver astrometry "Platesolver Agent"
check "the Solver tab source is related to Platesolver" wait_for 15 related "Platesolver Agent" "Imager Agent"
check "the switch is logged" wait_for 10 log_has "Solver agent changed to Platesolver Agent"
check "the Scheduler Agent stays loaded" driver_is scheduler ON
check_base_agents
check "the imager and the mount are still related" both_related "Imager Agent" "Mount Agent"
check "the Scheduler tab is shown" tab_shown
check "the scheduler is still selected" sched_has "SCHED SchedulerState Not started"

# ---------------------------------------------------------------------------
section "back to Astrometry with the scheduler loaded"
ain_do click Astrometry
check_solver astrometry platesolver "Astrometry Agent"
check "the Solver tab source is related to Astrometry" wait_for 15 related "Astrometry Agent" "Imager Agent"
check "the Scheduler Agent stays loaded" driver_is scheduler ON
check "the scheduler is still selected" sched_has "SCHED SchedulerState Not started"

# ---------------------------------------------------------------------------
section "a switch while the scheduler runs a task"
ain_do tab Solver
ain_do source None
check "the Solver tab source None is not related" wait_for 15 not_related "Astrometry Agent" "Imager Agent"
ain_do tab Scheduler
ain_do sched_click New
ain_do sched_open "$CASE_DIR/long.task"
ain_do sched_click Submit
check "a long task is stored" wait_for 10 sched_has "| Long | PLANNED"
ain_do sched_click Start
check "it runs" wait_for 30 sched_has "SCHED SchedulerCurrent Running: Long"
check "its sequence runs in the Scripting Agent" wait_for 10 state_is "Scripting Agent.SEQUENCE_STATE" BUSY
ain_do click INDIGO Solver
check_solver platesolver astrometry "Platesolver Agent"
check "the running sequence solves the images of the imager" wait_for 15 related "Platesolver Agent" "Imager Agent"
check "the task still runs" sched_has "SCHED SchedulerCurrent Running: Long"
check "the scheduler is busy" state_is "Scheduler Agent.AGENT_SCHEDULER_STATE" BUSY
check "the Scheduler Agent stays loaded" driver_is scheduler ON
prop_set "Scheduler Agent.AGENT_ABORT_PROCESS.ABORT=ON"
check "the scheduler stops" wait_for 30 sched_has "SCHED SchedulerState Stopped"

# ---------------------------------------------------------------------------
section "a restart keeps the solver and the scheduler"
stop_ain
check "Platesolver is saved" equals "$(saved_agent)" 1
check "the scheduler switch is saved" equals "$(saved_scheduler)" 1
start_ain
check_base_agents
check_solver platesolver astrometry "Platesolver Agent"
check "the Scheduler tab is shown" wait_for 20 tab_shown
stop_ain
stop_server

finish_case
