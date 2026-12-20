# The last frame of a batch is saved although its image comes after the batch ended. A proxy
# between AIN and the server holds back each image of the Imager Agent until the next update of
# AGENT_START_PROCESS or until the next exposure starts, see fake/late_image_proxy.py: the race
# happens every time, and the log of the proxy shows that it did.

PROXY_PORT=$((PORT + 1))
LOCAL_DIR=$HOME/ain_data
MARK=0
PROXY_MARK=0

mark() {	# the lines after this are the ones of the next step
	MARK=$(wc -l < "$CASE_DIR/ain.log")
	PROXY_MARK=$(wc -l < "$CASE_DIR/proxy.log")
}

since() {	# the log lines of AIN after the mark
	tail -n +$((MARK + 1)) "$CASE_DIR/ain.log"
}

proxy_since() {	# the log lines of the proxy after the mark
	tail -n +$((PROXY_MARK + 1)) "$CASE_DIR/proxy.log"
}

lines_are() {	# text, count: the lines of AIN after the mark with the text
	equals "$(since | grep -c "$1")" "$2"
}

proxy_lines_are() {	# text, count: the lines of the proxy after the mark with the text
	equals "$(proxy_since | grep -c "$1")" "$2"
}

local_files() {	# prefix: the images AIN saved
	find "$LOCAL_DIR" -type f -name "$1*" 2>/dev/null | wc -l
}

local_files_are() {	# prefix, count
	equals "$(local_files "$1")" "$2"
}

batch_ended() {
	since | grep -q "Batch finished"
}

expose() {	# object, frames: a batch from the Capture tab
	ain_do set CaptureObject "$1"
	ain_do set CaptureCount "$2"
	mark
	ain_do button Expose
	wait_for 60 batch_ended
}

services local:$PROXY_PORT
make_config
start_server
prop_set "Server.DRIVERS.indigo_ccd_simulator=ON"
wait_for 15 agent_present "$SIM_CAMERA"
: > "$CASE_DIR/proxy.log"
python3 -I "$TESTS_DIR/fake/late_image_proxy.py" $PROXY_PORT $PORT "$CASE_DIR/proxy.log" &
FAKE_PIDS="$FAKE_PIDS $!"
sleep 1
start_ain
check "the imager agent is seen through the proxy" wait_for 30 agent_present "Imager Agent"
wait_for 30 agent_present "Scripting Agent"
prop_set "Imager Agent.FILTER_CCD_LIST.$SIM_CAMERA=ON"
sleep 2
ain_do tab Capture
ain_do checkbox off "Save image copies on the server"
ain_do set CaptureExposure 1

section "a batch of one frame, its image comes after the batch ended"
check "the batch ends" expose L1 1
check "the image comes after the end of the batch" wait_for 10 proxy_lines_are "RELEASE Imager Agent.CCD_IMAGE after AGENT_START_PROCESS Ok" 1
check "AIN saves it" wait_for 15 lines_are "Image saved locally" 1
check "AIN has the file" wait_for 5 local_files_are L1 1

section "a batch of three frames, the last image after the end"
check "the batch ends" expose L3 3
check "the first two images come after the next exposure started" wait_for 10 proxy_lines_are "RELEASE Imager Agent.CCD_IMAGE after CCD_EXPOSURE Busy" 2
check "the last one after the end of the batch" wait_for 10 proxy_lines_are "RELEASE Imager Agent.CCD_IMAGE after AGENT_START_PROCESS Ok" 1
check "AIN saves all three" wait_for 15 lines_are "Image saved locally" 3
check "AIN has the three files" wait_for 5 local_files_are L3 3

section "a preview after the batch"
before=$(local_files "")
mark
ain_do button Preview
check "the preview image comes late too" wait_for 15 proxy_lines_are "RELEASE Imager Agent.CCD_IMAGE after a timeout" 1
check "it is downloaded" wait_for 15 lines_are "Imager Agent @ local.CCD_IMAGE (.*) downloaded" 1
sleep 2
check "it is not saved as the last frame of the batch" lines_are "Image saved locally" 0
check "AIN has no new file" equals "$(local_files "")" "$before"

section "batches one after the other"
check "the first batch ends" expose M1 1
check "its image is saved" wait_for 15 lines_are "Image saved locally" 1
check "the second batch ends" expose M2 1
check "its image is saved" wait_for 15 lines_are "Image saved locally" 1
check "each batch has its file" bash -c "[ \$(find '$LOCAL_DIR' -type f -name 'M1*' | wc -l) = 1 ] && [ \$(find '$LOCAL_DIR' -type f -name 'M2*' | wc -l) = 1 ]"

section "a sequence of AIN, the last image of each batch after its end"
cat > sequence.js <<JS
var sequence = new Sequence("late image test");
sequence.select_imager_camera("$SIM_CAMERA");
sequence.set_object_name("S1");
sequence.capture_batch(2, 1);
sequence.set_object_name("S2");
sequence.capture_batch(1, 1);
sequence.start();
JS
mark
check "the sequence ends" run_sequence sequence.js 90
check "the last image of each batch comes after its end" wait_for 10 proxy_lines_are "RELEASE Imager Agent.CCD_IMAGE after AGENT_START_PROCESS Ok" 2
check "AIN saves the frames of the first batch" wait_for 15 local_files_are S1 2
check "and of the second" wait_for 15 local_files_are S2 1
ain_do tab Capture

stop_ain
stop_server
finish_case
