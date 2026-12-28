# A server connected under two addresses, as localhost and by its name on the network, has every agent
# twice and sends each image twice, at the same time. AIN downloads the image of the agent of the tab,
# whichever comes first, and saves every frame. 127.0.0.2 stands for the address on the network.

LOCAL_DIR=$HOME/ain_data
MARK=0
NOT_FAST="Download is not fast enough"

mark() {	# the lines after this are the ones of the next step
	MARK=$(wc -l < "$CASE_DIR/ain.log")
}

since() {	# the log lines of AIN after the mark
	tail -n +$((MARK + 1)) "$CASE_DIR/ain.log"
}

lines_are() {	# text, count: the lines after the mark with the text
	equals "$(since | grep -c "$1")" "$2"
}

lines_above() {	# text, count
	[ "$(since | grep -c "$1")" -gt "$2" ]
}

local_files_are() {	# prefix, count
	equals "$(find "$LOCAL_DIR" -type f -name "$1*" 2>/dev/null | wc -l)" "$2"
}

no_skips() {	# no image was turned down for another download, the guider logs only to the terminal
	lines_are "$NOT_FAST\|Maximum concurrent downloads" 0
}

batch_ended() {	# service
	since | grep -q "Imager Agent @ $1: Batch finished"
}

start_batch() {	# object, frames
	ain_do set CaptureObject "$1"
	ain_do set CaptureCount "$2"
	mark
	ain_do button Expose
}

choose() {	# service: the Imager Agent of the Capture tab
	ain_do pick CaptureAgentSelect "Imager Agent @ $1"
	sleep 2
}

services_are() {	# lines of the services file
	mkdir -p "$XDG_CONFIG_HOME"
	printf "%s\n" "$@" > "$XDG_CONFIG_HOME/indigo_imager.services"
}

services_are "one@127.0.0.1:$PORT, M, 1" "two@127.0.0.2:$PORT, M, 1"
make_config
start_server
prop_set "Server.DRIVERS.indigo_ccd_simulator=ON"
wait_for 15 agent_present "$SIM_CAMERA"
start_ain
check "the imager agent is loaded" wait_for 30 agent_present "Imager Agent"
wait_for 30 agent_present "Scripting Agent"
prop_set "Imager Agent.FILTER_CCD_LIST.$SIM_CAMERA=ON"
ain_do tab Capture
check "both connections have their agent" wait_for 15 shows CaptureAgentSelect "Imager Agent @ two"
check "also the first one" shows CaptureAgentSelect "Imager Agent @ one"
sleep 2
ain_do checkbox off "Save image copies on the server"
ain_do set CaptureExposure 0.5

for service in one two; do
	section "a batch of the agent of connection $service"
	choose $service
	start_batch "F$service" 8
	check "the batch ends" wait_for 40 batch_ended $service
	check "AIN saves every frame" wait_for 10 local_files_are "F$service" 8
	check "no image is turned down" no_skips
	check "each is saved once" lines_are "Image saved locally" 8
	# Expose may also bring the image before the batch again, it is shown and not saved
	check "nothing is downloaded from the other agent" bash -c "! tail -n +$((MARK + 1)) '$CASE_DIR/ain.log' | grep 'Imager Agent.*downloaded' | grep -qv '@ $service'"
done

section "the agent is changed during a batch"
start_batch SW 10
check "the first frames are saved" wait_for 20 lines_above "Image saved locally" 2
ain_do pick CaptureAgentSelect "Imager Agent @ one"
check "the batch ends" wait_for 40 batch_ended one
sleep 2
check "AIN has every frame" bash -c "[ \$(find '$LOCAL_DIR' -type f -name 'SW*' | wc -l) -ge 10 ]"
check "the last ones came from the new agent" lines_above "Imager Agent @ one.CCD_IMAGE (.*) downloaded" 3
check "no image is turned down" no_skips

section "previews of the server"
choose two
ain_do click "Imager  Guider previews: Fine"
ain_do checkbox on "Save image copies on the server"
start_batch PV 4
check "the batch ends" wait_for 40 batch_ended two
sleep 1
check "every preview is downloaded from the chosen agent" lines_are "Imager Agent @ two.CCD_PREVIEW_IMAGE (.*) downloaded" 4
check "from no other" lines_are "Imager Agent @ one.* downloaded" 0
check "no preview is turned down" no_skips
check "none is saved by AIN" local_files_are PV 0
ain_do click "Off (Use actual images)"

section "downloads of the frames of the server"
prop_set "Imager Agent.AGENT_IMAGER_DOWNLOAD_FILES.REFRESH=ON"
sleep 2
ain_do checkbox on "Keep downloaded images on server"
mark
ain_do button "Download images"
check "the download ends" wait_for 30 lines_are "Download complete" 1
check "AIN has the four frames" lines_are "Image saved as '[^']*' and kept remotely" 4
check "no file is turned down" no_skips

section "the guider"
prop_set "Guider Agent.FILTER_CCD_LIST.CCD Guider Simulator=ON"
ain_do tab Guide
for service in one two; do
	ain_do pick GuiderAgentSelect "Guider Agent @ $service"
	sleep 2
	ain_do set GuiderExposure 0.5
	mark
	ain_do button Preview
	check "the images of the agent of connection $service come" wait_for 20 lines_above "Guider Agent @ $service.CCD_IMAGE (.*) downloaded" 4
	ain_do button Stop
	check "none of the other" bash -c "! tail -n +$((MARK + 1)) '$CASE_DIR/ain.log' | grep 'Guider Agent.*downloaded' | grep -qv '@ $service'"
	check "no image is turned down" no_skips
	sleep 1
done

section "a second server captures at the same time"
stop_ain
cp "$CASE_DIR/ain.log" "$CASE_DIR/ain_one_server.log"
PORT2=$((PORT + 1))
"$BIN/indigo_server" -p $PORT2 -v indigo_agent_imager indigo_ccd_simulator > "$CASE_DIR/server2.log" 2>&1 &
SERVER2_PID=$!
prop2() {
	timeout 8 "$BIN/indigo_prop_tool" set -t 1 "$1" -p $PORT2 >/dev/null 2>&1
}
second_has_camera() {
	timeout 8 "$BIN/indigo_prop_tool" list -t 1 -p $PORT2 2>/dev/null | grep -q "^Imager Agent.FILTER_CCD_LIST.$SIM_CAMERA"
}
check "the second server has its camera" wait_for 20 second_has_camera
prop2 "Imager Agent.FILTER_CCD_LIST.$SIM_CAMERA=ON"
services_are "one@127.0.0.1:$PORT, M, 1" "other@127.0.0.1:$PORT2, M, 1"
start_ain
ain_do tab Capture
check "both servers have their agent" wait_for 20 shows CaptureAgentSelect "Imager Agent @ other"
choose one
ain_do checkbox off "Save image copies on the server"
ain_do set CaptureExposure 0.5
prop2 "Imager Agent.AGENT_IMAGER_BATCH.COUNT=-1;EXPOSURE=0.1"
prop2 "Imager Agent.AGENT_START_PROCESS.EXPOSURE=ON"
start_batch OT 8
check "the batch ends" wait_for 40 batch_ended one
check "AIN saves every frame" wait_for 10 local_files_are OT 8
check "no image is turned down" no_skips
prop2 "Imager Agent.AGENT_ABORT_PROCESS.ABORT=ON"

stop_ain
stop_process "$SERVER2_PID"
stop_server
finish_case
