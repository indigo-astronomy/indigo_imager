# Ain INDIGO Imager - Users Guide
*(Ain Imager v.4.0)*

Revision: 15.12.2026 (draft)

Author: **Rumen G.Bogdanovski**

e-mail: *rumenastro@gmail.com*

## Table of Contents
1. [Introduction](#introduction)
1. [What is New in Version 4](#what-is-new-in-version-4)
1. [Main Window](#main-window)
1. [General Concepts](#general-concepts)
1. [Connecting to INDIGO Services](#connecting-to-indigo-services)
1. [Image Capture](#image-capture)
1. [Sequences](#sequences)
1. [Scheduler](#scheduler)
1. [Focusing](#focusing)
1. [Guiding](#guiding)
1. [Telescope Control](#telescope-control)
1. [Plate Solving](#plate-solving)
1. [Accessing Advanced Device and Agent Settings](#accessing-advanced-device-and-agent-settings)
1. [Managing Service Configurations](#managing-service-configurations)
1. [Companion Applications](#companion-applications)


## Introduction
*Ain INDIGO Imager* is a free and open-source astronomical image acquisition application distributed under the [INDIGO Astronomy open-source license](https://github.com/indigo-astronomy/indigo_imager/blob/master/LICENSE.md). *Ain* is designed to be easy to use and lightweight. It requires a running [INDIGO Server](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/INDIGO_SERVER_AND_DRIVERS_GUIDE.md).

*Ain* is supported on Linux, Windows and macOS operating systems and is available for download on the [INDIGO Astronomy](https://www.indigo-astronomy.org/downloads.html) website.

*Ain* is designed to be simple with very little business logic embedded; all the hard work is done by the INDIGO agents. It is essentially a user interface for the INDIGO agents. Because of that, upon connecting, *Ain* will automatically load any agents it needs to operate.

## What is New in Version 4

This guide describes *Ain Imager* version 4.0. The most important additions since the version 2 guide are:

* **Scheduler** - a new tab for the *INDIGO Scheduler Agent*, which runs imaging tasks unattended over one or many nights, with a visual task editor, an altitude chart of the night, the night plan and the run history. See [Scheduler](#scheduler).
* **Image output settings** - the data directory and a file name template with placeholders, in **File -> Image Output Settings...**. See [Data Storage](#data-storage).
* **Live stacking**, **Image Inspector** and **SNR measurement** of a star in the image area. See [Image Area](#image-area).
* **Preview Mode** - lightweight JPEG previews from the server to save bandwidth. See [Preview Mode](#preview-mode).
* **Plate solver selection** - *Astrometry Agent* or the new *Platesolver Agent*. See [Plate Solving](#plate-solving).
* **Dome control** in the **Telescope** tab and dome actions in sequences. See [Dome Tab](#dome-tab).
* A new **rotator gauge**. See [Rotator Tab](#rotator-tab).
* **Guiding**: target plot, correction response bars, new correction modes including *Predictive PEC* and *Multi Kernel GP*, new **Corrections** and **Calibration** tabs, and a guiding log. See [Guiding](#guiding).
* New sequence actions: frame ROI, filter offsets, solver filter, storage subdirectories, dome and **Break If Past** / **Resume Point** flow control. See [Sequences](#sequences).
* **Comets and asteroids** - the new **Set Object Motion** step tracks a moving target with the RA and Dec rates of an ephemeris (JPL Horizons, MPC), and **Set Track Rate**, **Set Track Rate Offset** and **Reset Track Rate Offset** control the track rate of the mount. A scheduler task keeps the rates of its target in the **Motion** field, which adds the **Set Object Motion** step to the task. See [Sequences](#sequences) and [Scheduler](#scheduler).
* Downloaded images keep the subfolders of the server, and the log shows where each image is kept. See [Where the Images are Kept](#where-the-images-are-kept).
* New companion applications: *Ain Platesolver* and *Ain Guide Log Viewer*. See [Companion Applications](#companion-applications).

## Main Window

The main window is divided into three main areas as seen in the picture below:

![](images_v4/capture_main_color.png)

Almost all widgets (buttons, drop-down menus, spin boxes, etc.) have tool-tips with information on what the widget does. In the case of numeric values, they also indicate the range of valid input.

### Control Area
This is the upper left area consisting of several tabs and sub-tabs: **Capture**, **Sequence**, **Scheduler** (when enabled), **Focus**, **Guide**, **Telescope** and **Solver**. The control area is where all configuration is done and all processes are controlled, such as guiding, taking exposures, etc. It will be described in detail in the following chapters. **Control + Tab** and **Control + Shift + Tab** step through the tabs.

### Image Area
This is the upper right area of the main window. In this area, the most recently captured image will be displayed. It is context-dependent as follows:

* In the **Capture**, **Focus**, and **Telescope** tabs, the last image from the main imaging camera will be displayed. Several overlays can be turned on or off from the **Tools** menu, such as image statistics (**Tools -> Image statistics**) and the image center mark (**Tools -> Image center**).

* In the **Sequence** tab, the last image of the sequence is displayed.

* In the **Scheduler** tab, the image area shows the task list, the night plan, the history and the settings of the scheduler instead of an image.

* In the **Guider** tab, the most recent image from the guiding camera is displayed and overlays for the selected guide stars and the image’s reference point are shown. This is described in detail in a later chapter.

* In the **Solver** tab, the image currently being solved is displayed.

When the mouse cursor is over the image, the current pixel value will be displayed in the upper right along with the mouse coordinates and the zoom level. Next to this are several buttons for controlling zooming and stretching. The stretch button opens a menu with the histogram stretch (**None**, **Slight**, **Moderate**, **Normal**, **Hard**), **Background Neutralization** and the **Debayer** pattern.

If the **Solver** or **Telescope** tab is active and the current image has been solved, the Right Ascension and Declination of the point under the mouse cursor are shown instead of the pixel coordinates. In this case, **Right-Clicking** on the image will copy the coordinates under the mouse into the **Telescope** tab. Pushing the **Goto** button will then slew the telescope to center on these coordinates (use **Control + Right-Click** to copy the coordinates and slew the telescope as a single action).

The mouse wheel zooms in or out of the image and **Left-Click + Drag** will pan the image.

When the image area is active, several shortcut keys can be used for zooming:
* **'+'** zoom in
* **'-'** zoom out
* **'1'** zoom 1:1
* **'f'** zoom to fit

#### Tools Menu

![](images_v4/menu_tools.png)

* **Image statistics** - shows the statistics of the image as an overlay.
* **Image center** - shows a mark at the center of the image.
* **Image Inspector** - analyzes the stars in the image and draws an overlay with the half flux diameter (HFD) in the center and in eight directions around it, the eccentricity and its angle, and the number of detected, used and rejected stars. It is updated with every new image while checked. It helps to find tilt, field curvature and collimation problems.

  ![](images_v4/image_inspector.png)

  The HFD is the median of the isolated stars of the cell. Saturated, touching and cut stars are not used, and stars that do not stand out well from the noise. The eccentricity is 0 for round stars; it is green below 0.4 and red above 0.55. A cell with less than four usable stars is gray with **few stars** instead of the eccentricity, and a cell without usable stars shows **no stars**.

* **Live image Stack** - turns live stacking on and off (see below).
* **Reset live stack** - clears the stack and starts again from the last frame.

#### Live Stacking

When **Tools -> Live image Stack** is checked, the frames taken with **Expose** in the **Capture** tab and the frames of the sequence batches are stacked as they arrive. A stack button appears at the right of the image area buttons. It switches between the live stack and the last frame; its tool-tip tells which one is displayed. If the image statistics overlay is shown, it also displays the number of the stacked frames.

![](images_v4/live_stack.png)

Light frames are aligned on the stars before they are added, including a rotation or a meridian flip. Other frame types (darks, flats, etc.) are added without alignment. JPEG and TIFF images can not be stacked; in this case the stack button shows a crossed out icon. Debayering can not be changed while live stacking is enabled.

The stack starts again when a new batch starts, when **Preview** or focusing starts, when the mount starts slewing, and with **Tools -> Reset live stack**. Preview frames are never stacked.

The live stack is for viewing only, the individual frames are saved as usual.

#### Measuring a Star (SNR)

**Control + Left-Click** or **Double-Click** on a star in the **Capture**, **Sequence** or **Guider** image shows the signal-to-noise ratio of the star with a quality verdict (from "Noisy" to "Excellent", or "SATURATED"), its peak value, total flux, mean signal and background, HFD, eccentricity, center and the radius used. The star is marked with a green circle and the background annulus with yellow circles. A plain **Left-Click** on the image hides it.

The verdict is "Close star" if there is another star in or at the green circle. The light of both is measured then, and the values are not of one star. In color images the mean of the three colors is measured, and the star is "SATURATED" if one of its colors is.

![](images_v4/snr_overlay.png)

### Log Area
The log area is the bottom part of the main window. In this area, all messages from the INDIGO framework will be displayed, preceded by a timestamp. There are three types of messages: *Information* - displayed in white, *Error* - displayed in red, and *Warning* - displayed in yellow. *Ain* does not display errors or warnings in dialog boxes; all errors, warnings, and messages are displayed in this log. In addition, each message can be accompanied by an audible notification. The sounds are selected in the **Settings** menu: **No sounds**, **Play Alert & Warning sounds** or **Play all sounds**. The log can be cleared with **Edit -> Clear Messages**.

### Settings Menu

![](images_v4/menu_settings.png)

* **Save noname images** - save images even if no object name is given (see [Object](#object)).
* **Preview Mode** - see [Preview Mode](#preview-mode).
* **Plate Solver Agent** - **Astrometry** (*Astrometry Agent*) or **INDIGO Solver** (*Platesolver Agent*), see [Plate Solving](#plate-solving).
* **Load Scheduler Agent** - load the *Scheduler Agent* on the connected services, which shows the **Scheduler** tab, see [Scheduler](#scheduler).
* **Auto connect new services** - connect to the newly discovered services automatically.
* **Restore window size at start** and **Compact window layout**.
* **Require user confirmation** - ask before operations like calibration or abort.
* **Use host suffix** - show the service name after the agent name (takes effect after reconnect).
* **Use locale specific decimal separator**.
* The sound notifications.
* **Enable image antialiasing** and **Enable guider antialiasing** - smoother display of the zoomed images.
* **Guider Graph** and **Guider RMSE Averaging** - see [Guiding](#guiding).
* **Save Guiding Log** - see [Guiding Log](#guiding-log).
* **Save INDIGO Log** and the log level (**Log Error**, **Log Info**, **Log Debug**, **Log Trace**) - for troubleshooting.

## General Concepts

### Data Storage
By default, Ain will store the files in a subdirectory of your home directory called "ain_data". Frames obtained on different dates will be saved in different subdirectories with the format "YYYY-MM-DD". The output directory changes automatically at noon, to keep the data from the same night in the same directory.

The data directory and the names of the image files are set in **File -> Image Output Settings...**:

![](images_v4/image_output_settings.png)

**Output directory** is the folder where "ain_data" is created. It can be typed in or selected with **Browse...**.

**Filename template** defines the image file names. It can contain any text and the placeholders listed in the dialog, which are replaced with the actual values when the image is saved:

| Placeholder | Value | Placeholder | Value |
|---|---|---|---|
| %o | Object name | %T | Sensor (target) temperature in °C |
| %F | Frame type | %nT | Temperature with n decimal digits |
| %C | Filter name | %E | Exposure time in seconds |
| %D | Date: YYYYMMDD | %nE | Exposure time with n decimal digits |
| %-D | Date: YYYY-MM-DD | %I | Sequential index, 3 digits |
| %.D | Date: YYYY.MM.DD | %nI | Sequential index, n digits |
| %H | Time: HHMMSS | %G | Gain |
| %-H | Time: HH-MM-SS | %O | Offset |
| %.H | Time: HH.MM.SS | %R | Resolution: WxH |
| %B | Binning | %P | Focuser position |

The default template is **%o_%-D_%F_%C**, for example "M31_2026-12-10_Light_L". A suffix with "a" (before noon) or "p" (after noon) and a 3 digit counter is added to keep the names unique, e.g. "M31_2026-12-10_Light_L_p001.fits". Values that are not available are written as "NA". **Right-Click** in the template field opens a menu to **Insert placeholder** and to **Restore default template**. **Restore defaults** sets both fields to their default values. The same template is used for the images saved on the server.

### Where the Images are Kept
Each "Image saved..." message in the log is preceded by a dot that tells where the image is kept: a **green** dot is a local file, a **blue** dot is a file on the server. A **filled** dot means that a copy exists in both places, a **ringed** dot means that the image is kept in one place only. For example, "◉ Image saved remotely as: ..." means that the image exists only on the server and has to be downloaded from the [Remote Images Tab](#remote-images-tab).

![](images_v4/log_dots.png)

### Widget Color Coding
*Ain Imager* uses colors to represent the states of the operations. Related widgets will be decorated differently depending on the status. **Default** color (or **green** in some cases) means that the operation is idle or finished successfully. **Red** means the operation failed or was canceled by the user. **Yellow** means the operation is in progress.

For example:

* Aborted exposure, **Expose** button in **red**:

	![](images_v4/exposure_aborted.png)

* Exposure in progress, **Expose** button in **yellow**:

	![](images_v4/exposure_busy.png)

* Exposure completed successfully, **Expose** button in default color:

	![](images_v4/exposure_ok.png)

### Preview Mode
INDIGO agents run on the server, and *Ain* only needs to display the images. If the network is slow (for example a remote observatory or Wi-Fi), the server can send stretched JPEG previews instead of the full raw frames. This is selected in **Settings -> Preview Mode**:

* **Off (Use actual images)** - the raw frames are transferred (default).
* **Guider preview: Fine / Normal / Coarse** - JPEG previews for the guider camera only.
* **Imager & Guider previews: Fine / Normal / Coarse** - JPEG previews for both cameras.

**Fine**, **Normal** and **Coarse** set the JPEG quality and therefore the size of the transferred image. When the imager preview is used, the image area shows "Remote Image Preview" and the actual frames are saved **on the server only**; they can be downloaded later from the [Remote Images Tab](#remote-images-tab).

## Connecting to INDIGO Services
*Ain* will automatically discover all INDIGO services available on the network. Depending on **Settings -> Auto connect new services**, it will connect or not to the newly discovered services.

Services can be managed from **File -> Manage Services** as shown below.

![](images_v4/available_services.png)

All available services will be listed. Use the checkboxes to connect or disconnect from a service. The connection status of the services will be restored when *Ain* is restarted, provided the service is still available.

The auto-discovered services will be listed with the "Bonjour" icon in front of their name and cannot be removed from the list. They will disappear when the server shuts down and reappear when it is back online.

Services that are not discoverable (not announced on the network or that are on a different network, in a remote observatory for example) can be manually added by the user. The service should be specified in the form **name\@host.domain:port** or **name\@ip_address:port** in the text field below the service list. If **port** is not specified, the default INDIGO port (7624) is assumed. Also, **name** has only one purpose, to give some meaningful name to the service and has nothing to do with the remote service. It can be any text string. If not specified, **host** will be used as a service name. Such services are displayed with a blue planet icon and can be removed manually.

## Image Capture
As mentioned above, *Ain Imager* uses agents to operate and the top drop-down menu is for agent selection. In the **Capture** tab, all available *Imager Agents* from all connected services will be listed. Depending on **Settings -> Use host suffix**, it will show or not show the service name as a suffix (takes effect after reconnect). *Ain* can use only one imager agent at a time.

![](images_v4/capture_main.png)

##### Camera
All cameras available to the selected *Imager Agent* will be listed in the drop-down. The selected camera will be used for image acquisition.

##### Wheel
All filter wheels available to the selected *Imager Agent* will be listed in the drop-down. The user should select the one attached to the selected camera.

##### Frame
All frame resolutions and pixel depths supported by the selected camera will be listed in the drop-down along with the frame types such as "Dark", "Light", "Flat", etc.

##### Exposure
Exposure time (in seconds) when the **Expose** or **Preview** button is pressed to start the capture of one or more images.

##### Delay
The delay (in seconds) between the exposures taken in a batch.

##### No Frames (Number of Frames)
How many frames should be taken in the batch exposure. Use -1 (shown as "∞") for an unlimited number of frames. In this case, the batch exposure will finish when the **Abort** button is pressed.

##### Filter
All available filters in the selected filter wheel will be listed in the drop-down. The selected filter is the one currently being used.

##### Object
The name of the object being photographed should be entered here. It is used in the saved file name (the **%o** placeholder of the [file name template](#data-storage)) and as an object name in the FITS header. Characters that can not be used in file names, like "/" or "\\", are replaced with "_" while typing. If there is no name specified and **Settings -> Save noname images** is checked, the "noname" string will be used as the object name, otherwise, the images will not be saved and a warning will be printed in the log.

##### Buttons and Progress
**Preview** takes single frames that are only displayed, **Expose** starts a batch with the given number of frames, **Pause** pauses the batch after the current frame and **Abort** stops it. The two progress bars show the progress of the current exposure and of the batch. The spinner on the right shows the progress of the image download.

##### Cooler
If the selected camera can report the sensor temperature, the current temperature will be shown. If the camera supports cooling, it can be enabled and disabled here along with setting the target temperature. If cooling, the cooler power will be displayed.

### Image Tab
![](images_v4/capture_image.png)

##### Preview Exposure
The time (in seconds) used to get a preview frame with the **Preview** button.

##### Image Format
The image file formats supported by the camera driver will be listed here. They can be different for different cameras. The selected format will be used as a storage format for the saved images. **Raw data** format is a special case. It is supposed to be used by INDIGO internally, this is why batches and sequences will not save images taken as **Raw data**.

##### Region of Interest
The region of interest (ROI) can be configured by specifying **X** and **Y** of the top left corner and **Width** and **Height** of the sub-frame.

### Dithering Tab
INDIGO can dither between the frames and it is configured in this tab.

![](images_v4/capture_dithering.png)

##### Enable Dithering
Enables and disables dithering.

##### Dithering Strategy
The dropdown menu lists the available dithering strategies to choose from.

##### Amount
This value, in pixels, specifies the maximum number of pixels the frame should be shifted during dithering. The actual shift is a random value and this specifies the upper limit.

##### Settle Timeout
The settle timeout is in seconds. It specifies how much time to wait for the guiding to settle after dithering. If it has not settled before this timeout is up, a warning is issued and the imager agent will proceed with the next exposure.

##### Skip Frames
Specifies how many frames to skip between dithering (0 means to dither after each frame).

### Camera Tab
In this tab, camera-specific parameters can be set: gain, offset, and binning.

![](images_v4/capture_camera.png)

### Remote Images Tab
INDIGO services can work in the so-called "clientless" or "headless" mode. This means that the server can operate autonomously. To achieve that, the client must connect, configure the service to perform some specific task, start it, and disconnect. The server will store the data locally and when the client connects again it can download the acquired data. This mode is configured in this tab.

 ![](images_v4/capture_remoteimages.png)

To enable the server to store the captured frames locally, check **Save image copies on the server**. If one does not want downloaded images deleted from the server after downloading, check **Keep downloaded images on server** otherwise images will be deleted once downloaded.

**Download images** downloads all images available on the server that are not downloaded yet; while downloading, the button changes to **Cancel download** and the progress bar shows how many images are downloaded. The images are saved in the date folder of the local [data directory](#data-storage). If the images are in subfolders on the server (for example a folder per target set by a sequence or by the scheduler), the same subfolders are created locally. Images with names that could point outside of the local folder are refused and reported in the log.

If the server is configured to keep the downloaded images they can still be removed when no longer needed. This is achieved by unchecking **Keep downloaded images on server** and pressing **Server cleanup**. This will remove any images that have already been downloaded. Those not yet downloaded are kept. This is useful when the images should be downloaded to several locations and removed once downloaded everywhere.

The line at the bottom shows the total and the free disk space on the server and how much of it is used. The LED turns orange or red when the disk is getting full.

## Sequences

Sequences are implemented in Ecma Script using the *INDIGO Scripting Agent* and are executed on the selected *Scripting Agent*. The user can add predefined actions to be executed. The sequence shown below will select the gear, enable the meridian flip, set the object name, reset the camera frame to full, unpark the mount, slew to the target, disable dithering and then take L, R, G, and B exposures in batches in a loop of 10 iterations. At the end it will park the mount.

![](images_v4/sequence_main.png)

### Editing Sequence
Each sequence consists of actions, which will be executed sequentially. Each action is described by zero or several properties like: Filter, exposure time, frame type, etc.

#### Sequence Name
The sequence name should be specified in the text field in the sequence view.

#### Add, Remove, Move Up, Move Down and Update Actions
To add a new Action to the sequence, the user should press the right mouse button at the position where it should be placed. A thin line (**Drop indicator**) will show the landing position and a menu will appear with all available actions:

![](images_v4/sequence_add.png)

Actions marked with *(new)* were added in version 4.

- **Capture**
  - **Set Object Name** - Sets the object name used as the image filename prefix and OBJECT keyword in the FITS header.
  - **Capture Batch** - Captures a batch of images with the specified count and exposure time in seconds.
  - **Enable Camera Cooler** - Enables the camera cooler and sets the temperature to the specified value in degrees Celsius.
  - **Disable Camera Cooler** - Disables the camera cooler.
  - **Select Frame Type** - Selects the frame type from the available options.
  - **Select Camera Mode** - Selects the camera mode from the available options.
  - **Select Image Format** - Selects the image format from the available options.
  - **Set Frame ROI** *(new)* - Sets the region of interest: left, top, width and height.
  - **Reset Frame to Full** *(new)* - Resets the frame to the full sensor.
  - **Set Camera Gain** - Sets the camera gain to the specified value.
  - **Set Camera Offset** - Sets the camera offset to the specified value.
  - **Set Storage Root (on server)** - Sets the folder on the server where the images are stored (formerly **Set Directory (on server)**). Images saved under an earlier storage root are no longer listed for download.
  - **Set Subdirectory (on server)** *(new)* - Sets a folder relative to the storage root, separated by "/". It can use the placeholders of the file name template, for example "targets/%o" saves the images of each object in its own folder. Empty saves into the storage root. The subfolders are kept when the images are downloaded.
  - **Set File Name Template** *(new)* - Sets the name of the saved images, without the extension, with the placeholders of the camera, for example "%o_%F_%C_%E_%3S" for the object name, the frame type, the filter, the exposure time and a sequence number.

- **Filter Wheel**
  - **Select Filter** - Selects a filter from the available options.
  - **Set Solver Filter** *(new)* - Selects the filter used for plate solving.
  - **Enable Filter Offsets** / **Disable Filter Offsets** *(new)* - Turns the focuser offsets of the filters on or off.

- **Focuser**
  - **Focus** - Focuses the camera with the specified exposure time in seconds.
  - **Focus (continue on failure)** - Focuses the camera with the specified exposure time in seconds and continues on failure.
  - **Set Focuser Position** - Sets the focuser position to the specified value.
  - **Clear Focus Selection** - Clears the focus selection.
  - **Enable Focuser Temperature Compensation** / **Disable Focuser Temperature Compensation** - Turns the temperature compensation on or off.

- **Guider**
  - **Calibrate Guiding** - Calibrates the guiding with the specified exposure time in seconds.
  - **Start Guiding** - Starts guiding with the specified exposure time in seconds. If the exposure is 0 (shown as "agent"), the exposure of the *Guider Agent* is used.
  - **Stop Guiding** - Stops guiding.
  - **Enable Dithering** - Enables dithering with the specified amount in pixels, time limit in seconds, and skip frames.
  - **Disable Dithering** - Disables dithering.
  - **Clear Guider Selection** - Clears the guider selection.

- **Mount**
  - **Slew** - Slews the mount to the specified RA and Dec coordinates.
  - **Precise Goto** - Performs a precise goto with the specified exposure time in seconds, RA, and Dec coordinates.
  - **Sync Center** - Syncs the mount with the solved frame and centers to the target RA and Dec.
  - **Enable Meridian Flip** - Enables meridian flip with the option to use a solver for precise centering with the specified offset from meridian in hours.
  - **Disable Meridian Flip** - Disables meridian flip.
  - **Park Mount** - Parks the mount.
  - **Unpark Mount** - Unparks the mount.
  - **Home Mount** - Homes the mount.
  - **Enable Tracking** / **Disable Tracking** - Turns the mount tracking on or off.
  - **Set Track Rate** *(new)* - Selects the track rate of the mount: *SIDEREAL*, *SOLAR*, *LUNAR* or *KING*. The rates a mount offers depend on its driver. Use it before **Set Object Motion** and **Set Track Rate Offset**, as some mounts reset the offset with the rate.
  - **Set Object Motion** *(new)* - Tracks a comet or an asteroid with the RA and Dec rates of an ephemeris (JPL Horizons, MPC), in arcseconds per hour, minute or second. The RA rate is the rate on the sky, dRA·cos(dec). It is converted at the current declination of the mount, so put this step after the slew to the object. The mount must support a track rate offset.
  - **Set Track Rate Offset** *(new)* - Adds the specified RA and Dec offsets, in arcseconds per second, to the selected track rate. The RA offset is the rate of the RA coordinate, not multiplied by cos(dec); for the rates of an ephemeris use **Set Object Motion**.
  - **Reset Track Rate Offset** *(new)* - Sets the offset to 0, which also ends the object motion.

- **Dome** *(new)*
  - **Slew Dome to Azimuth** - Slews the dome to the specified azimuth in degrees.
  - **Open Dome Shutter** / **Close Dome Shutter** - Opens or closes the shutter.
  - **Park Dome** / **Unpark Dome** - Parks or unparks the dome.
  - **Enable Dome Slaving** / **Disable Dome Slaving** - Makes the dome follow the telescope or stops it.

- **Rotator**
  - **Set Rotator Angle** - Sets the rotator angle to the specified value in degrees.

- **Flow Control**
  - **Repeat** - Repeats a set of actions for a specified number of iterations.
  - **Continue on Failure** - If an operation in the sequence fails, the execution will continue with the next action in the sequence.
  - **Abort on Failure** - If an operation in the sequence fails, the entire sequence will be aborted. This is the default behavior.
  - **Recover on Failure** - If an operation in the sequence fails, the execution will continue from the next defined **Recovery Point**.
  - **Recovery Point** - Marks a point in the sequence to resume execution if **Recover on Failure** execution policy is set. It has no effect with **Abort on Failure** and **Continue on Failure**
  - **Break If Past (Time)** *(new)* - If the given UTC time has passed, the execution skips to the next **Resume Point**.
  - **Break If Past (Hour Angle)** *(new)* - If the hour angle of the mount is past the given value in hours, the execution skips to the next **Resume Point**.
  - **Resume Point** *(new)* - Marks where the execution continues after a **Break If Past** action.

- **Devices**
  - **Select Imager Camera** - Selects an imager camera from the available options.
  - **Select Filter Wheel** - Selects a filter wheel from the available options.
  - **Select Focuser** - Selects a focuser from the available options.
  - **Select Guider Camera** - Selects a guider camera from the available options.
  - **Select Guider** - Selects a guider from the available options.
  - **Select Mount** - Selects a mount from the available options.
  - **Select Dome** *(new)* - Selects a dome from the available options.
  - **Select GPS** - Selects a GPS device from the available options.
  - **Select Rotator** - Selects a rotator from the available options.

- **Misc**
  - **Wait** - Suspends the sequence for a specified time in seconds.
  - **Wait Until** - Suspend sequence execution until given date and time in UTC.
  - **Wait for GPS** - Waits for the GPS to acquire a signal.
  - **Send Message** - Sends a message with the specified content.
  - **Set FITS Header** - add/change keyword and value in the FITS header.
  - **Remove FITS Header** - remove keyword from FITS header.
  - **Load Driver** - Loads a driver with the specified name.
  - **Unload Driver** - Unloads a driver with the specified name.
  - **Enable Verbose Logging** - Log more messages from the sequencer (default).
  - **Disable Verbose Logging** - Log less messages from the sequencer.
  - **Load Config** - Loads a configuration with the specified name.

**Wait Until** and **Break If Past (Time)** have a **Date** button. If it is checked, the given date and time is used. If it is unchecked, only the time of day is used: the action waits for (or checks) the next occurrence of this time, which is convenient for sequences that are used every night.

Once the action is placed, the user should configure it accordingly.

Actions can be freely dragged and dropped. This way the actions can be rearranged. As shown below:

![](images_v4/sequence_edit.png)

In order to remove actions, press the **(✕)** button on the right side of the action widget.

#### Enable and Disable Execution of Specific Actions

You can enable or disable specific actions in a sequence by clicking on the status LED icon. When an action is disabled, the icon will change to indicate its disabled state. Disabled actions are visually represented as shown below:

![](images_v4/disabled_action.png)

- Disabling **Repeat** Action: If a **Repeat** action is disabled, all actions nested within it will also be disabled automatically.
- Re-enabling Nested Actions: If you enable a single nested action within a disabled **Repeat** action, the **Repeat** action itself will also be enabled.

This feature allows you to selectively include or exclude actions from execution without permanently removing them from the sequence. Disabled actions are kept when the sequence is saved to a file and loaded again.

#### Sequence Flow Control

There are three sequence execution policies: **Abort on Failure**, **Continue on Failure**, and **Recover on Failure**. Each policy takes effect for the actions following it in the sequence. Policies can be changed multiple times within a single sequence.

While the first two policies are self-explanatory (as described above), **Recover on Failure** requires more attention. With this policy, if an action fails, execution will continue from the next defined **Recovery Point**. Multiple recovery points can be defined within a single sequence.

Here is an example of using execution policies:

![](images_v4/failed_sequence.png)

In this example, we:
1. Select the camera, enable its cooler and select the filter wheel and the mount
2. Unpark the mount and slew it to the target
3. Start a loop of 5 iterations to take exposures with B and V filters
4. At the recovery point, switch to **Continue on Failure**
5. Park the mount and disable the camera cooler

The sequence fails because filter "V" doesn't exist in the selected filter wheel. According to the policy set at the beginning, the sequence should recover on failure. We defined a recovery point at the end of the sequence where we shut down the equipment. At this point, we change the policy to **Continue on Failure** because we want to complete the entire shutdown section regardless of whether some actions fail.

**Break If Past** actions work in a similar way, but they do not depend on a failure. For example, a **Break If Past (Time)** action inside a **Repeat** loop with the time of the morning twilight will end the loop at dawn and the execution will continue after the next **Resume Point**, where the equipment can be parked.

#### Download Sequence from the Agent, Load from File and Save to File

The already loaded sequence can be downloaded from the selected *Scripting Agent* by clicking the download button (left button):

![](images_v4/sequence_download_load_save.png)

The sequence can be loaded from a file by clicking the folder button (the middle one) and choosing the sequence file.

The current sequence can be saved to a file by pushing the disk button (the right one) and providing a file name. The "*.js*" extension will be automatically added.

The sequence being edited or loaded will be uploaded to the *Scripting Agent* only when the sequence is started. Before that, all the changes will remain in the client only. Because of that, if the user changes the sequence while it is running the changes will not take effect. If the selected *Scripting Agent* is already running a sequence when *Ain* connects, its progress is displayed.

**NOTE:** Loading a sequence from a file or downloading it from the agent will replace the current sequence and unsaved changes will be lost.

### Start, Pause, Reset, Abort and sequence progress monitoring

The current sequence can be started with the **Run** button. This will also upload the current sequence to the *Scripting Agent* as described above. The log will show the estimated time of the sequence completion.

**Pause** will wait for the current action or exposure to complete and will pause the execution of the sequence before the next action begins. Actions are considered atomic operations from the sequencer's point of view and cannot be paused in the middle of their execution. The only exception is the **Capture Batch** action, which can be paused between individual exposures within the batch.

The **Abort** button will stop the current sequence. The completed actions will be decorated with green while the aborted one will be decorated red.

**Reset** will clear the sequence state and clear the progress.

Clicking **Run** after abort will start from the beginning.

![](images_v4/sequence_progress.png)

Progress can be monitored using the status, the three progress bars and the operation indicator as shown above. The first progress bar shows the elapsed time of each exposure. The second one shows the completed exposures in the current batch. The third one shows the sequence completion in percentages. Please note that the percentages represent the completed actions and are not related to time.

**Meridian Flip** will show if the meridian flip is enabled or disabled and if enabled it will give information on when it will happen as an offset from the transit time.

**Total Exposure** shows the total exposure time of all targets in the current sequence. It will be automatically calculated when the sequence is executed.

The **[&Sigma;]** button will update the total exposure time before the sequence is executed.

**NOTE:** Images acquired with a sequence are always saved on the server. If *Ain* is connected, they are also saved locally.

**NOTE:** The *Scripting Agent* can run one sequence at a time. If the scheduler (see the next chapter) is running a task on the same *Scripting Agent*, the **Sequence** tab will not start another sequence, and if the scheduler is waiting, *Ain* will ask before starting it.

## Scheduler

The **Scheduler** tab is the user interface of the [INDIGO Scheduler Agent](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/INDIGO_SCHEDULER_GUIDE.md). The scheduler runs imaging tasks unattended. Each task says what to observe, when it may run and how important it is, and the scheduler decides which task runs next and when, over as many nights as the tasks need.

A task is an ordinary sequence (the same as in the **Sequence** tab) with a few header lines that describe when and how it should run: the target, the constraints like the minimum altitude, the Moon distance or the time window, the priority, how many times it should run, etc. The scheduler runs the sequence of the selected task in the *Scripting Agent* of its server.

This chapter describes the user interface. The concepts, such as constraints, priorities, strategies, hooks and the night plan, are explained in detail in the [INDIGO Scheduler Agent - User Guide](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/INDIGO_SCHEDULER_GUIDE.md).

### Loading the Scheduler Agent
The **Scheduler** tab is shown when the *Scheduler Agent* is loaded on a connected service. If it is not, turn on **Settings -> Load Scheduler Agent**: *Ain* will load the agent on the connected services that have it, and on every service it connects to later. Turning it off does not unload the agent: the tab stays, and if the scheduler is running, it keeps running. The agent is just not loaded at the next connection.

The scheduler uses the *Scripting Agent*, the *Imager Agent* and the *Mount Agent* of the same service. The *Mount Agent* provides the geographic location of the site, which is needed for the altitude chart and for the planning, so it must be set correctly (see [Site Tab](#site-geographic-location-tab)).

![](images_v4/scheduler_main.png)

When the **Scheduler** tab is selected, the control area shows the state of the scheduler, the progress of the running task and the altitude chart of the night, and the image area shows the **Tasks**, **Night plan**, **Projects**, **History**, **Hooks** and **Settings** tabs. The **Projects** tab is shown only for an agent that has the project time accounting.

### Scheduler Control

![](images_v4/scheduler_control.png)

The drop-down menu at the top lists all available *Scheduler Agents*.

##### Status
- **Scheduler** - the state of the scheduler, as the *Scheduler Agent* reports it, with a LED:

  | State | LED | Meaning |
  |---|---|---|
  | Not started | grey | The scheduler has not run since the agent was loaded. |
  | Starting a task | yellow | A task is being started. |
  | Running | yellow | A task is running. |
  | Running a hook | yellow | A hook is running. |
  | Waiting for a task | yellow | Started, but no task runs: no task can run now, a planned run waits for its time, or another sequence is running. **Now** below tells why. |
  | Standby, waiting for a task | yellow | As above, but the equipment is put away by the **Idle** or **Night end** hook. |
  | Holding, unsafe conditions | red | The conditions are unsafe and nothing runs until they are safe again. |
  | Paused | yellow | Paused with **Pause**. |
  | Stopping, Stopping after the running task | yellow | The scheduler is stopping: it waits for the running task (after **Stop**) or runs the shutdown hook. |
  | Aborting, Aborting the task | yellow | **Abort** or **Abort task** was pressed and the task is being stopped. |
  | Stopped | green | The scheduler stopped normally. |
  | Stopped, see the log | red | The scheduler was aborted or stopped because of a problem. |
- **Now** - the name and the run ID of the running task and, on the second line, its planned start and end in UTC and the time left (or by how much it is over), for example "**NGC2414** #200.1" and "23:19 – 00:34 UTC, 1h 11m left". The run ID consists of the task ID and the run number, e.g. "#3.2" is the second run of task #3. When no task runs, it says why, for example "waiting: target below the altitude limit", or "nothing runs" when the scheduler is not started or is stopped.
- **Next** - the next run in the night plan with its run ID and, on the second line, its start and end in UTC and how soon it starts, for example "**NGC2841** #170.4" and "00:34 – 02:14 UTC, in 1h 11m". The date, with the year, is added when the run is not tonight.
- **Tonight** - the runs left in the night plan, the runs of the tasks and the runs of the hooks counted apart, and their total time, for example "3 runs, 1 hook planned, 3h 37m", and, on the second line, the sunset and the sunrise at the site in UTC.

Each of the rows **Now**, **Next** and **Tonight** has two lines and is shown also when no *Scheduler Agent* is selected, with a dash for every value, so nothing below it moves when the agent comes or goes.

##### Buttons
The buttons below the status control the scheduler:
- **Start** runs the startup hook and starts scheduling the tasks. Pressing **Start** while the scheduler is stopping after the running task keeps it running.
- **Pause** pauses the running task before its next operation and starts nothing new until **Resume** is pressed. The unsafe, night end and shutdown hooks still run.
- **Stop** lets the running task finish, then runs the shutdown hook and stops.
- **Abort task** aborts only the running task, and the scheduler goes on with the next one (asks for confirmation). The aborted task is not run again until it is reset or edited. It is available only while a task runs, not while a hook runs.
- **Abort** aborts the running task at once, runs the shutdown hook and stops (asks for confirmation).

The buttons have the colors described in [Widget Color Coding](#widget-color-coding): **Start** is **yellow** while the scheduler runs and **red** if it stopped with an error, **Resume** is **yellow** while the scheduler is paused, and **Stop**, **Abort task** and **Abort** are **yellow** until what they asked for is done. **Abort** is **red** if the agent refused the request.

##### Task Progress
The status, the exposure, batch and task progress bars and the total exposure of the running task are shown in the same way as in the **Sequence** tab. The **Task** bar shows the elapsed part of the expected duration of the task. The progress of the last task stays visible until the next task starts.

##### Counters
The tiles below the total exposure show the counters of the scheduler:

| Tile | Meaning |
|---|---|
| tasks | The number of tasks in the list, without the hook tasks. |
| done | The tasks of the list that are done, urgent ones too. |
| failed | The tasks of the list that failed, urgent ones too. Shown in red when it is not zero. |
| one-off done | The one-off tasks (see **Submit one-off** in [Task Editor](#task-editor)) that succeeded. A one-off task leaves the list when it ends, so it is counted here and not in **done**. |
| one-off failed | The one-off tasks that failed. Shown in red when it is not zero. |

The one-off counters are reset by **Manage -> Clear history...** in the **Tasks** tab.

##### Altitude Chart
The chart at the bottom, titled **Tonight**, shows the night from one hour before sunset to one hour after sunrise, with the UTC time on the horizontal axis and the altitude on the vertical axis:

![](images_v4/scheduler_chart.png)

- The background is shaded in sky blue for the daylight and the civil, nautical and astronomical twilight, darker towards the night.
- The dotted horizontal lines are the global minimum and maximum altitude from the **Settings** tab.
- The pale blue dotted curve is the Moon.
- The thin curves are the targets of the tasks that run tonight, and the thick parts of the curves are their runs: planned runs in the color of the target, finished runs in green (succeeded) or red (failed). A run is drawn at the position the scheduler gives for it. For a task with `@orbit`, which has no curve of its own, this is the position of the orbit at that run, so each run of a fast moving object, like a near Earth asteroid, shows only its own thick part. A run without any position has only its mark in the strip below the time axis, which shows all runs.
- The task selected in the **Tasks** list or in the **Night plan** is highlighted and labeled, with its own minimum altitude as a dotted line. The running task is labeled too.
- The red vertical line is the current time.

While the project time accounting is on (see [Projects Tab](#projects-tab)), the current semester and the time left in it are shown on the right of the title, for example "Semester 2026B, 31d 05h left". When no semester is current, it says so with a red LED, because no task can start then. The tool-tip shows the dates of the semester.

Hovering the mouse over the chart shows the time, the altitude of the targets, the Moon and the Sun and the runs at this time.

If the site is not known, the chart shows a message that the *Mount Agent* of the scheduler sets it.

### Tasks Tab

![](images_v4/scheduler_tasks.png)

The tasks are listed as cards, in the order chosen with **Order by** above the list. By **ID** they are in the order they were added. By **State** they are grouped, each group under a header with the number of its tasks: **Running & planned** (the running task first, then the planned ones by their start), **Queued**, **Unplanned**, **Deferred by accounting** (tasks whose project may not observe now, see [Projects Tab](#projects-tab)), **Held back** (disabled, failing or unreachable tasks), **Hooks** and **Finished**. By **Priority** the groups are **Urgent**, **High**, **Normal**, **Low** and **Hooks**, with the higher level first in each and the tasks with the same level in the same order as by state. By **Target type** the groups are **Coordinates** (`@target`), **Orbital elements** (`@orbit`) and **No coordinates** (hooks and tasks without a target), with the tasks in each in the same order as by state. An agent that does not give the target type has all its tasks under **Unknown target type**. While the project time accounting is on, **Project** groups the tasks by their project. A click on a group header folds the group and hides its tasks, another click unfolds it; a folded group stays folded as the list is updated. Each card has a time column on the left: the state LED, the start time and, in grey, the end time of the run of the task, for example "23:07 – 01:07" in UTC. For a planned or running task it is its run in the night plan, for a finished task its last run in the history, and a dash (–) when the task has no run. When the run is not tonight, its date with the year is shown below the times. Right of the time column are the name, the task ID and, on the right, the state of the task. The second line shows the priority, the number of done and requested runs, the retries left and the expected duration. The icon on the right of the second line, under the state, shows how the target is given: a galaxy with a small star for coordinates (`@target`), a body on its orbit for orbital elements (`@orbit`); a hook or a task without a target has no icon. The third line, in italics, shows why the task can not run now, if this is the case. The tool-tip of a card shows all the details.

The state LED is **yellow** for the running task, **green** for a finished task, **red** for a failed, expired or aborted task or for a task that can never run, and **grey** otherwise. A task aborted with **Abort task** is not run again until it is reset or edited.

The selected card has a pale blue bar on its left edge. Selecting a task selects its run in the **Night plan** and highlights its target in the chart. **Escape**, a click below the cards or **Control + Click** clears the selection. **Double-Click** on a task opens it in the task editor.

The field above the list on the left filters the tasks as you type, as the one of the **History** tab does. Text shows only the tasks whose name contains it, ignoring case, for example "jelly" shows "Jellyfish Nebula", and "#" with a number shows the tasks whose ID starts with it: "#1" shows the tasks #1, #10 and #15, and with a dot at the end, "#1.", only the task #1. While the project time accounting is on, "@" with the beginning of a project ID shows the tasks of these projects. While the list is filtered, the tasks found in folded groups are shown too, and the group headers show how many of their tasks match, for example "2 of 14". The (✕) button clears the filter. The filter changes only what is shown: the actions of **Manage** still work on all the tasks.

**Order by**, on the right of the filter, lists the tasks by **ID**, or grouped by **State** (the default), by **Priority** or by **Target type**, as described above. The choice is saved.

The buttons below the list, with the icons of the INDIGO web UI:
- **New** (plus icon) - writes a new task in the task editor.
- **Edit** (pencil icon) - opens the selected task in the task editor.
- **Duplicate** - opens a copy of the selected task in the task editor, named after it with " copy" added, for example "M31 copy". The copy is not in the scheduler until it is submitted.
- **Reset** - queues the task again with its run and retry counters cleared.
- **Delete** (trash icon) - deletes the selected task; a running task is aborted first.
- **Manage**, on the right - a menu for the whole scheduler, all the tasks at once and the history:
  - **Import tasks from files...** - loads tasks from ".task" files into the scheduler. The answer of the agent for each task is shown in the log.
  - **Export tasks to folder...** - saves all tasks as ".task" files to a folder.
  - **Reset all tasks...** - resets the counters of every task, except the running one.
  - **Delete all tasks...** - deletes every task except the hook tasks. It is available only when the scheduler is stopped.
  - **Clear history...** - clears the run history and resets the counters of the one-off tasks. It asks first, because the entries are deleted permanently and the agent keeps no copy. The tasks are not changed.

**Right-Click** on a task opens a menu with **Edit**, **Duplicate**, **Save to file...**, **Reset**, **Use as hook** and **Delete**. For the running task it also has **Abort**, the same as the **Abort task** button:

![](images_v4/scheduler_task_menu.png)

While the project time accounting is on, the menu of a task with a project also has **Show project**, which selects the project in the **Projects** tab. For a deferred task it has **Give hours to...**, which opens the cell with the hours of the project, and for a project the agent does not know **Add project...**.

**Use as hook** makes the task one of the hooks (see [Hooks Tab](#hooks-tab)). A task used as a hook should be a hook-only task, which is never scheduled as an ordinary task. If it is not, *Ain* offers to mark it as such (with `@priority hook`).

### Task Editor
The task editor opens in place of the task list with **New**, **Edit** or a **Double-Click** on a task, a run or a history entry. The back button in the upper left corner returns to the tab where the editor was opened from; the editor keeps the task.

![](images_v4/scheduler_editor_steps.png)

The top line of the editor shows whether the edited task is the same as the one in the scheduler ("Same as in the scheduler"), changed ("Modified, not submitted"), new ("Not in the scheduler") or running ("Running, read only"). The buttons on the right are:
- **New** (plus icon) - starts a new task.
- **Open** (folder icon) - opens a task file for editing.
- **Save** (disk icon) - saves the task to a file.
- **Submit** - stores the task in the scheduler. If the task was opened from the scheduler, or a task with the same name exists, it is updated and keeps its state and counters; otherwise it is added as a new task.
- **Submit one-off** - runs the task once as an urgent task: it interrupts the running task as soon as its own constraints hold. It is not stored and is removed after its run, and it is counted in the **one-off done** or **one-off failed** tile.

The second line shows the name of the task and the result of the last operation, for example "Accepted" or "Rejected" after **Submit**. The full answer of the scheduler, like the reason why a task is rejected, is shown in the log.

The running task can be viewed but not edited: the steps show their progress as in the **Sequence** tab. All other tasks can be edited and submitted while the scheduler runs.

If the editor is left with changes that are not submitted, with its back button or by selecting another tab, a bar above the task list, the night plan and the history reminds of them. **Edit** (pencil icon) returns to the editor and **Discard** (trash icon) discards the changes:

![](images_v4/scheduler_unsaved.png)

The task is edited in four pages: **Scheduling**, **Steps**, **Data** and **Text**.

#### Scheduling Page

![](images_v4/scheduler_editor_scheduling.png)

This page defines when and how the scheduler runs the task. Every field, except the task name, has a check box. An unchecked field is not written in the task and the scheduler uses its default. The tool-tips describe each field in detail. The target of the task is given by its **coordinates** or by its **orbital elements**, chosen next to the task name (see [Target by Coordinates or by Orbital Elements](#target-by-coordinates-or-by-orbital-elements)).

| Field | Description |
|---|---|
| **Task name** | The name of the task, unique, up to 40 characters, required. Next to it: **coordinates** or **orbital elements**, how the target is given. |
| **Project ID** | The project of the task, see [The Project of a Task](#the-project-of-a-task). |
| **Target** | With **coordinates**: the J2000 coordinates of the target. The search button selects the object from the database. The first slew or precise goto of the steps goes to the target; if **precise** is checked, the scheduler uses a precise goto with the given exposure to center the target. |
| **Motion** | With **coordinates**: the motion of a comet or an asteroid from an ephemeris (JPL Horizons, MPC): the RA rate on the sky, dRA·cos(dec), the Dec rate and their unit. It needs the target. The **Set Object Motion** step, which applies it, is added after the first slew or precise goto of the steps, and is removed when **Motion** is unchecked. |
| **Orbit** | With **orbital elements**: the orbital elements of a comet or an asteroid, from which the scheduler computes the position and the motion of the object at the start of every run. The edit button opens the [Orbital Elements](#orbital-elements) editor. **precise** and its exposure are those of **Target**. |
| **Priority** | The class (**urgent**, **high**, **normal**, **low** or **hook**) and the level (0-100) within the class. A **hook** task runs only as a hook. |
| **Duration** | The expected run time in minutes. Without it the scheduler estimates it from the steps. It is not a time limit. |
| **Altitude** | The minimum altitude of the target. |
| **Airmass** | The maximum airmass. |
| **Hour angle** | The hour angle range of the target. |
| **Moon distance** | The minimum distance from the Moon, optionally with a width that follows the Moon phase. |
| **Moon illumination** | The maximum Moon illumination. |
| **Darkness** | How dark the sky must be: none, civil, nautical or astronomical. |
| **Transparency** | The sky transparency needed: photometric, clear, cirrus or any. It needs a cloud sensor. |
| **Sky brightness** | The minimum sky brightness in mag/arcsec² (needs a sky quality meter). |
| **Seeing** | The maximum seeing (needs a seeing monitor). |
| **When the sky gets worse** | Continue or abort the run when the sky conditions get worse. |
| **Time window** | The UTC time window for the task: **nightly** (every night) or **absolute** (dates; the task expires when the window has passed). The whole run must fit in it. |
| **Repeat** | The number of successful runs and an optional pause between them. |
| **Retry** | How many times a failed run is repeated and after what delay. |
| **When preempted** | What happens to the task when an urgent task interrupts it: retry or fail. |
| **Enabled** | A disabled task is kept but never selected. |
| **Restore defaults** | **no** runs the task without the steps of the **Restore defaults** hook (see [Hooks Tab](#hooks-tab)). Without it the task gets them. |

When the priority class is **hook**, the constraints are disabled, as a hook task has none.

##### The Project of a Task
![](images_v4/scheduler_editor_project.png)

**Project ID** is the ID of the project the task belongs to. It is written to the FITS headers of the frames, and when the [Projects tab](#projects-tab) has the accounting on, the time of the task is charged to it. The arrow lists the projects of the scheduler with their titles and the time they have left. To find a project, type a part of its ID or title.

The project does not have to be in the list, any other text can be typed. With the accounting on, *Ain* shows **Unknown project** next to it, or **Project ID is required** when there is none. Such a task can be submitted, but it will not run until it has a project that is in the **Projects** tab. Hooks run without a project. With the accounting off every task runs, whatever its project is.

##### Target by Coordinates or by Orbital Elements
The choice next to the task name says how the target is given, and shows the fields of that kind only:
- **coordinates** - the **Target**, the J2000 RA and Dec of the object, and for a comet or an asteroid its **Motion**, the rates from an ephemeris. The rates are those of one night: for a fast moving object they have to be updated for every night. This is the choice for every object outside the solar system, as in the picture above.
- **orbital elements** - the **Orbit** of a comet or an asteroid. The scheduler computes the position and the motion of the object from the elements at the start of every run, plans the run by that position and gives both to the steps, so a near Earth object is found on every night without edits. The **Night plan** and the **History** show the coordinates of each run, and the altitude chart draws each run at its own position:

![](images_v4/scheduler_editor_orbit.png)

A task has one kind or the other: `@orbit` can not be used together with `@target` or `@motion`. Switching the choice moves the target to the other kind: a task with a checked **Target** or **Motion** gets a checked **Orbit**, and a task with a checked **Orbit** gets a checked **Target**. The values of the other kind are kept in the form but not written in the task. A task opened in the editor shows the kind it uses.

The **Orbit** field takes the elements in three forms:
- one line of `MPCORB.DAT` or `CometEls.txt` of the Minor Planet Center, pasted as it is,
- the elements of a comet by keyword, from the perihelion: `q AU e ecc i deg node deg peri deg T date [epoch date]`,
- the elements of an asteroid by keyword, from the mean anomaly: `a AU e ecc i deg node deg peri deg M deg epoch date`, for an elliptic orbit only (e < 1).

The dates are `YYYY-MM-DD.ddd` in TT, or a Julian date. Below the elements *Ain* shows what it reads from them, for example "perihelion form: q 0.7821 AU, e 0.9548, i 74.1°, epoch 2026-12-24". If the elements are invalid, it says why. If their epoch is more than 120 days away from today, an orange line warns that the target may be off position. To get current elements, open the elements editor with the pencil button and use **Find...**.

Checking **Orbit** adds the slew or the precise goto to the position of the object and the **Set Object Motion** step after it, both linked to the task, so they use the position and the motion the scheduler computes for the run. Unchecking **Orbit** removes **Set Object Motion**:

![](images_v4/scheduler_editor_orbit_steps.png)

##### Orbital Elements
The edit button of the **Orbit** field opens the elements of the task element by element, each in a field with its unit:

![](images_v4/scheduler_orbit_editor.png)

- **Form** - **q and T, perihelion (comets)**: the perihelion distance **q** and the time of the perihelion **T**, or **a and M, mean anomaly (asteroids)**: the semi-major axis **a** and the mean anomaly **M** at the epoch. A change of the form converts the elements. An open orbit (e of 1 or more) has the perihelion form only.
- **e**, **i**, **Ω**, **ω** - the eccentricity, the inclination, the longitude of the ascending node and the argument of the perihelion, in degrees.
- **Epoch of the elements** - the date the elements are for. The mean anomaly form needs it, the perihelion form may be without it; with it the scheduler can warn when the elements are old.
- **@orbit** - the value the task gets. Elements loaded from an MPC line and not changed are kept as that line.
- **Find...** - finds the elements by the name of the object, see below.

Below them the editor shows what it reads from the elements or why they are invalid. **OK** is enabled when the scheduler accepts the elements, and puts them into the task.

##### Finding the Elements
**Find...** in the orbital elements editor searches for a comet or an asteroid by its name or designation, for example "12P", "C/2023 A3", "Eros" or "2024 YR4":

![](images_v4/scheduler_orbit_search.png)

- **Online at JPL** - searches the Small-Body Database of JPL and gets the osculating elements of today from JPL Horizons, so the epoch is today. The name typed is sent to JPL. When Horizons has no elements of the object, those of the database are used.
- **Element files** - `MPCORB.DAT`, `CometEls.txt` or other files of the Minor Planet Center in their format, searched without the network. **Choose files...** selects them and *Ain* remembers them, **Forget the files** clears the list. The files are found at [minorplanetcenter.net](https://minorplanetcenter.net/iau/MPCORB/): `CometEls.txt`, and `MPCORB.DAT.gz`, to be unpacked.

**Search** or **Enter** lists the objects found and where they come from. When the name matches several objects at JPL, they are listed and the elements of the one picked are fetched with **Use**. The selected object shows what *Ain* reads from its elements and the elements themselves. **Use** or a **Double-Click** puts them into the editor. A task without a name, or still named "New task", gets the name of the object, as with the search of **Target**.

#### Steps Page
The steps of the task are edited the same way as a sequence in the **Sequence** tab (see [Sequences](#sequences)). The card at the top shows the task name and its scheduling; a **Double-Click** on it opens the **Scheduling** page.

Steps with coordinates, such as **Slew** or **Precise Goto**, have a link button next to the magnifier. When it is on (the icon is bright), the step uses the target of the task and its fields show *task target*. When it is off (the icon is dim), the step uses its own coordinates. When the target is set on the **Scheduling** page, the first slew or precise goto is updated to use it, or one is added. The link button of **Set Object Motion** makes the step use the **Motion** of the task, its rates and their unit, instead of its own, and is on by default. Time based steps such as **Wait Until** have a **Date** button; in tasks it is unchecked by default, so that the step uses the time of day of any night.

#### Data Page

![](images_v4/scheduler_editor_data.png)

How the frames of the task are saved and labelled:
- **Folder** - the subfolder for the frames of this task (see [Where the Data Goes](#where-the-data-goes)).
- **Observer** and **Principal investigator** - written to the FITS headers of the frames.

#### Text Page

![](images_v4/scheduler_editor_text.png)

The whole task as text, with syntax highlighting: the `// @key value` header lines followed by the sequence. Everything can be edited here. When another page is selected, the text is read back into the visual pages; if the text has code other than steps, or a value the pages can not show, the task can only be edited as text.

Task files written by hand or by other programs can be opened in the editor too. More examples can be found in the [INDIGO Scheduler Agent - User Guide](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/INDIGO_SCHEDULER_GUIDE.md).

### Night Plan Tab

![](images_v4/scheduler_plan.png)

The forecast of the rest of the night: the planned runs of the tasks and their order. The plan assumes that every run succeeds and takes its expected duration, and it is updated as the night goes on. Each card shows in its time column the state LED and the start and end time (UTC) of the run, with the date below when the run is not tonight, then the task name, the run ID and on the right the state of the run (**PLANNED** or **RUNNING**). The second line shows the priority, the run number, the quality of the slot, and the reason for the planning, if any (e.g. a meridian flip), and on the right, under the state, the icon of the target type, as in the **Tasks** list, and the J2000 coordinates of the run, for example "00:42:44 +41:16:09": the position of `@target`, or of `@orbit` at the start of the run. The bar under each card shows the night, with the twilight in sky blue, the run and the current time as a red line, as in the altitude chart.

Selecting a run selects its task in the **Tasks** tab and highlights it in the chart. **Double-Click** on a run opens its task in the editor.

### Projects Tab

![](images_v4/scheduler_projects.png)

An observatory that shares its time between projects can let the scheduler keep the books. Each project gets a number of hours for each semester, a task names its project in the **Project ID** field (`@project`), and every successful run is charged to it. With **Accounting on** a task starts only when its project has hours left in the current semester. The other tasks wait under **Deferred by accounting** in the **Tasks** tab with the reason. Hooks always run and are never charged. With the accounting off all the tasks run and nothing is charged, but the semesters, the projects and the hours can still be edited, so everything can be prepared in advance.

Below the check box are the current semester with its dates, the time left in it, the part of it that has passed, and the next semester. The table shows the projects in the current semester:

- **Project**, **Title** - the ID of the project, as in `@project`, and its title. The ID can not be changed later.
- **Tasks** - the number of its tasks.
- **Hours** - the time given to the project. It is edited in the cell, see below.
- **Used** - the time charged to the project, with the adjustments.
- **Planned** - the time of its runs in the night plan.
- **Left** - the hours less the used time. It is below zero when the last run took longer than the time that was left, because a run is never cut short.
- **Use** - the used time in green, the planned time in orange and the rest in grey. The whole bar is **red** when the project has no time left in this semester. This is not an error, the project has reached its limit.

The last row is the total. A click on a column header sorts the table by it, another click reverses the order. The field above the table shows only the projects whose ID or title contains the text, and the total is then of these projects only.

To change the hours, **Double-Click** on the cell or select it and type. The time can be typed as "12h30", "12:30", "12.5" or "45m". **Enter** sends it to the agent and **Escape** cancels it. An empty cell takes the hours away, so the project has none in this semester. A value that is not accepted stays in the cell in red, and its tool-tip shows the reason. For example, the agent does not take the hours away from a project that has already used some; set them to 0 instead.

The buttons below the table:
- **New project** - adds a project with its ID and title.
- **Edit project** - changes the title of the selected project, as a **Double-Click** on its name does.
- **Adjust time** - corrects the used time of the selected project, see below.
- **Delete** (trash icon) - deletes the project with its hours in all semesters. It asks first. Its tasks stay, but they are deferred.
- **Show tasks** and **Show history**, on the right - show only the tasks or only the history of the selected project in their tabs.

#### Semesters

![](images_v4/scheduler_hours.png)

**Semesters...** opens a window with the hours of every project in every semester. The current semester is tinted blue and the ended ones are grey. The hours are edited in the cells as in the **Projects** tab, also those of ended and future semesters. The current cell has a blue frame, and **Edit semester** opens the semester of this cell. The window can stay open while you work in the other tabs. Projects are added, edited and deleted in the **Projects** tab, and the window shows the change at once.

**New semester** adds a semester:

![](images_v4/scheduler_new_semester.png)

*Ain* suggests the name and the times of the one after the last semester. The times are in UTC. An **Open** semester has no end; only the last one can be open, and it ends when a later one is added. **Copy hours from** gives each project the same hours as it had in the chosen semester, so only the differences remain to be typed. Add the next semester before the current one ends, because no task of a project starts while there is no current semester.

**Edit semester** changes the start and the end of a semester. **End now** sets the end to the present time, and **Delete...** deletes the semester with all the hours in it, after a question. The name of a semester can not be changed.

#### Adjusting the Used Time

![](images_v4/scheduler_adjust.png)

**Adjust time** gives time back to a project with **Refund**, for example when the dome was half closed during a run, or takes more with **Charge**, for example for observations made by hand. The reason is required and is kept in the history. The cards below show in large digits the used time and the time left after the change, with the present ones next to them, and the line under them tells when deferred tasks may start again or when no time will be left. No more than the used time can be refunded: the **Used** card becomes red and shows how much is too much. For a semester that is not the current one only its hours are shown.

### History Tab

![](images_v4/scheduler_history.png)

The finished runs, oldest first. Each card shows in its time column the state LED and the start and end time (UTC) of the run, with the date below when it was not tonight, then the task name, the run ID and on the right the result of the run: **green** for succeeded, **red** for failed, aborted or preempted runs. The second line shows the priority, the run number and the quality, and on the right, under the result, the icon of the target type, as in the **Tasks** list, and the J2000 coordinates the run was given. For a task with orbital elements they change from run to run: in the picture *1 Ceres* is at 07:28:50 +28:46:49, and four nights earlier it was at 07:32:21 +28:19:59. The unsafe holds and the stops of the scheduler are listed too, with their reason in italics. The list follows the newest entry, like a log. The runs can not be selected, as in a log, but a **Double-Click** on a run opens its task in the editor.

The field above the list on the left filters the history as you type. Text shows only the runs of the tasks whose name contains it, ignoring case, for example "jelly" shows the runs of "Jellyfish Nebula". "#" with a number shows the runs whose ID starts with it: "#1" shows the runs of the tasks #1, #10 and #15, "#15." only the runs of the task #15, and "#15.1" its run #15.1, and #15.10 if there is one. The (✕) button clears the filter.

While the project time accounting is on, the second line of a run shows its project and the time charged to it. The changes of the accounting are listed too: **Semester** (a semester added, changed or deleted), **Hours** (the hours of a project changed), **Adjustment** (with the time charged or refunded and the reason) and **Balance** (the balance of a project at the end of a semester). In the filter, "@" with a project ID, for example "@2026B-017", shows only the runs and the changes of this project, and "@" with the beginning of an ID those of all the projects whose ID starts with it.

The history is cleared with **Manage -> Clear history...** in the **Tasks** tab.

### Hooks Tab

![](images_v4/scheduler_hooks.png)

Hooks are tasks that run at specific moments to prepare and to put away the equipment, for example to cool the camera and unpark the mount at startup, and to park the mount and close the dome at shutdown. Any stored task can be selected for each hook:

- **Startup** - when the scheduler starts.
- **Shutdown** - when the scheduler stops.
- **Night start** / **Night end** - at the start and at the end of every night with work.
- **Idle** - when no task could start for the **Idle hook delay**.
- **Resume** - before the next task after the **Idle** or **Night end** hook.
- **Unsafe** - when the conditions become unsafe (needs the *Auxiliary Agent* and a safety device such as a weather station).
- **Safe** - when the conditions have been safe again for the **Safe delay**.
- **Restore defaults** - at the start of every scheduled task, so that each task starts from the same equipment state, whatever the task before it changed. The steps of this task run as the first steps of the task, not as a sequence of their own, and they can only set things up: for example the camera mode, the frame type, the full frame, the gain and offset, dithering, the file name template, the track rate and FITS headers. Captures, waits, slews, focusing, the filter and the cooler are not allowed. The agent checks the task when it is selected or edited, and refuses to start while it is invalid; the reason is shown in the log. The other hooks and the tasks with **Restore defaults** set to **no** run without these steps. Older agents do not have this hook.

The **Hook timing** section sets how dark it must be for the night hooks (**Night limit**), offsets of the night start and end in minutes, the **Idle hook delay** and the **Safe delay**.

All changes on the **Hooks** and **Settings** tabs are sent to the agent immediately.

### Settings Tab

![](images_v4/scheduler_settings.png)

- **Observation data**
  - **Task name as object name** - the task name is used as the object name of the frames.
  - **Task FITS keywords** - the frames get the task name, the run and the night in the FITS keywords SCHTASK, SCHRUN and SCHNIGHT.
  - **Folder per task** - the frames of each task are saved in their own folder (see below).
  - **Folder per project** - the frames of each task with a project (set on the **Scheduling** page of the task editor) are saved in a folder named after the project. With **Folder per task** too, the task folder is inside the project folder.
  - **Base subfolder** - the folder of the task folders, relative to the folder of the *Imager Agent*. It can use placeholders, like "%-N" for the night. Empty puts the task folders directly into the folder of the *Imager Agent*.
- **Task selection** - the **Strategy**: **Compact** starts the best task as soon as one can run and fills the night from dusk; **Best visibility** plans the whole night and places the runs where their targets stand highest. The weights fine-tune the selection; see the [INDIGO Scheduler Agent - User Guide](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/INDIGO_SCHEDULER_GUIDE.md) for details.
- **Target altitude** - the global minimum and maximum altitude for all targets. The altitude of a task can only raise the minimum.
- **Sky conditions** - how long the sky conditions must hold, and after how many minutes a reading of the sensors is considered stale.
- **Safety** - what missing safety information means: **Treat as safe** or **Treat as unsafe**.
- **Timings** - the check interval and the start and stop timeouts.
- **Task duration estimate** - the time counted for each operation (focusing, slewing, calibration, etc.) and the overheads per frame and per operation, used to estimate the duration of a task without `@duration`.

### Where the Data Goes
The images of the scheduler tasks are saved on the server by the *Imager Agent*. With **Folder per task**, each task gets its own folder, named after the task (or after its **Folder** field), inside the **Base subfolder**. With **Folder per project**, the tasks of a project are saved in a folder named after the project, and with both, each task gets its own folder inside the project folder, for example "scheduler/2026-11-20/SURVEY-7/M31 LRGB". A task without a project gets no project folder.

The *Imager Agent* lists the images for download only in the folders at most 4 levels deep. The task folder is one level and the project and task folders together are two, so keep the **Base subfolder** at most 3 levels deep with **Folder per task** alone, and at most 2 levels deep with both. The default, "scheduler/%-N", is 2 levels deep. A task can also choose a folder with the **Set Subdirectory (on server)** step. When the images are downloaded from the [Remote Images Tab](#remote-images-tab), the same subfolders are created inside the local folder of the night in the data directory.

## Focusing
Focusing is a feature of the *Imager Agent* and it works with the selected imager agent.

![](images_v4/focus_main.png)

##### Focuser
All focuser devices available to the selected *Imager Agent* will be listed here. The correct one should be selected.

##### Absolute Position
The current focuser position will be displayed here. Entering a new value and pushing the **[>]** button will move the focuser to the new position. It can be used to assist the focusing by roughly moving to focus or retracting the focuser at the end of the imaging session.

##### Relative Move
Relative move will help achieve precise focus manually. The value represents how many steps, relative to the current position, the focuser should move when the **[>>]** (focus out) or **[<<]** (focus in) button is pushed.

##### Buttons
**Preview** takes exposures for manual focusing, **Focus** starts the focusing process and **Abort** stops it.

##### Reference T (Temperature)
The current temperature will be shown if the focuser has a temperature sensor. If **Auto compensation** is checked, the focus will be automatically corrected with the temperature change if the compensation factor is set in the **Misc** tab. This value must be determined by the user since it is setup dependent.

### Statistics Tab
![](images_v4/focus_statistics.png)

Essential focusing statistics along with a graphical representation will be displayed during manual or automatic focusing. The information displayed depends on the focus estimator being used. For the "U-Curve (HFD)" and "Iterative (HFD/Peak)" estimators, the half flux diameter (HFD) is shown on the graph, and the current and best HFD, FWHM, the drift and the peak value below it. For "Iterative (RMS/contrast)", the contrast will be shown, and for "Iterative (Bahtinov)", the Bahtinov mask focus error.

### Settings Tab
![](images_v4/focus_settings.png)

##### Exposure Time
Exposure time in seconds used during the focusing process.

##### Estimator and Focus Mode
The focus estimators provided by the *Imager Agent*, such as "U-Curve (HFD)", "Iterative (HFD/Peak)", "Iterative (RMS/contrast)" and "Iterative (Bahtinov)", are listed in the **Estimator** drop-down. The focus mode next to it can be "Manual" or "Auto".

##### Star Selection X/Y
The coordinates of the star that will be used for HFD focusing should be entered here. **Right-Click** on the image will load the coordinates of the cursor here and will move the selection overlay (a green square).

##### Star Count and Radius
The number of stars used for focusing and the radius, in pixels, of the aperture used to estimate FWHM and HFD. **Clear star selection** (**Shift + Backspace**) clears the selection and the agent will select the stars again.

##### Autofocus Settings
The steps, backlash, stacking and backlash overshoot of the autofocus. For the "U-Curve (HFD)" estimator, the step fields become **Sample step** and **Samples**. Auto focus configuration is described in the [INDIGO Imager Agent - Autofocus Tuning Guide](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/IMAGING_AF_TUNING.md).

### Misc (Miscellaneous) Tab
![](images_v4/focus_misc.png)

##### Save Bandwidth
To transfer less data through the network, sub-frames with sizes of 10 or 20 radii centered around the selection can be used. This is applicable only for the "Iterative (HFD/Peak)" estimator.

##### Focus Compensation
This is the temperature compensation factor, in steps per degree Celsius. It specifies how many steps will be applied when **Auto compensation** is ON with each degree change of the ambient temperature.

##### On Focus Failed (Peak/HFD)
This defines what to do if the autofocus procedure fails. If **Return to the initial position** is checked, it will return to the starting position; otherwise, it will just stop. This applies to the "Iterative (HFD/Peak)" estimator only. With "Iterative (RMS/contrast)", it will always stop.

##### Invert IN and OUT Motion
If the focuser is inverted and retracts on focus out motion, the motion should be inverted. This drop-down menu will be active if the selected focuser supports motion inversion.

## Guiding
*Ain* uses the service *Guider Agent* for guiding. The top drop-down menu has a list of all available guider agents, and the appropriate one should be selected.

![](images_v4/guider_main.png)

##### Camera
All cameras available to the selected *Guider Agent* will be listed here. The appropriate one should be selected.

##### Guider
All guider devices available to the selected *Guider Agent* will be listed here. The appropriate one should be selected. They can be part of the mount or the ST4 port of the guiding camera.

##### Buttons
- **Preview** button will start a loop of exposures with the guider camera.
- **Calibrate** button will start the calibration process during which the guiding parameters will be determined automatically.
- **Guide** button starts the guiding process.
- **Stop** button will stop each of the above processes.

### Statistics Tab
![](images_v4/guider_statistics.png)

The drop-down menu next to the title selects how the drift is displayed: as a **Graph** over time, as a **Target** (a polar plot of the recent drift, where a tight cluster in the center means good guiding), or **Both** side by side. What is displayed (RA / Dec drift in pixels or arc seconds, the guiding pulses, or the X / Y drift) is selected in **Settings -> Guider Graph**. While dithering, the graph has a shaded background and the image area shows "Dithering...".

Below the graph, the current drift, the correction and the RMSE (root mean square error) of the guiding are shown. The RMSE is computed **since guiding started** (session) or over the **recent frames only** (short-term), as selected in **Settings -> Guider RMSE Averaging**.

##### Response RA / Dec
The correction response bars show how well the guiding is tuned on each axis. They need a couple of minutes of steady guiding (100 frames) to become meaningful. When the marker is in the green center band, the axis is well tuned. To the right, the axis is under-correcting: the drift is not removed fast enough, try a stronger response. To the left, it is over-correcting: the error alternates sign frame after frame (oscillation), try a gentler response. A slight bias to the right is usually preferable. The tool-tip of each bar gives the verdict.

### Settings Tab
![](images_v4/guider_settings.png)

##### Exposure
Exposure time and delay between exposures can be specified in this section. Both are in seconds.

##### Guiding
*Guider Agent* provides several algorithms for drift detection and several options for guiding in declination. Both can be selected here. The detection modes are described in [INDIGO Guider Agent - Detection Modes](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/INDIGO_GUIDER_DETECTION_MODES.md).

In "Selection" guiding, the primary star can be selected by **Right-Clicking** on the star or by entering the coordinates in the **Star Selection X/Y** fields. The radius of the circle where the star can drift between two consecutive frames is specified in the **Selection radius** field. For multi-star "Selection" guiding, the number of stars to be used can be specified in the **Star count** field.

Only the first star can be selected manually or automatically. All other stars can only be auto-selected. The list of the selected stars can be cleared by pushing the **Clear star selection** button (**Control + Backspace**). This will force the *Guider Agent* to make a new selection when any process is started.

If the declination guiding runs away after a meridian flip, **Reverse Dec speed after meridian flip** should be checked. Some mounts track their "side of pier" state and automatically reverse the direction of the declination motor after a meridian flip. Other mounts do not do this. There is no way for INDIGO to know this in advance. This is why INDIGO needs this to be specified.

In "Donuts" guiding, the whole frame is used to detect drift, but some cameras have an unusable border around the frame. This can interfere with the guiding, and this area can be excluded by specifying **Edge Clipping**.

### Corrections Tab
![](images_v4/guider_corrections.png)

##### Correction Limits
The minimum error that is corrected, in pixels, and the minimum and maximum length of the guiding pulse, in seconds.

##### RA and Dec Corrections
The correction **Mode** of each axis is selected from the modes provided by the *Guider Agent*, and the parameters below it change with the mode:
- **PI controller** - **Aggressiveness** and **Integral gain**; the **I stack** sets how many frames the integral term uses.
- **Hysteresis** - **Aggressiveness** and **Hysteresis**.
- **Linear Trend** - **Aggressiveness**.
- **Predictive PEC** (RA only) - the **Reactive** and **Prediction gain** and the **Worm period** (0 means it is measured automatically). The model learns the periodic error of the mount and corrects it before it shows up.
- **Multi Kernel GP** (RA only) - like **Predictive PEC**, with a second stage period for mounts with more than one periodic component.
- **Resist Switch** (Dec only) - **Aggressiveness** and **Fast-switch threshold**: the Dec corrections change direction only when the error is consistent or larger than the threshold.

The correction modes and their tuning are described in [INDIGO Guider Agent - Correction Modes](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/INDIGO_GUIDER_CORRECTION_MODES.md), [INDIGO Guider Agent - PI Controller Tuning](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/GUIDING_PI_CONTROLLER_TUNING.md) and in [Guider Agent README](https://github.com/indigo-astronomy/indigo/blob/master/indigo_drivers/agent_guider/README.md).

### Calibration Tab
![](images_v4/guider_calibration.png)

##### Calibration Process Settings
The maximum number of calibration steps, the minimum drift in pixels the calibration must achieve, and the length of a calibration step in seconds ("Auto" if the agent selects it).

##### Guider Calibration Data
The **Dec Backlash** (the check box enables backlash compensation while guiding), the **Axis rotation angle** and the **RA/Dec speed** are computed during the calibration, but they can be fine-tuned manually.

##### Predictive PEC / Multi Kernel GP
When the RA correction mode is **Predictive PEC** or **Multi Kernel GP**, this section shows how much of the model is learned and the periods measured by it. The boxes are orange while the model is learning and green once it is learned. The delete button discards the learned model.

### Misc (Miscellaneous) Tab
![](images_v4/guider_misc.png)

##### Save Bandwidth
The guiding is done on the server and *Ain Imager* needs the images only for visualization, so sub-frames around the selected stars can be used. JPEG previews of the guider camera are selected in **Settings -> Preview Mode** (see [Preview Mode](#preview-mode)).

##### Camera Settings
Frame format, gain, and offset of the guiding camera can be specified in this section.

##### Guider Scope Profile
The focal length of the guider scope should be entered in order to enable the drift to be displayed in arc seconds. Otherwise, **Settings -> Guider Graph -> RA / Dec Drift (arcsec)** will have no effect, and the statistics and graph views will be in pixels.

### Guiding Log
When **Settings -> Save Guiding Log** is checked, *Ain* writes a guiding log file "ain_guiding_YYYY-MM-DD.log" in the date folder of the [data directory](#data-storage). Each guiding session starts with a header with the camera, the guider, the mount coordinates, the detection method, the correction settings and the calibration data, followed by the drift, the RMSE and the corrections of each frame and whether it was taken during dithering. The log can be analyzed with [Ain Guide Log Viewer](#ain-guide-log-viewer).

## Telescope Control
*Ain* uses the service *Mount Agent* to control mounts. The top drop-down menu has a list of all available mount agents and the appropriate one should be selected.

If the displayed image is solved a **Right-Click** on it will copy the coordinates under the mouse cursor in the **RA / Dec input** boxes and pushing **Goto** button will slew the telescope to these coordinates. **Control + Right-Click** will copy and slew the telescope in one action.

![](images_v4/telescope_main_solved.png)

##### Mount
All mounts available to the selected *Mount Agent* will be listed here. The appropriate one should be selected.

##### Az / Alt
Displays current target Azimuth and Altitude and uses color coding to give a visual clue of the target suitability to be observed:
* **Green** - the target is high above the horizon and is good to observe.
* **Yellow** - the target is low above the horizon.
* **Red** - the target is very low or below the horizon.

##### LST / Transit In
The local sidereal time and the time to the transit of the target.

##### RA / Dec Input
In these fields the target Right ascension and Declination should be entered. They will be used for goto if **Goto** is button is pushed or to synchronize the mount to these coordinates if **Sync** is button is pushed.

### Main Tab
![](images_v4/telescope_main.png)

##### N S W E buttons and slew rates
The mount can be moved by pushing **N S W E** buttons. The speed is selected from four available presets. The slowest is **Guide rate** and the fastest is **Max rate**.

##### Side of Pier
Shows on which side of the pier the telescope is.

##### Tracking / Not Tracking
This check box controls the mount tracking. The mount tracking is enabled if it is checked.

##### Go Home
Checking this check box will slew the mount to its home position.

##### Park / Parked / Unparked
Checking this checkbox will slew the mount to its park position, unchecking it will unpark the mount.

##### Joystick Control
All available joysticks will be listed here. The mount can be controlled with the selected joystick/gamepad. The button operation of the joystick can be configured in the driver through *INDIGO Control Panel*.

### Object Tab
![](images_v4/telescope_object.png)

Typing in the **Search** field will update the object list as you type with the objects that match the pattern. Once the desired object is selected its coordinates will be loaded in telescope coordinate fields and clicking on **Goto** will point the telescope to the selected object.

Each object in the list has a tool tip with information about the object like coordinates, magnitude and type.

#### Manage Custom Objects
Custom objects can be added by clicking on the **[+]** button in the object tab. The following dialog will appear:

![](images_v4/add_object.png)

The data fields should be filled and the **Add object** button should be pushed to create the custom object.  The current telescope coordinates can be loaded in the **Right ascension** and **Declination** fields by pushing the target button.

Pushing the **[-]** button will remove the selected custom object. Please note that standard library objects can not be removed. If **Custom objects only** is checked, only the custom objects are listed.

### Solver Tab
![](images_v4/telescope_solver.png)

In the solver tab the user should select the image source and exposure time to be used. Three operations can be performed:
- **Precise Goto** - the selected agent will slew the telescope to the input coordinates and then perform solve and center.
- **Solve & Center** - the selected agent will take an exposure, solve it, and using the solution as a reference will perform a precise goto to the target coordinates.
- **Solve & Sync** - the selected agent will take an exposure, solve it, and the solution will be sent to the telescope as a reference (sync the telescope with the solution). This will allow precise goto in the vicinity.

### Rotator Tab
![](images_v4/telescope_rotator.png)

In the **Rotator** drop-down menu, all available rotators will be listed. The selected rotator will be used.

The gauge shows the rotator position: 0° is at the top and the angle grows clockwise. The filled marker is the current position and the hollow marker is the target. The gap in the scale shows the travel limits of the rotator, if any. The gauge blinks while the rotator is moving and it is mirrored if **Reverse direction** is checked.

The **Position** can be entered in the spinbox or picked by dragging on the gauge. The **[>]** button will move the rotator to the selected angle (and abort the move while moving). The sync button will sync the rotator to the selected angle.

If the **[+]** or **[-]** buttons are pressed, the rotator will move clockwise or counterclockwise relative to the current position with the angle entered in the second spinbox.

**Parallactic angle** and **Derotation rate** are shown for Alt-Azimuth mounts. **Start derotation** will start the compensation for the field rotation introduced by the Alt-Azimuth mounts, and the LED shows the derotation state.

### Dome Tab
![](images_v4/telescope_dome.png)

In the **Dome** drop-down menu, all domes available to the selected *Mount Agent* will be listed. The selected dome will be used.

The drawing shows the dome and the telescope seen from above. The slit turns with the dome azimuth and is drawn open or closed, and the telescope is drawn at its azimuth and altitude with its line of sight, so it is easy to see if the slit is in front of the telescope. The type of the dome (classic, half dome or clamshell) and its dimensions are taken from the dome driver.

- **Park** / **Parked** / **Unparked** - parks or unparks the dome.
- **Shutter open** / **Shutter closed** - opens or closes the shutter.
- **Azimuth** - the current azimuth of the dome. A new azimuth can be entered in the spinbox; the **[>]** button slews the dome to it and the sync button sets it as the current azimuth (asks for confirmation).
- The **[+]** and **[-]** buttons move the dome clockwise or counterclockwise by the angle entered next to them.
- **Slave to mount** - keeps the dome slit in front of the telescope. The LED shows the slaving state.

### Site (Geographic Location) Tab
![](images_v4/telescope_site.png)

In the **Source** drop-down menu, all available geo-location sources will be listed. Examples include the GPS device selected in the **GPS** tab or the selected **Mount Agent** coordinates, which are set in the **Set Location / Time** section.

If **Keep mount time synchronized** is checked, whenever the time or geo coordinates of the source are changed, the mount will also be updated. This is somewhat dangerous as the GPS may lose its signal and the mount will lose alignment.

### GPS Tab
![](images_v4/telescope_gps.png)

In the **GPS** drop-down menu all available GPS devices will be listed. The selected GPS can be used as a time and geographic coordinates source in the **Site** tab. It also shows the position data from the selected device.

### Polar Align Tab
![](images_v4/telescope_polaralign.png)

**Start alignment** takes and solves the frames while the mount moves in hour angle by **Hour Angle move**, then reports the total polar error and the azimuth and altitude errors with the direction to turn the adjustment knobs. **Recalculate error** takes a new frame after an adjustment and updates the error, and **Stop** ends the procedure.

While this tab is active and the alignment is in progress, the image area shows the **Polar Error** overlay:

![](images_v4/telescope_polaralign_overlay.png)

The marker shows the position of the pole relative to the target in the center. The scale of the circles follows the error: 1' and 6' for errors up to 6', 10' and 60' up to 1°, 1° and 5° up to 5°, and 5° and 15° above that. On the right are the azimuth and altitude errors, with arrows that show the direction of the correction. The color shows how big the error is: green below 1', orange from 1' to 6' and red above 6'.

Performing the telescope polar alignment procedure is described in detail in [INDIGO Astrometry Agent - Polar Alignment Guide](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/POLAR_ALIGNMENT.md).

## Plate Solving
*Ain* can use one of two plate solving agents, selected in **Settings -> Plate Solver Agent**:
- **Astrometry** (*Astrometry Agent*) - uses the Astrometry.net solver and its index files.
- **INDIGO Solver** (*Platesolver Agent*) - the INDIGO plate solver. Its index files must be installed and selected in **Platesolver Agent > Index management** in *INDIGO Control Panel* (or with [Ain Platesolver](#ain-platesolver)).

Changing the selection unloads one agent and loads the other on all connected services. The choice is remembered and applied when *Ain* connects. The agent can not be changed while it is solving.

Plate solving configuration and usage is described in [INDIGO Astrometry Agent - Plate Solving Guide](https://github.com/indigo-astronomy/indigo/blob/master/indigo_docs/PLATE_SOLVING.md) and in [Astrometry Agent README](https://github.com/indigo-astronomy/indigo/blob/master/indigo_drivers/agent_astrometry/README.md)

![](images_v4/solver_main.png)

**Image source** selects the agent whose images are solved: one of the *Imager Agents* or *Guider Agents*, or "Upload File". If a local file needs to be solved, **Image source** should be set to "Upload File". In this case, pushing the **Solve** button will display a file select dialog for choosing the file to be solved.

**Filter** selects the filter used for solving. It is offered when the image source is an *Imager Agent* with a filter wheel; "Current filter" keeps the filter in use. This is useful when the narrowband filters need very long exposures to solve.

If the displayed image is solved a **Right-Click** on it will copy the coordinates under the mouse cursor in the **RA / Dec input** boxes and pushing **Goto** button will slew the telescope to these coordinates. **Control + Right-Click** will copy and slew the telescope in one action. This can be used to center a certain object in the frame. The telescope coordinates offset regarding to the solved image coordinates will be taken in to account, unless the solved image is an Uploaded file. In this case the solved coordinates will be used as most likely the telescope is pointing to another coordinates and the offset can not be calculated.

If you use the target button (next to the solution status indicator) to load the solved image center in to **RA / Dec input** fields, the coordinates will NOT be adjusted to compensate for the telescope coordinates offset.

NOTE: If you want to get the same framing of an object as in a previous session, upload and solve a frame from this session and  **Right-Click** or **Control + Right-Click** on the image center and center the telescope to these coordinates as described above. Then if the rotation angle is different, rotate the camera until the same rotation angle is reached as the rotation ange of the reference frame.

## Accessing Advanced Device and Agent Settings

*Ain Imager* provides access to a subset of the standard properties of the devices and agents. The whole set of properties can be monitored and modified with the *INDIGO Control Panel*, free and open source application available for Linux, Windows and macOS.

 ![](images_v4/ICP.png)

 *Ain* provides a shortcut to it from **File -> INDIGO Control Panel**.

*INDIGO Control Panel* is essential for the initial service configuration like loading the necessary drivers and initial device configuration.

## Managing Service Configurations

Note: This feature is experimental!

*Ain Imager* can use *Configuration Agents* running on INDIGO services to manage the configuration of each service. It can save, load, delete and create new configurations for each INDIGO service. The configuration manager dialog can be accessed from **File -> Manage Service Configurations**.

![](images_v4/config_manager.png)

Available configuration agents will be listed in the top drop-down menu and available configurations will be listed in the **Configuration** combo box.

More information about configuration management can be found in [INDIGO Configuration Agent README](https://github.com/indigo-astronomy/indigo/blob/master/indigo_drivers/agent_config/README.md).

## Companion Applications

The *Ain* suite includes several small applications that work without an INDIGO server.

### Ain Viewer
*Ain Viewer* is an image viewer for FITS, XISF, RAW and JPEG images with the same image area as *Ain Imager* (stretching, debayering, zooming, image statistics, **Image Inspector**). **Next Image** and **Previous Image** browse the images in the folder. It can show the FITS header (**Image Info**), save the view as PNG, convert RAW images to FITS and quickly stack the selected images. Images can also be opened by dropping them in the window.

### Ain Platesolver
*Ain Platesolver* is an image viewer with a built-in plate solver; it does not need an INDIGO server.

![](images_v4/ain_platesolver.png)

- **Solve** - **Solve Image** solves the opened image. On the solved image the RA and Dec under the mouse are shown and the deep sky objects and the brightest stars can be drawn over the image (**Deep sky** and **Stars**). The solution can be copied (**Copy Coordinates**, **Copy Solution**) or saved next to the image as a ".wcs" file (**Save WCS**), like Astrometry.net and ASTAP do.
- **Hints** - the search radius, the approximate coordinates, the pixel scale, the parity, the downsampling, the depth and the time limit.
- **Indexes** - the index files: checking an index downloads it, unchecking it deletes it, and **Use indexes** selects the ones used for solving. The best index has a scale near 0.7 x the size of the frame.

### Ain Guide Log Viewer
*Ain Guide Log Viewer* analyzes the guiding logs written by *Ain* (see [Guiding Log](#guiding-log)). Open a log with **File -> Open Guiding Log...** or drop it in the window and select the guiding session. It shows the settings of the session, the RMSE and the peak errors (optionally without the dithering frames), the correction response of each axis and the graph of the guiding. **PE Reconstruction** reconstructs the periodic error of the RA axis and **PE Spectrum** shows its frequency spectrum with the worm period and its harmonics. Both can be exported to CSV.

![](images_v4/ain_guidelog_viewer.png)

**PE Reconstruction** reconstructs the RA periodic error from the corrections and the residual error of the samples shown on the graph: the error the mount would have without guiding (yellow) and the residual error after guiding (gray). It shows the peak-to-peak and RMS periodic error, the residual RMS and how much of the error the guiding suppressed. The calibration and the declination are taken from the log and can be corrected; the curve can be detrended and smoothed. To analyze only a part of the session, for example the part before a meridian flip or a jump of the mount, limit the samples on the graph with **X Range**. The picture below shows the first 3000 s of a session with **Linear detrend** and **PE smoothing**.

![](images_v4/ain_guidelog_pe.png)

**PE Spectrum** shows the amplitude spectrum of the reconstructed periodic error by period, with the fundamental (marked f₀, usually the worm period) and its dominant harmonics labeled. The table on the right lists the peaks found, the fundamental first, with the amplitude as a percentage of the strongest peak.

![](images_v4/ain_guidelog_fft.png)
