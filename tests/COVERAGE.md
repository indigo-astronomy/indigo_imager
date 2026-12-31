# Test coverage of AIN

This is the line coverage of `ain_imager` from these tests. It was measured on 2026-12-11, on the `scheduler`
branch after commit `1a3dca4`, with `66_focuser`.

The project time accounting (the Projects tab) came after it. `unit/scheduler_accounting`, measured alone on
2026-12-31, runs 93–100% of the lines of each of its files. `86_scheduler_accounting` and `89_scheduler_memory` were
not measured, and the numbers below are without all three.

## Summary

The tests run **76%** of the lines of AIN: 19368 of 25427. Before `66_focuser` it was 74%: 18817 of 25374.
Before the image pipeline unit test it was 63%: 16019 of 25347. On 2026-12-10, before `65_guider` and
`67_telescope`, it was 56%: 14069 of 25167.

The suite passed: 14 cases and the 4 unit tests passed, and 3 cases were skipped. The skipped cases are
`50_solve_platesolver`, `60_solver_busy` and `95_platesolver_save_wcs`, because there was no test image and no
solver indexes. Their solver paths are counted as not covered.

For the tabs, the share of functions run says more than the share of lines. Building a tab runs hundreds of
lines once, but the handlers of what the user clicks may never run.

## Well covered

These cover:

- starting a capture
- saving and downloading images
- switching the Plate Solver agent and its failures
- the solver steps of a sequence
- the meridian flip
- almost all of the scheduler
- the Guide tab: its settings, preview, calibration and guiding
- the Focus tab: the moves, its settings, a star, preview, the focusing loop, autofocus and Abort
- the Telescope tab: the mount, objects, rotator, dome, site and GPS
- the image pipeline: loading each image format, debayering, the stretch, the statistics, the SNR, the image
  inspector and live stacking

| Area | Lines | Functions | Was on 2026-12-10 |
|---|---|---|---|
| Stretch, image statistics, WCS of a preview (`coordconv`) | 90–95% | all | 0–74% |
| Loading images (`imagepreview`, FITS, XISF) | 82–89% | 25/29, all | 51–74% |
| Live stacking | 85% | 57/129 | 1%, 1/120 |
| Image inspector, SNR | 82–84% | all | 0% |
| Scheduler panel (`SchedulerWidget`, `scheduler_tab`) | 90–99% | 120/130 | the same |
| Task form and task editor | 91–98% | 74/76, 33/35 | the same |
| Focus tab, focus graph | 96–100% | 37/41, 4/4 | 65%, 2/40 |
| Guide tab | 90% | 68/80 | 62%, 5/80 |
| Telescope tab | 90% | 77/95 | 56%, 3/95 |
| Scheduler altitude chart | 89% | 32/41 | the same |
| Sequence parser, item model, `syncutils` | 88–100% | all or nearly all | the same |
| Sequence tab | 84% | 8/10 | the same |
| Property updates from the server (`handlepropertychange`) | 88% | 102/106 | 74%, 84/106 |
| INDIGO client, property cache | 79–83% | 20/24, 9/10 | the same |
| Custom objects (dialog, model) | 64–78% | 4/6, 7/7 | 25–54%, 2/6, 3/7 |
| Solver tab | 74% | 16/27 | the same |
| Capture tab | 75% | 21/54 | 71%, 17/54 |

Not covered in these areas:

- importing and exporting scheduler tasks
- Save to file of the scheduler and of the task editor
- Pause and Reset of the Sequence tab
- **Guide tab:**
  - the frame size, gain, offset and focal length of the guider camera
  - selecting a star with a right click on the image
  - resetting the PPEC or MKGP model
  - the guide log
- **Focus tab:**
  - selecting a star with a right click on the image
  - inverting the motion, as the focuser simulator has no such setting
- **Telescope tab:**
  - solving: Solve & Sync, Solve & Center, precise goto, running polar alignment, which need the solver indexes
  - the relative moves of the rotator, as the simulator has none
  - picking the rotator position on its view, or with Enter in the field
  - the joystick, as there is no simulator of one
  - a right click on the image for its coordinates

## Not covered, or barely

| Area | Lines | Functions | Not exercised |
|---|---|---|---|
| Capture tab settings | – | – | Cooler, filter wheel, frame type, binning, gain and offset, dithering, abort, pause |
| Property writes (`changeproperty`) | 62% | 71/108 | The writes behind the capture settings, solving, the config agent |
| Polar alignment widget | 45% | 16/30 | The error it draws, as no alignment runs |
| Main window menus (`imagerwindow`) | 59% | 37/107 | See below |
| Image viewer | 52% | 43/83 | Zoom, the mouse actions, debayer, stretch presets, the inspection and SNR overlays |
| Inspection and SNR overlays | 13% | 7/14, 1/4 | Drawing the results; the unit test checks the results only |
| DSLR RAW | 62% | 3/4 | `dslr_raw_image_info` of a real camera file; the test has a DNG it makes |
| Server list and the config dialog | 25–64% | 6/25, 8/16 | Adding, removing and connecting servers by hand, as the tests start fixed services; the config manager dialog |
| File name template dialog | 0% | 0/9 | Not tested |

The menu actions of the main window that are not exercised:

- save image
- load, save and delete config
- ACL and log levels
- sounds
- preview modes, stretch and debayer options
- guide graph options
- live stack
- About and the User Guide

## Where tests would pay off most

1. **Capture tab settings and main menu actions.** Cooler, filter, binning, abort, save image, loading and saving
   a config.
2. **Image viewer.** Zoom, the mouse, the stretch and debayer menus and the overlays, with a preview from a file.
   Picking a star with a right click, for the Focus and the Guide tab.
3. **Solving from the Telescope tab.** Solve & Sync, Solve & Center and polar alignment, with the solver indexes.

## How to measure it again

```
make coverage                    # every case, about half an hour
make coverage CASES="85 87"      # selected cases
```

`make coverage` does these steps:

- It builds `ain_imager` and the scheduler task and image pipeline unit tests with `--coverage` and no optimization, out of the
  tree in `build/coverage`.
- It runs the unit tests and the cases against those builds.
- It writes the report:
  - `build/coverage/coverage.txt` gives every file of `ain_imager_src` and `common_src`, sorted by size, with
    the lines and functions that ran.
  - `build/coverage/coverage.json` lists the functions and the lines that never ran.

The report is written also when a case fails. `make` fails then.

The tests end AIN with SIGTERM, which writes no coverage data. The coverage build adds
`coverage/gcov_sigterm.c`, which writes the data on SIGTERM. A case that fails, and leaves AIN to be killed by
the cleanup of the runner, writes no data.

A case that is skipped counts as not run, so set `AIN_TEST_IMAGE` and install the solver indexes to measure the
solver cases too.
