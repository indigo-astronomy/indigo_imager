# The exit of AIN, as from its menu: it disconnects the INDIGO client from the window, waits for the client to stop
# and for the workers to end, then takes the window apart. A thread of the client blocked on a signal to the window
# goes on. AIN exits cleanly and soon when it is idle, right after its start while the properties of the server pour
# in, during a batch and during a download of the images of the server; it saves its configuration each time.

IMAGER="Imager Agent"
SERVER_DIR=$HOME/indigo_image_cache
LOCAL_DIR=$HOME/ain_data
EXIT_TIMEOUT=20
EXIT=

quit_ain() {	# AIN quits, EXIT is its exit status, or hung when it is still running after EXIT_TIMEOUT
	ain_do quit
	local i
	for i in $(seq 1 $((EXIT_TIMEOUT * 2))); do
		kill -0 "$AIN_PID" 2>/dev/null || break
		sleep 0.5
	done
	if kill -0 "$AIN_PID" 2>/dev/null; then
		kill -9 "$AIN_PID" 2>/dev/null
		wait "$AIN_PID" 2>/dev/null
		EXIT=hung
	else
		wait "$AIN_PID"
		EXIT=$?
	fi
	AIN_PID=
}

exited_cleanly() {
	equals "$EXIT" 0
}

waited_for_all() {	# nothing was left running at the exit
	! grep -qE "does not stop, exiting without it|workers still run, exiting without them" "$CASE_DIR/ain.log"
}

config_saved_since() {	# file: the configuration of AIN is newer than the file
	[ "$XDG_CONFIG_HOME/indigo_imager.conf" -nt "$1" ]
}

batch_is() {
	equals "$(state_of "$IMAGER.AGENT_START_PROCESS")" "$1"
}

not_busy() {
	! batch_is BUSY
}

server_files() {
	find "$SERVER_DIR" -maxdepth 1 -type f -name "S*" 2>/dev/null | wc -l
}

equals_files() {	# count: the frames of the server
	equals "$(server_files)" "$1"
}

start_capture() {	# AIN with the camera of the simulator in its Capture tab
	start_ain
	wait_for 30 agent_present "Scripting Agent"
	prop_set "$IMAGER.FILTER_CCD_LIST.$SIM_CAMERA=ON"
	wait_for 15 shows CaptureCameraSelect "$SIM_CAMERA"
	ain_do tab Capture
}

services local:$PORT
make_config
start_server
prop_set "Server.DRIVERS.indigo_ccd_simulator=ON"
wait_for 15 agent_present "$SIM_CAMERA"

# ---------------------------------------------------------------------------
section "an idle AIN exits"
start_capture
touch "$CASE_DIR/before"
sleep 1
quit_ain
check "AIN exits cleanly" exited_cleanly
check "it waits for the client and the workers" waited_for_all
check "it saves its configuration" config_saved_since "$CASE_DIR/before"

# ---------------------------------------------------------------------------
section "a worker running at the exit"
start_capture
: > "$CASE_DIR/ain.out"
ain_do worker 2
quit_ain
check "AIN exits cleanly while a worker runs" exited_cleanly
check "the worker ends before the window is taken apart" grep -q "^WORKER done window=alive" "$CASE_DIR/ain.out"
check "it waits for it" waited_for_all

start_capture
: > "$CASE_DIR/ain.out"
ain_do worker 8
quit_ain
check "AIN exits cleanly while a worker runs longer than the exit waits" exited_cleanly
check "it tells that it exits without it" grep -q "1 workers still run, exiting without them" "$CASE_DIR/ain.log"

# ---------------------------------------------------------------------------
section "AIN exits right after its start"
# the server sends all its properties to a new client, the client waits for the window to take each of them
for i in 1 2 3; do
	start_ain
	quit_ain
	check "AIN exits cleanly while the properties come, time $i" exited_cleanly
	check "it waits for the client and the workers, time $i" waited_for_all
done

# ---------------------------------------------------------------------------
section "AIN exits during a batch"
start_capture
ain_do set CaptureExposure 2
ain_do set CaptureCount 5
ain_do set CaptureObject B
ain_do press CaptureExpose
check "a batch runs" wait_for 15 batch_is BUSY
touch "$CASE_DIR/before"
sleep 1
quit_ain
check "AIN exits cleanly during the batch" exited_cleanly
check "it waits for the client and the workers" waited_for_all
check "it saves its configuration" config_saved_since "$CASE_DIR/before"
prop_set "$IMAGER.AGENT_ABORT_PROCESS.ABORT=ON"
wait_for 15 not_busy

# ---------------------------------------------------------------------------
section "AIN exits during a download"
start_capture
ain_do tab "Remote images"
ain_do toggle CaptureSaveOnServer on
ain_do toggle CaptureKeepOnServer on
ain_do set CaptureExposure 0.2
ain_do set CaptureCount 6
ain_do set CaptureObject S
ain_do press CaptureExpose
check "a batch saved on the server ends" wait_for 60 batch_is OK
check "the server keeps its frames" wait_for 10 equals_files 6
ain_do toggle CaptureSaveOnServer off
rm -rf "${LOCAL_DIR:?}"/*
prop_set "$IMAGER.AGENT_IMAGER_DOWNLOAD_FILES.REFRESH=ON"
sleep 2
# the download starts and AIN quits in the same pass of the commands, its worker asks for the first file
echo "press CaptureDownload" >> "$CASE_DIR/ain.cmd"
quit_ain
check "AIN exits cleanly as a download starts" exited_cleanly
check "it waits for the client and the workers" waited_for_all
for gap in 0.05 0.1 0.2; do
	start_capture
	rm -rf "${LOCAL_DIR:?}"/*
	ain_do tab "Remote images"
	echo "press CaptureDownload" >> "$CASE_DIR/ain.cmd"
	sleep $gap
	quit_ain
	check "AIN exits cleanly while the files come, after $gap s" exited_cleanly
	check "it waits for the client and the workers, after $gap s" waited_for_all
done

stop_server
finish_case
