# The Projects tab and the project time accounting with the real Scheduler Agent: the semesters, the projects and
# their hours, refused values, a charged run, the deferred tasks, an adjustment, another client, and the agent going away.

AGENT="Scheduler Agent"
ACC="$AGENT.AGENT_SCHEDULER"

table() {	# name: the TABLE lines of a new look at a table
	ain_do table "$1"
	tac "$CASE_DIR/ain.out" | sed "/^TABLE $1 columns /q" | tac | grep "^TABLE $1 " | sed "s/^TABLE $1 //"
}
table_has() {	# name, text: a line of the table contains the text
	table "$1" | grep -qF -- "$2"
}
table_lacks() {
	! table_has "$1" "$2"
}
table_match() {	# name, extended regular expression
	table "$1" | grep -qE -- "$2"
}
rows() {	# name: the first column of the rows, in their order
	table "$1" | sed -n 's/^row \([^ ]*\) .*/\1/p' | paste -sd' '
}
rows_are() {
	equals "$(rows "$1")" "$2"
}
tip_has() {	# name row column, text
	ain_do table_tip "$1"
	grep '^TABLE_TIP' "$CASE_DIR/ain.out" | tail -1 | grep -qF -- "$2"
}
sched() {	# the SCHED lines of a new dump
	ain_do sched_dump
	tac "$CASE_DIR/ain.out" | sed '/^SCHED_DUMP/q' | tac | grep '^SCHED '
}
sched_has() {
	sched | grep -qF -- "$1"
}
sched_lacks() {
	! sched_has "$1"
}
sched_match() {
	sched | grep -qE -- "$1"
}
menu_has() {	# text: an item of the open context menu
	ain_do popup_items
	grep '^POPUP_ITEMS' "$CASE_DIR/ain.out" | tail -1 | grep -qF -- "$1"
}
question_is() {	# text: the last question of AIN contains it
	grep '^QUESTION' "$CASE_DIR/ain.out" | tail -1 | grep -qF -- "$1"
}
closed() {	# name: there is no such widget any more
	ain_do widget "$1"
	grep -E "^(WIDGET|ERROR no widget) $1( |$)" "$CASE_DIR/ain.out" | tail -1 | grep -q '^ERROR'
}
no_text() {	# name: the label is there and empty
	shown "$1" | grep -qE "text=$"
}
iso() {	# a time of date
	date -u -d "$1" +%Y-%m-%dT%H:%M:%SZ
}
task_file() {	# name, project line, seconds
	cat > "$CASE_DIR/$1.task" <<EOF
// @task     $1
$2
// @duration 1

var sequence = new Sequence(scheduler_task.name);
sequence.wait($3);
sequence.start();
EOF
	ain_do sched_click New
	ain_do sched_open "$CASE_DIR/$1.task"
	ain_do sched_click Submit
	wait_for 10 log_has "'$1' added"
}

services local:$PORT
make_config
set_saved_scheduler 1
start_server indigo_agent_scripting indigo_agent_imager indigo_agent_mount indigo_agent_scheduler
start_ain
wait_for 30 agent_present "$AGENT"
ain_do resize 1400 900
ain_do tab Scheduler

section "the Projects tab without accounting"
check "it is between the night plan and the history" wait_for 15 sched_has "SCHED TabNames Tasks, Night plan, Projects, History, Hooks, Settings"
ain_do tab Projects
check "the accounting is off" shows SchedulerAccounting "checked=0"
check "it says there are no projects" shows SchedulerProjectsHint "There are no projects"
check "New can be pressed" shows SchedulerProjectNew enabled=1
for button in Edit Adjust Delete; do check "$button needs a selected project" shows "SchedulerProject$button" enabled=0; done

section "a semester and projects"
start=$(iso '60 days ago 00:00') end=$(iso '60 days 23:59:59') next_start=$(iso '61 days 00:00')
ain_do press SchedulerShowHours
check "the window opens" shows SchedulerHoursWindow visible=1
ain_do press SchedulerSemesterNew
check "the first semester has no name yet" shows SchedulerDialogAccept enabled=0
ain_do type SchedulerSemesterName NOW
ain_do set SchedulerSemesterStart "$start"
ain_do set SchedulerSemesterEnd "$end"
ain_do press SchedulerDialogAccept
check "the agent has it" wait_for 10 prop_is "${ACC}_CURRENT_SEMESTER" NAME '"NOW"'
check "with its times" prop_is "${ACC}_SEMESTER_NOW" START "\"$start\""
check "the dialog is closed" wait_for 5 closed SchedulerSemesterDialog
check "the strip has it" wait_for 5 shows SchedulerSemester "Semester NOW"
check "nothing over the chart while the accounting is off" no_text SchedulerCurrentSemester
ain_do press SchedulerSemesterNew
ain_do type SchedulerSemesterName CLASH
ain_do set SchedulerSemesterStart "$(iso '1 day')"
ain_do set SchedulerSemesterEnd "$(iso '90 days')"
ain_do press SchedulerDialogAccept
check "the agent refuses one that overlaps, the dialog says why" wait_for 10 shows SchedulerDialogError "overlap"
ain_do press SchedulerDialogCancel
check "Cancel closes it" wait_for 5 closed SchedulerSemesterDialog
for project in "GAL-1 Nearby galaxies" "COMET-2 Comets" "VAR-3 Variable stars"; do
	ain_do press SchedulerProjectNew
	ain_do type SchedulerProjectId "${project%% *}"
	ain_do type SchedulerProjectTitle "${project#* }"
	ain_do press SchedulerDialogAccept
	check "project ${project%% *} is added" wait_for 10 table_has SchedulerHours "row ${project%% *} | ${project#* } |"
	wait_for 5 closed SchedulerProjectDialog
done
ain_do press SchedulerProjectNew
ain_do type SchedulerProjectId gal-1
check "an ID that is used, in any case, can not be added" shows SchedulerDialogAccept enabled=0
ain_do press SchedulerDialogCancel

section "hours typed in the tables"
ain_do table_edit SchedulerHours GAL-1 NOW 12h30
check "hours and minutes reach the agent as a number" wait_for 10 prop_is "${ACC}_PROJECT_GAL-1" NOW '"12.5"'
check "the cell shows them" wait_for 5 table_match SchedulerHours '^row GAL-1 \| Nearby galaxies \| 12h30$'
check "the total too" table_match SchedulerHours '^row Total \|.*\| 12h30$'
ain_do table_edit SchedulerHours COMET-2 NOW lots
check "a value that is no time is refused at once, in the cell" table_match SchedulerHours '^row COMET-2 \| Comets \| lots\[refused\]$'
check "and is not sent" log_lacks "COMET-2' rejected"
ain_do table_edit SchedulerHours COMET-2 NOW 2
check "the next one is taken" wait_for 10 table_match SchedulerHours '^row COMET-2 \| Comets \| 2h00$'
ain_do press SchedulerHoursClose
check "Close closes the window" wait_for 5 closed SchedulerHoursWindow
ain_do table_edit SchedulerProjects VAR-3 Hours 30
check "the Projects tab has the same cell" wait_for 10 table_match SchedulerProjects '^row VAR-3 \| Variable stars \| 0 \| 30h00 \| 0h00 \| 0h00 \| 30h00 \|'
check "the total of all" wait_for 5 table_match SchedulerProjects '^row Total \|[^|]*\|[^|]*\| 44h30 '
ain_do table_edit SchedulerProjects VAR-3 Hours
check "an empty cell takes the hours away" wait_for 10 table_match SchedulerProjects '^row VAR-3 \| Variable stars \|[^|]*\| – '

section "the order and the filter"
check "by ID" rows_are SchedulerProjects "COMET-2 GAL-1 VAR-3 Total"
ain_do table_sort SchedulerProjects Hours
check "by hours, the total last" rows_are SchedulerProjects "VAR-3 COMET-2 GAL-1 Total"
ain_do table_sort SchedulerProjects Hours
check "the other way, the total last" rows_are SchedulerProjects "GAL-1 COMET-2 VAR-3 Total"
ain_do table_sort SchedulerProjects Project
ain_do type SchedulerProjectsFilter galax
check "the filter finds a title" rows_are SchedulerProjects "GAL-1 Total"
check "the total is of what is shown" table_match SchedulerProjects '^row Total of 1 of 3 \|  \|[^|]*\| 12h30 '
ain_do type SchedulerProjectsFilter ""

section "the tasks of the projects"
ain_do toggle SchedulerAccounting on
check "the accounting is on in the agent" wait_for 10 prop_is "${ACC}_ACCOUNTING" ENABLED ON
check "and in the tab" wait_for 5 shows SchedulerAccounting "checked=1"
check "the current semester is over the chart" wait_for 5 shows SchedulerCurrentSemester "Semester NOW, "
ain_do tab Tasks
task_file Galaxy "// @project gal-1" 5
task_file Comet "// @project COMET-2" 5
task_file Stray "// @project NOVA-9" 5
task_file Stars "// @project VAR-3" 5
ain_do tab Tasks
check "the tasks have a group for those the accounting holds back" wait_for 15 sched_match "SchedulerTasksGroup Deferred by accounting"
check "a project that is not known defers its task" wait_for 10 sched_match "SchedulerTasks #[0-9]+ \| Stray \| DEFERRED .*NOVA-9' is not known"
check "a project without hours too" wait_for 10 sched_match "SchedulerTasks #[0-9]+ \| Stars \| DEFERRED "
check "the project counts its tasks in any case" wait_for 10 table_match SchedulerProjects '^row GAL-1 .*\| 1 \|'
ain_do sched_edit Stray
ain_do sched_page Scheduling
check "the editor shows that its project is not known" wait_for 5 shows TaskField_project_warning "visible=1"
check "it says so" shows TaskField_project_warning "Unknown project"
ain_do sched_click "Project ID"
check "without a project it is required" shows TaskField_project_warning "Project ID is required"
ain_do sched_click "Project ID"
ain_do shot "$CASE_DIR/unknown.png"
ain_do sched_form_set project 0 GAL-1
check "the project field is shown" shows TaskField_project_0 "visible=1"
check "a known project has no warning" hidden TaskField_project_warning
ain_do sched_click Submit
check "the task gets its project" wait_for 10 sched_match "SchedulerTasks #[0-9]+ \\| Stray \\| .*\\| GAL-1"
ain_do sched_form_set project 0 NOVA-9
ain_do sched_click Submit
check "any other text is accepted too" wait_for 10 sched_match "SchedulerTasks #[0-9]+ \\| Stray \\| DEFERRED .*NOVA-9' is not known"
ain_do tab Tasks
ain_do sched_menu Galaxy
check "the menu of a task leads to its project" menu_has "Show project gal-1"
ain_do popup_pick Show project gal-1
check "it selects it in the Projects tab" wait_for 5 table_has SchedulerProjects "selected GAL-1"
check "the tab is shown" sched_has "SCHED CurrentTab Projects"
ain_do press SchedulerShowTasks
check "Show tasks shows only its tasks" wait_for 5 sched_has "SCHED SchedulerTasksHidden Comet"
check "in the Tasks tab" sched_has "SCHED CurrentTab Tasks"
ain_do sched_tasks_filter
ain_do sched_menu Stars
check "the menu of a task without hours gives them" menu_has "Give hours to VAR-3..."
ain_do popup_pick Give hours to VAR-3...
check "the cell of its hours is open" wait_for 5 table_has SchedulerProjects "editor VAR-3"
ain_do table_edit SchedulerProjects VAR-3 Hours 0.001
check "the hours are given" wait_for 10 table_match SchedulerProjects '^row VAR-3 \| Variable stars \|[^|]*\| 0h00 '
ain_do tab Tasks
check "its task is not deferred any more" wait_for 10 sched_match "SchedulerTasks #[0-9]+ \| Stars \| (UNPLANNED|PLANNED|QUEUED) "

section "a run is charged"
ain_do sched_click Start
check "the scheduler runs the tasks it may and stops" wait_for 90 log_has "deferred by accounting, the scheduler stopped"
check "the run of the project is in the history with its charge" sched_match 'SchedulerHistory .*#[0-9]+\.1 \| Stars \| task .*SUCCEEDED .*\| VAR-3 \| 0h00'
check "the hours of the project are used up" wait_for 10 log_has "Project 'VAR-3' hours exhausted in semester 'NOW'"
check "the task of the unknown project did not start" sched_lacks "| Stray | task"
ain_do tab Projects
ain_do table_select SchedulerProjects VAR-3
ain_do press SchedulerShowHistory
check "Show history shows only the project" wait_for 5 shows SchedulerHistoryFilter "text=@VAR-3"
check "the other runs are hidden" sched_match "SCHED SchedulerHistoryHidden "
ain_do sched_history_filter

section "an adjustment"
ain_do tab Projects
ain_do table_select SchedulerProjects COMET-2
ain_do press SchedulerProjectAdjust
ain_do pick SchedulerAdjustAction Charge
ain_do type SchedulerAdjustTime 2h30
check "it needs a reason" shows SchedulerDialogAccept enabled=0
ain_do type SchedulerAdjustReason Manual run
check "the result is shown before" shows SchedulerAdjustUsedValue "text=2h30"
check "with the time that will be left" shows SchedulerAdjustLeftValue "text=-0h30"
check "and what it is now" shows SchedulerAdjustLeftBefore "text=now 2h00"
check "it warns that the tasks will be deferred" shows SchedulerAdjustNote "No time will be left"
check "the button says what it does" shows SchedulerDialogAccept "text=Charge checked"
ain_do press SchedulerDialogAccept
check "the project has less than nothing left" wait_for 10 table_match SchedulerProjects '^row COMET-2 \| Comets \|[^|]*\| 2h00 \| 2h30 \| 0h00 \| -0h30 '
check "the history has it" wait_for 10 sched_match 'SchedulerHistory .*adjust.*COMET-2 \| \+2h30 .*Manual run'
wait_for 5 closed SchedulerAdjustDialog
ain_do press SchedulerProjectAdjust
ain_do type SchedulerAdjustTime 9
ain_do type SchedulerAdjustReason Too much
check "no more than the used time can be refunded" shows SchedulerDialogAccept enabled=0
check "the dialog tells why" shows SchedulerAdjustNote "Can not refund more than the used time"
check "the used time does not go below zero" shows SchedulerAdjustUsedValue "text=2h30"
check "it tells how much is too much" shows SchedulerAdjustUsedBefore "text=6h30 too much"
ain_do press SchedulerDialogCancel
ain_do table_edit SchedulerProjects COMET-2 Hours
check "the agent does not clear used hours, the cell keeps the value and its error" wait_for 10 table_match SchedulerProjects '^row COMET-2 \| Comets \|[^|]*\| [^|]*\[refused\]'
check "the tooltip says why" tip_has "SchedulerProjects COMET-2 Hours" "set 0 instead"
ain_do table_edit SchedulerProjects COMET-2 Hours 2
check "the hours are as before" wait_for 10 table_match SchedulerProjects '^row COMET-2 \| Comets \|[^|]*\| 2h00 \|'

section "the next semester"
ain_do press SchedulerShowHours
ain_do press SchedulerSemesterNew
check "it starts after the last one" shows SchedulerSemesterStart "$(LC_ALL=C date -u -d "$next_start" '+%-d %b %Y') 00:00:00"
ain_do type SchedulerSemesterName 2099.1
ain_do pick SchedulerSemesterCopy "NOW (3 projects)"
ain_do press SchedulerDialogAccept
check "the window has its column with the hours copied" wait_for 10 table_match SchedulerHours '^row GAL-1 \| Nearby galaxies \| 12h30 \| 12h30$'
check "the strip has it as the next" wait_for 5 shows SchedulerSemesterNext 2099.1
wait_for 5 closed SchedulerSemesterDialog
ain_do table_edit SchedulerHours GAL-1 2099.1 20
check "its hours can be changed" wait_for 10 table_match SchedulerHours '^row GAL-1 \| Nearby galaxies \| 12h30 \| 20h00$'
ain_do widget_shot SchedulerHoursWindow "$CASE_DIR/hours.png"
ain_do press SchedulerSemesterEdit
ain_do pick SchedulerSemesterEdited 2099.1
ain_do answer No
ain_do press SchedulerSemesterDelete
check "the question names it" question_is "Delete the semester '2099.1'?"
check "with No the agent still has it" test -n "$(item "${ACC}_SEMESTER_2099_1" START)"
ain_do answer Yes
ain_do press SchedulerSemesterDelete
check "Yes deletes its column" wait_for 10 table_match SchedulerHours '^row GAL-1 \| Nearby galaxies \| 12h30$'
ain_do press SchedulerHoursClose

section "another client"
ain_do table_select SchedulerProjects GAL-1
prop_set "${ACC}_ADD_PROJECT.PROJECT=OTHER-7;TITLE=From elsewhere"
check "its project comes" wait_for 10 table_has SchedulerProjects "row OTHER-7 | From elsewhere"
prop_set "${ACC}_PROJECT_GAL-1.NOW=15"
check "so do its hours" wait_for 10 table_match SchedulerProjects '^row GAL-1 \| Nearby galaxies \|[^|]*\| 15h00 '
prop_set "${ACC}_PROJECT_GAL-1.TITLE=Galaxies"
check "and its title" wait_for 10 table_has SchedulerProjects "row GAL-1 | Galaxies |"
check "the selection stays" table_has SchedulerProjects "selected GAL-1"
ain_do table_type SchedulerProjects GAL-1 Hours 4
prop_set "${ACC}_PROJECT_GAL-1.NOW=16"
sleep 1
check "a value that comes while one is typed does not close the cell" table_has SchedulerProjects "editor GAL-1"
ain_do table_edit SchedulerProjects GAL-1 Hours 17
check "what is typed is sent" wait_for 10 prop_is "${ACC}_PROJECT_GAL-1" NOW '"17"'
prop_set "${ACC}_ACCOUNTING.DISABLED=ON"
check "the box follows the agent" wait_for 10 shows SchedulerAccounting checked=0
check "no task is deferred any more" wait_for 10 sched_lacks "| DEFERRED |"
ain_do toggle SchedulerAccounting on
wait_for 10 shows SchedulerAccounting checked=1
ain_do table_select SchedulerProjects OTHER-7
ain_do answer Yes
ain_do press SchedulerProjectDelete
check "Delete asks and deletes the project" wait_for 10 table_lacks SchedulerProjects "OTHER-7"
check "the question names it" question_is "Delete the project 'OTHER-7"
ain_do table_select SchedulerProjects COMET-2
ain_do shot "$CASE_DIR/projects.png"
ain_do tab Tasks
ain_do shot "$CASE_DIR/tasks.png"
ain_do tab History
ain_do shot "$CASE_DIR/history.png"
ain_do tab Projects

section "the agent goes and comes"
ain_do press SchedulerShowHours
prop_set "Server.DRIVERS.indigo_agent_scheduler=OFF"
check "the window closes with it" wait_for 20 closed SchedulerHoursWindow
prop_set "Server.DRIVERS.indigo_agent_scheduler=ON"
wait_for 20 agent_present "$AGENT"
check "the projects are back, the agent kept them" wait_for 20 table_match SchedulerProjects '^row COMET-2 \| Comets \|[^|]*\| 2h00 \| 2h30 '
check "nothing went wrong in the tables" bash -c "! grep -q '^ERROR no \(cell\|table\|column\|editor\)' '$CASE_DIR/ain.out'"
stop_ain
finish_case
