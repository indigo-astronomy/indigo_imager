# The work AIN hands to its threads leaves the widgets and its lists to the main thread: switching an
# agent clears its tab there, also when the server of the selected agent goes away, and Cancel of a
# download of the images of the server or a cleanup started twice change the lists of files there.
# AIN logs a change of its tabs made outside the main thread, the case looks for it. Two servers, the
# camera is the simulator on the first.

IMAGER="Imager Agent"
SERVER_DIR=$HOME/indigo_image_cache
LOCAL_DIR=$HOME/ain_data
PORT_B=$((PORT + 1))
SWITCHES=8

prop_b() {
	timeout 8 "$BIN/indigo_prop_tool" "$@" -p $PORT_B 2>&1
}

agent_present_b() {
	prop_b list -t 1 | cut -d. -f1 | grep -qx "$1"
}

no_thread_errors() {
	! grep -q "outside the main thread" "$CASE_DIR/ain.log"
}

ain_alive() {
	kill -0 "$AIN_PID" 2>/dev/null && ain_do sync
}

current_is() {	# combo, text: the choice of a named combo box
	shows "$1" "current='$2'"
}

has_item() {	# combo, text: an item of a named combo box
	shown "$1" | grep -q "items=\[\(.* | \)\?$2\( | .*\)\?\]"
}

lacks_item() {	# combo, text
	shown "$1" | grep -q "items=" && ! has_item "$1" "$2"
}

server_files() {
	find "$SERVER_DIR" -maxdepth 1 -type f -name "T*" 2>/dev/null | wc -l
}

local_files() {
	find "$LOCAL_DIR" -type f -name "T*" 2>/dev/null | wc -l
}

files_are() {	# where, count
	equals "$("$1")" "$2"
}

batch_is() {
	equals "$(prop list_state "$IMAGER.AGENT_START_PROCESS" -t 1 | head -1 | sed 's/.* = //')" "$1"
}

MARK=0
mark() {
	MARK=$(wc -l < "$CASE_DIR/ain.log")
}

since_has() {	# text: a line of the log of AIN after the mark
	tail -n +$((MARK + 1)) "$CASE_DIR/ain.log" | grep -qF "$1"
}

COMBOS="CaptureAgentSelect:Imager GuiderAgentSelect:Guider TelescopeAgentSelect:Mount SolverAgentSelect:Astrometry SequenceAgentSelect:Scripting"

pick_all() {	# service: the agents of the service in every tab
	local entry
	for entry in $COMBOS; do
		ain_do pick "${entry%%:*}" "${entry##*:} Agent @ $1"
	done
}

all_on() {	# service: every tab has the agent of the service
	local entry
	for entry in $COMBOS; do
		current_is "${entry%%:*}" "${entry##*:} Agent @ $1" || return 1
	done
}

services a:$PORT b:$PORT_B
make_config
start_server
"$BIN/indigo_server" -p $PORT_B -v > "$CASE_DIR/server_b.log" 2>&1 &
SERVER_B_PID=$!
# killed with the fakes when the case ends
FAKE_PIDS="$FAKE_PIDS $SERVER_B_PID"
wait_for 15 prop_b list Server.DRIVERS -t 1
prop_set "Server.DRIVERS.indigo_ccd_simulator=ON"
wait_for 15 agent_present "$SIM_CAMERA"
start_ain
check "the agents are loaded on the first server" wait_for 30 agent_present "Scripting Agent"
check "and on the second" wait_for 30 agent_present_b "Scripting Agent"
prop_set "$IMAGER.FILTER_CCD_LIST.$SIM_CAMERA=ON"
for entry in $COMBOS; do
	check "the ${entry##*:} agents of both servers are listed" wait_for 20 has_item "${entry%%:*}" "${entry##*:} Agent @ b"
done

# ---------------------------------------------------------------------------
section "switching the agents"
ain_do tab Capture
pick_all a
check "every tab starts on the first server" wait_for 10 all_on a
check "the camera of the first server is listed" wait_for 15 has_item CaptureCameraSelect "$SIM_CAMERA"
for i in $(seq 1 $SWITCHES); do
	pick_all b
	pick_all a
done
check "AIN responds after $SWITCHES switches of every agent back and forth" ain_alive
check "every tab ends on the first server" all_on a
check "the camera of the first server is listed again" wait_for 15 has_item CaptureCameraSelect "$SIM_CAMERA"
pick_all b
check "every tab switches to the second server" wait_for 10 all_on b
check "the camera of the first server is gone from the tab of the second" wait_for 15 lacks_item CaptureCameraSelect "$SIM_CAMERA"
check "the tabs are cleared in the main thread" no_thread_errors

# ---------------------------------------------------------------------------
section "the workers act on the agent of the tab"
# the workers read the name of the agent from the copy the main thread keeps of the choice of the tab
prop_b set -t 1 "Server.DRIVERS.indigo_ccd_simulator=ON" >/dev/null
wait_for 15 agent_present_b "$SIM_CAMERA"
check "the camera of the second server is listed in its tab" wait_for 15 has_item CaptureCameraSelect "$SIM_CAMERA"
ain_do pick CaptureCameraSelect "$SIM_CAMERA"
check "the camera picked reaches the imager agent of the second server" wait_for 10 bash -c "timeout 8 '$BIN/indigo_prop_tool' list -t 1 -p $PORT_B 'Imager Agent.FILTER_CCD_LIST' | grep -qx 'Imager Agent.FILTER_CCD_LIST.$SIM_CAMERA = ON'"
ain_do tab Capture
ain_do set CaptureExposure 0.2
ain_do set CaptureCount 2
ain_do set CaptureObject W
mark
ain_do press CaptureExpose
check "a batch runs on the imager agent of the second server" wait_for 30 since_has "Imager Agent @ b: Batch finished"
check "not on the first" bash -c "! tail -n +$((MARK + 1)) '$CASE_DIR/ain.log' | grep -qF 'Imager Agent @ a: Batch started'"
ain_do pick CaptureAgentSelect "Imager Agent @ a"
check "the tab switches to the first server" wait_for 10 current_is CaptureAgentSelect "Imager Agent @ a"
check "its camera is listed" wait_for 15 has_item CaptureCameraSelect "$SIM_CAMERA"
sleep 1
mark
ain_do press CaptureExpose
check "after the switch a batch runs on the imager agent of the first server" wait_for 30 since_has "Imager Agent @ a: Batch finished"
check "not on the second" bash -c "! tail -n +$((MARK + 1)) '$CASE_DIR/ain.log' | grep -qF 'Imager Agent @ b: Batch started'"
pick_all b
check "every tab is on the second server again" wait_for 10 all_on b
check "the workers leave the tabs to the main thread" no_thread_errors

# ---------------------------------------------------------------------------
section "the server of the selected agents goes away"
stop_process "$SERVER_B_PID"
check "AIN responds when the server of every selected agent goes away" ain_alive
check "every tab falls back to the first server" wait_for 20 all_on a
for entry in $COMBOS; do
	check "the ${entry##*:} agent of the gone server is not listed" wait_for 10 lacks_item "${entry%%:*}" "${entry##*:} Agent @ b"
done
check "the camera of the first server is listed again" wait_for 15 has_item CaptureCameraSelect "$SIM_CAMERA"
check "the tabs are cleared in the main thread also then" no_thread_errors

# ---------------------------------------------------------------------------
section "Cancel of a download"
ain_do tab "Remote images"
ain_do toggle CaptureSaveOnServer on
ain_do toggle CaptureKeepOnServer on
ain_do set CaptureExposure 0.2
ain_do set CaptureCount 6
ain_do set CaptureObject T
ain_do press CaptureExpose
check "a batch saved on the server ends" wait_for 60 batch_is OK
check "the server keeps its frames" wait_for 10 files_are server_files 6
# AIN downloads what it does not have
rm -rf "${LOCAL_DIR:?}"/*
prop_set "$IMAGER.AGENT_IMAGER_DOWNLOAD_FILES.REFRESH=ON"
sleep 2
mark
# the harness runs the commands it finds in one pass: Cancel comes after a gap, while the files come, or
# right after the start, while the worker asks for the first file; AIN has none of the files each time
for gap in 0.3 0.25 0.2 0.15 0.1 0.05 0 0 0 0; do
	rm -rf "${LOCAL_DIR:?}"/*
	echo "press CaptureDownload" >> "$CASE_DIR/ain.cmd"
	sleep $gap
	echo "press CaptureDownload" >> "$CASE_DIR/ain.cmd"
	ain_do sync
done
check "the last one is canceled" wait_for 10 shows CaptureDownloadProgress "Download canceled"
check "AIN responds after a download started and canceled ten times" ain_alive
sleep 3
rm -rf "${LOCAL_DIR:?}"/*
mark
ain_do press CaptureDownload
check "a download after them ends" wait_for 60 since_has "Download complete"
check "it brings every frame once" files_are local_files 6
check "the server keeps them" files_are server_files 6

# ---------------------------------------------------------------------------
section "a cleanup started twice"
ain_do toggle CaptureKeepOnServer off
mark
ain_do press CaptureServerCleanup
ain_do press CaptureServerCleanup
check "the cleanup removes the downloaded frames" wait_for 20 files_are server_files 0
check "AIN responds" ain_alive
check "the lists of files are changed in the main thread" no_thread_errors
ain_do toggle CaptureSaveOnServer off

stop_ain
stop_server
finish_case
