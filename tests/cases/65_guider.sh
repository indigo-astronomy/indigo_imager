# The Guide tab: the devices and the settings of the tab reach the Guider Agent and the changes of the agent
# reach the tab, preview, calibration and guiding run with the guider camera of the CCD simulator, the buttons
# follow the process.

GUIDER="Guider Agent"
CAMERA="CCD Guider Simulator"

shown() {	# name: the WIDGET line of a new dump of a named widget
	ain_do widget "$1"
	grep "^WIDGET $1 " "$CASE_DIR/ain.out" | tail -1
}

shows() {	# name, text: the widget shows the text
	shown "$1" | grep -qF -- "$2"
}

hidden() {	# name: the widget is not shown
	shows "$1" "visible=0"
}

spin_value() {	# name: the number a spin box shows, 0 for its text of 0 like Auto
	shown "$1" | sed -n 's/.* value=\(.*\)/\1/p' | sed 's/^[^-0-9].*/0/'
}

value_is() {	# name, number: a spin box shows the number
	local value
	value=$(shown "$1" | sed -n 's/.* value=\(.*\)/\1/p')
	[ -n "$value" ] && awk -v a="$value" -v b="$2" 'BEGIN { exit !(a + 0 == b + 0) }'
}

agent_is() {	# property, item, value: as indigo_prop_tool prints it, a number compared as a number
	local value
	# the item by its whole name, a name like "CCD Guider Simulator (guider)" is no pattern
	value=$(prop list "$GUIDER.$1" -t 1 | grep -F ".$2 = " | head -1 | sed 's/.* = //')
	[ -n "$value" ] || return 1
	if [[ $3 =~ ^-?[0-9.]+$ ]]; then
		awk -v a="$value" -v b="$3" 'BEGIN { exit !(a + 0 == b + 0) }'
	else
		equals "$value" "$3"
	fi
}

process_is() {	# state of AGENT_START_PROCESS
	equals "$(state_of "$GUIDER.AGENT_START_PROCESS")" "$1"
}

idle() {
	! process_is BUSY
}

frames_above() {	# count: the agent counted more frames
	local frame
	frame=$(item "$GUIDER.AGENT_GUIDER_STATS" FRAME)
	[ -n "$frame" ] && [ "${frame%.*}" -gt "$1" ]
}

calibrated() {	# the agent and the tab have the speed of both axes
	[ "$(state_of "$GUIDER.AGENT_START_PROCESS")" = OK ] && ! value_is GuiderRaSpeed 0 && ! value_is GuiderDecSpeed 0
}

drift_shown() {	# name: a label shows two numbers in pixels
	shown "$1" | grep -qE "text=[-+]?[0-9]+\.[0-9]+ [-+]?[0-9]+\.[0-9]+ px"
}

frame_sizes_offered() {
	shown GuiderFrameSizeSelect | grep -q "items=\[[^]]"
}

image_shown() {
	shown GuiderViewer | grep -qvE "image=0x0$"
}

services local:$PORT
make_config
start_server
prop_set "Server.DRIVERS.indigo_ccd_simulator=ON"
wait_for 15 agent_present "$CAMERA"
start_ain
check "AIN loads the guider agent" wait_for 30 agent_present "$GUIDER"
ain_do tab Guide

section "the agent and the devices"
check "the agent is selected" wait_for 10 shows GuiderAgentSelect "current='$GUIDER @ local'"
check "the cameras of the server are offered" shows GuiderCameraSelect "| $CAMERA |"
ain_do pick GuiderCameraSelect "$CAMERA"
check "a camera picked is selected in the agent" wait_for 10 agent_is FILTER_CCD_LIST "$CAMERA" ON
check "the frame sizes of the camera are offered" wait_for 10 frame_sizes_offered
ain_do pick GuiderSelect "$CAMERA (guider)"
check "a guider picked is selected in the agent" wait_for 10 agent_is FILTER_GUIDER_LIST "$CAMERA (guider)" ON

section "the settings reach the agent"
ain_do set GuiderExposure 0.5
check "exposure time" wait_for 10 agent_is AGENT_GUIDER_SETTINGS EXPOSURE 0.5
ain_do set GuiderDelay 0.2
check "exposure delay" wait_for 10 agent_is AGENT_GUIDER_SETTINGS DELAY 0.2
ain_do set GuiderDelay 0
check "exposure delay back to none" wait_for 10 agent_is AGENT_GUIDER_SETTINGS DELAY 0
ain_do pick GuiderDetectionModeSelect Centroid
check "drift detection" wait_for 10 agent_is AGENT_GUIDER_DETECTION_MODE CENTROID ON
ain_do pick GuiderDetectionModeSelect Selection
check "drift detection back to the selection" wait_for 10 agent_is AGENT_GUIDER_DETECTION_MODE SELECTION ON
ain_do pick GuiderDecGuidingSelect "North only"
check "Dec guiding" wait_for 10 agent_is AGENT_GUIDER_DEC_MODE NORTH ON
ain_do pick GuiderDecGuidingSelect "North and south"
check "Dec guiding back to both" wait_for 10 agent_is AGENT_GUIDER_DEC_MODE BOTH ON
ain_do toggle GuiderReverseDec off
check "Dec not reversed after a flip" wait_for 10 agent_is AGENT_GUIDER_FLIP_REVERSES_DEC DISABLED ON
ain_do toggle GuiderReverseDec on
check "Dec reversed after a flip" wait_for 10 agent_is AGENT_GUIDER_FLIP_REVERSES_DEC ENABLED ON
ain_do set GuiderStarRadius 12
check "selection radius" wait_for 10 agent_is AGENT_GUIDER_SELECTION RADIUS 12
ain_do set GuiderStarCount 2
check "star count" wait_for 10 agent_is AGENT_GUIDER_SELECTION COUNT 2
ain_do set GuiderStarCount 1
ain_do set GuiderEdgeClipping 6
check "edge clipping" wait_for 10 agent_is AGENT_GUIDER_SELECTION EDGE_CLIPPING 6
ain_do set GuiderStarX 100
ain_do set GuiderStarY 80
check "a star selected by its coordinates" wait_for 10 agent_is AGENT_GUIDER_SELECTION X 100
check "both of them" agent_is AGENT_GUIDER_SELECTION Y 80
ain_do press GuiderClearSelection
check "Clear star selection clears it" wait_for 10 agent_is AGENT_GUIDER_SELECTION X 0
check "both coordinates" agent_is AGENT_GUIDER_SELECTION Y 0

section "the corrections reach the agent, the tab shows the settings of the mode"
ain_do tab Corrections
ain_do set GuiderMinError 0.1
check "min correction error" wait_for 10 agent_is AGENT_GUIDER_SETTINGS MIN_ERROR 0.1
ain_do set GuiderMinPulse 0.02
ain_do set GuiderMaxPulse 0.8
check "min pulse" wait_for 10 agent_is AGENT_GUIDER_SETTINGS MIN_PULSE 0.02
check "max pulse" wait_for 10 agent_is AGENT_GUIDER_SETTINGS MAX_PULSE 0.8
ain_do set GuiderPiRaAggr 60
ain_do set GuiderPiDecAggr 55
check "PI aggressiveness of RA" wait_for 10 agent_is AGENT_GUIDER_SETTINGS AGGRESSIVITY_RA 60
check "and of Dec" wait_for 10 agent_is AGENT_GUIDER_SETTINGS AGGRESSIVITY_DEC 55
ain_do set GuiderPiIGainRa 0.6
ain_do set GuiderPiIGainDec 0.4
ain_do set GuiderIs 3
check "integral gain of RA" wait_for 10 agent_is AGENT_GUIDER_SETTINGS I_GAIN_RA 0.6
check "and of Dec" wait_for 10 agent_is AGENT_GUIDER_SETTINGS I_GAIN_DEC 0.4
check "I stack" wait_for 10 agent_is AGENT_GUIDER_SETTINGS STACK 3
check "the PI mode shows its settings" shows GuiderPiRaAggr "visible=1"
check "and not those of the other modes" hidden GuiderHystRaAggr

ain_do pick GuiderRaCorrectionModeSelect Hysteresis
check "RA hysteresis mode" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_RA HYSTERESIS ON
check "shows its settings" wait_for 10 shows GuiderHystRaAggr "visible=1"
check "and not the PI ones" hidden GuiderPiRaAggr
ain_do set GuiderHystRaAggr 70
ain_do set GuiderHystHysteresisRa 20
check "its aggressiveness" wait_for 10 agent_is AGENT_GUIDER_SETTINGS HYSTERESIS_AGGRESSIVENESS_RA 70
check "its hysteresis" wait_for 10 agent_is AGENT_GUIDER_SETTINGS HYSTERESIS_HYSTERESIS_RA 20
ain_do pick GuiderRaCorrectionModeSelect "Linear Trend"
check "RA linear trend mode" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_RA LINEAR_TREND ON
check "shows its settings" wait_for 10 shows GuiderLtRaAggr "visible=1"
ain_do set GuiderLtRaAggr 65
check "its aggressiveness" wait_for 10 agent_is AGENT_GUIDER_SETTINGS LINEAR_TREND_AGGRESSIVENESS_RA 65
ain_do pick GuiderRaCorrectionModeSelect "Predictive PEC"
check "RA predictive PEC mode" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_RA PPEC ON
check "shows its settings" wait_for 10 shows GuiderPpecReactiveGainRa "visible=1"
ain_do tab Calibration
check "the Calibration tab shows the reset of its model" shows GuiderPpecReset "visible=1"
check "and how much of it is learned" shows GuiderGpLearningLabel "visible=1"
ain_do tab Corrections
ain_do set GuiderPpecReactiveGainRa 40
ain_do set GuiderPpecPredGainRa 60
check "its reactive gain" wait_for 10 agent_is AGENT_GUIDER_SETTINGS PPEC_REACTIVE_GAIN_RA 40
check "its prediction gain" wait_for 10 agent_is AGENT_GUIDER_SETTINGS PPEC_PREDICTION_GAIN_RA 60
ain_do pick GuiderRaCorrectionModeSelect "Multi Kernel GP"
check "RA multi kernel GP mode" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_RA MKGP ON
check "shows its settings" wait_for 10 shows GuiderMkgpReactiveGainRa "visible=1"
ain_do set GuiderMkgpReactiveGainRa 45
ain_do set GuiderMkgpPredGainRa 55
check "its reactive gain" wait_for 10 agent_is AGENT_GUIDER_SETTINGS MKGP_REACTIVE_GAIN_RA 45
check "its prediction gain" wait_for 10 agent_is AGENT_GUIDER_SETTINGS MKGP_PREDICTION_GAIN_RA 55
ain_do pick GuiderRaCorrectionModeSelect Proportional-Integral
check "RA back to PI" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_RA PI_CONTROLLER ON
ain_do tab Calibration
check "the reset of a model is hidden again" wait_for 10 hidden GuiderPpecReset
check "and its learning" hidden GuiderGpLearningLabel
ain_do tab Corrections

ain_do pick GuiderDecCorrectionModeSelect "Resist Switch"
check "Dec resist switch mode" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_DEC RESIST_SWITCH ON
check "shows its settings" wait_for 10 shows GuiderRswitchDecAggr "visible=1"
ain_do set GuiderRswitchDecAggr 75
ain_do set GuiderRswitchFastThreshold 4
check "its aggressiveness" wait_for 10 agent_is AGENT_GUIDER_SETTINGS RESIST_SWITCH_AGGRESSIVENESS_DEC 75
check "its fast threshold" wait_for 10 agent_is AGENT_GUIDER_SETTINGS RESIST_SWITCH_FAST_THRESHOLD_DEC 4
ain_do pick GuiderDecCorrectionModeSelect Hysteresis
check "Dec hysteresis mode" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_DEC HYSTERESIS ON
ain_do set GuiderHystDecAggr 50
ain_do set GuiderHystHysteresisDec 15
check "its aggressiveness" wait_for 10 agent_is AGENT_GUIDER_SETTINGS HYSTERESIS_AGGRESSIVENESS_DEC 50
check "its hysteresis" wait_for 10 agent_is AGENT_GUIDER_SETTINGS HYSTERESIS_HYSTERESIS_DEC 15
ain_do pick GuiderDecCorrectionModeSelect "Linear Trend"
check "Dec linear trend mode" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_DEC LINEAR_TREND ON
ain_do set GuiderLtDecAggr 45
check "its aggressiveness" wait_for 10 agent_is AGENT_GUIDER_SETTINGS LINEAR_TREND_AGGRESSIVENESS_DEC 45
ain_do pick GuiderDecCorrectionModeSelect Proportional-Integral
check "Dec back to PI" wait_for 10 agent_is AGENT_GUIDER_CORRECTION_MODE_DEC PI_CONTROLLER ON

section "the calibration settings and the misc settings reach the agent"
ain_do tab Calibration
# the values the calibration runs with later
cal_steps=$(spin_value GuiderCalSteps)
cal_drift=$(spin_value GuiderCalDrift)
cal_step=$(spin_value GuiderCalStep)
ain_do set GuiderCalSteps 15
ain_do set GuiderCalDrift 12
ain_do set GuiderCalStep 0.3
check "max calibration steps" wait_for 10 agent_is AGENT_GUIDER_SETTINGS MAX_CALIBRATION_STEPS 15
check "min calibration drift" wait_for 10 agent_is AGENT_GUIDER_SETTINGS MIN_CALIBRATION_DRIFT 12
check "calibration step" wait_for 10 agent_is AGENT_GUIDER_SETTINGS STEP0 0.3
ain_do toggle GuiderApplyBacklash on
check "Dec backlash applied" wait_for 10 agent_is AGENT_GUIDER_APPLY_DEC_BACKLASH ENABLED ON
ain_do set GuiderDecBacklash 2
check "Dec backlash" wait_for 10 agent_is AGENT_GUIDER_SETTINGS BACKLASH 2
ain_do toggle GuiderApplyBacklash off
check "Dec backlash not applied" wait_for 10 agent_is AGENT_GUIDER_APPLY_DEC_BACKLASH DISABLED ON
ain_do set GuiderDecBacklash 0
ain_do set GuiderCalSteps "$cal_steps"
ain_do set GuiderCalDrift "$cal_drift"
ain_do set GuiderCalStep "$cal_step"
check "the calibration settings are back" wait_for 10 agent_is AGENT_GUIDER_SETTINGS STEP0 "$cal_step"
ain_do tab Misc
# the agent takes half the size of the subframe
ain_do pick GuiderSubframeSelect "10 radii"
check "a subframe of 10 radii" wait_for 10 agent_is AGENT_GUIDER_SELECTION SUBFRAME 5
ain_do pick GuiderSubframeSelect "20 radii"
check "a subframe of 20 radii" wait_for 10 agent_is AGENT_GUIDER_SELECTION SUBFRAME 10
ain_do pick GuiderSubframeSelect Off
check "no subframe" wait_for 10 agent_is AGENT_GUIDER_SELECTION SUBFRAME 0

section "the changes of the agent reach the tab"
prop_set "$GUIDER.AGENT_GUIDER_SETTINGS.EXPOSURE=0.7"
check "exposure time" wait_for 10 value_is GuiderExposure 0.7
prop_set "$GUIDER.AGENT_GUIDER_DETECTION_MODE.DONUTS=ON"
check "drift detection" wait_for 10 shows GuiderDetectionModeSelect "current='Donuts'"
prop_set "$GUIDER.AGENT_GUIDER_CORRECTION_MODE_RA.HYSTERESIS=ON"
check "RA correction mode" wait_for 10 shows GuiderRaCorrectionModeSelect "current='Hysteresis'"
prop_set "$GUIDER.AGENT_GUIDER_SELECTION.RADIUS=9"
check "selection radius" wait_for 10 value_is GuiderStarRadius 9
prop_set "$GUIDER.AGENT_GUIDER_DETECTION_MODE.SELECTION=ON"
prop_set "$GUIDER.AGENT_GUIDER_CORRECTION_MODE_RA.PI_CONTROLLER=ON"
ain_do set GuiderExposure 0.5
check "the settings are back for the runs" wait_for 10 agent_is AGENT_GUIDER_SETTINGS EXPOSURE 0.5

section "preview"
ain_do press GuiderPreview
check "Preview starts the preview" wait_for 10 process_is BUSY
check "an image of the guider camera is shown" wait_for 20 image_shown
check "Calibrate can not be clicked during it" wait_for 10 shows GuiderCalibrate "enabled=0"
check "Guide neither" shows GuiderGuide "enabled=0"
ain_do press GuiderStop
check "Stop stops it" wait_for 15 idle
check "the buttons can be clicked again" wait_for 10 shows GuiderGuide "enabled=1"
ain_do press GuiderPreview
check "Preview starts it again" wait_for 10 process_is BUSY
ain_do press GuiderPreview
check "and a second click stops it" wait_for 15 idle

section "calibration"
ain_do press GuiderCalibrate
check "Calibrate starts the calibration" wait_for 10 process_is BUSY
check "Preview can not be clicked during it" wait_for 10 shows GuiderPreview "enabled=0"
check "the calibration ends, the tab shows the speeds it measured" wait_for 300 calibrated

section "guiding"
ain_do tab Statistics
ain_do press GuiderGuide
check "Guide starts guiding" wait_for 10 process_is BUSY
check "Calibrate can not be clicked during it" wait_for 10 shows GuiderCalibrate "enabled=0"
check "the agent guides" wait_for 60 frames_above 5
check "the tab shows the drift" drift_shown GuiderRdDriftLabel
check "and the RMSE" drift_shown GuiderRmseLabel
check "the graph is shown" shows GuiderGraph "visible=1"
ain_do pick GuiderPlotSelect Target
check "Target shows the target plot" wait_for 10 shows GuiderTarget "visible=1"
check "instead of the graph" hidden GuiderGraph
ain_do pick GuiderPlotSelect Both
check "Both shows both" wait_for 10 shows GuiderGraph "visible=1"
check "next to each other" shows GuiderTarget "visible=1"
ain_do pick GuiderPlotSelect Graph
ain_do press GuiderGuide
check "a second click on Guide stops guiding" wait_for 15 idle

stop_ain
stop_server
finish_case
