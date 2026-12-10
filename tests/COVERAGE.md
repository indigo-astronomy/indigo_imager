# Test coverage of AIN

This is the line coverage of `ain_imager` from these tests. It was measured on 2026-12-10, at commit `cd3f074`
of the `scheduler` branch.

## Summary

The tests run **56%** of the lines of AIN: 14069 of 25167.

The suite passed: 11 cases passed and 3 were skipped. The skipped cases are `50_solve_platesolver`,
`60_solver_busy` and `95_platesolver_save_wcs`, because there was no test image and no solver indexes. Their
solver paths are counted as not covered.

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

| Area | Lines | Functions |
|---|---|---|
| Scheduler panel (`SchedulerWidget`, `scheduler_tab`) | 90–99% | 120/130 |
| Task form and task editor | 91–98% | 74/76, 33/35 |
| Scheduler sky chart | 89% | 32/41 |
| Sequence parser, item model, `syncutils` | 88–100% | all or nearly all |
| Sequence tab | 84% | 8/10 |
| INDIGO client, property cache | 78–83% | 20/24, 9/10 |
| Property updates from the server (`handlepropertychange`) | 74% | 84/106 |
| Solver tab | 73% | 16/27 |
| Capture tab | 71% | 17/54 |

Not covered in these areas:

- importing and exporting scheduler tasks
- Save to file of the scheduler and of the task editor
- Pause and Reset of the Sequence tab

## Not covered, or barely

| Area | Lines | Functions | Not exercised |
|---|---|---|---|
| Telescope tab | 56% | 3/95 | Every user action, see below; `67_telescope` was added after this measurement and covers most of them |
| Polar alignment | 10% | 7/30 | The widget, start and stop, recalculating the error, the settings |
| Guider tab | 62% | 5/80 | Every user action, see below; `65_guider` was added after this measurement and covers them |
| Focuser tab | 68% | 4/40 | Focus in and out, autofocus, estimators, backlash, temperature compensation |
| Capture tab settings | – | – | See below |
| Property writes (`changeproperty`) | 28% | 22/108 | Mostly the writes behind the tabs above |
| Main window menus (`imagerwindow`) | 55% | 36/107 | See below |
| Live stacking | 1% | 1/120 | Not tested |
| Image inspector, SNR, image statistics | 0% | 0/84 | Not tested |
| Image viewer | 49% | 41/83 | Zoom, the mouse actions, debayer, stretch presets, the inspection and SNR overlays |
| Image formats | – | – | XISF, TIFF, JPEG, DSLR RAW, debayering of the preview; only FITS is loaded |
| Server list and the config dialog | 25–64% | 6/25, 8/16 | Adding, removing and connecting servers by hand, as the tests start fixed services; the config manager dialog |
| File name template dialog, `coordconv.c` | 0% | 0/9, 0/5 | Not tested |

The user actions that are not exercised:

- **Telescope tab**, covered since by `67_telescope`, except solving (Solve & Sync, Solve & Center, precise goto,
  polar alignment), the relative moves of a rotator, which the simulator does not have, and the joystick:
  - mount goto, sync, park, home, the moves of the arrows, the rates, tracking
  - Solve & Sync, Solve & Center, precise goto
  - object search and custom objects
  - dome, rotator, GPS and joystick
- **Guider tab**, covered since by `65_guider`, except dithering and the guide log:
  - calibrate, guide, preview and the star selection
  - every guiding setting: PI, hysteresis, PPEC, MKGP and dithering
  - the guide graphs
- **Capture tab settings:** cooler, filter wheel, frame type, binning, gain and offset, dithering, abort, pause,
  preview.
- **Main window menus:**
  - save image
  - load, save and delete config
  - ACL and log levels
  - sounds
  - preview modes, stretch and debayer options
  - guide graph options
  - live stack
  - About and the User Guide

## Where tests would pay off most

1. ~~**Guider tab.**~~ Done in `65_guider`.
2. ~~**Telescope tab.**~~ Done in `67_telescope`, except solving, which needs the solver indexes.
3. **Image pipeline.** These need no server and fit as unit tests, like `download_name_test`:
   - loading XISF, TIFF, JPEG and DSLR RAW
   - the stretcher
   - image statistics
   - SNR
   - live stacking
4. **Focuser tab.** Autofocus with the focuser simulator.
5. **Capture tab settings and main menu actions.** Cooler, filter, binning, abort, save image, loading and saving
   a config.

## How to measure it again

```
make coverage                    # every case, about half an hour
make coverage CASES="85 87"      # selected cases
```

`make coverage` does these steps:

- It builds `ain_imager` and the scheduler task unit test with `--coverage` and no optimization, out of the
  tree in `build/coverage`.
- It runs the unit test and the cases against those builds.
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
