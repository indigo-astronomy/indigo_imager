# The Telescope tab: the mount, the rotator, the dome and the GPS of the simulators are selected in the Mount
# Agent, the site, goto, sync, abort, the moves, the rates, tracking, home and park reach the mount, the object
# search fills the coordinates, custom objects are added and removed, the rotator and the dome move, the polar
# alignment settings reach the solver agent. Solving itself is left to the solver cases.

AGENT="Mount Agent"
MOUNT="Mount Simulator"
ROTATOR="Field Rotator Simulator"
DOME="Dome Simulator"
GPS="GPS Simulator"
SOLVER="Platesolver Agent"

mount_at() {	# ra hours, dec degrees: the mount points there and has stopped
	[ "$(state_of "$MOUNT.MOUNT_EQUATORIAL_COORDINATES")" = OK ] &&
		prop_is "$MOUNT.MOUNT_EQUATORIAL_COORDINATES" RA "$1" 0.02 &&
		prop_is "$MOUNT.MOUNT_EQUATORIAL_COORDINATES" DEC "$2" 0.1
}

mount_stopped_away_from() {	# ra hours: the mount stopped before it reached the RA
	[ "$(state_of "$MOUNT.MOUNT_EQUATORIAL_COORDINATES")" != BUSY ] && ! prop_is "$MOUNT.MOUNT_EQUATORIAL_COORDINATES" RA "$1" 0.5
}

shows_not() {	# name, text: the widget is there and does not show the text
	local line
	line=$(shown "$1")
	[ -n "$line" ] && ! grep -qF -- "$2" <<< "$line"
}

label_not_zero() {	# name: a label shows a value other than zero
	shown "$1" | grep -qE "text=.*[1-9]"
}

list_count_is() {	# name, count: items in a named list
	shows "$1" "count=$2 "
}

list_has_items() {
	shown "$1" | grep -qvE "count=0 "
}

text_starts() {	# name, text: a named text field starts with the text
	shown "$1" | grep -qF "text=$2"
}

at_home() {	# the homing ended, the simulator stops tracking at home
	[ "$(state_of "$MOUNT.MOUNT_HOME")" = OK ] && prop_is "$MOUNT.MOUNT_TRACKING" OFF ON
}

rotator_at() {	# degrees
	[ "$(state_of "$ROTATOR.ROTATOR_POSITION")" = OK ] && prop_is "$ROTATOR.ROTATOR_POSITION" POSITION "$1" 0.1
}

dome_at() {	# degrees
	[ "$(state_of "$DOME.DOME_HORIZONTAL_COORDINATES")" = OK ] && prop_is "$DOME.DOME_HORIZONTAL_COORDINATES" AZ "$1" 0.5
}

services local:$PORT
make_config
set_saved_agent 1
start_server indigo_mount_simulator indigo_rotator_simulator indigo_dome_simulator indigo_gps_simulator indigo_agent_platesolver
start_ain
check "AIN loads the mount agent" wait_for 30 agent_present "$AGENT"
ain_do tab Telescope

section "the devices are selected in the agent"
check "the agent is selected" wait_for 10 shows TelescopeAgentSelect "current='$AGENT @ local'"
ain_do pick TelescopeMountSelect "$MOUNT"
check "a mount picked is selected" wait_for 10 prop_is "$AGENT.FILTER_MOUNT_LIST" "$MOUNT" ON
check "the tab can control it then" wait_for 10 shows TelescopeTrack "enabled=1"
ain_do tab Rotator
ain_do pick TelescopeRotatorSelect "$ROTATOR"
check "a rotator picked is selected" wait_for 10 prop_is "$AGENT.FILTER_ROTATOR_LIST" "$ROTATOR" ON
ain_do tab Dome
ain_do pick TelescopeDomeSelect "$DOME"
check "a dome picked is selected" wait_for 10 prop_is "$AGENT.FILTER_DOME_LIST" "$DOME" ON
ain_do tab GPS
ain_do pick TelescopeGpsSelect "$GPS"
check "a GPS picked is selected" wait_for 10 prop_is "$AGENT.FILTER_GPS_LIST" "$GPS" ON

section "the site"
check "the GPS tab shows the fix of the GPS" wait_for 30 shows_not TelescopeGpsStatus "text=Unknown"
check "and its position" wait_for 10 label_not_zero TelescopeGpsLatitude
ain_do tab Site
ain_do pick TelescopeCoordSourceSelect "Use GPS coordinates"
check "the GPS as the source of the site" wait_for 10 prop_is "$AGENT.AGENT_SITE_DATA_SOURCE" GPS ON
ain_do pick TelescopeCoordSourceSelect "Use agent coordinates"
check "the agent as the source of the site" wait_for 10 prop_is "$AGENT.AGENT_SITE_DATA_SOURCE" HOST ON
ain_do set TelescopeLatInput "42:40:00"
ain_do set TelescopeLonInput "23:20:00"
ain_do press TelescopeSetSite
check "Set sends the latitude to the agent" wait_for 10 prop_is "$AGENT.GEOGRAPHIC_COORDINATES" LATITUDE 42.6667 0.001
check "and the longitude" prop_is "$AGENT.GEOGRAPHIC_COORDINATES" LONGITUDE 23.3333 0.001
check "the tab shows the site of the agent" wait_for 10 shows TelescopeLatitude "42°"
ain_do toggle TelescopeSyncTime off
check "the mount time is not kept synchronized" wait_for 10 prop_is "$AGENT.AGENT_SET_HOST_TIME" MOUNT OFF
ain_do toggle TelescopeSyncTime on
check "the mount time is kept synchronized" wait_for 10 prop_is "$AGENT.AGENT_SET_HOST_TIME" MOUNT ON

section "the mount"
ain_do tab Main
if [ "$(prop_value "$MOUNT.MOUNT_PARK" PARKED)" = ON ]; then
	ain_do toggle TelescopePark off
fi
check "the mount is unparked" wait_for 15 prop_is "$MOUNT.MOUNT_PARK" UNPARKED ON
ain_do toggle TelescopeTrack on
check "tracking on" wait_for 10 prop_is "$MOUNT.MOUNT_TRACKING" ON ON
ain_do toggle TelescopeTrack off
check "tracking off" wait_for 10 prop_is "$MOUNT.MOUNT_TRACKING" OFF ON
ain_do toggle TelescopeTrack on
for rate in Guide:GUIDE Center:CENTERING Find:FIND Max:MAX; do
	ain_do toggle "Telescope${rate%%:*}Rate" on
	check "the ${rate%%:*} rate" wait_for 10 prop_is "$MOUNT.MOUNT_SLEW_RATE" "${rate##*:}" ON
done
ain_do type TelescopeRaInput "12:00:00"
ain_do type TelescopeDecInput "80:00:00"
ain_do press TelescopeGoto
check "the mount slews to it" wait_for 60 mount_at 12 80
check "the tab shows where the mount points" wait_for 10 label_not_zero TelescopeAltLabel
check "and the sidereal time" label_not_zero TelescopeLstLabel
ain_do type TelescopeDecInput "70:00:00"
ain_do press TelescopeSync
check "Sync makes the mount take the coordinates" wait_for 15 mount_at 12 70
ain_do type TelescopeRaInput "0:00:00"
ain_do press TelescopeGoto
check "a long goto starts" wait_for 10 equals "$(state_of "$MOUNT.MOUNT_EQUATORIAL_COORDINATES")" BUSY
ain_do press TelescopeAbort
check "Abort stops it on the way" wait_for 10 mount_stopped_away_from 0
ain_do toggle TelescopeGuideRate on
ain_do hold TelescopeMoveNorth
check "holding N moves the mount north" wait_for 10 prop_is "$MOUNT.MOUNT_MOTION_DEC" NORTH ON
ain_do release TelescopeMoveNorth
check "letting it go stops it" wait_for 10 prop_is "$MOUNT.MOUNT_MOTION_DEC" NORTH OFF
ain_do hold TelescopeMoveSouth
check "holding S moves it south" wait_for 10 prop_is "$MOUNT.MOUNT_MOTION_DEC" SOUTH ON
ain_do release TelescopeMoveSouth
check "letting it go stops it" wait_for 10 prop_is "$MOUNT.MOUNT_MOTION_DEC" SOUTH OFF
ain_do hold TelescopeMoveEast
check "holding E moves it east" wait_for 10 prop_is "$MOUNT.MOUNT_MOTION_RA" EAST ON
ain_do release TelescopeMoveEast
check "letting it go stops it" wait_for 10 prop_is "$MOUNT.MOUNT_MOTION_RA" EAST OFF
ain_do hold TelescopeMoveWest
check "holding W moves it west" wait_for 10 prop_is "$MOUNT.MOUNT_MOTION_RA" WEST ON
ain_do press TelescopeMoveStop
check "the stop button between them stops it" wait_for 10 prop_is "$MOUNT.MOUNT_MOTION_RA" WEST OFF
ain_do release TelescopeMoveWest

section "objects"
ain_do tab Object
ain_do type TelescopeObjectSearchLine M31
check "a search lists the objects" wait_for 10 list_has_items TelescopeObjectList
ain_do select TelescopeObjectList "M31"
check "a clicked object fills the coordinates" wait_for 10 text_starts TelescopeRaInput "0:42:"
check "both of them" text_starts TelescopeDecInput "41:"
ain_do type TelescopeObjectSearchLine Vega
ain_do enter TelescopeObjectSearchLine
check "Enter takes the first object found" wait_for 10 text_starts TelescopeRaInput "18:36:"
ain_do press TelescopeAddObject
check "the button opens the custom object dialog" wait_for 10 shows CustomObjectName "visible=1"
ain_do set CustomObjectName "Test Target"
ain_do set CustomObjectRa "10:00:00"
ain_do set CustomObjectDec "20:00:00"
ain_do set CustomObjectDescription "a custom object"
ain_do press CustomObjectAdd
check "the object is added" wait_for 10 log_has "Object 'Test Target' added to custom database"
ain_do press CustomObjectClose
ain_do type TelescopeObjectSearchLine "Test Tar"
check "the search finds it" wait_for 10 list_count_is TelescopeObjectList 1
ain_do select TelescopeObjectList "Test Target"
check "its coordinates fill the fields" wait_for 10 text_starts TelescopeRaInput "10:00:"
ain_do type TelescopeObjectSearchLine M3
check "a search finds the catalog objects" wait_for 10 list_has_items TelescopeObjectList
ain_do toggle TelescopeCustomObjectsOnly on
check "but not with Custom objects only" wait_for 10 list_count_is TelescopeObjectList 0
ain_do type TelescopeObjectSearchLine Test
check "which lists the custom objects" wait_for 10 list_count_is TelescopeObjectList 1
ain_do toggle TelescopeCustomObjectsOnly off
ain_do type TelescopeObjectSearchLine M31
ain_do select TelescopeObjectList "M31"
ain_do press TelescopeRemoveObject
check "a catalog object can not be removed" wait_for 10 log_has "Only objects in custom database can be removed"
ain_do type TelescopeObjectSearchLine "Test Tar"
ain_do select TelescopeObjectList "Test Target"
ain_do answer No
ain_do press TelescopeRemoveObject
check "Remove asks first" bash -c "grep '^QUESTION' '$CASE_DIR/ain.out' | tail -1 | grep -qF 'Test Target'"
check "No keeps the object" list_count_is TelescopeObjectList 1
ain_do answer Yes
ain_do press TelescopeRemoveObject
check "Yes removes it" wait_for 10 log_has "Object 'Test Target' removed"
ain_do type TelescopeObjectSearchLine "Test Tar"
check "the search does not find it any more" wait_for 10 list_count_is TelescopeObjectList 0

section "the rotator"
ain_do tab Rotator
check "the tab can control it" wait_for 10 shows TelescopeRotatorReverse "enabled=1"
ain_do set TelescopeRotatorPosition 30
ain_do press TelescopeRotatorGoto
check "Goto turns the rotator to the position" wait_for 60 rotator_at 30
check "the tab shows the position" wait_for 10 shows TelescopeRotatorPositionLabel "30.0"
ain_do set TelescopeRotatorPosition 45
ain_do press TelescopeRotatorSync
check "Sync makes the rotator take the position" wait_for 15 rotator_at 45
check "the step of the relative moves is disabled, the simulator has none" shows TelescopeRotatorRelative "enabled=0"
ain_do toggle TelescopeRotatorReverse on
check "the direction reversed" wait_for 10 prop_is "$ROTATOR.ROTATOR_DIRECTION" REVERSED ON
ain_do toggle TelescopeRotatorReverse off
check "the direction normal" wait_for 10 prop_is "$ROTATOR.ROTATOR_DIRECTION" NORMAL ON
ain_do toggle TelescopeRotatorDerotate on
check "derotation is enabled in the agent" wait_for 10 prop_is "$AGENT.AGENT_PROCESS_FEATURES" ENABLE_FIELD_DEROTATION ON
ain_do toggle TelescopeRotatorDerotate off
check "and disabled" wait_for 10 prop_is "$AGENT.AGENT_PROCESS_FEATURES" ENABLE_FIELD_DEROTATION OFF

section "the dome"
ain_do tab Dome
check "the tab can control it" wait_for 10 shows TelescopeDomePark "enabled=1"
# the simulator starts parked, a parked dome does not move
if [ "$(prop_value "$DOME.DOME_PARK" PARKED)" = ON ]; then
	ain_do toggle TelescopeDomePark off
fi
check "the dome is unparked" wait_for 60 prop_is "$DOME.DOME_PARK" UNPARKED ON
ain_do toggle TelescopeDomeShutter on
check "the shutter opens" wait_for 60 prop_is "$DOME.DOME_SHUTTER" OPENED ON
ain_do set TelescopeDomeAz 90
ain_do press TelescopeDomeAzGoto
check "Goto turns the dome to the azimuth" wait_for 120 dome_at 90
check "the tab shows the azimuth" wait_for 10 shows TelescopeDomeAzLabel "90.0"
ain_do set TelescopeDomeAz 100
ain_do press TelescopeDomeAzSync
check "Sync makes the dome take the azimuth" wait_for 15 dome_at 100
ain_do set TelescopeDomeRelative 10
ain_do press TelescopeDomeCw
check "CW turns it by the step" wait_for 60 dome_at 110
ain_do press TelescopeDomeCcw
check "CCW turns it back" wait_for 60 dome_at 100
ain_do toggle TelescopeDomeSlaving on
check "slaving is enabled in the agent" wait_for 10 prop_is "$AGENT.AGENT_PROCESS_FEATURES" ENABLE_DOME_SLAVING ON
ain_do toggle TelescopeDomeSlaving off
check "and disabled" wait_for 10 prop_is "$AGENT.AGENT_PROCESS_FEATURES" ENABLE_DOME_SLAVING OFF
ain_do toggle TelescopeDomeShutter off
check "the shutter closes" wait_for 60 prop_is "$DOME.DOME_SHUTTER" CLOSED ON
ain_do toggle TelescopeDomePark on
check "the dome parks" wait_for 120 prop_is "$DOME.DOME_PARK" PARKED ON

section "polar alignment settings"
check "the solver agent is loaded" wait_for 30 agent_present "$SOLVER"
ain_do tab "Polar align"
ain_do set TelescopeSolverExposure3 2
check "the exposure reaches the solver agent" wait_for 10 prop_is "$SOLVER.AGENT_PLATESOLVER_PA_SETTINGS" EXPOSURE 2
ain_do set TelescopePaMoveHa 25
check "the hour angle move" wait_for 10 prop_is "$SOLVER.AGENT_PLATESOLVER_PA_SETTINGS" HA_MOVE 25
ain_do toggle TelescopePaRefraction on
check "the refraction compensation" wait_for 10 prop_is "$SOLVER.AGENT_PLATESOLVER_PA_SETTINGS" COMPENSATE_REFRACTION 1

section "home and park"
ain_do tab Main
ain_do toggle TelescopeHome on
check "Go home sends the mount home, where it stops tracking" wait_for 60 at_home
ain_do toggle TelescopePark on
check "Park parks the mount" wait_for 60 prop_is "$MOUNT.MOUNT_PARK" PARKED ON

stop_ain
stop_server
finish_case
