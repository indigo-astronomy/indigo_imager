# The Capture tab: the camera and the wheel, the frame, the filter, the cooler and the settings of its
# Image, Dithering, Camera and Remote images tabs reach the Imager Agent, and the Guider Agent for
# the dithering; the changes of the agents reach the tab. Abort ends a batch. The camera and the
# wheel are those of the CCD simulator.

IMAGER="Imager Agent"
GUIDER="Guider Agent"
SERVER_DIR=$HOME/indigo_image_cache

imager_is() {	# property, item, value: of the Imager Agent
	prop_is "$IMAGER.$1" "$2" "$3"
}

guider_is() {	# property, item, value: of the Guider Agent
	prop_is "$GUIDER.$1" "$2" "$3"
}

state_is() {	# Device.PROPERTY, state
	equals "$(state_of "$1")" "$2"
}

batch_is() {	# state of AGENT_START_PROCESS
	equals "$(state_of "$IMAGER.AGENT_START_PROCESS")" "$1"
}

not_busy() {
	! batch_is BUSY
}

frame_is() {	# the frame the agent counted
	local frame
	frame=$(item "$IMAGER.AGENT_IMAGER_STATS" FRAME)
	[ "${frame%.*}" = "$1" ]
}

temperature_below() {	# degrees: the camera reports a lower temperature
	local value
	value=$(prop_value "$IMAGER.CCD_TEMPERATURE" TEMPERATURE)
	[ -n "$value" ] && awk -v a="$value" -v b="$1" 'BEGIN { exit !(a < b) }'
}

label_below() {	# name, number: a text field of the tab shows a lower number
	local value
	value=$(shown "$1" | sed -n 's/.* text=\([-0-9.]*\).*/\1/p')
	[ -n "$value" ] && awk -v a="$value" -v b="$2" 'BEGIN { exit !(a < b) }'
}

frames_below() {	# count: the agent counted fewer frames
	local frame
	frame=$(item "$IMAGER.AGENT_IMAGER_STATS" FRAME)
	[ -n "$frame" ] && [ "${frame%.*}" -lt "$1" ]
}

power_shown() {	# the tab shows a cooler power above zero
	shown CaptureCoolerPower | grep -qE 'text=[0-9.]+%' && ! shows CaptureCoolerPower "text=0.0%"
}

server_files() {	# the images the server keeps
	find "$SERVER_DIR" -maxdepth 1 -type f 2>/dev/null | wc -l
}

server_files_are() {
	equals "$(server_files)" "$1"
}

services local:$PORT
make_config
start_server
prop_set "Server.DRIVERS.indigo_ccd_simulator=ON"
wait_for 15 agent_present "$SIM_CAMERA"
start_ain
check "AIN loads the imager agent" wait_for 30 agent_present "$IMAGER"
check "and the guider agent" wait_for 30 agent_present "$GUIDER"
ain_do tab Capture

# ---------------------------------------------------------------------------
section "the agent and the devices"
check "the agent is selected" wait_for 10 shows CaptureAgentSelect "current='$IMAGER @ local'"
check "the cameras of the server are offered" shows CaptureCameraSelect "| $SIM_CAMERA |"
check "no camera is selected yet" shows CaptureCameraSelect "current='No camera'"
ain_do pick CaptureCameraSelect "$SIM_CAMERA"
check "a camera picked is selected in the agent" wait_for 10 imager_is FILTER_CCD_LIST "$SIM_CAMERA" ON
check "its frame sizes are offered" wait_for 10 shows CaptureFrameSizeSelect "items=[RAW 1600x1200 | RAW 800x600 | RAW 400x300]"
check "its wheel is offered" wait_for 10 shows CaptureWheelSelect "| $SIM_WHEEL"
ain_do pick CaptureWheelSelect "$SIM_WHEEL"
check "a wheel picked is selected in the agent" wait_for 10 imager_is FILTER_WHEEL_LIST "$SIM_WHEEL" ON
check "its filters are offered" wait_for 10 shows CaptureFilterSelect "items=[Filter #1 | Filter #2 | Filter #3 | Filter #4 | Filter #5]"
ain_do pick CaptureWheelSelect "No wheel"
check "No wheel deselects the wheel" wait_for 10 imager_is FILTER_WHEEL_LIST NONE ON
ain_do pick CaptureWheelSelect "$SIM_WHEEL"
check "the wheel is selected again" wait_for 10 imager_is FILTER_WHEEL_LIST "$SIM_WHEEL" ON

# ---------------------------------------------------------------------------
section "the frame and the filter reach the agent"
ain_do pick CaptureFrameSizeSelect "RAW 800x600"
check "frame size" wait_for 10 imager_is CCD_MODE BIN_2x2 ON
ain_do pick CaptureFrameSizeSelect "RAW 1600x1200"
check "frame size back to the full one" wait_for 10 imager_is CCD_MODE BIN_1x1 ON
ain_do pick CaptureFrameTypeSelect Dark
check "frame type" wait_for 10 imager_is CCD_FRAME_TYPE DARK ON
ain_do pick CaptureFrameTypeSelect Light
check "frame type back to light" wait_for 10 imager_is CCD_FRAME_TYPE LIGHT ON
ain_do pick CaptureFilterSelect "Filter #3"
check "filter" wait_for 10 imager_is AGENT_WHEEL_FILTER 3 ON
check "the wheel goes to its slot" wait_for 15 prop_is "$SIM_WHEEL.WHEEL_SLOT" SLOT 3
ain_do pick CaptureFilterSelect "Filter #1"
check "filter back to the first" wait_for 10 imager_is AGENT_WHEEL_FILTER 1 ON

# ---------------------------------------------------------------------------
section "the cooler"
ain_do set CaptureSetTemp -10
ain_do toggle CaptureCoolerOnOff on
check "the cooler is turned on" wait_for 10 imager_is CCD_COOLER ON ON
check "the camera cools down" wait_for 30 temperature_below 24
check "the tab shows the temperature" wait_for 10 label_below CaptureCurrentTemp 24
check "and the power" wait_for 10 power_shown
ain_do toggle CaptureCoolerOnOff off
check "the cooler is turned off" wait_for 10 imager_is CCD_COOLER OFF ON

# ---------------------------------------------------------------------------
section "the Image tab"
ain_do tab Image
ain_do pick CaptureImageFormatSelect "XISF format"
check "image format" wait_for 10 imager_is CCD_IMAGE_FORMAT XISF ON
mark=$(wc -l < "$CASE_DIR/ain.log")
ain_do pick CaptureImageFormatSelect "Raw data"
check "raw data" wait_for 10 imager_is CCD_IMAGE_FORMAT RAW ON
check "is said not to be saved" wait_for 10 bash -c "tail -n +$((mark + 1)) '$CASE_DIR/ain.log' | grep -q 'Indigo RAW format is for internal use'"
ain_do pick CaptureImageFormatSelect "FITS format"
check "image format back to FITS" wait_for 10 imager_is CCD_IMAGE_FORMAT FITS ON
ain_do set CaptureRoiX 100
ain_do set CaptureRoiY 50
ain_do set CaptureRoiWidth 800
ain_do set CaptureRoiHeight 600
ain_do set CaptureExposure 0.5
ain_do set CaptureDelay 0.25
ain_do set CaptureCount 2
ain_do set CaptureObject ""
ain_do press CaptureExpose
check "a batch starts" wait_for 10 batch_is BUSY
check "with the exposure of the tab" imager_is AGENT_IMAGER_BATCH EXPOSURE 0.5
check "its delay" imager_is AGENT_IMAGER_BATCH DELAY 0.25
check "and its count" imager_is AGENT_IMAGER_BATCH COUNT 2
check "the region of interest reaches the camera, left" imager_is CCD_FRAME LEFT 100
check "top" imager_is CCD_FRAME TOP 50
check "width" imager_is CCD_FRAME WIDTH 800
check "height" imager_is CCD_FRAME HEIGHT 600
check "the batch ends" wait_for 30 batch_is OK
check "with both frames" frame_is 2
ain_do set CaptureRoiX 0
ain_do set CaptureRoiY 0
ain_do set CaptureRoiWidth 1600
ain_do set CaptureRoiHeight 1200
ain_do set CaptureDelay 0

# ---------------------------------------------------------------------------
section "the Dithering tab"
ain_do tab Dithering
check "dithering is enabled" shows CaptureDitherEnable "checked=1"
ain_do toggle CaptureDitherEnable off
check "it is disabled in the agent" wait_for 10 imager_is AGENT_PROCESS_FEATURES ENABLE_DITHERING OFF
ain_do toggle CaptureDitherEnable on
check "and enabled again" wait_for 10 imager_is AGENT_PROCESS_FEATURES ENABLE_DITHERING ON
ain_do pick CaptureDitherStrategySelect Random
check "the strategy reaches the guider agent" wait_for 10 guider_is AGENT_GUIDER_DITHERING_STRATEGY RANDOM ON
ain_do pick CaptureDitherStrategySelect "Randomized spiral"
check "strategy back to the randomized spiral" wait_for 10 guider_is AGENT_GUIDER_DITHERING_STRATEGY RANDOMIZED_SPIRAL ON
ain_do set CaptureDitherAmount 3
check "the amount reaches the guider agent" wait_for 10 guider_is AGENT_GUIDER_SETTINGS DITHERING_MAX_AMOUNT 3
ain_do set CaptureDitherTimeout 30
check "the settle timeout" wait_for 10 guider_is AGENT_GUIDER_SETTINGS DITHERING_SETTLE_TIME_LIMIT 30
check "the amount is kept" guider_is AGENT_GUIDER_SETTINGS DITHERING_MAX_AMOUNT 3
ain_do set CaptureDitherSkip 2
check "the frames to skip reach the imager agent" wait_for 10 imager_is AGENT_IMAGER_BATCH FRAMES_TO_SKIP_BEFORE_DITHER 2

# ---------------------------------------------------------------------------
section "the Camera tab"
ain_do tab Camera
ain_do set CaptureGain 150
check "gain" wait_for 10 imager_is CCD_GAIN GAIN 150
ain_do set CaptureOffset 10
check "offset" wait_for 10 imager_is CCD_OFFSET OFFSET 10
# each binning box sends its own change; the simulator bins both axes alike and refuses 2x1
ain_do set CaptureBinX 2
check "a binning the camera refuses is reported" wait_for 10 state_is "$IMAGER.CCD_BIN" ALERT
check "the camera keeps its binning" imager_is CCD_BIN HORIZONTAL 1
check "and the tab shows it again" wait_for 10 value_is CaptureBinX 1

# ---------------------------------------------------------------------------
section "the changes of the agents reach the tab"
prop_set "$IMAGER.CCD_FRAME_TYPE.FLAT=ON"
check "frame type" wait_for 10 shows CaptureFrameTypeSelect "current='Flat'"
prop_set "$IMAGER.CCD_FRAME_TYPE.LIGHT=ON"
prop_set "$IMAGER.CCD_MODE.BIN_4x4=ON"
check "frame size" wait_for 10 shows CaptureFrameSizeSelect "current='RAW 400x300'"
check "and the binning of the mode" wait_for 10 value_is CaptureBinX 4
prop_set "$IMAGER.CCD_MODE.BIN_1x1=ON"
check "binning back to 1x1" wait_for 10 value_is CaptureBinY 1
prop_set "$IMAGER.AGENT_WHEEL_FILTER.2=ON"
check "filter" wait_for 15 shows CaptureFilterSelect "current='Filter #2'"
prop_set "$IMAGER.CCD_IMAGE_FORMAT.TIFF=ON"
check "image format" wait_for 10 shows CaptureImageFormatSelect "current='TIFF format'"
prop_set "$IMAGER.CCD_IMAGE_FORMAT.FITS=ON"
prop_set "$IMAGER.CCD_GAIN.GAIN=120"
check "gain" wait_for 10 value_is CaptureGain 120
prop_set "$IMAGER.CCD_OFFSET.OFFSET=5"
check "offset" wait_for 10 value_is CaptureOffset 5
prop_set "$IMAGER.CCD_COOLER.ON=ON"
check "the cooler turned on" wait_for 10 shows CaptureCoolerOnOff "checked=1"
prop_set "$IMAGER.CCD_COOLER.OFF=ON"
check "and off" wait_for 10 shows CaptureCoolerOnOff "checked=0"
prop_set "$IMAGER.AGENT_PROCESS_FEATURES.ENABLE_DITHERING=OFF"
check "dithering disabled" wait_for 10 shows CaptureDitherEnable "checked=0"
prop_set "$IMAGER.AGENT_PROCESS_FEATURES.ENABLE_DITHERING=ON"
prop_set "$IMAGER.AGENT_IMAGER_BATCH.FRAMES_TO_SKIP_BEFORE_DITHER=4"
check "frames to skip" wait_for 10 value_is CaptureDitherSkip 4
prop_set "$GUIDER.AGENT_GUIDER_DITHERING_STRATEGY.SPIRAL=ON"
check "dithering strategy" wait_for 10 shows CaptureDitherStrategySelect "current='Spiral'"
prop_set "$GUIDER.AGENT_GUIDER_SETTINGS.DITHERING_MAX_AMOUNT=5"
check "dithering amount" wait_for 10 value_is CaptureDitherAmount 5
prop_set "$IMAGER.FILTER_CCD_LIST.NONE=ON"
check "a camera deselected" wait_for 10 shows CaptureCameraSelect "current='No camera'"
prop_set "$IMAGER.FILTER_CCD_LIST.$SIM_CAMERA=ON"
check "and selected again" wait_for 10 shows CaptureCameraSelect "current='$SIM_CAMERA'"

# ---------------------------------------------------------------------------
section "Abort ends a batch"
ain_do set CaptureExposure 2
ain_do set CaptureCount 5
ain_do press CaptureExpose
check "a batch starts" wait_for 10 batch_is BUSY
check "its first frame is taken" wait_for 15 frame_is 1
ain_do press CaptureAbort
check "Abort ends it" wait_for 10 not_busy
check "before all its frames" frames_below 5
check "Expose can start a batch again" wait_for 10 shows CaptureExpose "text=Expose"

# ---------------------------------------------------------------------------
section "Server cleanup"
ain_do tab "Remote images"
ain_do toggle CaptureSaveOnServer on
ain_do set CaptureExposure 0.5
ain_do set CaptureCount 1
ain_do set CaptureObject C1
ain_do press CaptureExpose
check "a batch saved on the server ends" wait_for 30 batch_is OK
check "the server keeps the frame" wait_for 10 server_files_are 1
ain_do toggle CaptureKeepOnServer on
prop_set "$IMAGER.AGENT_IMAGER_DOWNLOAD_FILES.REFRESH=ON"
sleep 2
mark=$(wc -l < "$CASE_DIR/ain.log")
ain_do press CaptureDownload
check "AIN saved the frame of its batch, it is not downloaded again" wait_for 30 bash -c "tail -n +$((mark + 1)) '$CASE_DIR/ain.log' | grep -q 'No images to download'"
check "the server still has it" server_files_are 1
ain_do toggle CaptureKeepOnServer off
ain_do press CaptureServerCleanup
check "Server cleanup removes the downloaded frame" wait_for 15 server_files_are 0
ain_do toggle CaptureSaveOnServer off

ain_do shot "$CASE_DIR/capture_tab.png"
stop_ain
stop_server
finish_case
