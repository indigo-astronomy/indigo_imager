# Where a captured image is kept, and the dot of the log line that tells it: blue for the copy of
# the server, green for the copy of AIN, solid when the image is in both places, a ring when it is
# in one place alone. The camera is the simulator, AIN captures from its Capture tab.

services local:$PORT
make_config
start_server
prop_set "Server.DRIVERS.indigo_ccd_simulator=ON"
wait_for 15 agent_present "$SIM_CAMERA"
start_ain
check "the imager agent is loaded" wait_for 30 agent_present "Imager Agent"
wait_for 30 agent_present "Scripting Agent"
prop_set "Imager Agent.FILTER_CCD_LIST.$SIM_CAMERA=ON"
sleep 2
ain_do tab Capture
ain_do set CaptureExposure 1
ain_do set CaptureCount 1

SERVER_DIR=$HOME/indigo_image_cache
LOCAL_DIR=$HOME/ain_data
MARK=0

mark() {	# the log lines after this are the ones of the next step
	MARK=$(wc -l < "$CASE_DIR/ain.log")
}

since() {	# the log lines of AIN after the mark
	tail -n +$((MARK + 1)) "$CASE_DIR/ain.log"
}

dots_are() {	# dot, text, count: the lines after the mark with the dot and the text
	equals "$(since | grep -c "<b>$1</b></font> $2")" "$3"
}

lines_are() {	# text, count: the lines after the mark with the text, whatever dot
	equals "$(since | grep -c "$1")" "$2"
}

local_files() {	# prefix: the images AIN saved
	find "$LOCAL_DIR" -type f -name "$1*" 2>/dev/null | wc -l
}

server_files() {	# prefix: the images the server saved
	find "$SERVER_DIR" -maxdepth 1 -type f -name "$1*" 2>/dev/null | wc -l
}

server_files_are() {	# prefix, count
	equals "$(server_files "$1")" "$2"
}

expose() {	# object: a batch of one frame from the Capture tab
	ain_do set CaptureObject "$1"
	mark
	ain_do button Expose
	wait_for 30 bash -c "tail -n +$((MARK + 1)) '$CASE_DIR/ain.log' | grep -q 'Batch finished'"
}

section "a frame saved by AIN alone"
ain_do checkbox off "Save image copies on the server"
check "the batch ends" expose A1
check "the line of AIN has the ring of one place" wait_for 10 dots_are ◉ "Image saved locally" 1
check "and no dot of both places" dots_are ● "Image saved locally" 0
check "there is no line of the server" lines_are "Image saved remotely" 0
check "AIN has the file" equals "$(local_files A1)" 1
check "the server not" equals "$(server_files A1)" 0

section "a preview after a batch"
before=$(local_files "")
mark
ain_do button Preview
check "the preview comes" wait_for 15 lines_are "Imager Agent @ local.CCD_IMAGE (.*) downloaded" 1
sleep 2
check "it is not saved as the frame of the batch" lines_are "Image saved locally" 0
check "AIN has no new file" equals "$(local_files "")" "$before"

section "a frame saved by both"
ain_do checkbox on "Save image copies on the server"
check "the batch ends" expose B1
check "the line of the server has the dot of both places" wait_for 10 dots_are ● "Image saved remotely" 1
check "and the line of AIN too" wait_for 10 dots_are ● "Image saved locally" 1
check "no ring of one place" bash -c "! tail -n +$((MARK + 1)) '$CASE_DIR/ain.log' | grep -q '<b>◉</b></font> Image saved'"
check "AIN has the file" equals "$(local_files B1)" 1
check "the server too" equals "$(server_files B1)" 1

section "a frame without an object name"
before=$(local_files "")
check "the batch ends" expose ""
check "the line of the server has the ring of one place" wait_for 10 dots_are ◉ "Image saved remotely" 1
check "AIN warns that it does not save it" wait_for 10 lines_are "image not saved locally, provide object name" 1
check "and has no line of its own" lines_are "Image saved locally" 0
check "AIN has no new file" equals "$(local_files "")" "$before"

section "previews of the server only"
ain_do click "Imager  Guider previews: Fine"
ain_do checkbox off "Save image copies on the server"
check "the batch ends" expose D1
check "the line of the server has the ring of one place" wait_for 10 dots_are ◉ "Image saved remotely" 1
sleep 2
check "AIN does not save the preview" lines_are "Image saved locally" 0
check "AIN has no file" equals "$(local_files D1)" 0
check "the server has it" equals "$(server_files D1)" 1
ain_do click "Off (Use actual images)"

section "a sequence of AIN"
cat > sequence.js <<JS
var sequence = new Sequence("save test");
sequence.select_imager_camera("$SIM_CAMERA");
sequence.set_object_name("E1");
sequence.capture_batch(1, 1);
sequence.start();
JS
mark
check "the sequence ends" run_sequence sequence.js 60
check "the sequence saves on the server although AIN does not, the line of the server has the dot of both places" wait_for 10 dots_are ● "Image saved remotely" 1
check "and the line of AIN too" wait_for 10 dots_are ● "Image saved locally" 1
check "AIN has the file" equals "$(local_files E1)" 1
check "the server too" equals "$(server_files E1)" 1
ain_do tab Capture

section "downloads kept on the server"
# a file of another client is named without the hash of AIN, it can not be told downloaded
cp "$(find "$SERVER_DIR" -maxdepth 1 -name 'D1*' | head -1)" "$SERVER_DIR/Plain_001.fits"
prop_set "Imager Agent.AGENT_IMAGER_DOWNLOAD_FILES.REFRESH=ON"
sleep 2
ain_do checkbox on "Keep downloaded images on server"
mark
ain_do button "Download images"
check "the download ends" wait_for 30 lines_are "Download complete" 1
check "the frames of the server alone are downloaded, with the dot of both places" dots_are ● "Image saved as '[^']*' and kept remotely" 2
check "the server keeps them" equals "$(server_files "")" 5
check "the file without the hash is not downloaded" equals "$(local_files Plain)" 0

section "downloads removed from the server"
ain_do checkbox on "Save image copies on the server"
check "the batch ends" expose ""
prop_set "Imager Agent.AGENT_IMAGER_DOWNLOAD_FILES.REFRESH=ON"
sleep 2
ain_do checkbox off "Keep downloaded images on server"
mark
ain_do button "Download images"
check "the download ends" wait_for 30 lines_are "Download complete" 1
check "the new frame is downloaded with the ring of one place" dots_are ◉ "Image saved as '[^']*' and removed remotely" 1
check "the server removes every downloaded frame" wait_for 15 server_files_are "" 1
check "and keeps the file without the hash" equals "$(server_files Plain)" 1

section "downloads into subfolders"
# the Imager Agent saves into a subfolder of its folder and lists the file with it, AIN keeps the subfolder
server_tree_is() {	# path pattern, count: the images of the server in its subfolders
	equals "$(find "$SERVER_DIR" -mindepth 2 -type f -path "$1" 2>/dev/null | wc -l)" "$2"
}
local_tree() {	# path pattern: the images AIN saved in subfolders of its date folder
	find "$LOCAL_DIR" -mindepth 3 -type f -path "$1" 2>/dev/null | wc -l
}
# '_' and '.' in the folders, so only the base name may tell the hash
SUB="M_31/v1.2"
subdir_is() {	# value as indigo_prop_tool prints it
	equals "$(item 'Imager Agent.CCD_LOCAL_MODE' SUBDIR)" "$1"
}
prop_set "Imager Agent.CCD_LOCAL_MODE.SUBDIR=$SUB"
check "the Imager Agent has the subfolder" wait_for 10 subdir_is "\"$SUB\""
check "the batch ends" expose ""
check "the server saves the frame in the subfolder" wait_for 10 server_tree_is "$SERVER_DIR/$SUB/*" 1
prop_set "Imager Agent.AGENT_IMAGER_DOWNLOAD_FILES.REFRESH=ON"
sleep 2
ain_do checkbox on "Keep downloaded images on server"
mark
ain_do button "Download images"
check "the download ends" wait_for 30 lines_are "Download complete" 1
check "the frame is saved in the same subfolder of the date folder, with the dot of both places" dots_are ● "Image saved as '[^']*/M_31/v1\.2/[^/']*' and kept remotely" 1
check "AIN has it there" equals "$(local_tree "$LOCAL_DIR/*/$SUB/*")" 1
check "the server keeps it" server_tree_is "$SERVER_DIR/$SUB/*" 1
mark
ain_do button "Download images"
check "a frame downloaded into a subfolder is known by its hash" wait_for 10 lines_are "No images to download" 1
check "and is not downloaded again" lines_are "Image saved as" 0
check "the batch ends" expose ""
prop_set "Imager Agent.AGENT_IMAGER_DOWNLOAD_FILES.REFRESH=ON"
sleep 2
ain_do checkbox off "Keep downloaded images on server"
mark
ain_do button "Download images"
check "the download ends" wait_for 30 lines_are "Download complete" 1
check "the frame downloaded before is removed by its name with the subfolder" lines_are "Removing 1 downloaded images from server" 1
check "the new frame is saved in the subfolder with the ring of one place" dots_are ◉ "Image saved as '[^']*/M_31/v1\.2/[^/']*' and removed remotely" 1
check "AIN has both there" equals "$(local_tree "$LOCAL_DIR/*/$SUB/*")" 2
check "the server removes both from the subfolder" wait_for 15 server_tree_is "$SERVER_DIR/$SUB/*" 0
check "and keeps the file without the hash" equals "$(server_files Plain)" 1
prop_set "Imager Agent.CCD_LOCAL_MODE.SUBDIR="
check "the subfolder is cleared" wait_for 10 subdir_is '""'

section "a paused batch"
# the batch still runs while it is paused: Expose stops it, Preview and Focus would abort it and stay disabled
batch_is() {	# state of AGENT_START_PROCESS
	equals "$(state_of "Imager Agent.AGENT_START_PROCESS")" "$1"
}
frame_is() {	# the frame the agent counted
	local frame
	frame=$(item "Imager Agent.AGENT_IMAGER_STATS" FRAME)
	[ "${frame%.*}" = "$1" ]
}
paused() {
	prop_is "Imager Agent.AGENT_PAUSE_PROCESS" PAUSE_WAIT ON || prop_is "Imager Agent.AGENT_PAUSE_PROCESS" PAUSE ON
}
not_paused() {
	! paused
}
ain_do set CaptureExposure 2
ain_do set CaptureCount 3
ain_do press CaptureExpose
check "the batch starts" wait_for 10 batch_is BUSY
check "its first frame is taken" wait_for 15 frame_is 1
ain_do press CapturePause
check "Pause pauses it" wait_for 10 paused
check "the button offers to resume" wait_for 15 shows CapturePause "text=Resume"
check "the batch still runs" batch_is BUSY
check "Expose can stop it" shows CaptureExpose "enabled=1"
check "Preview can not be clicked" shows CapturePreview "enabled=0"
check "Focus neither" shows FocuserFocus "enabled=0"
ain_do press CapturePause
check "Resume resumes it" wait_for 10 not_paused
check "the button offers to pause" wait_for 10 shows CapturePause "text=Pause"
check "the batch ends with all its frames" wait_for 30 batch_is OK
check "all three" frame_is 3
check "Preview can be clicked again" wait_for 10 shows CapturePreview "enabled=1"

ain_do shot "$CASE_DIR/capture.png"
stop_ain
stop_server
finish_case
