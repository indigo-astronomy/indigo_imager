# The Focus tab: the focuser of the CCD simulator is selected in the Imager Agent, the moves of the tab reach the
# focuser, the settings of the tab reach the agent and the changes of the agent reach the tab, preview and the
# focusing loop show the star, autofocus brings a defocused simulator back to focus, Abort stops it.

AGENT="Imager Agent"
CAMERA="CCD Imager Simulator"
FOCUSER="CCD Imager Simulator (focuser)"

agent_is() {	# property, item, value [tolerance]: of the Imager Agent
	prop_is "$AGENT.$1" "$2" "$3" "$4"
}

process_is() {	# state of AGENT_START_PROCESS
	equals "$(state_of "$AGENT.AGENT_START_PROCESS")" "$1"
}

idle() {
	! process_is BUSY
}

focuser_at() {	# position: the focuser stopped there
	[ "$(state_of "$FOCUSER.FOCUSER_POSITION")" = OK ] && prop_is "$FOCUSER.FOCUSER_POSITION" POSITION "$1"
}

focuser_moving() {
	equals "$(state_of "$FOCUSER.FOCUSER_POSITION")" BUSY
}

focuser_stopped_before() {	# position: the move was stopped before the focuser reached it
	[ "$(state_of "$FOCUSER.FOCUSER_POSITION")" != BUSY ] && ! prop_is "$FOCUSER.FOCUSER_POSITION" POSITION "$1"
}

position_shown() {	# position: the label of the tab shows it
	shown FocuserPositionLabel | grep -qE "text= *$1$"
}

defocus() {	# steps from the best focus of the simulator, the blur grows with it
	local focus
	focus=$(prop_value "$FOCUSER.FOCUSER_SETUP" FOCUS)
	[ -n "$focus" ] && awk -v f="$focus" 'BEGIN { printf "%d", (f < 0 ? -f : f) }'
}

in_focus() {	# steps: the simulator is closer to its best focus
	local focus
	focus=$(defocus)
	[ -n "$focus" ] && [ "$focus" -le "$1" ]
}

out_of_focus() {	# steps: the simulator is farther from its best focus
	local focus
	focus=$(defocus)
	[ -n "$focus" ] && [ "$focus" -gt "$1" ]
}

stopped_unfinished() {	# the process stopped and did not finish
	! process_is BUSY && ! process_is OK
}

frames_above() {	# count: the agent counted more frames
	local frame
	frame=$(item "$AGENT.AGENT_IMAGER_STATS" FRAME)
	[ -n "$frame" ] && [ "${frame%.*}" -gt "$1" ]
}

hfd_shown() {	# the HFD label shows the current and the best HFD
	shown FocuserHfdLabel | grep -qE "text=[0-9]+\.[0-9]+ / [0-9]+\.[0-9]+$" && ! shows FocuserHfdLabel "text=0.00 /"
}

on_statistics() {	# name, text: the widget on the Statistics tab shows the text, the Settings tab is shown again
	local result
	ain_do tab Statistics
	shows "$1" "$2"
	result=$?
	ain_do tab Settings
	return $result
}

near() {	# a, b: within a hundredth, as a spin box shows a coordinate
	awk -v a="$1" -v b="$2" 'BEGIN { d = a - b; exit !(a != "" && b != "" && d < 0.01 && d > -0.01) }'
}

star_shown() {	# x, y: the tab shows the selection
	near "$(spin_value FocuserStarX)" "$1" && near "$(spin_value FocuserStarY)" "$2"
}

agent_star_at() {	# x, y: the agent measures the star there
	near "$(prop_value "$AGENT.AGENT_IMAGER_SELECTION" X)" "$1" && near "$(prop_value "$AGENT.AGENT_IMAGER_SELECTION" Y)" "$2"
}

agent_has_star() {	# the agent has a star selected
	! agent_star_at 0 0 && [ -n "$(prop_value "$AGENT.AGENT_IMAGER_SELECTION" X)" ]
}

stars_found() {	# count: the agent found more stars
	prop list "$AGENT.AGENT_IMAGER_STARS" -t 1 | grep -qE "\.$1 = "
}

progress_running() {	# the progress of an exposure, a busy bar for one shorter than a second
	shown FocuserProgress | grep -qE "text=(Focusing: .* elapsed\.\.\.)?$"
}

image_shown() {
	shown ImagerViewer | grep -qvE "image=0x0$"
}

services local:$PORT
make_config
start_server indigo_ccd_simulator
start_ain
check "AIN loads the imager agent" wait_for 30 agent_present "$AGENT"
check "the focuser of the simulator is there" wait_for 15 agent_present "$FOCUSER"
prop_set "$AGENT.FILTER_CCD_LIST.$CAMERA=ON"
check "the imager camera is selected" wait_for 10 agent_is FILTER_CCD_LIST "$CAMERA" ON
ain_do tab Focus

section "the focuser"
check "the focusers of the server are offered" wait_for 10 shows FocuserSelect "| $FOCUSER"
ain_do pick FocuserSelect "$FOCUSER"
check "a focuser picked is selected in the agent" wait_for 10 agent_is FILTER_FOCUSER_LIST "$FOCUSER" ON
check "the tab shows its position" wait_for 10 position_shown 0
check "the relative move can be set" wait_for 10 shows FocuserSteps "enabled=1"
check "its temperature is shown" wait_for 10 shows FocuserTemperature "text=25.0"
check "with the temperature compensation" shows FocuserCompensationFrame "visible=1"
check "the compensation can be switched" shows FocuserAutoCompensation "enabled=1"
check "it is off" shows FocuserAutoCompensation "checked=0"

section "moves"
ain_do set FocuserPosition 500
ain_do press FocuserGoto
check "the go to button moves the focuser to the position" wait_for 15 focuser_at 500
check "the tab shows it" wait_for 10 position_shown 500
ain_do set FocuserSteps 200
ain_do press FocuserOut
check "a move out moves it out by the steps" wait_for 15 focuser_at 700
check "the tab shows it" wait_for 10 position_shown 700
ain_do set FocuserSteps 300
ain_do press FocuserIn
check "a move in moves it in by the steps" wait_for 15 focuser_at 400
ain_do set FocuserPosition 15000
ain_do press FocuserGoto
check "a long move starts" wait_for 10 focuser_moving
ain_do press FocuserGoto
check "the go to button stops a move" wait_for 10 focuser_stopped_before 15000
check "the tab shows where it stopped" wait_for 10 position_shown "$(prop_value "$FOCUSER.FOCUSER_POSITION" POSITION | cut -d. -f1)"
ain_do set FocuserPosition 0
ain_do press FocuserGoto
check "back at the start, in focus" wait_for 30 focuser_at 0
check "the simulator is in focus there" in_focus 0

section "the settings reach the agent"
ain_do tab Settings
check "the estimators are offered" shows FocuserEstimatorSelect "U-Curve (HFD) | Iterative (HFD/Peak) | Iterative (RMS/contrast) | Iterative (Bahtinov)"
ain_do pick FocuserEstimatorSelect "Iterative (HFD/Peak)"
check "the iterative estimator" wait_for 10 agent_is AGENT_IMAGER_FOCUS_ESTIMATOR HFD_PEAK ON
check "shows its steps" wait_for 10 shows FocuserInitialStep "visible=1"
check "and not those of the U-curve" hidden FocuserUcurveStep
check "labeled as steps" shows FocuserInitialStepLabel "text=Initial step:"
check "the HFD is shown" on_statistics FocuserHfdFrame "visible=1"
check "the graph shows the HFD" shows FocuserGraphLabel "text=Focus HFD (px):"
ain_do pick FocuserEstimatorSelect "Iterative (RMS/contrast)"
check "the contrast estimator" wait_for 10 agent_is AGENT_IMAGER_FOCUS_ESTIMATOR RMS_CONTRAST ON
check "shows the contrast" wait_for 10 on_statistics FocuserContrastFrame "visible=1"
check "and not the HFD" on_statistics FocuserHfdFrame "visible=0"
check "the graph shows the contrast" shows FocuserGraphLabel "text=RMS Contrast (x100):"
ain_do pick FocuserEstimatorSelect "Iterative (Bahtinov)"
check "the Bahtinov estimator" wait_for 10 agent_is AGENT_IMAGER_FOCUS_ESTIMATOR BAHTINOV ON
check "shows the Bahtinov error" wait_for 10 on_statistics FocuserBahtinovFrame "visible=1"
check "the graph shows it" shows FocuserGraphLabel "text=Bahtinov error (px):"
ain_do pick FocuserEstimatorSelect "U-Curve (HFD)"
check "the U-curve estimator" wait_for 10 agent_is AGENT_IMAGER_FOCUS_ESTIMATOR U_CURVE ON
check "shows its samples" wait_for 10 shows FocuserUcurveSamples "visible=1"
check "and its step" shows FocuserUcurveStep "visible=1"
check "and not the iterative steps" hidden FocuserInitialStep
check "labeled as samples" shows FocuserFinalStepLabel "text=Samples:"
check "the HFD is shown again" on_statistics FocuserHfdFrame "visible=1"

ain_do set FocuserBacklash 30
check "backlash" wait_for 10 agent_is AGENT_IMAGER_FOCUS BACKLASH 30
ain_do set FocuserBacklash 0
check "backlash back to none" wait_for 10 agent_is AGENT_IMAGER_FOCUS BACKLASH 0
ain_do set FocuserBacklashOvershoot 2
check "backlash overshoot" wait_for 10 agent_is AGENT_IMAGER_FOCUS BACKLASH_OVERSHOOT_FACTOR 2
ain_do set FocuserBacklashOvershoot 1
check "backlash overshoot back to none" wait_for 10 agent_is AGENT_IMAGER_FOCUS BACKLASH_OVERSHOOT_FACTOR 1
ain_do set FocuserStarRadius 10
check "selection radius" wait_for 10 agent_is AGENT_IMAGER_SELECTION RADIUS 10
ain_do set FocuserStarCount 2
check "star count" wait_for 10 agent_is AGENT_IMAGER_SELECTION COUNT 2
ain_do set FocuserStarCount 1
check "star count back to one" wait_for 10 agent_is AGENT_IMAGER_SELECTION COUNT 1
ain_do set FocuserStarX 120
ain_do set FocuserStarY 90
check "a star selected by its coordinates" wait_for 10 agent_is AGENT_IMAGER_SELECTION X 120
check "both of them" wait_for 10 agent_is AGENT_IMAGER_SELECTION Y 90
ain_do press FocuserClearSelection
check "Clear star selection clears it" wait_for 10 agent_is AGENT_IMAGER_SELECTION X 0
check "both coordinates" wait_for 10 agent_is AGENT_IMAGER_SELECTION Y 0
check "and the tab" wait_for 10 value_is FocuserStarX 0

ain_do tab Misc
ain_do pick FocuserSubframeSelect "10 radii"
check "a subframe of 10 radii" wait_for 10 agent_is AGENT_IMAGER_SELECTION SUBFRAME 5
ain_do pick FocuserSubframeSelect "20 radii"
check "a subframe of 20 radii" wait_for 10 agent_is AGENT_IMAGER_SELECTION SUBFRAME 10
ain_do pick FocuserSubframeSelect Off
check "no subframe" wait_for 10 agent_is AGENT_IMAGER_SELECTION SUBFRAME 0
check "on a failure the focuser returns" shows FocuserFailReturn "checked=1"
ain_do toggle FocuserFailReturn off
check "a failure stops it where it is" wait_for 10 agent_is AGENT_IMAGER_FOCUS_FAILURE STOP ON
ain_do toggle FocuserFailReturn on
check "it returns again" wait_for 10 agent_is AGENT_IMAGER_FOCUS_FAILURE RESTORE ON
ain_do set FocuserCompensationSteps 7
check "temperature compensation steps" wait_for 10 agent_is FOCUSER_COMPENSATION COMPENSATION 7
check "reach the focuser" wait_for 10 prop_is "$FOCUSER.FOCUSER_COMPENSATION" COMPENSATION 7
ain_do toggle FocuserAutoCompensation on
check "automatic compensation" wait_for 10 prop_is "$FOCUSER.FOCUSER_MODE" AUTOMATIC ON
check "the tab shows it" wait_for 10 shows FocuserAutoCompensation "checked=1"
ain_do toggle FocuserAutoCompensation off
check "manual focus again" wait_for 10 prop_is "$FOCUSER.FOCUSER_MODE" MANUAL ON
check "the tab shows it" wait_for 10 shows FocuserAutoCompensation "checked=0"
ain_do set FocuserCompensationSteps 0

section "the changes of the agent reach the tab"
prop_set "$AGENT.AGENT_IMAGER_FOCUS.BACKLASH=40"
check "backlash" wait_for 10 value_is FocuserBacklash 40
prop_set "$AGENT.AGENT_IMAGER_FOCUS.U_CURVE_SAMPLES=12"
check "U-curve samples" wait_for 10 value_is FocuserUcurveSamples 12
prop_set "$AGENT.AGENT_IMAGER_FOCUS_ESTIMATOR.HFD_PEAK=ON"
check "estimator" wait_for 10 shows FocuserEstimatorSelect "current='Iterative (HFD/Peak)'"
ain_do tab Settings
check "with its steps" wait_for 10 shows FocuserInitialStep "visible=1"
ain_do tab Misc
prop_set "$AGENT.AGENT_IMAGER_SELECTION.RADIUS=14"
check "selection radius" wait_for 10 value_is FocuserStarRadius 14
prop_set "$AGENT.AGENT_IMAGER_FOCUS_FAILURE.STOP=ON"
check "on a failure" wait_for 10 shows FocuserFailReturn "checked=0"
prop_set "$AGENT.AGENT_IMAGER_FOCUS_FAILURE.RESTORE=ON"
prop_set "$FOCUSER.FOCUSER_MODE.AUTOMATIC=ON"
check "automatic compensation of the focuser" wait_for 10 shows FocuserAutoCompensation "checked=1"
prop_set "$FOCUSER.FOCUSER_MODE.MANUAL=ON"
check "and manual" wait_for 10 shows FocuserAutoCompensation "checked=0"
ain_do set FocuserBacklash 0
ain_do set FocuserStarRadius 12
check "the settings are back for the runs" wait_for 10 agent_is AGENT_IMAGER_FOCUS BACKLASH 0

section "a star"
# the agent finds the stars of the picture of the simulator, the third is bright and not saturated
ain_do tab Settings
prop_set "$AGENT.AGENT_IMAGER_STARS.REFRESH=ON"
check "the agent finds stars" wait_for 30 stars_found 2
prop_set "$AGENT.AGENT_IMAGER_STARS.2=ON"
check "the agent selects one" wait_for 10 agent_has_star
star_x=$(prop_value "$AGENT.AGENT_IMAGER_SELECTION" X)
star_y=$(prop_value "$AGENT.AGENT_IMAGER_SELECTION" Y)
check "the tab shows the star the agent selected" wait_for 10 star_shown "$star_x" "$star_y"
ain_do press FocuserClearSelection
check "Clear star selection clears it" wait_for 10 agent_star_at 0 0
check "and the tab" wait_for 10 star_shown 0 0
ain_do set FocuserStarX "$star_x"
ain_do set FocuserStarY "$star_y"
check "the star typed in is selected in the agent" wait_for 10 agent_star_at "$star_x" "$star_y"

section "preview"
ain_do tab Statistics
ain_do set FocuserExposure 5
ain_do press FocuserPreview
check "Preview takes an exposure" wait_for 10 equals "$(state_of "$AGENT.CCD_EXPOSURE")" BUSY
check "Focus can not be clicked during it" wait_for 10 shows FocuserFocus "enabled=0"
ain_do press FocuserPreview
check "a second click aborts it" wait_for 10 equals "$(state_of "$AGENT.CCD_EXPOSURE")" ALERT
check "Focus can be clicked again" wait_for 10 shows FocuserFocus "enabled=1"
ain_do set FocuserExposure 0.5
ain_do press FocuserPreview
check "the preview comes" wait_for 20 image_shown
check "the exposure ends" wait_for 10 equals "$(state_of "$AGENT.CCD_EXPOSURE")" OK

section "focusing loop"
ain_do pick FocuserModeSelect Manual
ain_do press FocuserFocus
check "Focus in the manual mode starts the loop" wait_for 10 agent_is AGENT_START_PROCESS PREVIEW ON
check "the agent runs it" wait_for 10 process_is BUSY
check "the exposure time of the tab is used" agent_is AGENT_IMAGER_BATCH EXPOSURE 0.5
check "Preview can not be clicked during it" wait_for 10 shows FocuserPreview "enabled=0"
check "frames come" wait_for 60 frames_above 2
check "the tab shows the HFD" wait_for 10 hfd_shown
check "and the progress" progress_running
ain_do press FocuserFocus
check "a second click on Focus stops it" wait_for 15 idle
check "Preview can be clicked again" wait_for 10 shows FocuserPreview "enabled=1"

section "autofocus"
ain_do tab Settings
ain_do pick FocuserEstimatorSelect "Iterative (HFD/Peak)"
check "iterative" wait_for 10 agent_is AGENT_IMAGER_FOCUS_ESTIMATOR HFD_PEAK ON
ain_do set FocuserInitialStep 20
ain_do set FocuserFinalStep 5
ain_do set FocuserStack 1
ain_do set FocuserPosition 150
ain_do press FocuserGoto
check "the focuser is moved out of focus" wait_for 15 focuser_at 150
check "the simulator is out of focus" out_of_focus 100
ain_do tab Statistics
ain_do pick FocuserModeSelect Auto
ain_do press FocuserFocus
check "Focus in the auto mode starts autofocus" wait_for 10 agent_is AGENT_START_PROCESS FOCUSING ON
check "the steps of the tab are used" agent_is AGENT_IMAGER_FOCUS ITERATIVE_INITIAL 20
check "the final step too" agent_is AGENT_IMAGER_FOCUS ITERATIVE_FINAL 5
check "and the stacking" agent_is AGENT_IMAGER_FOCUS STACK 1
check "autofocus ends" wait_for 300 idle
check "it succeeds" process_is OK
check "the simulator is in focus" in_focus 25
check "the tab shows it is complete" wait_for 10 shows FocuserProgress "text=Focusing: Complete"

section "abort"
ain_do set FocuserPosition 150
ain_do press FocuserGoto
check "out of focus again" wait_for 15 focuser_at 150
ain_do press FocuserFocus
check "autofocus starts again" wait_for 10 process_is BUSY
ain_do press FocuserAbort
check "Abort stops it, unfinished" wait_for 15 stopped_unfinished
check "the tab shows it stopped" wait_for 10 shows FocuserProgress "text=Focusing: Stopped"
ain_do pick FocuserModeSelect Manual

stop_ain
stop_server
finish_case
