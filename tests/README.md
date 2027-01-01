# AIN solver agent tests

End to end tests of the Plate Solver setting, the solver steps of the sequencer and the meridian
flip. They run the real `ain_imager` without a display against a real `indigo_server`, with
simulators where hardware would be needed. `95_platesolver_save_wcs` runs `ain_platesolver` the
same way, without a server.

```
make                    # build the helpers
make test-quick         # no indexes needed, about 4 minutes
make test               # everything, about 17 minutes
make test CASES="menu_switch 80"
make test-unit          # unit tests, no server and no display, a few seconds
make test-memory        # the memory of the project time accounting, about 3 minutes
make coverage           # the cases and the unit tests with coverage builds, see COVERAGE.md
./run_tests.sh -l       # list the cases
```

Build `ain_imager` and INDIGO first. `indigo` in the repository root is used unless `INDIGO_ROOT`
says otherwise. Sequencer.js is embedded in `ain_imager`, so rebuild it after updating the script.

## Isolation

Each case runs under `unshare -rn` with a temporary `HOME`. AIN discovers servers on the network and
loads and unloads their drivers, so the runner stops if it can not create the namespace instead of
running on the real network. Only the index files are used from `~/.indigo`, or from
`AIN_TEST_INDEX_HOME`, as links. The runner fails if files in those index folders change during a
run, which also happens if a real session solves at the same time.

## Cases

| Case | Checks | Needs |
|---|---|---|
| `10_startup_load` | the saved agent is loaded when a server connects | |
| `20_menu_switch` | the menu switches, saves and restores the agent | |
| `30_switch_failures` | refused unload, failed load, lost connection, two servers (fake server) | |
| `40_sequencer_script` | Sequencer.js picks the loaded agent, `select_solver_agent()` overrides it, `set_subdirectory()` is a step | |
| `44_two_connections` | a server connected under two addresses sends each image twice: AIN downloads the one of the agent of the tab, whichever comes first, and saves every frame of a batch, also when the agent is changed during the batch and next to a second server that captures too; the previews of the server, the downloads of saved frames and the guider | |
| `45_image_save` | the dots of where a captured image is kept; downloads kept on or removed from the server, also from the subfolders of the Imager Agent into the same subfolders of the date folder; a paused batch keeps its buttons and ends with all its frames after Resume | |
| `46_batch_last_frame` | the last frame of a batch is saved when its image comes after the batch ended, a frame in the middle when its image comes after the next exposure started, also in a sequence; a preview after a batch is not saved; a proxy (`fake/late_image_proxy.py`) delivers the images late every time | |
| `47_capture_tab` | Capture tab: the camera, the wheel, the frame size and type, the filter and the cooler reach the Imager Agent, so do the image format, the region of interest, the delay and the count of a batch, the dithering of the Dithering tab (also of the Guider Agent), the gain, the offset and a refused binning of the Camera tab; the changes of the agents reach the tab; Abort ends a batch, Server cleanup removes the downloaded frames | |
| `48_worker_threads` | the work AIN hands to its threads leaves the tabs and the lists of files to the main thread: every agent of the tabs switched back and forth between two servers, the workers acting on the agent of the tab, also after a switch, the server of the selected agents going away, Cancel of a download right after its start and while the files come, a cleanup started twice; AIN logs a change of its tabs outside the main thread | |
| `49_shutdown` | the exit of AIN as from its menu: idle, while a worker runs, also longer than the exit waits, right after the start while the properties of the server come, during a batch and during a download; AIN exits cleanly, waits for the client and the workers and saves its configuration | |
| `50_solve_platesolver` | a real solve matches the WCS in the image header | image, solver indexes |
| `60_solver_busy` | no switch during a real solve, it works after aborting | image, 421x indexes |
| `65_guider` | Guide tab: the camera, the guider and every setting of the tab reach the Guider Agent, the changes of the agent reach the tab, the settings of each correction mode, preview, calibration and guiding with the buttons and the plots | |
| `66_focuser` | Focus tab: the focuser of the CCD simulator selected in the Imager Agent, goto, the relative moves and stopping a move, every setting of the tab reaches the agent and the focuser, the changes of the agent reach the tab, the estimators show their settings and statistics, a star found by the agent or typed in, preview, the focusing loop with its HFD, autofocus from a defocused simulator back to focus, Abort | |
| `67_telescope` | Telescope tab: the mount, rotator, dome and GPS simulators selected in the Mount Agent, the site, goto, sync, abort, the moves, rates, tracking, home and park, the object search and custom objects, the rotator and the dome, the polar alignment settings in the solver agent | |
| `70_sequence_solver` | Run button: solver steps reach the loaded agent, Solver tab refills | indexes |
| `75_switch_relations` | a loaded agent is related to the mount and the source again, also during a sequence | indexes |
| `80_meridian_flip` | flip with Use Solver during a batch on both agents | indexes |
| `90_flip_failure` | a failed flip sets the sequence state to Alert only during a sequence | 421x indexes |
| `85_scheduler` | Scheduler tab: the state of the scheduler as the agent gives it, also waiting for a task, tasks added from the editor, the line where a step picked from the context menu lands, as in the Sequence tab, rejected uploads, text mode, a run, Reset of one task from the button and the context menu, Reset all next to a running task, Abort task from the button and the context menu with the scheduler going on, Delete all keeping the hook tasks and refused while the scheduler runs, the restore defaults hook from the Hooks tab and the context menu, refused when it captures, and `@defaults no`, edits, the base subfolder and the folder of a task on the server (Scheduler Agent) | |
| `86_scheduler_accounting` | Projects tab with the project time accounting of the Scheduler Agent: semesters and projects from their dialogs, also refused ones, hours typed in both tables, the order, the filter and the totals, the tasks the accounting defers and the ways from a task to its project and back, a run charged to its project, an adjustment, hours the agent refuses to clear, hours copied to the next semester, another client that changes the same project, the agent going away with the window open | |
| `87_scheduler_mode` | Load Scheduler Agent in Settings: it loads the agent on the connected servers and at the connection and never unloads it; the Scheduler tab is shown while the agent is loaded, also by another client | |
| `88_scheduler_agents` | the agents AIN loads at the connection with the Scheduler Agent and either solver agent, also on a server started with drivers on its command line; switching the solver agent keeps the scheduler loaded and selected, also while it runs a task; the relations AIN sets between the imager, guider, mount and solver agents, after a switch and for a running scheduler task | |
| `89_scheduler_memory` | the memory of AIN with 256 projects with hours in 64 semesters, the limits of the agent: the heap in use does not grow while the hours change, the window and the dialogs open and close, and the agent goes and comes | |
| `95_platesolver_save_wcs` | Save WCS of `ain_platesolver` writes a .wcs file matching the WCS in the image header, also for a mirrored copy; replacing the file and a failed save | image, solver indexes |

A case without what it needs is skipped, not failed. `95_platesolver_save_wcs` needs `AIN_TEST_IMAGE` with
a CD matrix in its header and `ain_platesolver` built (`AIN_PLATESOLVER_BIN` to use another one). `AIN_TEST_IMAGE` must be a FITS image with
`CRVAL1`/`CRVAL2` near its centre, and for `60_solver_busy` narrower than the 421x indexes cover, so
that solve-field keeps working on it.

See `COVERAGE.md` for which parts of AIN the tests cover, and `make coverage` to measure it again.

## Stress test

`stress/run_stress.sh [rounds]` is not a case of `run_tests.sh`, it takes about half an hour. In the same
isolation as the cases, `stress/pump.py`, a plain INDIGO client, fills the task list of the Scheduler Agent to
its limit of 1024 tasks and Delete all empties it, in each round, in a burst and paced in turn; it deletes 200
tasks one by one, runs a night of 300 short tasks with one-off urgent tasks while the tabs are switched, and
reconnects with a full list. It checks that AIN stays up and shows what the agent has, and prints the memory
and the CPU time of AIN after each step. `stress/sample.sh` samples the main thread of its AIN with gdb.

## How it works

- `harness/ain_harness.cpp` is preloaded into `ain_imager` and drives the real widgets from a command
  file. Only `QFileDialog::getOpenFileName` is replaced, as file dialogs can not be answered headless.
  The Focus, Guide and Telescope tabs are driven by the object names of their widgets: `widget` reports what a widget
  shows, `pick`, `press` (`press_later` for a button that opens a dialog), `toggle`, `type`, `enter`, `select`, `hold` and `release` act on it as the user does. `quit` exits AIN as its menu does, `worker` runs a task of a given length in its pool of workers.
  The tables of the Projects tab are driven by `table`, `table_select`, `table_edit`, `table_type`, `table_tip` and
  `table_sort`; `heap` reports the memory in use. The helpers for them are in `lib/common.sh`.
- `harness/conf_offset.cpp` reports where the saved choice is in the config file.
- `unit/scheduler_task/` checks the scheduler task editor: the header form and the visual editor keep every
  example task of `INDIGO_SCHEDULER_GUIDE.md` unchanged, a task with `set_subdirectory()` too, a task they can not
  show is kept as text.
- `unit/scheduler_accounting/` checks the project time accounting: how hours are read and written, the data and the
  requests of the accounting, and each widget by itself, the table with its order, filter, selection and cell editor, the
  usage bar, the value tile, the semester strip, the filter field, the project
  field of the task editor, the dialogs, the buttons, the Projects tab, the window with the
  hours and the deferred tasks in the scheduler view, all against a fake agent (`fake_agent.cpp`) that answers as the
  Scheduler Agent does. With `memory` it measures how the heap grows at the limits of the agent, with `shots DIR` it
  draws the widgets.
- `unit/image_pipeline/` checks the image code of `common_src` on images it makes in memory: loading FITS, XISF
  (plain and compressed with zlib and LZ4, with and without byte shuffling), INDIGO RAW, JPEG, PNG, TIFF and a DNG
  through LibRaw, files that are refused, debayering of each pattern up to the corners, the stretch and its
  parameters, the image statistics and the histogram, the SNR of a star, the image inspector, the live stacker
  with each alignment method on shifted and rotated star fields, and the WCS of a preview.
- `unit/exposure_progress_test.cpp` checks the elapsed time of the exposures of a batch with the updates of the Imager
  Agent: a frame that is announced is at its start, not at its end.
- `unit/download_name_test.cpp` checks the names of downloaded images: a subfolder of the server is kept, a name
  that could point outside the local folder is refused, and the hash is found in the base name alone.
- `unit/wcs_file_test.cpp` checks the .wcs header of `ain_platesolver`: its FITS format and its
  orientation against the coordinates the application shows under the mouse, for every rotation and
  both parities.
- `unit/service_model/` checks the service discovery: the callbacks of Avahi or Bonjour, called from a thread of their
  own, change the list of the servers in the main thread, a server of this computer is kept as localhost. The discovery
  and the connections of INDIGO are stubs; the discovery can not run in the network namespace of the cases.
- `unit/selected_agent/` checks the copy of the agent chosen in a combo box that the workers read: the main thread
  reads the combo box and keeps the copy, a worker reads the copy, a whole name while the choice changes.
- `unit/shutdown_wait/` checks the wait of the exit: a thread blocked on a signal of a blocking connection to the
  window goes on while the main thread waits for it, also many signals of several threads, the wait ends after its
  time, only the calls to the window are dropped.
- `unit/shared_buffers_test.sh` checks that no function of `ain_imager_src` has a static char buffer, which the
  workers running the function at once would share.
- `fake/fake_indigo_server.py` produces the failures a real server can not be made to produce.
- `fake/fill_accounting.py` fills the project time accounting of the Scheduler Agent.
- `fake/send_script.py` runs a script in the Scripting Agent.

## What this does not cover

Real mounts and cameras, including slow or failed flip slews, resuming guiding after a flip, and real
servers in the two server case.

On failure the logs stay in the directory the runner prints: `result.txt`, `server.log`, `ain.out`
and `ain_panel.txt` for each case.
