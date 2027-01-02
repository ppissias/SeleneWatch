# SeleneWatch User Manual

SeleneWatch uses a camera on a telescope or a fixed lens pointed at the sky. After setup, choose what you want to do.

1. [Watch the sky through the night](#2-watching-the-sky) for meteors, lightning, aircraft and satellites.
2. [Capture lunar and planetary video](#7-recording-every-frame) with **Record** in Preview.
3. [Explore the Moon with Live Lunar Atlas](#lunar-atlas) to identify craters and inspect the terrain.
4. [Make time-lapses of the Moon and the planets](#3-time-lapses-of-the-moon-and-the-planets) to see shadows, rotation, and the motion of moons.
5. [Watch for shadows crossing the Moon](#4-shadows-crossing-the-moon) to catch aircraft and satellites in silhouette.
6. [Watch for impact flashes on the Moon’s dark side](#5-impact-flashes-on-the-moons-dark-side).

> **What SeleneWatch saves are candidates, not discoveries.** A clip shows that something changed in the frame. What it was is for you to judge. A lunar impact flash is normally confirmed only when another observer, at another telescope, recorded it too; SeleneWatch keeps the frames, times and settings needed to compare.

**Other documents:** [How SeleneWatch finds lunar impact flashes](FLASH_DETECTION.md) · [Camera settings guide](CAMERA_SETTINGS_GUIDE.md) · [Watch together in detail](COLLABORATIVE_WATCHING.md) · [Building from source](DEVELOPER.md)

---

## Contents

1. [Getting started](#1-getting-started)
   - [1.1 Installing and connecting a camera](#11-installing-and-connecting-a-camera)
   - [1.2 The main window](#12-the-main-window)
   - [1.3 Where SeleneWatch saves](#13-where-selenewatch-saves)
   - [1.4 Your site and instrument](#14-your-site-and-instrument)
   - [1.5 Choosing a source and starting Preview](#15-choosing-a-source-and-starting-preview)
   - [1.6 Seeing the image: stretch and histogram](#16-seeing-the-image-stretch-and-histogram)
   - [1.7 Measure](#17-measure)
   - [1.8 Ending a session by itself](#18-ending-a-session-by-itself)
   - [1.9 Checking on SeleneWatch from your phone](#19-checking-on-selenewatch-from-your-phone)
   - [1.10 Letting your AI agent set up a watch (experimental)](#110-letting-your-ai-agent-set-up-a-watch-experimental)
2. [Watching the sky](#2-watching-the-sky)
3. [Time-lapses of the Moon and the planets](#3-time-lapses-of-the-moon-and-the-planets)
4. [Shadows crossing the Moon](#4-shadows-crossing-the-moon)
5. [Impact flashes on the Moon's dark side](#5-impact-flashes-on-the-moons-dark-side)
   - [Get ready for a flash watch](#get-ready-for-a-flash-watch)
   - [Lunar coordinates](#lunar-coordinates)
   - [The flash page](#the-flash-page)
   - [Possible faint flashes (experimental)](#possible-faint-flashes-experimental)
   - [Watch lunar flashes together (experimental)](#watch-lunar-flashes-together-experimental)
6. [Feature lock and guiding](#6-feature-lock-and-guiding)
   - [6.1 How SeleneWatch tracks the Moon, Sun and planets](#61-how-selenewatch-tracks-the-moon-sun-and-planets)
7. [Recording every frame](#7-recording-every-frame)
8. [The report and the saved files](#8-the-report-and-the-saved-files)
   - [The nightly report](#the-nightly-report)
   - [Flashes in the nightly report](#flashes-in-the-nightly-report)
   - [The recording viewer](#the-recording-viewer)
   - [What is in the output folder](#what-is-in-the-output-folder)
9. [Test signals](#9-test-signals)
   - [The simulated camera](#the-simulated-camera)
10. [Troubleshooting](#10-troubleshooting)
11. [What has been tested](#11-what-has-been-tested)
- [Lunar Atlas](#lunar-atlas)
- [Asteroid occultations](#asteroid-occultations)
- [Annex A. How colour cameras are handled](#annex-a-how-colour-cameras-are-handled)
- [Annex B. Command-line scanner (`SeleneWatchCli`)](#annex-b-command-line-scanner-selenewatchcli)
  - [Batch scanning in the desktop app](#batch-scanning-in-the-desktop-app)

---

## 1. Getting started

### 1.1 Installing and connecting a camera

SeleneWatch runs on Windows 10 and 11, 64-bit. Each release comes in two forms, on the [releases page](https://github.com/ppissias/SeleneWatch/releases):
- **An installer** that installs SeleneWatch for your Windows user, with a Start menu entry and an optional Desktop shortcut, without administrator rights. Uninstalling it, or installing a newer version, leaves your saved observations alone.
- **A zip** to unpack into any folder you can write to, and run from there.

Both include everything SeleneWatch needs, except camera drivers. Install your camera maker's driver before connecting the camera:

| Cameras | What you need | Tested |
| --- | --- | --- |
| **ZWO ASI** | ZWO's Windows driver. ZWO's library comes with SeleneWatch. | Yes, with an ASI120MM Mini, on the bench and outdoors all night |
| **QHYCCD** | QHY's Windows driver and SDK package (the *All-In-One* installer). SeleneWatch finds the library. | Yes, with a QHYCCD 5L-II colour camera on hardware |
| **Player One** | Player One's driver and its 64-bit library. SeleneWatch finds it where N.I.N.A. or SharpCap installed it, or beside SeleneWatch, or you choose it. | In software; waiting for a camera |
| **ToupTek**, and the brands whose cameras it makes (such as Altair) | The camera's driver and ToupTek's 64-bit library, found the same way. | Yes, tested on hardware |

**Settings → Camera support…** shows, while the stream is stopped, which libraries were found, their versions, and the cameras connected, and lets you choose a library yourself.

To guide a mount (for the Moon and the planets), install the [ASCOM Platform](https://ascom-standards.org/) and your mount's ASCOM driver.

### 1.2 The main window

![SeleneWatch's main window during a lunar replay in Shadows / crossings mode](docs/images/readme-main-window.png)

*The main window in Preview, playing a recorded lunar video in **Shadows / crossings** mode. At the top: the modes and the tools. Below them: the command bar and the view buttons. On the right: the detection settings, with a graph of the deepest fall in brightness. At the bottom: the status bar.*

**The mode bar** at the very top switches between the five workspaces — **Flashes**, **Shadows / crossings**, **Sky**, **Time-lapse**, and **Lunar Atlas** — each with its own icon, colour accent, top-bar badge, and right-sidebar header banner (in **Red night vision**, icons and contrast replace non-red colours). Choosing a mode selects the matching watch, swaps the right sidebar to that mode's controls (**Detection**, **Time-lapse**, or **Lunar Atlas**), and updates the primary start action without resetting settings. Right beside them on the same bar, highlighted **Tools** buttons (**Camera settings**, **Guiding**, **Display**) open or hide floating instrument windows (which can also be docked by dragging) without crowding the sidebar. **Polar alignment**, **[Go to…](#go-to-the-moon-or-a-planet)** and **[Occultation](#asteroid-occultations)** are there too. In a narrow window these three show only their icons, and their tooltips name them. **Polar alignment** is [switched off in this release](#polar-alignment-assistant).

**The command bar** below it holds what you use most:
- **Source**: a camera, a recording, or, with testing tools on, the synthetic test scenes and the [simulated camera](#the-simulated-camera). **Connect at startup** opens the same camera next time.
- **Start preview** and then **Stop**; once Preview is running, **Start monitoring** / **Stop monitoring** (or **Start time-lapse** / **Stop time-lapse** in **Time-lapse**, or **Identify Moon** in **Lunar Atlas**); **Save now**, which saves a clip by hand while monitoring; and **Record** with an optional number of frames ([chapter 7](#7-recording-every-frame)). Preview always comes first—even for recordings—so you can check framing, exposure, and anchor/lock boxes before starting a session.
- **Detector learning period:** Whenever a stream starts (or after a watch change or detector reset), the detector adapts to the scene's background and noise for one **Reference time** (`2 s` by default for Moon and Fast sky, `10 s` for Slow sky, capped at `15 s`). During this countdown, **Peak σ** feedback and triggers pause with a clear *Adapting detector to the scene…* progress bar so startup spikes never distort the graph or fire false clips, while your sliders and profiles stay editable. Once Preview has adapted, pressing **Start monitoring** arms immediately.
- **Ends** and **Change…**: when the session ends by itself ([1.8](#18-ending-a-session-by-itself)).
- **The mode badge** on the right: **STOPPED**, **PREVIEW**, **MONITORING** or **TIME-LAPSE**. It also says what is being saved. **Event clips off** in Preview and **Event clips on** in Monitoring are about the clips that SeleneWatch saves by itself. **● RECORDING** appears beside it while a recording of every frame runs, which is possible in both. If the drive is too slow or full, it says **Recording failed**, and its help says why.

SeleneWatch is always in one of these modes:

| Mode | What happens | Camera settings | What is saved |
| --- | --- | --- | --- |
| **Preview** (blue) | You frame, focus and tune. Detection runs and shows what would trigger, but nothing is saved. | You can change them | Nothing, unless you press **Record** |
| **Monitoring** (green) | Every change that passes the detection settings is saved as a clip, with the frames before and after it. | Fixed, so each clip's settings are known | Clips, the session's journal and report |
| **Time-lapse** (purple) | Bursts of frames at a fixed interval, stacked and turned into a video ([chapter 3](#3-time-lapses-of-the-moon-and-the-planets)). | Fixed | The stacks and the video |

**The image.** The bar above it switches between **Fit**, **100%** and **200%**; the mouse wheel zooms around the pixel under the pointer (25% to 800%), and dragging moves the zoomed image. **100%** shows one camera pixel on one screen pixel, also when Windows scales the display (for example to 125%). Context-sensitive quick drawing buttons (**Lock box**, **Clear lock** while locked, **Show guiding / stabilization lock**, **Anchor**, **Mask**, **ROI**) sit right on the same bar alongside **Measure**, **Stabilized view**, **Histogram**, and **Focus view** (`F11`). With **Show guiding / stabilization lock** ticked, the preview draws the active guiding or automatic stabilization lock box (labelled **Guiding + Stabilize lock** when stabilization uses your guiding box), amber excluded border strips along shifted edges, and a compact corner legend. While stabilization runs, the legend always lists the automatic box and the excluded edge, also at moments when there is nothing to draw. A short click chooses a pixel, for its noise reading, a test signal, or a lock. Dragging draws a box only while a drawing tool is active.

**The panels.** The right sidebar holds the active mode's panel (**Detection**, **Time-lapse**, or **Lunar Atlas**) plus the optional **Histogram** below it. **Camera**, **Guiding**, and **Display** open as floating tool windows from the top **Tools** buttons (or the **View** menu) and can be dragged to dock if you prefer. Clip timing (**Pre-event history**, **Quiet tail**, **Maximum after trigger**), **RAM ceiling**, and **Disk reserve** live under **Settings → Capture & storage…**. The **View** menu also chooses the theme (**Dark**, **Red night vision** or **System**) and resets the layout. SeleneWatch remembers the window's layout, size and theme.

**The menus.** **Session** holds actions for the run in progress: **Schedule a recording…**, **Status on your phone…**, and **Watch lunar flashes together (experimental)…**. **Results** opens reports and the output folder, opens a finished time-lapse for processing, and batch-scans saved recordings. **Settings** holds persistent choices for the site and instrument, plate solving, the Gaia account, output folder, capture and storage, and camera support.

**Help on every control.** Point at a control for its explanation, or click the small **ⓘ** beside it. **Help → User Manual** (`F1`) opens this manual.

**The status bar** at the bottom shows processing load and the latest message. When a report is ready, its buttons are beside the message, and so is the line of an agent that is connected. Below them are the mode, frame rate, frame count, camera drops, candidates, memory in use, frame size and format, and lock.

Spin boxes, sliders and closed lists ignore the mouse wheel, so scrolling a panel never changes a setting by accident. **New version … available** appears at the top right when a newer release is out; SeleneWatch checks once at startup and never installs anything itself.

#### Processing load

**FPS** counts frames received each second. **Processing** shows how much of the time between frames SeleneWatch spends handling them. At 100 fps there are 10 ms per frame. An average of 9 ms uses 90% of that time. The reading covers about five seconds, or at least three intervals for slow exposures.

- **Measuring** appears at startup or while waiting for fresh frames. **High** starts at 75% and **Near limit** at 90%. The warning clears after load falls five percentage points below its threshold.
- With a live camera, **~** marks an estimate based on the frames received. SeleneWatch cannot tell how fast the camera would have run with less processing. Check **SDK drops** too. Some cameras do not report them. A drop can also come from the connection.
- Synthetic input and real-time playback have a target interval. **Behind** means processing takes longer than that interval and delivery is falling behind. **Fast playback** shows milliseconds per frame without a speed warning.
- Hover over **Processing** for average time and the time within which 95% of recent frames finished. The breakdown separates alignment, detection, enhanced fits, time-lapse and other work. It excludes decoding, drawing the window and background writes. Limited searches mean the detector could only check part of the frame or some possible fits. The frame still arrived.
- What each of the three flash searches costs was measured: see [What the searches cost](FLASH_DETECTION.md#what-the-searches-cost).

SeleneWatch shares large pictures between several processor cores. On a laptop with 16 cores, a simulated camera with 9 megapixels ran at its full 20 frames a second without lost frames, with the standard detection and the faint search on. An older or smaller computer needs more time.

If the load stays high, try a smaller capture area or a lower frame rate. In Flashes or Shadows, compare the same scene with enhanced detection off and on. SeleneWatch leaves the settings unchanged. The phone page shows the current load and warning. After Monitoring, the nightly report shows processing times, load for paced input, and when the near-limit warning appeared and ended.

### 1.3 Where SeleneWatch saves

**Settings → Output folder…** sets the one folder that holds everything SeleneWatch saves (your user folder's *SeleneWatch* folder unless you change it):

```text
<output folder>/
    events/moon/   one folder per Moon monitoring session, with its clips and report
    events/sky/    one folder per sky monitoring session, with its clips and report
    recordings/    recordings started in Preview
    timelapses/    one folder per time-lapse
    collab/        collaborative watch session logs and offline reports (when used)
    collab_cache/  temporary copies for Recover (deleted after each check, on stop and on exit)
```

![The output folder dialog](docs/images/manual-output-folder.png)

*The output folder dialog shows where each kind of output goes and how much space is free.*

- **Use a folder on a fast local disk.** A folder synchronised to the cloud (OneDrive, Dropbox, Google Drive, iCloud) slows writing down, and SeleneWatch warns about it.
- **Nothing is written elsewhere behind your back.** Before Monitoring, recording or a time-lapse starts, SeleneWatch checks that the folder exists, can be written, and leaves the **Disk reserve** free. If a drive is unplugged, it refuses and says why. If the folder was deleted while Preview runs, **Recreate folder** makes it again without stopping the stream.
- **Results → Open output folder** opens it in Explorer. Recordings you open are only read, never changed.

### 1.4 Your site and instrument

**Settings → Site and instrument…** records who observed, where, and with what:

![The site and instrument dialog](docs/images/manual-site-instrument.png)

*Example values, not a real site. **Image scale** is calculated from the focal length and the pixel size.*

- **Observer and site:** a name, the site, and its position (latitude, longitude and height). The position is needed to end a session at dawn or when the Moon sets ([1.8](#18-ending-a-session-by-itself)).
- **Instrument:** the telescope, its aperture and focal length, and a fallback camera pixel size. For a live camera, SeleneWatch trusts the binned pixel size reported by the camera SDK when available; it uses the Site pixel size for recordings, imported still images, and cameras that do not report pixel size. From focal length and pixel size it computes the image scale in arcseconds per pixel and gives speeds in degrees per second.
- **Presets:** **Save as preset** keeps all of this under a name, such as *Home, 8-inch* and *Club field, refractor*; choosing it fills it back in.
- **Time:** SeleneWatch records the state of Windows' clock service at every start. Tick **Compare the PC clock with an NTP server at each Start** to also measure how far the computer's clock is off, when you need accurate times to compare with other observers. When a **Flashes** watch starts, the status line warns, without stopping the watch, if nothing keeps the clock to time, if no comparison is made, if the server did not answer, or if the clock is more than 100 ms off. The nightly report says the same at its top. The clock is kept by the Windows Time service or by another time program, such as Meinberg NTP, which usually switches the service of Windows off. SeleneWatch asks such a program on your computer whether its clock is synchronized. A flash is confirmed only by another observer seeing it at the same moment, so fix the clock before the night when you can.

### 1.5 Choosing a source and starting Preview

1. With the stream stopped, choose the **Source**:
   - **A camera.** Press **Refresh cameras** in its panel and choose your camera.
   - **Recording file**, then **Open…**: a SER file, or an uncompressed AVI. When FireCapture's log file is beside it, its start time, exposure, gain and frame rate are used. **Speed** plays it in real time or as fast as possible. Tick **Loop first … s** to repeat the start of the recording and choose how each lap transitions: **Reset each lap** restarts the detector and history at every wrap, **Continuous (ping-pong)** plays forward and backward with no jump at the ends so the detector and history run as one uninterrupted stream, and **Continuous (wrap)** wraps back to the start without resetting the detector.
   - **Synthetic** (with **View → Testing tools** on): a cratered Moon, or a starry sky with a horizon, depending on what you watch. Useful for practice without hardware.
   - **Simulated camera (testing)** (with testing tools on): the Moon as your own telescope would show it, with real controls. See [The simulated camera](#the-simulated-camera).
2. Press **Start preview**. Nothing is saved in Preview unless you press **Record**. While a recording's index is being read, **Cancel start** clears the request. Choosing another file or source also clears it. Start the new source when you are ready.
3. In the camera's panel, set **Exposure**, **Gain**, **Offset** and the other controls with their sliders or by typing a value. When a camera is first connected, SeleneWatch starts its speed and USB bandwidth / USB traffic controls at their fastest settings for maximum frame rate (you can lower them if a shared USB hub drops frames). **Exposure range** sets the slider's steps for what you watch (**Planetary**, up to 20 ms; **Fast**, 5 to 100 ms; **Sky**, 50 ms to 5 s), and changes by itself when you change what you watch. Changes reach the camera within a moment; the detector then relearns the background for a few seconds (**Settling**). Changing the raw format, the binning, or a typed region of interest needs **Apply settings**, which restarts Preview briefly.
   - **Region of interest:** **Draw ROI** and drag a box on the image to crop the sensor to it at once; or choose a centred crop under **ROI preset**; **Center** centres the crop and **Full** returns to the whole sensor. Each camera's own rules for crop sizes are applied for you.
   - **RAW16** keeps every bit the camera delivers.

![The camera panel beside the Detection panel](docs/images/manual-camera-settings.png)

*The camera's settings are on the left, in an earlier version of the window and with a simulated camera. The panel's controls depend on your camera.*

#### Polar alignment assistant

**Still under test, and switched off in this release.** The **Polar alignment** button in the top **Tools** bar cannot be clicked, and its tooltip says why. The assistant works with a scripted mount and with mount simulators, but nobody has tried it on a real mount yet. This section describes it as it is built. You can [practise it indoors](#practise-a-polar-alignment) with drawn stars and a mount simulator.

The **Polar alignment assistant** helps you point your mount's polar axis at the celestial pole. SeleneWatch measures how far off the axis is and guides your adjustments with the altitude and azimuth knobs.

**How it works.** SeleneWatch plate-solves star fields at three positions of the right ascension (RA) axis. It does not time star drift, and the pole itself may be hidden behind a wall. Click **How it works** to see the same five steps as pictures. **Back** and **Next** move between them, and **Play** animates them in turn.

1. Start at pole home: the counterweight bar hangs straight down and the telescope points at the celestial pole.
2. The mount slews to view 1. It then turns only the RA axis, by the same angle each time, to views 2 and 3. Declination stays fixed, so the three views lie on a circle around the mount's axis.
3. At each view the mount settles, the camera takes an image and the plate solver finds the exact sky position of the image centre.
4. The three solved centres lie on a circle. Its centre is where the mount's axis points. The gap to the celestial pole is the polar alignment error, split into altitude and azimuth.
5. You turn the knobs on the mount base. Fresh solves show the gap shrinking until the window says **Within goal**.

![Step 4 of How it works: the solved centres, the mount axis and the celestial pole](docs/images/manual-polar-how-it-works.png)

*Step 4 of **How it works**. This is a drawing that explains the method, not a measurement.*

**Check the readiness list at the top.** Each item has a green, red or grey light. You can plan and mark obstructions with every light red or grey. The button **Check home and review slews** needs every item green.

| Checklist item | What to look for |
|---|---|
| **Camera** | Start Preview with a live camera. A recording or synthetic source can test a solver but cannot measure polar error. |
| **Plate solving** | **Configured** means SeleneWatch found the program and catalogue files. **Untested** means there is no result for these settings and this Preview. Click **Configure…** to check the paths or test a star field. **Solve passed** means a field matched. A later field can still fail. |
| **Mount** | Choose **ASCOM telescope** and your driver once in **Guiding**. If Guiding is hidden in Sky mode, use a lunar workspace for setup. Click **Connect** there or beside the selected driver in the checklist. Both use the same connection. The light turns green when the mount is connected, equatorial, unparked and tracking, with guiding off. Otherwise the text says what is missing, for example **Parked** or **Tracking off**. |
| **Home position** | Checked with the mount ready and **Start in** set to **Now**. It confirms pole home and shows the hour angle. If the mount is not at home, the text gives the reading, what is expected and what to do. While the mount tracks at home, a reading whose hour angle keeps pace with the sky still counts as home. |
| **Observing site** | Compares the saved latitude and longitude with the ones the mount driver reports, to within 0.05°. A mismatch shows both pairs and their differences. **Copy saved coordinates** copies the saved latitude and longitude for the driver's site settings. **Use mount's coordinates** replaces the saved site position with the mount's, keeping the obstruction map for this site. Neither button sends anything to the mount. Invalid or missing mount coordinates are reported separately. |
| **Planned views** | **All N planned views are in open sky** when the route and the adjustment period pass. Otherwise the line names the first failing check or the blocked point. |

![The polar alignment assistant at night with three views in open sky](docs/images/manual-polar-assistant.png)

*Window test with a fictitious site at local midnight. The equipment lights come from the test, not from a real mount or camera. The picture shows the earlier layout with the **Widest clear turn** button.*

#### Plan three views from your site

The numbers **1, 2 and 3** on the chart mark the centres of the three camera views. Each view needs its own image of stars and a plate solve. The camera can face a clear part of the sky even when a wall hides the pole. You can plan without any equipment connected.

1. In **Settings → Site and instrument…**, tick **Position known** and save the name, latitude, longitude and height. Use a distinct site name for each observing spot. Open the assistant. Check north or south, east or west, height, local time on the PC and UTC. **Last PC clock check…** shows the last available session check. It can be out of date.
2. Select **Obstructions (walls, roofs, trees)**. Here you mark where buildings, the balcony, trees or walls block your view. Polar alignment only takes images in the open sky. Drag the two blue handles to the sides of your opening or type the limits in **Open from** … **to**. Read the opening clockwise from true north (0°) through east (90°), south (180°) and west (270°). For a view across north, try 315° to 45°. **All** resets just the two handles.
3. Choose an edge: **Lower edge (railing, wall)**, **Upper edge (roof)** or **Blocked sectors (tree, building)**. Altitude runs from the horizon (0°) to overhead (90°). Click the chart to add or replace a point at the nearest whole azimuth degree, or type two numbers in degrees per line. Use a decimal point. One point sets a flat edge. With several points, the line joins them across north as well. A blocked sector hides every altitude between its two azimuths.
4. For an east-facing balcony, try 45° to 160° with `0 25` in **Lower edge** for a railing and `0 60` in **Upper edge** for a roof. In **Blocked sectors**, enter `130 140` for a pillar. Delete the line to remove it. Grey marks the obstructions. Amber adds the **Safety margin** in both azimuth and altitude. With a 2° margin, a field centre due east must be above 27° and below 58° in this example.
5. Select **Plan polar alignment**. SeleneWatch suggests views at once and shows them on the chart, **Your sky tonight: open sky and planned star fields**: where the camera would look after two equal turns about the RA axis. Grey is blocked, amber is the safety margin, the numbered circles are where the telescope will point, and a red circle is blocked. **Home** marks the pole-home start position, with a dashed line to view 1. The Sun and Moon positions are approximate at the chosen start.
6. Read the table **Where the telescope will point**. It lists **View 1 (start)**, **View 2**, **View 3** and **While you adjust the knobs**, which is where the last view will be when your adjustment time ends. Each row gives the time, azimuth, altitude and **In open sky**: ✓, or ✗ with the reason, such as **above the roof edge** or **too low**. The line below gives the Moon and the Sun, for example **Moon: below the horizon · Sun: below the horizon (safe)**.
7. **Save obstructions** keeps the open range, the three lists and the margin for that site name, position and height. The window stays open so you can keep planning. **Close** discards edits since your last save. Changing the instrument alone keeps the same obstructions. Trial fields and times reset each time you open the window.

**Recommended views.** The assistant chooses view 1, the direction and the turn size together. The line under **Recommended views** describes the plan, for example *Plan 1 of 4 · 3 views · 20° west per turn · altitude 38° to 47° · nearest planned field is 18.0° from the meridian.* It avoids the meridian, keeps every view inside your open sky and prefers a comfortable margin and a useful altitude. When the mount is ready it also asks the driver, without moving the mount, whether any view would cause a meridian flip, and adds **Driver check passed**. Until then the plan is provisional. Click **Find another plan (1 of 4)** to step through the other plans; a plan skipped because of a predicted flip is named in the line. To enter your own view 1, direction or turn, open **Adjust views**; the button then reads **Recommended views** and returns to the suggested plan.

**The map shows what the camera can see, not where the telescope can move.** A wall often hides the pole, for example behind the building a balcony faces, while the camera still sees three good star fields. SeleneWatch takes images only in open sky: it checks every planned view and every field again before an exposure. On the way from pole home and between two views, the telescope may pass behind what you marked. The limits for the Sun, the altitude and the meridian hold on the whole way. **SeleneWatch does not know what the telescope could hit.** Check yourself, before you approve a slew, that the tube, the counterweights and the cables have room.

**Widest clear turn.** Under **Adjust views**, wider turns measure the axis more accurately. Under **Turn per step** the assistant rates the current turn by how much a 1′ error in one image would shift the result: **Good** for 10′ or less, **Fair** up to 30′ and **Poor** above that. Click **Widest clear turn** to try turns from 45° down to 10°, in the chosen direction first and then the other. It keeps the widest turn whose views, including your adjustment time, stay in open sky and whose route stays on one side of the meridian. A line then explains the answer and what blocks the next wider turn, for example *23° west is the widest clear turn. At 24° west: After view 3 — Blocked sector near azimuth 168.2°, altitude 76.8°.* The answer changes with view 1, the start time and the obstructions, because the sky turns while you measure. The line disappears when you change the plan.

**Choosing the views.** Start on focused stars away from glare. Try a [test solve](#plate-solve-a-star-field) there. Aim for views at least 15° above the horizon. Near the pole even a large turn can leave the centres too close together to measure the axis well. Try a field farther from the pole or a wider turn if its views are in open sky. Leave time to adjust without crossing the meridian. For the last view, avoid pointing straight up or exactly east or west. See the [three-point alignment guide](https://github.com/isbeorn/nina.plugin.polaralignment/blob/master/PolarAlignment/FAQ.md).

![Example balcony on the Obstructions tab with view 3 above the roof margin](docs/images/manual-horizon.png)

*Window test with a fictitious site and balcony in daylight, so the Sun is above the horizon. The blue handles leave a view from 45° to 160°. With a 3° margin below a 60° roof, view 3 at 58.1° is too high.*

**Import lower edge…** or **Import upper edge…** replaces only the selected draft list. Both use the [N.I.N.A. custom horizon format](https://nighttime-imaging.eu/docs/develop/site/tabs/options/general.html). For a roof, enter the highest visible altitude at each azimuth. Use a text file up to 256 KiB with at least two rows of azimuth and altitude separated by spaces or tabs. Each list holds up to 4,096 pairs. Text after `#` is ignored. If you include both 0° and 360°, give them the same height. Review the chart before saving.

| Control | Starting value | What to try |
|---|---|---|
| **Open from** … **to** | 0° to 360° | Drag the handles or enter two different limits. Blocked sectors still apply. |
| **Lower edge**, **Upper edge**, **Blocked sectors** | Empty | With no entries the chart assumes an open view from 0° to 90°. |
| **Safety margin** | 2° | Allow extra room beside walls and above or below edges. |
| **Recommended views** | Suggested automatically | **Find another plan** steps through the alternatives. Under **Adjust views** the button reads **Recommended views**. |
| **Adjust views → View 1 azimuth**, **View 1 altitude** | 90°, 45° | Click the chart or open **Adjust views** and type the first direction. |
| **Adjust views → RA direction**, **Turn per step** | West, 15° | Change all turns together. The distance between field centres depends on where you start. |
| **Adjust views → Widest clear turn** | On request | Find the widest turn whose views stay in open sky, and explain the result. Check the real route before moving. |
| **Advanced → Start in** | Now | Drag the slider or enter minutes to preview up to 24 hours ahead of the PC clock. Return to **Now** to start. |
| **Advanced → Between solves**, **Adjust for** | 2 min, 5 min | Estimate the time between pictures, including turning, settling, exposure and solving. Allow time to adjust the base. |
| **Advanced → Local air** | 1010 hPa, 10 °C | Enter the pressure at your site and the outdoor temperature. Avoid weather reports corrected to sea level. Set pressure to zero to switch refraction off. The reference stays the geometric celestial pole. |
| **Advanced → Five views · check the arc** | Off | Halve the step and take two extra measurements. Allow time for four turns. Views 1, 3 and 5 give the axis. Views 2 and 4 check it. |

**Check home and review slews** opens the live run when every item is green. When it is grey, the line under it says what is missing: **Start in** is not **Now**, plate solving or the mount or the camera is not ready, a check failed, or a view or the route is not possible, with the first problem.

**Check the real view and keep away from the Sun.** The chart assumes an aligned mount tracking the stars. It checks field centres at each predicted exposure and after adjustment. It cannot verify the camera's full view, a meridian flip, or clearance for the telescope, counterweights and cables. The obstructions are separate from the detector's camera mask and session end times.

#### Automatic polar alignment with your ASCOM mount

**The telescope moves.** The assistant slews your equatorial mount through the three planned views. It solves each field with the camera and then guides your knob adjustments. You approve every slew, and you can press **STOP** at any time. Stay at the mount and keep a way to stop it that does not depend on the computer: the hand controller or the power switch.

It works with an ASCOM equatorial mount connected in **Guiding**: a German equatorial mount (such as an EQ6 on EQMOD) or a fork or wedge. The driver must support slewing while the program waits and sidereal tracking. A German mount must report its pier side and predict the pier side of each destination. The assistant refuses a move that would change sides, so plan all views on one side of the meridian.

1. At night, aim the polar axis at the pole by eye or with a compass and set its altitude near your latitude. Up to 15° off is enough; a compass that shows magnetic north, or iron nearby, already takes some of that. If you are more than 5° off, the alignment has [two steps](#if-the-mount-is-more-than-5-off-two-steps). Focus on stars, start **Preview** with a live camera and [test the solver](#plate-solve-a-star-field). Use an exposure of 30 seconds or less.
2. In **Guiding**, choose **ASCOM telescope**, select your driver and click **Connect**. Leave guiding and calibration off. Unpark the mount and start sidereal tracking. Check the site, the PC date and UTC.
3. Put the mount at **pole home**: the counterweight bar hangs straight down and the telescope points along the polar axis at the celestial pole. The assistant always makes the first slew from home to view 1. If the mount is not at home, the window gives the reading and asks you to return it there. There is no start from a field you chose yourself. A wall that hides the pole is no problem for the assistant. Check that the telescope has room on its way to view 1.
4. [Plan the views](#plan-three-views-from-your-site). Recommended views are suggested for you; check the chart and table. Press **Check home and review slews**. Opening the run window does not move the telescope.
5. Read the checks, the table of views and the current mount position. The safety acknowledgement unlocks once the home, site, UTC, standstill, motion and planned-view checks pass. Tick it and the pole-home confirmation once you have checked each one. At home, compare your mount with the picture: it shows pole home seen from the side, for your hemisphere. If you correct the mount, press **Check home again** for fresh readings; ticking the confirmation also reads them again. While the mount waits at home, the hour angle may keep pace with sidereal tracking; the window accepts that and says so.
6. Press **Slew from home to View 1**. It approves the move from home to view 1. Starting clears any guide lock and calibration.
7. After each solve the window waits. Check that the tube, counterweights and cables have room, then press **Approve slew to view 2** (and then view 3). Each slew needs its own approval. If a solve fails, **Retry solve** takes a new exposure without moving. The solver starts at the expected place and searches up to 30° around it, so a crooked mount needs no setting. If the picture is too dim, raise **Exposure** or **Gain** in this window first. Before view 2 the window may add that the camera may see no stars there: with a crooked mount the view lies beside the plan. You can go on, and if the solve fails, choose another plan.
8. After the last solve the knob adjustment opens. No more slews follow. [Adjust the knobs](#adjust-the-knobs). If the mount is more than 5° off, the run ends after view 2 already, and you [turn the tripod first](#if-the-mount-is-more-than-5-off-two-steps). When the alignment is within your goal the window says so and what comes next. **Measure again** closes the window and opens a new supervised run with the same plan; return the mount to pole home on the controller first. Calibrate guiding again before you use it.

**Reading the run window.** A large coloured banner shows what is happening now. The same colours appear in **How it works**.

| Colour | Shown while |
|---|---|
| Blue | Checking the mount, slewing to a view or settling |
| Amber | Taking an image |
| Purple | Plate solving |
| Teal | Measuring the axis |
| Green | Adjusting the knobs |
| Grey | Waiting for your checks or approval |
| Red | Needs your attention: the reason is underneath |

The strip under the banner, **Home → View 1 → View 2 → View 3 → Adjust**, ticks each finished step. The table lists each **Planned view**, its move and progress. After each solve, the **Camera solve** column shows the solved centre, how far it is from where the mount reported pointing, and a small copy of the image. **Details** opens the time-stamped log.

![The run window before the slew to view 3](docs/images/manual-polar-run.png)

*A [practised alignment](#practise-a-polar-alignment) with drawn stars, ASTAP and the ASCOM mount simulator, at an invented place. A real run shows **Live run** in the title.*

**STOP** cancels the run. During a slew it asks the driver to stop and waits for fresh, unchanging positions. If the mount keeps moving, the driver stops answering or the connection drops, stop it at the mount at once. A reconnect in Guiding ends the run. Start a new plan after any stop.

| Control | Starting value | What it does |
|---|---|---|
| **Check home again** | On request | Reads the mount again and repeats the home, site, UTC and planned-view checks. It sends no movement and changes no coordinates. |
| **The mount is physically at pole home, as in the picture.** | Off | Your check of pole home by eye. Ticking it also reads the mount again. |
| **I checked the full travel of both axes, the clearance to stop, the independent stop and the active mount limits. I will supervise.** | Off | Your check of the whole route and of the mount's own safety. Both boxes disappear when the run starts. The sky chart checks only what the camera can see. The telescope may pass behind marked obstructions. The chart cannot see cables, the tripod, the pier or how far the mount travels while stopping. It unlocks once the live checks pass. |
| **Exposure**, **Gain** | As in **Camera settings** | Changes the camera's settings, because the main window cannot be used while the assistant is open. They can be changed before the first slew, while a slew waits for your approval, and after a failed solve. The next image uses them, once the camera has confirmed them. Exposures go up to 30 seconds. |
| **STOP** | — | Cancels pending steps, or aborts a slew and waits for standstill. |

**Between solves** is a planning estimate. Before each turn the assistant checks the predicted route for at least three minutes of sky rotation, even if you expect to finish sooner. It checks again from the current position when you approve the next turn.

The assistant requests a stop if the move from home exceeds one minute or a later turn exceeds three minutes. These limits include the mount checks and settling. It also stops the sequence if the run exceeds 30 minutes, if the mount settles more than 1° from its commanded position, if the solved views do not fit a turn in right ascension alone, or if the axis is more than 15° from the pole. It sends no Sync and no slew back to home. **Tested** with a scripted mount in the automated tests, and with the ASCOM mount simulator and drawn stars. **It has not yet been run on a physical mount.** Watch the first runs closely.

#### If the mount is more than 5° off: two steps

The knobs of many mounts reach only a few degrees. So a large error is corrected in two steps, and the run window says so as well.

| Your mount is off by | What happens |
|---|---|
| **up to 5°** | The run takes all views, and you [adjust the knobs](#adjust-the-knobs). |
| **5° to 15°** | **Step 1, rough:** the run ends after view 2, and you turn the whole tripod. **Step 2, fine:** you measure again and adjust the knobs. |
| **more than 15°** | The run ends after view 2 and says how far off the mount is and which way to turn it. Turn it, and start again at pole home. |

After view 2 the window **Polar alignment · Turn the tripod** opens for step 1.

1. Read the large lines, for example **Polar error 11.6°** and **Turn the tripod 11.0° west and raise the axis 6.0°**. East and west describe where to turn the polar end of the axis. The error is given in tenths of a degree, because two views cannot tell more.
2. Turn the whole tripod a part of the way. Set the altitude with the mount's own adjuster. Watch the cables, and keep the tripod level.
3. Let go for a few seconds and wait for the new numbers. SeleneWatch takes and solves one image after the other. An image without sharp stars does no harm: the next one follows by itself.
4. When less than 2° is left, the banner says **✓ Step 1 done**, and the window takes no more images. Return the mount to pole home on the controller and press **Measure again**. That is step 2: a new run with the same plan, all views, and then the knobs.

![Step 1: the window asks to turn the whole tripod](docs/images/manual-polar-tripod.png)

*A [practised alignment](#practise-a-polar-alignment) with drawn stars, ASTAP and the ASCOM mount simulator, at an invented place. With a real mount the window has no simulated knobs.*

#### Adjust the knobs

After the last view the window **Polar alignment · Adjust the knobs** opens. The mount keeps tracking and no more slews follow. SeleneWatch takes and solves a fresh image of the last view every few seconds.

1. Read the banner. Green **Adjust your knobs** means the numbers are fresh. Amber and purple mean a new image is being taken and solved: keep adjusting. Teal **Measuring · Wait for a fresh solve** means the last numbers are old: do not adjust. Grey **Feedback paused** and red **Needs your attention** mean stop adjusting.
2. Read **Polar error** in large type and the two knob directions under it, for example **Lower 27′** and **Turn west 42′** (60′ is 1°). East and west describe where to turn the polar end of the axis. Use only the base's altitude and azimuth adjusters.
3. Turn one knob at a time and wait for the next solve. After each solve the error shows a trend: **↓ improving**, **↑ getting worse** or **→ no clear change**. If it gets worse, check the direction of your turn.
4. Stop when **✓ Within goal** appears in green. The banner says **Within goal · Three solves in a row** once three consecutive solves fit the goal. The window then adds **Done · The alignment is within your goal** and says to return the mount to pole home on the controller before a new run and to calibrate guiding again. To verify, press **Measure again** for a fresh supervised run with the same plan after returning the mount to home, or go **Back to plan**. Calibrate guiding again before using it.

![The knob adjustment with simulated corrections](docs/images/manual-polar-alignment.png)

*Window test with fixed simulated solves for a northern mount whose axis starts 27′ too high and 42′ east of the pole. The window asks to lower the axis by 27′ and turn the base west by 42′. In this simulated 420-pixel field the reference star would move by 6.5 pictures.*

**The way of a star.** The picture beside the numbers is the last solved image. It shows how the stars move while you turn the knobs. The text beside it explains the lines with your own numbers:

- **The white circle** marks a star. SeleneWatch chooses one near the middle after each solve. You need not click anything; a click chooses another star.
- **1, orange:** the way of the star while you correct the azimuth.
- **2, blue:** its way while you then correct the altitude.
- **The blue ring** is the goal: when the star is there, the mount is aligned. The ring is as large as the measurement is uncertain.
- **An arrow at the edge** means that the way goes on outside the picture. The small map shows all of it, with the picture as a rectangle.

The picture stands still until the next solve. If no suitable star was found, use the numbers. **Details** has the times, the changes since the start and the uncertainty.

**Reading the changes.** Positive values mean up or east. They are under **Details**. Each change compares the signed correction still needed with the preceding solve. The assistant accounts for tracking at exposure time. It waits for two readings beyond the tolerance on the other side before recommending reversal. Stop turning if it says **Moving away** or **Possible overshoot**. The image is a prediction from one exposure and stays still between solves.

| Control | Starting value | When to use it |
|---|---|---|
| **Pause feedback** | Updates every solve | Stop capturing and hide directions. **Resume feedback** waits for a new image. Neither button changes tracking. |
| **Exposure**, **Gain** | As in **Camera settings** | Change them at any time. A change during a solve is kept, and **For the next image** appears beside it. |
| **Goal** | 3′ | Choose a total error from 1′ to 30′. Three consecutive estimates must fit the goal including the model allowance. |
| **Measure again** | — | Close the adjustment and start a new supervised run with the same plan. Return the mount to pole home on the controller first. |
| **Back to plan** | — | Close the adjustment and return to the assistant. |

**When to choose another plan.** This first version supports sites from 1° to 85° north or south, turns of 10° to 45° for three views or 5° to 22.5° for five, centres at least 5° apart and at least 15° above the horizon. Keep to one side of the meridian and allow at most 30 minutes for the sequence. A final view near due east, due west or overhead can make the adjustments hard to distinguish. The axis may be up to 15° from the pole; from 5° on there are [two steps](#if-the-mount-is-more-than-5-off-two-steps).

**If feedback goes stale**, stop adjusting. The window shows the age of the last accepted solve and hides directions after a failed refresh or two minutes without a fresh measurement. Check tracking and measure again if anything moved unexpectedly. A clock jump, changed image scale or inconsistent rotation can invalidate the measurement. If camera exposure restoration is unconfirmed, stop and restart Preview.

**How much to trust a correction.** The rating under **Turn per step** shows how much a 1′ error in the middle view could shift the result. Wider turns usually help. Model RMS estimates typical error for an assumed 1″ scatter in each coordinate of each solve. The window hides small directions within twice that estimate or 1′, whichever is larger, allowing for latitude in azimuth. Three views cannot measure systematic errors. Check again with different fields if you can.

#### Go to the Moon or a planet

**Still under test, and switched off in this release** for real mounts, like the polar alignment. You can [practise it](#practise-a-polar-alignment) with drawn stars and a mount simulator.

**Go to…** in the **Tools** bar turns the telescope to the Moon, Jupiter, Saturn, Uranus or Neptune, or to the star of an [asteroid occultation](#asteroid-occultations). First it takes a picture of the stars where the telescope looks now, and so finds out how far off the mount is. It tells the mount, slews, and takes pictures again until the target is near the middle of the picture. SeleneWatch calculates the positions itself, without the internet.

**What you need:** night, the target at least 10° high, live **Preview**, a [plate solver](#plate-solve-a-star-field), your place in **Settings → Site and instrument…**, and an equatorial mount with an ASCOM driver. Connect it under **Guiding**, unpark it and switch its tracking on.

1. Point the telescope at a clear part of the sky and focus on the stars. It may look anywhere: near its home position, or where you moved it with the mount's own controls.
2. Press **Go to…**, choose the target and press **Solve the stars here**. The telescope does not move for this.
3. **Read the warning.** The window shows where the target is, how far the mount is off, how far the telescope will travel, on which **side of the pier** the mount believes the tube to be, and whether it will **turn over to its other side**. Some drivers do not say this; then expect that it does.
4. Compare the side of the pier with the real mount. Only at the home position there is nothing to compare, because the tube is above the pier. Look at the whole way of the tube, the counterweight and the cables. Then tick the box and press **Go to Saturn**, or whatever you chose.
5. **Stay beside the mount and watch it.** The large red **STOP** works at any time. While the telescope moves, the space bar and **Esc** stop it too. If it does not stop, switch the mount off.
6. After the slew SeleneWatch solves the stars again and corrects by itself, up to three times. It asks you again before a correction that is longer than 8° or that may change the side of the pier.
7. When the window says **The telescope looks at Saturn**, close it and set the exposure for the planet.

**For the Moon** the last stars are solved 5° beside it, because its light hides the stars around it. From there one short slew goes to the Moon itself. Then close the window, shorten the exposure and look for it. If it is not in the picture, press **Solve again here**.

![The window before the slew, with the warning about the pier](docs/images/manual-go-to.png)

*Simulated: the mount simulator stands at pole home, on a mount that is 1.3° crooked, and will turn over to reach the planet.*

- **SeleneWatch does not know which way the mount turns.** It knows only where the telescope ends. It cannot see the tripod, the pier, a wall or a cable.
- **Not while the Sun is up.** The telescope could pass the Sun on its way.
- **The mount is told where it really looks: a Sync, once in each run.** Close to the pole this waits until after the first slew, because there it could turn the mount's right ascension wrong. A driver without a Sync is slewed with the error taken into account.
- **The mount decides whether it accepts the Sync.** SeleneWatch has no limit of its own, but it warns when the mount is more than 10° off. That happens when the tube was moved by hand while the mount was off. If the mount refuses, the telescope does not move. Then switch the mount off, move the tube to about its home position, switch it on again and start anew. The limits of the mount are right again after that, too.
- **EQMOD keeps each Sync as an alignment point.** If its positions become strange after many runs, clear the alignment points in EQMOD.
- **After STOP nothing starts again by itself.** Each run needs a new picture and a new approval.
- **Motion unknown** means that SeleneWatch could not see the mount stand still. Stop it at the mount. **STOP** then sends the command once more. Disconnect and connect the mount before the next slew.
- **Calibrate the guiding afterwards.** A slew clears the guide calibration and the lock.
- **It works only in Preview.** Your phone, your AI agent and the command line cannot start it.

#### Plate solve a star field

Click **ⓘ** beside a setting in **Configure plate solving…** for guidance. You can also point at the control to see the same explanation.

Identify where the camera points by matching stars in one Preview frame with a catalogue on your computer. This works on a star field, including one in a recording. For a close-up of the Moon use Lunar Atlas. This test sends no commands to the mount.

1. Install [ASTAP](https://www.hnsky.org/astap.htm) with a suitable star database, or the [Watney command-line solver](https://github.com/Jusas/WatneyAstrometry/releases) with its [quad database](https://github.com/Jusas/WatneyAstrometry/wiki/Quad-database-downloads). For Watney set `quadDbPath` in `watney-solve-config.yml` to the full database folder path.
2. Open **Settings → Configure plate solving…**. Select **Browse…** beside each solver you have installed. The messages below the paths tell you whether SeleneWatch found the program and recognised catalogue files. A file check cannot tell you whether the catalogue covers your field.
3. Choose the **Preferred solver** and press **Save**. You can do this with the camera disconnected. **Cancel** discards every change in this dialog, even after a test.
4. To check a field, focus on stars and start Preview. Stop recording, scheduled recording and guiding first. For a narrow lunar crop, try **Full**. Reopen **Configure plate solving…** and press **Test plate solving…**. You can also test edits before saving them.
5. Check **Field height** and press **Test solve**. SeleneWatch gives the local program a temporary monochrome FITS copy of a fresh frame. No image is uploaded. **Cancel** in this window stops the test. Wait for any exposure change to finish, then press **Close** to return to the settings.

**Saved settings**

| Control | Starting value | What it does |
|---|---|---|
| **Preferred solver** | ASTAP | Pick the first solver to try. The **ASTAP** and **Watney** boxes remember separate paths. Choose trusted local copies of `astap_cli.exe` or `astap.exe` and `watney-solve.exe`. |
| **Try the other solver if the preferred solver fails** | Off | Try the same frame once with the other local solver after a failure or timeout. Skip a missing program or an unsupported field. Cancelling stops both attempts. |
| **Use full resolution in ASTAP for fields under 0.2° high** | On | Keep individual pixels for a narrow field. The camera's binning stays unchanged. |
| **Find exposure automatically** | Off | On a camera with adjustable exposure and a current exposure of up to 30 seconds, try up to six changes. Increase exposure for too few star-like peaks or shorten it for a bright background or too many saturated pixels. Gain and crop stay fixed. |
| **Longest trial** | 5 seconds | Upper limit for automatic trials, from 0.01 to 30 seconds, within the camera's range. Longer exposures take more time to settle and may show trails. |
| **Timeout per solver** | 90 seconds | Allow 1 to 600 seconds for each program. Camera settling and exposure trials take extra time. |

**Test only.** Check the field height in degrees, especially for recordings. SeleneWatch estimates it from frame height, focal length and binned pixel size when available. Zero uses the solver's default range. You can override resolution and exposure options here without changing the saved defaults. Under **Advanced**, tick **Search within 3° of a J2000 position** to enter approximate **RA** and **Dec** in degrees. Multiply RA in hours by 15. Watney also needs a field height. Collapsing **Advanced** turns off the position hint.

The result gives the frame number, time if known, estimated star count, background and fraction of samples near saturation. A successful match adds the centre in J2000 right ascension and declination in degrees, the scale in arcseconds per pixel, the direction of the top of the image and whether the view is mirrored. The star count is an estimate capped at 500. Only a catalogue match confirms a solution.

If the test fails, check the messages for each solver, focus, exposure, field height and catalogue coverage. Watney accepts a field radius (half the diagonal) from 0.1° to 16°. For smaller fields try ASTAP at full resolution with an approximate centre. After automatic trials check for **Original exposure restored**. If restoration is unconfirmed, stop the stream, check the camera controls and restart Preview before observing.

### 1.6 Seeing the image: stretch and histogram

What you set in the **Display** window (**Tools → Display** or **View → Display**) and in the histogram changes **only what you see**. The detector and the saved clips always use the camera's samples as they arrived.

![Display stretch and the histogram](docs/images/manual-display-histogram.png)

*The **Display** window (**Tools → Display**) with **Auto-stretch**, on a recorded lunar video. The stretch changes only what you see. The histogram at the lower right shows the camera's real values: nothing at zero, and nothing at the maximum.*

- **Display:** **Linear** shows the full range; **Black / white levels** stretches between two values you set; **Auto-stretch** chooses them from the image. **Invert brightness** and **Show Bayer colour** are for viewing only ([Annex A](#annex-a-how-colour-cameras-are-handled)).
- **The histogram** (**Histogram** on the preview bar, or **View → Histogram**) shows the camera's values before any stretch, with the share of pixels at zero and at the top of the range, where detail is lost. It starts at a compact height at the bottom of the right sidebar and remembers whatever height you resize it to for each mode.
- **Capture & storage** (**Settings → Capture & storage…**) sets clip timing (**Pre-event history**, **Quiet tail**, **Maximum after trigger**), **RAM ceiling**, and **Disk reserve**, which take effect at the next Start. **Save the video of clips from recordings** (on) matters only when you play a recording: see [evidence without videos](#evidence-without-videos).

The [camera settings guide](CAMERA_SETTINGS_GUIDE.md) suggests exposure, gain and histogram levels for each kind of observing.

### 1.7 Measure

Open **Measure** beside the drawing tools above the preview. **Area** and **Seeing** work on live frames and recordings, including during Monitoring. You choose the exposure, gain and sensitivity K. In Preview, the **Focus** tab helps you [focus a wide lens](#focus) in the sky watches or [focus a telescope](#focusing-a-telescope) in the Moon watches and **Time-lapse**. Only the wide lens helper borrows the exposure. Lunar Atlas has no Focus tab.

#### Area

1. Press **Draw area**. Drag a rectangle, or click up to 32 corners and double-click the last one to close a polygon. For earthshine, trace the dim terrain between the sunlit crescent and the sky.
2. Read the separate histogram. It counts every pixel inside the outline, before display stretch, zoom or colour processing. The whole-frame Histogram remains available. The readout gives the median in camera units (ADU) and percent of full scale, the middle 90% of values, the number of samples and the percentages at zero and saturation.
3. Compare the line with the shaded band. Adjust exposure and gain in **Camera settings** during Preview. Check again as twilight fades.

| Watch | Line | Guide |
| --- | --- | --- |
| Flashes | Median of earthlit ground | 5–15% |
| Shadows / crossings | 99.9th percentile of the sunlit area | 60–80%, with no saturation |
| Sky, fast or slow | Median of clear sky | 8–30% |
| Time-lapse or Lunar Atlas, live view | Median | Check the shares at zero and saturation |

![Measure shows the histogram of a patch of earthlit ground](docs/images/manual-measure-area.png)

*A patch of earthlit ground in a real recording with 8 bits. The median of 83,600 pixels is 11.8% of full scale, inside the green band. No sample is at zero and none is saturated. Check both ends of the histogram even when the median looks right.*

The outline stays on the same camera pixels even if the Moon drifts. Press **Draw area** again to replace it or **Clear** to remove it. A new source or frame size clears the selection. The area is independent of the detector mask, guiding lock and camera crop. If it contains no pixels, there is no reading.

#### Seeing

For the [nightly report](#sharpness), choose how to estimate the width of a point of light. This starts **Off**. It affects the check for sensor hits. It never rejects a clip.

- **Measure on the Moon's limb** works on mono frames. Before raising exposure for earthshine, frame a clean, unsaturated stretch of the lit edge against dark sky. Use **Draw limb box** (at least 72 × 24 px so five stretches fit) to isolate it or **Clear limb box** to search the whole frame. If the bright edge gives no width, because it is overexposed or not in the picture, SeleneWatch measures [the dim, earthlit edge](#the-earthlit-edge) instead. The green box is saved separately; if a saved box lies outside a smaller camera or crop, SeleneWatch warns instead of measuring there. Press **Measure on the limb**. Green circles show the edges used. SeleneWatch aims for 30 good frames and needs at least five. It shows the time, the median and the width at the sharper quarter of the frames. A measured limb width and Measure area carry over when you start Monitoring on the same camera layout, and a failed re-measurement keeps the previous valid width.
- The width is in pixels, with an angular equivalent when the image scale is known. Focus and optics also broaden the edge. The dim earthlit limb overstates the width.
- **Estimate from typical seeing** converts arcseconds to pixels. Check the focal length and effective pixel size, including camera binning. The camera supplies the pixel size when possible. For recordings and cameras without this information, use **Set up optics…**. This option needs both values.
- **Off** leaves the report to use its fallback limits. Measure again after changing the source or image scale.

##### The earthlit edge

For a flash watch the exposure is long. The bright side is then overexposed, but the dark side shows a dim edge against the sky. SeleneWatch can measure there too:

1. The mount must track, so that the Moon stands still for about a second. SeleneWatch averages 11 frames for each measurement.
2. Press **Measure on the limb**. After ten frames without a width from the bright edge, it changes to the dim edge by itself. This takes up to half a minute.
3. If it finds nothing, use **Draw limb box** around a long, clear part of the dim edge, away from the bright crescent.

The result says **at most**, because mountains at the edge of the Moon blur it a little more. On two nights satellites crossed the picture and showed the true width: 6.2 px instead of the 7.6 px from the edge, and about 7 px instead of about 9 px. The search for possible faint flashes and the report allow for this. On the NASA recording of 17 March 2013 the edge gave 5.2 px, and the flash itself was about 3.6 px wide.

With a width selected, compare **Minimum patch** with the estimated size of a faint flash at about 1.5 times K. Adjust K and **Minimum patch** in **Detection**. Check **Would trigger** in Preview and try a [marked test flash](#9-test-signals) with **View → Testing tools**. Turn testing tools off before observing.

#### Focus

For a wide lens that you focus by hand, as for a meteor watch. SeleneWatch measures how wide a star is in the picture while you turn the lens. The tab is there in **Fast sky events** and **Slow & faint sky**, and works in Preview.

1. Point the camera at the sky and start Preview. Turn the lens until you see points of light, sharp or not.
2. Open **Measure → Focus** and press **Find a star**. SeleneWatch tries exposures of about 30, 100 and 200 ms at the gain you have set. It picks a star that stands alone on clear sky, marks it in the preview and shows it enlarged. To use another star, click it in the preview. Do not turn the lens while it says **Setting the exposure**. After that the exposure stays.
3. Turn the lens a little, let go, and wait for the words. The bar gets shorter as the star gets sharper. The line on it marks the smallest width seen.
4. Go on while it says **Sharper**. When it says **Wider**, turn back until you read **Close to best seen**.
5. If you began far out of focus, press **Find a star** once more now. The exposure then fits the sharp star, and small differences show better.
6. Tighten the lens and look again, because tightening can turn it.
7. Press **Done**. Your own exposure comes back. Now choose the exposure and gain for the night, draw the mask, and check the sky under [Area](#area).

![The Focus tab while the lens is turned too far](docs/images/manual-measure-focus.png)

*A drawn star. The lens was turned past the best place: the star is 3.6 pixels wide now and was 2.1 before.*

| Words | What to do |
| --- | --- |
| **Wait** | Let go of the lens. The last readings do not agree yet, or no new pictures arrive. |
| **Setting the exposure** | Do not turn the lens yet. This happens once for each star. |
| **Try a small turn** | The star is measured. Turn a little, in either direction. |
| **Sharper: go on**, **Wider: turn back** | Compared with the place of the lens before this one. |
| **Close to best seen** | The star got sharper, then wider, and is now as small as it has been. |
| **No star found** | Turn the lens until points of light appear and try again, or click a star. |
| **No star here** | There is no star where you clicked. Click the middle of one. |
| **Another star is too close** | Two stars that run together cannot be measured. Click one that stands alone. |
| **Too faint** | Turn the lens back a little, or click a brighter star. |
| **Very small** | A very sharp star or a hot pixel. If it does not change when you turn the lens, click another one. |
| **Star lost** | The camera moved too far, or the star got too faint. Click the same star again. The smallest width stays. |
| **Not now** | The line below says what has to end first, for example a recording. |

- **Best seen is the best of the places you tried.** SeleneWatch cannot know whether the lens would do better further on. So always turn until it says **Wider**.
- **A shake does no harm.** Turning the lens moves the camera. That only makes the star look wider for a moment, and the words wait until it is over. The star is followed if it moves by less than 40 pixels.
- **The exposure is set once for a star, before you turn.** It leaves room, because a star gets brighter as it gets sharper. If the star is overexposed all the same, the tab says so. It then looks wider than it is, but smaller is still sharper. The gain and the settings in the camera's panel stay as they are.
- **Your exposure comes back** when you leave the tab, and before a recording or Monitoring starts. If you change the exposure or the gain yourself meanwhile, your value stays, and **Best seen** starts again. **Follow the sky's brightness** pauses while the tab is open.
- **On a recording** you can practise, but the exposure cannot change.
- **With a raw colour camera** the readings are coarser. A star in perfect focus may not be found there, because it is as small as a hot pixel. Click it, or turn the lens a little first.
- **Far out of focus under a bright sky** the stars can be too faint for the search. Turn the lens until points of light appear, then press **Find a star** again.

**Focus** has been used on one evening with one 8 mm lens and one camera. The fixed exposure and the present search were made after that evening. So far they were tried on drawn skies and on saved clips, blurred by calculation.

#### Focusing a telescope

1. Start Preview in **Flashes**, **Shadows / crossings** or **Time-lapse**. Bring a star or the bright edge of the Moon or a planet into view. For the edge, use a mono camera and an exposure short enough to show the edge clearly.
2. Open **Measure → Focus**. It starts by itself. Green circles show the parts of the edge being measured. If the meter finds no edge, it looks for a star and marks it in the preview.
3. Turn the focuser a little, let go and wait a few seconds. Watch **Now** and the line on the graph. The smaller the width, the sharper the picture. **Keep the same part of the edge in view.** Even on the same Moon, another part can give a different width.
4. Go a little past the smallest width, until the line rises again. Turn back towards the place where it was smallest. **Best** is the smallest **Now** among the places you tried.
5. To measure a star of your choice, click its centre in the preview. **Moon's edge** returns to the edge. Changing between a star and the edge clears the graph and **Best**. **Start again** clears both and lets the meter choose again.
6. Close **Measure** or choose another tab when you finish. The meter leaves all camera settings alone.

![Telescope Focus tab with individual widths, the median line and the band above Best](docs/images/manual-focus-telescope.png)

*A real recording of Mars, played in a loop with the focus unchanged. The edge measures 11.08 pixels now. The smallest median so far was 10.04 pixels. Both are inside the shaded band.*

Each dot is one width in pixels of the original frame (**px**). The line and **Now** show the median over the last 2.5 seconds. They need at least three readings spanning two seconds. A pause of more than a second leaves a gap. The graph shows up to three minutes. The thin line at **Best** stays even when the reading that set it has scrolled out of view.

**Differences under about 20% mean little.** The shaded band extends that far above **Best**. At a fixed focus, 43 of 44 medians in four recordings were within 20% of the smallest in their recording. Air movement alone can change the width. The meter has been tried on recordings and drawn stars. A trial while turning a real telescope's focuser is still to come.

| Words | What they mean |
| --- | --- |
| **Not now** | The line below says why. Start Preview and show the live picture. An ordinary recording or guiding may continue. |
| **Looking…** | The meter looks for the edge first, then for a star. With a colour camera it looks only for stars. |
| **Nothing to measure** | It keeps trying. Bring the edge into view, shorten the exposure if the edge is overexposed, or click a star. |
| **Measuring the edge** | The meter searches the whole picture for a bright edge. It ignores the box under **Seeing** and cannot use the dim earthlit edge. |
| **Measuring a star** | An overexposed star looks wider than it is. A very small one could be a hot pixel. Stars can be measured on mono, raw Bayer and RGB frames. |
| **No reading** | The edge or star may have moved out of view or too far out of focus. After a shake the meter looks for the star across the whole picture. |
| **No star here** | The click missed, or the star could not be measured. The previous measurement continues. |

An upright line marks a change. **Other star** means you picked another star or the meter may have found a different one. **Picture moved** means the circles moved to another part of the edge. **Camera changed** marks a pause while the camera settled. **Best** stays across these marks. Use **Start again** if the widths are no longer comparable.

Leaving the tab, ending Preview, changing the source or frame size, or starting Monitoring clears the readings. They never enter a report or change the width chosen under **Seeing**.

### 1.8 Ending a session by itself

The **Ends** row above the image says when Monitoring or a time-lapse will end by itself, for example *Ends: 04:55 local (02:55 UTC), the Moon below 10° · then the mount stops tracking*. While a session runs it counts down. **Change…** sets it:

- **When it ends:** at a local time; after a duration; **at dawn**, when the Sun rises above an altitude (−10° unless you change it); or, for the Moon, **when the Moon is below** an altitude (10°). Tick any of them: the first one met ends the session. Dawn and the Moon need the site's position ([1.4](#14-your-site-and-instrument)).
- **What the mount does then** (with a mount connected): **Stops tracking** or **Keeps tracking**. SeleneWatch asks the first time. On a German equatorial mount, hours of tracking unattended can turn the telescope into the pier, so if it keeps tracking, set the limits in the mount's driver. It sends no slew and does not park the mount.

A session also ends by itself when the camera fails, when the disk reaches its reserve, or when guiding is lost ([chapter 6](#6-feature-lock-and-guiding)). After you click **Stop** or **Stop monitoring**, the button says **Closing…** until everything is saved. When that takes longer, a small window says what is still being done, for example finding the place of the last flash on the Moon. The nightly report comes after that, so it has the place of every flash that could be found. You can start again when the button is back. **STOP** for the mount works all the time. **Waiting for mount to stop tracking** blocks mount-dependent starts while the mount command is pending. If its result is uncertain, check the mount and acknowledge the warning. The reason and the mount result are recorded with the session. **When you press Stop yourself**, the mount is left as it is.

### 1.9 Checking on SeleneWatch from your phone

While a session runs unattended, you can follow it from your phone's browser, for example from inside the house: whether it still monitors, whether the lock holds, and how many events it has caught. The page only shows; nothing on it changes SeleneWatch.

**Turning it on:**
1. Choose **Session → Status on your phone…** and click **Start status page**. The local server stays off until you start it, so SeleneWatch does not open a network port or ask Windows for firewall permission until you choose to use this feature.
2. If you want the status page to start automatically whenever SeleneWatch opens, tick **Start automatically when SeleneWatch opens**.
3. The first time you start it, Windows may ask whether SeleneWatch may use the network. Allow it on **private networks**.
4. Point your phone's camera at the QR code and open the link. Keep it as a bookmark: it stays the same from night to night.

The phone must be on the same network as the computer, normally your home Wi-Fi.

![The status page on a phone, with sample data](docs/images/phone-status.png)

*The status page on a phone, here with sample data.*

**Finding the page.**
- **The address:** the QR code holds the computer's address, the port (8080 unless you change it) and an access key. **Copy address** copies it, to send to your phone another way.
- **More than one network:** if the computer has several, choose the one your phone is on under **Address**. Wi-Fi is listed first.
- **By name:** the dialog also shows the address by the computer's name (`http://<name>.local:8080/…`). It works on many phones, and keeps working if the router gives the computer a new address.
- **A new address:** if the router gives the computer a new address, scan the code again, or reserve the address in the router's settings.

**What it shows**, refreshed every 5 seconds:
- **The mode:** **Monitoring**, **Time-lapse**, **Preview**, **Stopped**, or a failure in red. The top corner says when SeleneWatch last answered, and turns red after 20 seconds without an answer.
- **The session:** the watch, the camera, when it started and when it ends; for a time-lapse, its stacks and the latest one.
- **This session's events:** the candidates, the clips by group ([chapter 8](#8-the-report-and-the-saved-files)), any clip not saved, and the last clip with its picture.
- **The camera and the disk:** the lock and guiding, frame rate, processing load and warnings, dropped frames, and free disk space.
- **The live view and the last message:** the image as the screen shows it, every 15 seconds, and the status bar's last message.

**Safety.** The page answers only devices on your local network, and only with the access key that is in the QR code. **New key…** makes a new key, so addresses saved with the old one stop working. The page shows nothing about where your site is.

**Away from home.** The page works only on the same network. Rather than opening a port on your router, install a private network app such as [Tailscale](https://tailscale.com) on the computer and the phone; its address then appears under **Address** too.

### 1.10 Letting your AI agent set up a watch (experimental)

If you use an AI agent that can run commands on your computer, such as Claude Code, Codex or Gemini CLI, it can prepare a watch for you. It looks through the camera, sets the exposure, calibrates and guides the mount, leaves out what disturbs, sets the detection, and tries it all on the live picture. **You start the watch yourself.** The agent has no command for it.

**This is experimental.** So far it has only been tried with the [simulated camera](#the-simulated-camera) and with simulated mounts, not under a real sky. SeleneWatch says so each time before it lets an agent in. Look at what the agent set before you start.

**How to use it:**

1. Point the telescope at the Moon and focus. The agent cannot do either.
2. Choose **Flashes**, **Shadows / crossings** or **Time-lapse** at the top. If you use a mount, choose it under **Guiding**.
3. Click **Ask my agent…** at the top of the window, read the warning and choose **Continue**.
4. Under **Set up this watch**, click **Copy prompt and let the agent in**, and paste the text into your agent. You can read and change the text first.
5. Wait for the agent's answer. The text asks it to be ready after 5 to 10 minutes, to keep the whole field of the camera, and to set a lock only if it is necessary. Change these words if you want something else. It tells you what it chose and why, what its last trial showed, and what it is not sure about.
6. Start the watch. If the agent left guiding on, it goes on by itself as soon as the lock holds again after your start, and the status bar says so.

![The window while an agent works](docs/images/manual-agent.png)

*Simulated camera, five days after new Moon. The agent has calibrated the simulated mount, exposed for the dark side, set the lock box and turned guiding on. At the bottom right the window shows its last step and **Stop agent**.*

![The small window with the text and the changes](docs/images/manual-agent-changes.png)

*The small window has the text to copy, and below it every setting that the agent changed, with the value before.*

**What you should know:**

- **You stay in control.** You can use every button while the agent works. **Stop agent**, at the bottom of the window, ends what it is doing and closes the way in. Closing SeleneWatch closes it too.
- **Its settings stay.** They are saved for the next night, as if you had set them yourself.
- **During a watch the agent can only look.** Every change is refused while a watch, a recording or a time-lapse runs. While a group watch is open, trials are refused too.
- **The mount gets only guide pulses.** The agent may calibrate and start guiding. It cannot turn the telescope or switch tracking on or off.
- **Only the agent's guiding goes on at a start.** Guiding that you turned on yourself is off after every start, for safety, as always. **Stop guiding** always wins, and guiding that stopped by itself is not turned on again. If the lock does not hold within a minute after the start, guiding stays off and the window says so.
- **What the agent sees:** the live picture, the settings, and in the trials what triggered. Its answers hold no name, no position of your site and no serial number. The files that a trial saves do hold them, as after every watch, and the copied text asks the agent not to repeat or send them. If your agent runs in the cloud, it sends the pictures to its provider.
- **Only programs of your own Windows user can get in,** and only with the code in the copied text. The code is new each time. Nothing goes through the network.

**The trial.** The agent can start a trial of 20 seconds to 5 minutes. It is a real watch with your settings, but it is saved under `agent/trials` and not among your watches. It ends by itself. In **Flashes** it can draw a few test flashes of known brightness, marked as test data, to see which of them the settings catch. A real flash during a trial is saved like in a watch. In **Time-lapse** a trial takes one burst and shows the stack.

**Asking a question.** The second page, **Ask a question**, copies a text for anything else: a report, a clip, your recordings, or SeleneWatch itself. It tells the agent where the manual, the reports and your files are, and which watch was the last one. It gives no access to the camera. The files themselves can hold your name, your site and the camera's serial number, and the text asks the agent to keep them out of its answers.

**For agents.** The commands are `SeleneWatchCli live --code CODE …`. `help` lists all of them with what they do, and every answer is one JSON document. See [Annex B](#live-commands-for-an-agent).

---

## 2. Watching the sky

Point a camera with a wide lens at the sky, start Monitoring, and SeleneWatch saves everything that appears where the camera points: meteors, lightning, aircraft, satellites, and things you did not expect. The next morning, a report lists them.

### How it works

SeleneWatch learns, pixel by pixel, how bright the sky normally is and how much it flickers. A pixel that suddenly rises well above its own flicker (by **K** times its noise) is marked, and a group of neighbouring marked pixels is a candidate. In Monitoring, each candidate is saved as a clip, with the frames from a few seconds before it to a few seconds after.

There are two sky watches, chosen under **Watching** at the top of the Detection panel. Each keeps its own settings:

| Watch | For | Exposures | Why |
| --- | --- | --- | --- |
| **The sky: fast events (meteors, lightning)** | Meteors, fireballs, lightning, aircraft and satellites, with their path frame by frame | Up to 40 ms (25 frames a second, as meteor networks use) | A meteor crosses a pixel in a few thousandths of a second. A longer exposure adds no more of its light, only more sky background and more noise. |
| **The sky: slow and faint (long exposures)** | Faint light that lasts: aurora, airglow, slow satellites, and a time-lapse of the night | Up to 2 s | Light that stays in place keeps adding up, so longer exposures show fainter light. |

What both share:
- **Long trails and lightning.** Patches may be large and long (up to 3000 pixels and 30 times longer than wide). A clip keeps 3 seconds before a trigger and up to 20 after, and a long event, such as an aircraft crossing for minutes, continues into the next clip.
- **The whole sky at once.** When a large share of the sky brightens at once (2% unless you change it), as with lightning or a bright fireball, that triggers too.
- **Stars that drift.** A patch that keeps firing is allowed back into the background after 20 seconds in Fast sky or 60 seconds in Slow & faint sky. With a long lens on a tripod, turn on **Compensate for star drift** in Preview. The detector follows the movement several stars share and shows its speed in pixels per second, in the Detection panel and in the status bar (`Star drift: 7.8 px/s`, `following`, `lost` or `looking`). The horizon mask stays fixed to the camera. Sky that comes into view, from behind the mask or at the edge of the frame, first learns its own brightness and noise for about a second (at least 5 frames) before it can trigger, so a twinkling star rising into view is not taken for a flash. If the stars are lost for a moment (up to half a second, or two frame intervals when frames are further apart), the detector keeps following them at their measured speed. If they stay lost, the detector goes back to ordinary sky detection and shows that in the readout. Saved frames keep their original pixels.
- **A mask.** **Draw mask** and click around trees, roofs and streetlights; nothing is tested there. The saved frames keep those pixels as they were.
- **Following the sky's brightness.** **Follow the sky's brightness** adjusts the exposure, and then the gain, within limits you set, to keep the sky between 8 and 30% of the camera's range from dusk to dawn. It changes at most once every two minutes.
- **Ending at dawn.** **Ends → At dawn** stops Monitoring when the Sun rises ([1.8](#18-ending-a-session-by-itself)).

### Step by step

1. Enter your site's position under **Settings → Site and instrument…** ([1.4](#14-your-site-and-instrument)), and choose your camera under **Source**.
2. Under **Watching**, choose **Fast sky events (meteors, lightning)** or **Slow & faint sky (long exposures)**.
3. Start Preview at night and focus the lens with [Measure → Focus](#focus). Then set the exposure and gain for the night: at most 40 ms for meteors.
4. Draw a mask over the horizon:
   - **Draw mask**, click the corners of each area and double-click to close it (or drag for a rectangle). Turn **Draw mask** off when done.
   - **Save…** on the **Profile** row keeps these settings under a name; tick **Include mask** to keep the mask with them, for a site of its own.
5. Set up the night:
   - **Change…** beside **Ends**: tick **At dawn**.
   - Tick **Follow the sky's brightness** and set its exposure and gain limits.
   - For a meteor watch, consider **Only keep meteors**. Read [what the filter removes](#only-keep-meteors) before switching it on.
   - To catch fainter meteors too, tick [Faint meteors (experimental)](#faint-meteors-experimental).
   - In full darkness, open [Measure](#17-measure) and draw around clear sky. Aim for a median of 8–30%. The brightness follower uses the whole unmasked sky independently.
   - **Time-lapse while monitoring** (slow and faint watch only): keeps one frame every 30 seconds (or what you choose) as a lossless image, and builds a video of the night as it goes, ready when Monitoring stops.
6. Press **Start monitoring**. It runs until dawn, then stops by itself.
7. In the morning, choose **Results → Open last nightly report** ([chapter 8](#8-the-report-and-the-saved-files)). Check both **Moving** and **Brief** for possible meteors.

### Only keep meteors

**Leave this off if you want every recording.** In **Fast sky events**, tick **Only keep meteors** before you start monitoring. The choice stays fixed while monitoring. It resets when you switch to another watch or restart SeleneWatch.

SeleneWatch saves the clip first. It checks for rapid motion in at least two consecutive frames. A meteor can trigger the detector just once, or its streak can jump so far between two frames that it counts as several separate lights. So for every streak that was detected on a single frame, SeleneWatch also checks the raw frames immediately before and after. It looks for faint light along the streak in either direction. It does this too when a star or an aircraft shares the clip. A fast light that was [traced through the clip](#8-the-report-and-the-saved-files) also counts as a likely meteor.

**The filter permanently removes the clip's original SER video unless it finds a likely meteor.** Hits on a single frame, twinkling stars, lights that were already there, slow crossings such as aircraft, and everything else without fast motion lose their video. The nightly report lists these clips and the reasons under **Filtered clips and reasons**. You still have the previews, measurements and candidate log. The previews cannot restore the original video.

Clips that could not be checked keep their video: those with missing frames, a clip cut off when Monitoring stops, and a brightening of a large part of the sky, which can be a fireball or lightning. Manual saves, marked tests and continuous recordings are protected. A fast object can be an insect or aircraft. A real meteor can be lost if it appears on only one frame, is very faint, or moves slowly across your view. After your first nights with the filter, check **Filtered clips and reasons** in the report to see how it handles your camera.

A clip of the [search for faint meteors](#faint-meteors-experimental) always keeps its video.

### Faint meteors (experimental)

A meteor draws its light out into a thin line. When the meteor is faint, no single pixel of the line is bright enough for the detector. This search adds up the light along short lines in every direction, and looks for a light that moves on by the same step on three pictures in a row. So it finds meteors that the detector does not see at all.

**It is off at first.** In **Fast sky events**, tick **Faint meteors (experimental)** before you start monitoring. SeleneWatch remembers the choice. The detector goes on exactly as before, and a meteor that both of them see is saved once.

**What you get.** Each find gets a clip like every other event. Its event is in the group **Moving** and says *found only by the search for faint meteors*, or, when the detector saw something too, what each of them saw. The overview marks where the light was first seen and where it was last seen (**end**), unless the detector's own path of it is marked there already. In `03_diff_annotated.png` you see its whole path at once: the brightest that each pixel was while the light passed. `event.txt` lists every place with its frames. The nightly report has a section **Faint meteors**: how many lights were found, for how long the search was able to find one, and how many frames it had to leave out. All finds are also in `faint_meteors.txt`.

**While it runs,** one line under the box says how it is going:

| It says | What it means |
| --- | --- |
| **Every frame is searched** | All is well. |
| **At 60 frames a second, 2 are added together** | Your camera is faster than the search needs. It works, but one longer exposure shows more than two short ones added together. 33 ms gives about 30 frames a second. |
| **It looks less finely** | The computer needs the time. The faintest and fastest meteors may be missed. |
| **12% of the frames are not searched** | The computer is too slow for this picture size. Use a smaller camera area or a longer exposure. No frame is lost for the clips or the detector: only this search leaves frames out. |
| **Not searched. The camera gives 5 frames a second** | With fewer than 15 frames a second, a short meteor is not on three pictures. Use a shorter exposure. |

**What it does not find:** a meteor that is on one or two frames only, and very slow ones. The detector is better for both.

**Expect something else now and then.** An insect, a bird or an aircraft moves evenly too, and light near the ground can flicker in a row. Mask the roofs and lamps. When the whole sky lights up at once, as with lightning, the search waits until it is over.

**What was measured.** On 296 clips saved with one 8 mm lens, the search found all 65 lights with a path that SeleneWatch already knew, and 18 meteors that nobody had noticed before. There was one false find in 51 minutes. How many false ones a whole night brings is not known yet.

### What it looks like

![A meteor captured automatically, played at its real speed](docs/images/readme-meteor-realtime.gif)

*A meteor caught by a fixed ZWO ASI120MM Mini on 21 November 2026 at 03:49:57 UTC, played at its real speed.*

![The overview of that meteor](docs/images/readme-meteor-overview.jpg)

*The overview saved with each clip: the frame with what changed (orange) and the trigger marked, the frames before, during and after around it, and a line saying what was measured. The hatched area is the mask over the rooftops.*

![A bright meteor captured automatically on 25 November 2026, played at its real speed](docs/images/readme-meteor-20261125-realtime.gif)

*A longer meteor caught by the same fixed ZWO ASI120MM Mini on 25 November 2026 at 22:05:24 UTC (30 ms exposures, 30 fps), cropped around its track and played at its real speed.*

![The overview of the 25 November 2026 meteor](docs/images/readme-meteor-20261125-overview.jpg)

*Its saved overview: 34 active frames over 1.10 s, moving 42 px right and 362 px down (~330 px/s) with a 48.6 σ peak rise.*

![The morning report](docs/images/sky-report.png)

*The report of that night: 55 clips became 25 events, grouped by what was measured. The brief events come first; their pictures are crops around each event, so a streak shows as a streak.*

![A short streak captured by the sky watch](docs/images/manual-sky-streak.jpg)

*Another real event from a night with the same camera: a streak on a single frame (18 November 2026, 01:02:56 UTC).*

![The mask over the horizon](docs/images/manual-sky-mask.png)

*Test data: a synthetic sky with a mask (red) over the roofs and trees. The panel says **Mask: 1 of 16 shapes**. Nothing under the mask can trigger.*

### Sky controls

| Control | What it does | Starting value |
| --- | --- | --- |
| **Watching** | The fast or the slow sky watch | — |
| **Only keep meteors** | Fast sky only. Remove the SER of every clip that was checked and shows no likely meteor | Off |
| **Faint meteors (experimental)** | Fast sky only. Also [look for meteors too faint for the detector](#faint-meteors-experimental), and save a clip of each | Off |
| **Sensitivity K** | How far above its own noise a pixel must rise | 6 |
| **Minimum / Maximum patch**, **Maximum box / patch** | How large a group of pixels may be, and how long and thin | 8 to 3000 pixels, 30 times |
| **Large brightening** | The share of the sky that, brightening at once, triggers | 2% |
| **Learn a patch after** | How long a patch may keep firing before it is learned | 20 s fast, 60 s slow |
| **Compensate for star drift** | Follows the common movement of several stars inside the detector. Watch the speed and tracking state in Preview before arming | Off |
| **Mask** | Areas left out | None |
| **Follow the sky's brightness** | Keeps the sky between 8 and 30%, within your limits | Off |
| **Time-lapse while monitoring** | Slow watch: a frame every interval, and a video | Off, 30 s |
| **Pre-event history / Quiet tail / Maximum after trigger** (Settings → Capture & storage…) | How much of the clip is kept before and after | 3 s, 5 s, 20 s |

---

## 3. Time-lapses of the Moon and the planets

Shadows lengthen across craters near the terminator, Jupiter turns in ten hours, its moons move from night to night. A time-lapse shows changes too slow to see at the eyepiece.

For sunsets, moving clouds, or landscapes, choose **Fixed camera** under **Target preset** in **Time-lapse**. Set the camera on a tripod or switch off mount tracking and guiding, then frame the scene in Preview and click **Start time-lapse**. When capture ends, open **Process time-lapse…** on the capture panel to make the video. [Time-lapse while monitoring](#2-watching-the-sky) is also available on the slow sky watch.

### How it works

- **Bursts at a fixed interval.** Every **Interval** (for example 60 seconds), SeleneWatch collects frames for the **Capture window** (for example 15 seconds), scores the sharpness of each, and keeps the sharpest (**Keep best**, at most **Max frames/period**).
  - If memory runs short and no frame fits, SeleneWatch warns you and records the skipped period in `timelapse.txt`. The `ram_refused` count shows how many frames it could not keep during the burst.
- **Stacked.** The Moon and Planet presets align the frames of each burst before stacking, then align the stacks across the run.
  - **The Moon** is aligned by shift and rotation, inside the **lunar anchor** you choose: a steady, sunlit area. Without an anchor the whole frame is used, sky included, and a passing cloud can turn a stack wrongly. The panel warns in amber until you set one.
  - **A planet** is never rotated: each stack is shifted so the planet's disk stays where it was. Moons beside it do not count, however bright they are. Only a moon so close that its light runs into that of the planet can still pull it by a fraction of a pixel.
  - **Fixed camera** keeps the original position and angle of every frame. With several frames kept per burst, it combines them at their original pixel positions. Use a short window and one kept frame for fast-moving clouds to avoid blending their motion.
- **Kept safely.** SeleneWatch saves each completed stack as an unsharpened 32-bit FITS file with its capture times. If stacking falls behind, SeleneWatch skips a burst and records it.
- **The field is kept in place.** The feature lock follows a crater or the planet's disk, and guiding corrects the mount ([chapter 6](#6-feature-lock-and-guiding)).

### Step by step

1. In Preview, frame the Moon or the planet. Use short exposures for sharp frames, and check with the histogram that the brightest parts are not saturated.
2. Lock on a crater, or on the planet with the lock box around the whole disk and some dark sky around it, and start guiding if you have a mount ([chapter 6](#6-feature-lock-and-guiding)).
3. Open **View → Time-lapse**:
   - Choose **Moon**, **Planet**, or **Fixed camera** under **Target preset**.
   - **Interval** and **Capture window**. For a planet, keep the capture window short (a minute or so) so its rotation does not blur a burst.
   - **Moon: Lunar anchor → Select…** and drag a box around a sunlit area that will stay lit, with steady shadows, for the whole session.
   - **Stops** sets when capture ends. Choose when the session ends or after a number of stacks. [Ending a session by itself](#18-ending-a-session-by-itself)
   - **Also save raw SER bursts** keeps every stacked frame. It can fill a drive in one night, so it asks first and is off again the next time SeleneWatch starts.
   - **Multi-point alignment in each burst** (Moon): the air bends every part of a frame differently. This puts each part in place by itself before the frames are averaged, for sharper stacks. In three of the maintainer's recordings it kept 30 to 37% more fine detail. Stacking takes longer: about 5 s instead of 2 s for a burst of 113 frames of 1280 × 960. If there is not enough time or memory before the next burst, that burst uses one shift for the whole frame. The panel and `timelapse.txt` say so, and no frame is lost. It is off until you turn it on.
   - **Long exposure** (Planet, with a live camera): a second burst in each interval for the faint moons. See [Two exposures](#two-exposures-for-a-planet-and-its-moons) below.
   - **Also watch for transits** (Moon or Planet): watches for shadows between the bursts, with the shadows watch's settings ([chapter 4](#4-shadows-crossing-the-moon)).
4. Press **Start time-lapse** (on the command bar or in the right sidebar). Above the main preview, **Time-lapse view** switches between **Live camera**, **Latest stack**, and **Sequence loop** so you can inspect stacks or watch the sequence play back at full zoom and pan while capture continues. Below the preview, the collapsible **Latest stacks** thumbnail strip shows each completed stack—click any thumbnail to inspect it full-size in the main viewport. The sidebar shows each stack's progress, sharpness, shift, rotation, and any warnings.
5. When capture ends, click **Process time-lapse…** on the panel to open the saved stacks. If you close SeleneWatch while capturing, **Stop and close** finishes saving the time-lapse before the app closes.

### Two exposures for a planet and its moons

An exposure that is right for Jupiter or Saturn is too short for most of their moons. With **Long exposure**, each interval has two bursts: one with the exposure of the camera panel, for the planet, and one with the long exposure, for the moons. The planet burns out in the second one, and that is expected.

1. In Preview, set gain and exposure for the planet as always. SeleneWatch uses the same gain for both bursts.
2. Choose **Planet** under **Target preset**, and set **Long exposure** to at least three times the exposure of the camera, up to 900 ms. **Its capture window** is the length of the second burst. **[Find the exposures…](#finding-the-two-exposures)** helps with both exposures.
3. If you guide, put the lock box around the whole planet with dark sky around it. Guiding goes on during the long bursts, on the middle of the burnt-out disk, and waits while the exposure changes. A lock on a detail of the planet is refused, because the detail burns out.
4. Press **Start time-lapse**. The preview becomes brighter during the long bursts.

- **The interval must have room** for both bursts and for two changes of the exposure. Each change takes 1 second and three times the long exposure. With bursts of 15 and 20 s and a long exposure of 900 ms, that is 42.4 s. The panel shows the shortest interval and raises yours if it is too short.
- **What is saved:** the short stacks in `stacks/`, the long ones in `stacks_long/`. Every file carries its own exposure and times. Of the long exposure, every frame is stacked, at most 200, because the sharpness of a burnt-out disk says little.
- **Frames that are too bright or too dark for their burst are left out,** for example when the camera still delivers frames with the exposure from before. If a whole burst does not fit, it is skipped. `timelapse.txt` names both.
- **Your own exposure comes back** when the time-lapse ends.
- **Join the two** afterwards: click **Process time-lapse…**, then **Combine the two exposures…**. It makes a new session folder with the ending `_combined` and opens it. The planet comes from the short stacks, as does every place that is burnt out in a long one. All the rest comes from the long stacks, at the brightness of the short ones, so the moons are as bright beside the planet as they really are. There is nothing to set, and the captured stacks stay as they are. An interval in which one of the two stacks is missing is left out and named in `timelapse.txt`. A very small moon that is burnt out in only a few pixels of the long stack can come out too faint. Measure its brightness in the short stacks, or choose a shorter long exposure.
- **Then make the moons visible** as for any planet, with **Outer gain** and **Outer asinh (moons)** under [Dual-region](#improving-it-afterwards). The sky has much less noise than with the short exposure alone, so they can be set higher.
- **A hot pixel can look like a moon,** because time-lapses use no dark frames and good guiding keeps it at the same place. Compare with a sky chart, or with a moon's movement from stack to stack.
- *Tried only with drawn planets and a simulated camera so far, not on the sky.*
- **Not possible with two exposures:** a transit watch between the bursts, raw SER bursts, and recordings as the source.

#### Finding the two exposures

**Find the exposures…** in the Time-lapse panel works in Preview, with a live camera and the **Planet** preset. It opens a window with the live picture. It measures and shows, and the camera changes only when you press a button.

1. **The planet.** SeleneWatch finds the planet and shows its brightest part as a share of the range. Aim for 50 to 75%. If it is outside, the window names the exposure that would give 70%, and **Use** sets it. If that exposure becomes long, close the window and raise the gain instead, because short exposures keep the planet sharp.
2. **The moons.** Set a long exposure and press **Try**. When the picture has settled, click a moon. SeleneWatch adds up the frames of 3 to 10 seconds and says one of these:
   - **Clear,** with the signal-to-noise that one stack of your long bursts would have. From 10 on, a moon counts as clear.
   - **Too faint,** with a longer exposure to try, or that even 900 ms is not enough.
   - **Burnt out,** with a shorter exposure to try if you want detail on this moon. If not, leave it: in the joined picture, burnt-out places come from the short stacks.
   - **Nothing stands out here.** Click closer to the moon, or try a longer exposure.
3. After another **Try**, the same moon is measured again. **Use … as long exposure** puts the value into the Time-lapse panel.

- **A faint moon may fill only 1 or 2% of the range and still be clear,** because a stack has far less noise than one frame. That is why the window judges a moon by its signal-to-noise, not by the histogram.
- **A star or a hot pixel looks the same** to this measurement. Check with a sky chart that you clicked a moon.
- **When you close the window, the camera gets your own exposure back.** The window waits until the camera has confirmed it. The rest of SeleneWatch is locked while the window is open, so nothing can start with the long exposure by mistake. Guiding goes on.
- *Tried only with drawn planets and moons so far, not on the sky.*

### Improving it afterwards

**Results → Process time-lapse…** opens the latest session with saved stacks. Use **Open session…** to choose an earlier run. The two previews let you compare the saved stack and the result while you work through the five sections. Below the **After** preview, the **After histogram** shows the brightness of the displayed result from 0 to 255, with the shares of pixels at 0 and 255 and the median; it updates as sharpening, stretching and brightness settings change.
- **Workflow & profiles:** three icon buttons (**Moon**, **Planet**, **Fixed camera**) adapt the alignment, brightness levelling, and dual-region controls to your target, auto-detected from the session's FITS `OBJECT` metadata and freely switchable at any time. Settings can be saved and loaded as reusable profiles.
- **1. Frames & alignment** *(applies to FITS, MP4, GIF, and SER)*:
  - **Quality filter:** drop blurred or cloudy stacks. The graph beside the controls plots each stack's quality score in order, with kept stacks filled, dropped stacks open and the best stack ringed; click a point to select that stack. **Local rolling median** compares each stack's sharpness with the stacks around it (ideal for long Moon runs), **Session median** compares with the whole session, **Keep sharpest %** keeps the best share, and **Minimum quality (absolute)** keeps every stack at or above a fixed score instead of comparing with its neighbours. In absolute mode the threshold is a dashed line on the graph that you can drag, or type into **Q ≥**; its label shows how many stacks are excluded. **◀ Dropped / Dropped ▶** steps through dropped stacks, and the full-height **Frames / stacks** list on the left (toggled with **Inspect stacks**) lets you inspect every stack and keep or drop any frame by hand.
  - **Re-align stacks (optional):** re-align every saved stack onto a reference stack before sharpening and exporting (never modifies the original `stacks/`):
    - **Feature box** moves the whole picture: one shift and turn, measured in the box. Pick a reference stack, click **Draw feature box**, and drag a box around the planet or a crisp lunar crater on the **Before** preview (labelled **Planet feature box** or **Lunar feature box** on the legend).
    - **Multi-point (tile alignment)**, for the Moon, matches many small squares of ground with the reference stack and bends each part of the stack onto it. The air moves each part of the Moon differently, so one shift for the whole picture leaves its parts shaking from stack to stack. Each stack is interpolated once. Ground without points, such as the dark side, follows the whole picture. When it finishes, the program reports the shake before and after, in pixels, measured at places that took no part in the correction. A small export crop can hold too few such places to be measured by itself. On a two-hour session of 114 stacks, the shake fell from 0.45 to 0.17 px, and the whole run took 17 s with mild sharpening and a SER export.
    - **Alignment points** belong to **Multi-point**. Automatic points stand on the lit ground. Dim ground, such as the strip beside the terminator, gets none; add them by hand if you want them there. Green points are used. An orange cross marks a point that is not used in the stack shown; rest the mouse on it to read why.
      - **Point spacing (px)** is the distance between points and **Number of points** the most to use, up to 2,000. If the spacing gives more points than the number, it is widened evenly until they fit. With only a number set, the spacing follows from it. **Auto** is 24 px.
      - **Rectangle size (px)** is the side of the square matched around each point. The whole square is matched, so beside a crater a smaller one keeps the shadow out.
      - **Edit points** shows the reference on **Before**. Click to add a point exactly there, or click a point to remove it; drag with the right button to pan. **Undo** takes back the last change, **Clear all** starts from none, and **Back to automatic** drops your points.
      - **Show alignment points**, above the previews beside **Blink**, takes the points and the exclusion zones off both pictures, so that you can judge the sharpening. The alignment uses them all the same. **Edit points** and **Draw exclusion zone** show them again.
      - **Draw exclusion zone** marks an area in which no square may lie. Draw as many as you need. While the button is on, click a zone to remove it; **Clear zones** removes them all.
      - **Moving shadows:** near the terminator, shadows creep over the ground during a long session. A point on a shadow's edge follows the shadow and bends the ground beside it. Draw an exclusion zone over the terminator, or remove the points on shadow edges. The program does not do this by itself.
      - In each stack, at least 3 of the points and at least a quarter of them must be found again. Otherwise the stack is probably clouded or turned too far, and the few points left are often wrong. Such a stack keeps the alignment it was saved with during the capture. It stays in the video, and the result names it. The check is most reliable with the automatic spacing.
      - Points and zones belong to the reference stack, so the program asks before a new reference clears them. The file `processing.json` in the result's folder records them.
    - You can start processing as soon as the folder opens. Unless you choose a reference yourself, processing waits for the background check to pick the sharpest clear stack.
    - **Correct rotation** (on by default for Moon, off for planets) fits both shift and field rotation; untick it for shift-only alignment. It belongs to **Feature box**. **Multi-point** always follows rotation.
    - **Save re-aligned FITS stacks** (off by default) also writes the unsharpened re-aligned stacks into the new run folder's `stacks/` subfolder.
- **2. Sharpening (FITS + all exports):** compare **Before** and **After** side by side at any zoom, or click **Blink** to swap **After** between the two in the same place twice a second. New captures start with sharpening strength at zero. **Before** keeps the same brightness however strong the sharpening: both panes, and the exports, take their black and white levels from the unsharpened stack.
  - **Deconvolution** (off by default) undoes the blur of seeing and optics before any other sharpening. Choose **Lucy–Richardson** (iterative, the most detail) or **Wiener** (one step, faster).
    - **Blur shape:** **Gaussian**, **Moffat** (wider wings, set by **Moffat beta**; lower is wider), or **Star image**: **Choose…** a FITS or image file of one unsaturated star, recorded with the same camera and optics. It is centred and normalised automatically.
    - **Blur size (px)** is the blur's sigma in stack pixels. **Measure on limb** measures it on the stack shown, from profiles across the sunlit limb, and reports the result with the spread of the middle half of the profiles. The limb is not a perfectly sharp edge, so the measurement is an upper bound: start slightly below it. A value that is too large makes dark rings and noise.
    - **Iterations** (Lucy–Richardson only): more gives more detail and more noise. **Regularisation** holds back noise; for Wiener it is the noise-to-signal ratio.
    - **Prevent ringing at the limb** (on by default) keeps the result inside the original's local range at strong edges such as the limb, so no dark or bright rings appear beside them.
    - On a 1.2 MP stack, Lucy–Richardson with 30 iterations took about 1 s and Wiener about 0.25 s per stack in a test build; regularisation adds about half. A whole run takes that time for each stack.
  - **Method:** **Unsharp mask** (single radius and strength), **Wavelets (à trous)**, or **Wavelets + Unsharp mask**.
    - **Wavelets** has six layers with their own strength and noise suppression, and planet and Moon starter presets. **Layer sizes** chooses **Doubling (1, 2, 4 … 32 px)** or **Linear (1, 2, 3 … 6 px)**; linear layers give finer control over small detail.
    - Each layer's noise floor is measured from the stack's own noise, so faint fine detail is boosted while flat noise is held back by that layer's noise suppression. **Use the Noise threshold for wavelets (earlier versions)** applies the single **Noise threshold** to every layer instead, as earlier versions did. Profiles saved by earlier versions turn this on, so they give the same result as before.
  - **Halo guard** (0 to 1) limits how far sharpening can push a pixel beyond its neighbours' range; 1 removes halos at edges completely.
  - **Sharpen brightness only (keeps colours)** (colour stacks only, on by default for new profiles) sharpens the brightness and keeps each pixel's colour, so colour noise is not amplified.
- **3. Stretch & brightness (MP4, GIF, stretched SER):**
  - **Brightness levelling:** match brightness and haze across stacks against the sharpest clear stack — **Match planet brightness (disc & sky)** in **Planet** mode (uses the auto-detected planet disc core and surrounding sky so small planets are not swamped by empty dark sky), **Match brightness (global)**, or **Match brightness + patchy clouds (Moon)** in **Moon** mode.
  - **Auto stretch black/white** picks black and white display levels automatically from the sharpest clear stack (ignoring alignment borders and capturing small planets without clipping); untick to set **Black level** and **White level** by hand. **Neutralize colour background** (colour stacks only, on by default) removes each colour channel's additive sky floor so daytime sky or light pollution does not tint the Moon while planets keep their colour. Choose **Gamma** or **Asinh (colour-preserving)** as the main stretch curve.
- **4. Dual-region (planet & moons / earthshine):** expanded by default in **Planet** mode and collapsed out of the way in **Moon** and **Fixed camera** (one click to open for crescent earthshine or eclipses). Choose **Auto bright target (planet & rings)** to wrap the brightest object automatically on every stack, or **Manual ellipse** / **Manual box** to drag your own shape (when **Re-align** is active, re-alignment runs first and manual zones are drawn on the re-aligned **After** pane). Tick **Sharpen target region only** here to keep sharpening strictly on the target. Outside the feathered boundary (**Margin** and **Feather**), the sky floor is matched automatically (`median + 3σ`) so both zones blend without a visible seam while **Outer asinh (moons)**, **Outer gain**, optional **Outer black offset**, and noise-scaled **Outer sky denoise** lift faint moons (such as Titan, Rhea, Dione, Tethys, and Enceladus) without blowing out the planet disc. Tick **Show mask boundary overlay** to preview the cyan inner and amber outer boundaries (display only, never exported).
  - **Remove the planet's glow** (**Planet** only, on for new sessions): a planet spreads some light around itself, and strong outer settings lift that light too. You then see a dark ring around the planet and a bright one around that. With this option, only what stands above the glow is lifted, such as moons. A moon that is bright beside the planet, such as Ganymede in a sharp picture, keeps its light and dark areas. A moon very close to the planet can stay hidden in the glow. If a profile you saved in an earlier version uses **Dual-region**, the option starts off, so that its picture stays the same. Tick it to try it.
  - **To bring out faint moons,** raise **Outer gain** and **Outer asinh (moons)** step by step until the moons are clear. Small grains in the sky then become visible too. **Outer sky denoise** makes them weaker.
- **5. Export (MP4 / GIF / SER)** lets you choose **Crop to valid overlap**, **Frame rate**, and the output formats. **SER** writes one lossless frame per kept stack with its UTC timestamp. Tick **Stretch SER (match MP4)** to apply the video stretch instead of saving linear 16-bit mono or RGB. Click **Process time-lapse** to save the processed stacks and selected exports in a new timestamped folder inside the session. The source stacks stay in their original folder.

**The report of a Moon time-lapse.** Each processing run that makes an MP4, GIF or SER of a Moon time-lapse also writes `report.html` into its folder. Click **Open report** when the run ends, or later with that folder open. It holds the video, the settings, and what the Moon did during the time-lapse:

- **Calculated**, from your site and the time alone: how high the Moon stood, how far away it was, and how large its disk looked at the start and at the end. The distance changes for two reasons, which are listed separately: the turning Earth carries you towards the Moon or away from it, and the Moon moves on its orbit. Near the horizon, the air also presses the disk flat.
- **Measured in the pictures**: the same change, found by following many places on the lit ground through up to 60 stacks. It works when only a part of the Moon is in the picture. The two results stand side by side, with a chart.
- **Scale of the pictures**, from matching a stack with the lunar maps. If it is more than 5% from what your focal length and pixel size give, the report says so and names the focal length that fits.
- **First and last picture**, side by side or with **Blink** in the same place. The last picture is turned and shifted onto the first but keeps its size, so you see the Moon shrink or grow, its face turn slightly, and the shadows move.

![Change of the Moon's size in a time-lapse report](docs/images/timelapse-report-size.png)

*Real capture, 16 December 2026: from 18:44 to 20:37 UTC, while the Moon sank towards the horizon, its disk became 0.41 ± 0.02% narrower (calculated: 0.39%) and 0.74 ± 0.05% less high (calculated: 0.69%).*

The measurement uses the original stacks, because **Multi-point** takes the change of size out of the processed ones. It adds about 7 seconds for a session of 114 stacks. It needs at least four stacks, their date and time, and the latitude and longitude of the site (**Settings → Site and instrument…**) entered before the capture. Without them the report says what is missing and shows no numbers. The report does not name you or your site, but the Moon's height and direction at a known time tell roughly where you were. Keep that in mind before you share it.

**Rebuild stacks from raw SER…**, next to **Open session…**, makes the stacks again from a session captured with **Also save raw SER bursts**. For the Moon, choose **Multi-point alignment in each burst** or **One shift per frame**, so you can compare the two on the same night. Every saved frame is used. The new stacks go to a new session folder beside the old one, which then opens. The recordings and the old stacks are not changed. A stack whose recording is missing or incomplete is left out and listed in the new `timelapse.txt`. Sessions captured by older versions cannot be rebuilt, because they did not note which recording and which part of the frame belong to a stack.

**MP4 quality** starts at **Medium**. Choose **High** or **Very high** to preserve finer details at the cost of a larger file. **Fixed camera** starts with brightness levelling, auto stretch and colour neutralization off to show the scene's changing light and colour.

For a close-up, zoom and pan in **After**, click **Draw export crop**, and drag a box. The box's size on the screen, in screen pixels at the zoom you drew it, sets the output dimensions, so the export shows what you saw. The readout gives the magnification (for example **at 200% of the stack's pixels**) and warns when it is below 100%, which discards stack pixels. After you draw it, you can zoom or pan to inspect the preview and the export size stays set; the readout then says the view's zoom differs, and you can draw the crop again to export at the new zoom. The dashed **Export crop** outline marks the selection. **Clear crop** removes it.

**Apply crop to** starts at **GIF only** and can include MP4. The readout shows the pixel dimensions for each selected format. MP4 trims the last column or row if its width or height is odd. Cropped exports can be up to 4096 pixels per side. **Crop to valid overlap** may trim the selection after re-alignment while keeping the chosen magnification. **Scaling filter** starts at **Lanczos**. Choose **Nearest** to show the individual source pixels when enlarging the crop.

To export a processed run again with a different crop, quality or frame rate, choose its folder with **Open session…**. **Rebuild video only (reuse sharpened/)** uses its saved FITS files and writes the new export into a separate folder. Stacks you had dropped by hand stay dropped until you keep them again, and **Crop to valid overlap** follows the stacks kept now. The run profile saves the crop and its size. You can apply a named profile without redrawing the crop.

![A stack from a Moon time-lapse](docs/images/timelapse-moon-stack.jpg)

*One sharpened stack of a Moon time-lapse, from 57 stacks a minute apart.*

![Time-lapse mode on a recorded lunar video](docs/images/manual-timelapse.png)

*A test run on a recorded lunar video. The dashed pink box is the **Lunar anchor**: every stack is aligned on it. Below are the stacks made so far. On the right are the settings and the progress. The short interval of 5 s is only for this test.*

![Processing a time-lapse](docs/images/manual-resharpen.png)

*Processing a short test time-lapse made from a recorded video of the Alpine Valley region. On the left is the list of stacks with their sharpness. In the centre you compare the same area **Before** and **After** at 100%: the fine lines are clearer after sharpening. The controls on the right follow the order of the work.*

### Watching for transits during a Moon time-lapse

With **Also watch for transits**, the shadows watch runs between the bursts. It pauses while a burst is captured and stacked. The Time-lapse panel and the top of the Detection panel show whether it is watching, saving, or paused for a burst. A crossing during a pause can be missed. You can use **Multi-point alignment in each burst** together with it, but it can take longer and leave less time to watch for transits: in a test with a burst every minute, about 40 s of each minute were watched instead of 43 s. If a crossing clip is still being saved when a burst is due, the burst waits up to five seconds, or is skipped and recorded. **Open transit clips** opens the crossings saved during the time-lapse. When the time-lapse finishes or you stop it, select **Open nightly report** to review the candidates and the intervals watched. Reopen it from **Results → Open last nightly report**.

### Time-lapse controls

| Control | What it does |
| --- | --- |
| **Target preset** | **Moon** fits shift and rotation. **Planet** centres the disk. **Fixed camera** keeps the camera framing. |
| **Interval**, **Capture window** | How often a burst starts, and how long it collects frames. **Fixed camera** starts at 5 s and 1 s. |
| **Keep best**, **Max frames/period** | The share of frames kept, and the most kept (up to 200). **Fixed camera** starts at 100% and one frame. |
| **Long exposure**, **Its capture window** | Planet with a live camera: a second burst in each interval for the faint moons. Starts at **Off**. |
| **Lunar anchor** | Moon: the area each stack is aligned on. Strongly recommended |
| **Crop around locked feature** | Crops each stack around the lock. Available for **Moon** and **Planet**. |
| **Stops** | When the session ends, or after a number of stacks |
| **Also save raw SER bursts** | Keeps every stacked frame (very large) |
| **Multi-point alignment in each burst** | Moon: puts every part of a frame in place by itself. Sharper stacks, longer stacking |
| **Also watch for transits** | Moon or Planet: the shadows watch between bursts |

---

## 4. Shadows crossing the Moon

Aircraft, the International Space Station and satellites pass in front of the sunlit Moon as dark silhouettes. SeleneWatch can catch them in two ways: a watch that saves any crossing as it happens, and a recording at a time set in advance, for a crossing you know is coming.

### How the shadows watch works

**Shadows / crossings (Moon, Sun, planets)**, under **Watching**, looks only for pixels that get darker. Nothing that brightens triggers it: the bright surface shimmers with the seeing, and that would otherwise trigger all night (planetary shadow/crossing watching is experimental). Its starting settings are chosen to stay quiet on the sunlit Moon:
- **K 12**: a pixel must fall twelve times its own noise. On five recordings of the sunlit Moon, nothing triggered at this K.
- **A shadow of at least 20 pixels**, and up to 20 000 pixels, enough for a close aircraft.
- **One frame is enough**, so that the ISS and satellites are caught.

**Why one frame.** The ISS covers its own length, 109 metres, in about 14 ms, at any distance, and a satellite in less. So it shows on a few frames as it crosses the field, but each time hundreds of pixels further on: its shadow never appears twice in the same place. A watch that waited for the same shadow on two frames in a row would never catch it. On two recordings of the sunlit Moon, test ISS crossings at their real size and speed were caught 23 times out of 24 with one frame, and never with two; with either, nothing else triggered at K 12. Aircraft are slower (one takes about a quarter of a second to move its own length) and are caught either way. If seeing makes one-frame shadows on your nights, untick **Allow a one-frame trigger**: aircraft are still caught, the ISS and satellites no longer.

### Automatic: catching crossings as they happen

1. In Preview, frame the sunlit Moon, and lock and guide if you have a mount ([chapter 6](#6-feature-lock-and-guiding)).
2. Under **Watching**, choose **Shadows / crossings (Moon, Sun, planets)**.
3. In [Measure](#17-measure), select a bright sunlit area. Adjust gain and exposure to put the bright end at 60–80%, keeping the exposure at 10 ms or less. Start with K at 12 or higher on the sunlit Moon.
4. Set when the session ends ([1.8](#18-ending-a-session-by-itself)), for example when the Moon sinks below 10°.
5. Press **Start monitoring**. The readouts under K show the deepest fall and the largest shadow, and the graph plots the deepest fall against K. One pixel beyond K is not a shadow yet: its patch must also pass the size, shape and confirmation checks. **Would trigger on darkening** in Preview is the detector's decision. Each crossing is saved as a clip, with its path drawn in blue on its overview.

**Large darkening**, off at first, triggers when a large share of the frame darkens at once, such as a very close aircraft or a bird filling the frame.

### Planned: recording a predicted crossing

For an ISS transit or another crossing you know the time of, record every frame around it ([chapter 7](#7-recording-every-frame)): press **Record** shortly before, or set **Session → Schedule a recording…** with the predicted time and start Monitoring. Tick **Compare the PC clock with an NTP server** under **Settings → Site and instrument** when the timing matters. For a star that an asteroid hides, see [Asteroid occultations](#asteroid-occultations).

### What it looks like

![Monitoring the Moon for shadows and crossings in SeleneWatch](docs/images/manual-darkening-transit.png)

*Sample data: **Shadows / crossings** monitoring NASA's public-domain lunar ISS transit sequence (`NHQ201903160004`) at default K 12 with **Filter out lunar edge artifacts** and **Advanced detection** shown on the right, and the live **Deepest fall** graph crossing K 12 as the ISS silhouette passes across the Moon.*

![An ISS silhouette crossing the Moon, detected by SeleneWatch on a public-domain NASA sequence](docs/images/transit-iss-nasa-moon.png)

*Sample data: a public-domain NASA lunar ISS transit sequence (16 March 2019, credit: NASA / Joel Kowsky, `NHQ201903160004`), replayed through the shadows watch at K 12 with a one-frame trigger. SeleneWatch detected all five crossing frames in a straight line (grouped as **Moving**, 220 σ deepest fall) and centred the crop strip on the ISS silhouette.*

![An ISS silhouette crossing the Sun, detected by SeleneWatch on a public-domain NASA sequence](docs/images/transit-iss-nasa-sun.png)

*Sample data: a public-domain NASA solar ISS transit sequence (24 June 2020, credit: NASA / Joel Kowsky, `NHQ202006240004`), replayed through the same shadows watch at K 12. All six crossing frames are marked in blue along a straight line (grouped as **Moving**, 184 σ deepest fall), with the ISS silhouette centred in the peak crop.*

![A test ISS silhouette crossing the Moon, as SeleneWatch saved it](docs/images/transit-iss-test.png)

*Test data: an ISS silhouette at its real size and speed for a 9.25-inch telescope (0.33″ per pixel, the ISS about 45° up), added to a real recording of the sunlit Moon, and saved by the shadows watch. It shows on three frames, far apart. No real transit was recorded here.*

### Shadows controls

| Control | What it does | Starting value |
| --- | --- | --- |
| **Watching** | **Shadows / crossings (Moon, Sun, planets)** *(experimental on planets)* | — |
| **Sensitivity K** | How far below its own noise a pixel must fall | 12 |
| **Minimum / Maximum patch** | The size of a shadow, in darkened pixels | 20 to 20 000 |
| **Maximum box / patch** | How long and thin a shadow may be | 10 times |
| **Allow a one-frame trigger** | On: one frame is enough, as the ISS and satellites need. Off: the same shadow must be seen on two frames in a row, which only aircraft and slower objects do | On |
| **Stabilize detection against drift/shake** | Aligns each frame to sub-pixel precision inside the detector before checking for shadows (raw saved SER frames stay untouched). Uses your active Feature Lock box if set, otherwise follows the Moon in nearly the whole picture, and a planet by the middle of its disk. Holds briefly through passing shadows and falls back cleanly to unstabilized detection if lock is lost. Adds about 2 ms for a frame of 1280×960, more for a larger one | Off |
| **Enhanced shadow detection (experimental)** | Also look for faint shadows moving steadily across three aligned frames. Turns on stabilization. | Off |
| **Large darkening** | The share of the frame that, darkening at once, triggers | Off |
| **Filter out lunar edge artifacts** | Drops compact patches that something other than a crossing explains: the edge of the stabilized view, where the ground has only just come into view; the moving lunar limb; and ground moved by the seeing, when the edge of a crater's shadow shifts by a pixel or two and the bright ground beside it goes dark for one frame. A dropped patch creates no candidate entry or clip. With this off, the report labels those findings and keeps their clips. A very faint crossing, or one at the edge of the view, can be dropped too. SeleneWatch checks edge motion up to 32 times per frame. If it runs out of checks or has no previous frame, it keeps the remaining candidates and labels them **Limb unchecked**. Settings saved before 24 December 2026 keep what they had, which was off unless you ticked it. | On |
| **Mask** | Camera pixels left out: sensor defects such as a flickering pixel cluster, a dust shadow or a reflection. See [Masking sensor defects](#masking-sensor-defects) | None |

### Enhanced shadow detection (experimental)

In **Shadows / crossings**, tick **Enhanced shadow detection (experimental)** in Preview or Monitoring. You can also try it in **Results → Batch scan recordings…**. The Shadows watch and named profiles remember your choice. Enabling it turns on **Stabilize detection against drift/shake**. Turning stabilization off clears the option. Turning only the motion check off leaves stabilization on, so you can compare the same recording with the same alignment.

The usual detector still checks each frame with your **Sensitivity K**, minimum patch size and confirmation settings. Keep **Allow a one-frame trigger** on for fast crossings. The extra check looks for patches of at least six pixels that darken by at least six times their noise. It needs three consecutive frames with alignment locked, a steady direction and similar speed. It shares the mask and maximum patch limits. It always leaves out newly exposed strips and patches explained by motion of the lunar edge or of the ground.

A motion-only candidate triggers on the third frame. The first frame of the path is recorded as its onset. In the report look for **Enhanced shadow (motion)**. In the clip record and batch results, `shadow_method=motion` means only the extra check triggered. A matching standard trigger takes precedence. Check the original frames before interpreting a candidate. Unrelated dark patches can line up by chance.

If alignment is lost, a frame is missing or the scene is too busy, standard detection continues. Hover over **Processing** for the number of skipped shadow motion checks. The nightly report and batch summary also record skips. Skipping a check does not discard the frame. Batch **Auto-tune K** tests your selected combination and leaves the motion thresholds fixed. It excludes trial settings with incomplete searches. If the same moving shadow triggers at every K, try a quiet section of the recording. Raising K only changes the standard check.

---

## 5. Impact flashes on the Moon's dark side

Small meteoroids hit the Moon all the time. The dark side of the Moon is lit only faintly, by sunlight that the Earth reflects (**earthshine**). There, a large enough impact shows as a brief flash, from a few hundredths of a second up to about a second. Amateurs with a small telescope and a video camera can record these **lunar impact flashes**. A flash seen by one observer is a candidate. It is confirmed when another observer recorded it at the same moment.

**When to watch.** From a thin crescent, about 10% lit, up to half lit or more. How far past half depends on how well your telescope keeps the stray light of the sunlit side out of the picture, and on the sky. A well-baffled refractor on a transparent night can often reach 60%. A larger phase leaves less of the dark side to watch, but the Moon is usually up longer after dark. The [camera settings guide](CAMERA_SETTINGS_GUIDE.md#13-recommended-camera-parameters-for-lunar-flashes) has the camera values.

### How it works

SeleneWatch learns how bright every pixel of the earthshine normally is, and how much it goes up and down by itself (its **noise**). A pixel that rises K times its own noise is marked. Marked pixels that touch form a patch, and a patch of the right size and shape is a candidate. A flash can be on a single frame, so one frame is enough at the start.

![A test flash seen by the detector in four steps, and the brightness of its centre pixel over time](docs/images/flash-standard-check.png)

*A marked test flash in a real recording. Of all pixels, those far above their own noise are marked. Here 28 of them touch, so this is a candidate.*

Two more checks look at the same frames. Both are experimental. The faint search is on from the start, the enhanced detection is off:

| Check | Finds | Result |
| --- | --- | --- |
| Standard detection | Flashes with several bright pixels, also bright and long ones | A clip at once |
| [Enhanced flash detection](#enhanced-flash-detection-experimental) | Small, sharp flashes with at least one bright pixel | A clip at once |
| [Faint search](#possible-faint-flashes-experimental) | The faintest flashes, also those too faint for both. It does not use K | A clip one or two seconds later, and a list in the nightly report |

**One flash is recorded once,** also when all three find it, and [your group](#watch-lunar-flashes-together-experimental) hears of it once.

[How SeleneWatch finds lunar impact flashes](FLASH_DETECTION.md) explains all three with pictures, what was measured, and what is not known yet.

### Step by step

**Get ready** at the top of the **Flashes** panel [leads you through the preparations](#get-ready-for-a-flash-watch) and shows what is done.

1. **Frame the earthshine** in Preview. Keep most of the bright crescent outside the picture, so that its glare does not spread. Keep enough lunar detail to lock on ([chapter 6](#6-feature-lock-and-guiding)).
2. Choose the **Flashes** mode. **Watching** says **Flashes (Moon, earthlit side)**.
3. **Set the camera.** Switch on **Auto-stretch** to see the earthshine. In **Measure → Area**, draw around the dim ground. Adjust exposure and gain until its median is about 5–15%, ideally near 10%, with no pixels at zero. Up to 20% is fine too, if the red area in step 5 leaves the earthshine free. Keep the exposure below about 50 ms. The [camera settings guide](CAMERA_SETTINGS_GUIDE.md) explains why. If you want the report to judge how sharp a flash is, use [Measure → Seeing](#17-measure) on the lit edge before you raise the exposure.
4. **Hold the Moon still.** Lock on a feature (see [locking on earthshine](#61-how-selenewatch-tracks-the-moon-sun-and-planets)), and start guiding if you have a mount. Leave **Stabilize detection against drift/shake** on.
5. **Check the area.** Tick **Show mask** beside **Ignore brighter than**. The red area must cover the bright side and its glare, and leave the earthshine free. See [What is not watched](#what-is-not-watched).
6. **Find the coordinates** (optional). Click **Determine Lunar Coordinates**, so that each flash gets its place on the Moon. See [Lunar coordinates](#lunar-coordinates).
7. **Choose the sensitivity.** Start with K 6 and a **Minimum patch** of 8. The graph shows the strongest single pixel of each frame. It may cross K now and then: one pixel is not a flash yet. **Would trigger** in Preview tells you what the detector decides.
8. **Set when the session ends** ([1.8](#18-ending-a-session-by-itself)), for example when the Moon sinks below 10°.
9. Press **Start monitoring**. If you see a flash by eye that was not caught, press **Save now**: it keeps the frames from just before.
10. When the watch ends, [open the report](#flashes-in-the-nightly-report).

**Try it first with a test flash.** Turn on **View → Testing tools**, click on the earthshine and add a **Bright flash** ([chapter 9](#9-test-signals)). The line below says whether it would trigger. It also says if the pixel you clicked lies in the area that is not watched.

![A marked test flash during Monitoring of a recorded earthshine](docs/images/manual-test-flash.png)

*Test data: **Testing tools** are on, and a test flash was just added at the small cross in the middle of a real recording. The graph on the right shows it as a peak far above K.*

### Get ready for a flash watch

**Get ready** at the top of the **Flashes** panel opens a list of the preparations, in the order in which they are best done. The button shows how many are done, for example **Get ready · 5 of 8**. The window stays beside the main window, and you can use both.

![The list of preparations, with what is done and what was measured](docs/images/manual-get-ready.png)

*With the simulated camera. Guiding and seeing are optional and were left out. The clock was not compared with a time server.*

| Step | Need | What it asks for |
| --- | --- | --- |
| **1. Your place and telescope** | Recommended | Your latitude and longitude, the aperture and the focal length. They are saved, so check them when you have moved, changed the telescope, or added a Barlow lens or a reducer |
| **2. Brightness of the dark side** | Recommended | 5–15% of full scale, measured in an area that you draw. Do this before the other steps: they depend on the exposure and the gain |
| **3. Stabilization** | Recommended | It is on and holds the Moon |
| **4. Guiding** | Optional | A mount is guiding, and the Moon is at its place |
| **5. Seeing** | Optional | How wide a point of light is tonight. Mono cameras only |
| **6. What is not watched** | Recommended | The bright side is left out, and the ground of step 2 is not |
| **7. Noise, K and minimum patch** | Recommended | The noise was measured, and K is above it |
| **8. Lunar coordinates** | Optional. **Needed** in a group, in the **Recover** role | Each flash gets its latitude and longitude, and your station can look for the flashes of the others |

- **✓** is done, **○** is open, and **…** is under way. **↻** was done, but no longer fits: the exposure, the gain or a detection setting has changed since. Do it again.
- **ⓘ** says why a step helps. The button beside a step starts it or opens its place.
- **Nothing here is a must.** **Start monitoring** works at any time. The list only shows; it changes no setting by itself, and you choose K.
- **Below the list** you see whether the clock of the computer was compared with a time server, and whether the camera loses frames. Both matter only with a camera, not with a recording.
- **During Monitoring** the list goes on showing the state. The noise can only be measured in **Preview**.
- What was measured is forgotten when you start **Preview** again.

### The Flashes panel

![The Flashes panel with its detection settings](docs/images/manual-flash-panel.png)

*An earlier version: **Get ready** is now at the top. From top to bottom: the group watch, the lunar coordinates, and the three checks, each with a short explanation: the standard detection with its live graph and the measured noise level, the enhanced detection and the faint search. Below them is what all three share. The enhanced detection is switched on here; it starts off.*

[Flash controls](#flash-controls) lists what each one does.

### What is not watched

**The sunlit side and its glare** are left out: no flash can be seen there, and the flicker would trigger all the time. **Ignore brighter than** sets the limit, 30% of the camera's range at the start. **Margin around it** also leaves out some pixels all round, 8 at the start, because the bright edge flickers. Both count for all three checks. To watch every brightness, turn **Ignore brighter than** down to **Off**. The area follows the Moon as it drifts.

![The area that is not watched, shaded in red](docs/images/manual-flash-mask.png)

*A real recording with **Show mask** on. The red area covers the sunlit side, its glare and both ends of the crescent.*

**The margin.** At the edge of that area, and most of all at the two ends (horns) of the crescent, moving air lets glare flicker into the watched ground. The box beside the percentage, **+ px margin**, leaves out some more pixels all round. It starts at 8.

- Raise it if triggers keep appearing along the edge.
- Lower it on a wide phase with little glare.

*Measured on one night (13 December 2026):* about half of 161 triggers were at the two horns. A margin of 8 left out every one that was within 8 pixels of the glare, and kept all others. It cost about 9% of the earthlit area. Settings saved before the margin existed keep no margin until you set one.

You can also draw your own shapes over a faulty spot of the sensor: see [Masking sensor defects](#masking-sensor-defects).

### Lunar coordinates

SeleneWatch can find out which part of the Moon the camera sees. Each flash then gets its latitude and longitude on the Moon. It compares your picture with maps from NASA's Lunar Reconnaissance Orbiter that come with the program.

**Before or during the watch:**

1. **Stabilize detection against drift/shake** must be on, as it is from the start. Wait until it is locked on the Moon. You do not need a mount.
2. Click **Determine Lunar Coordinates**. SeleneWatch adds up 120 frames in the background, which makes the dim ground visible, and compares the result with the maps. You can keep watching.
3. **Check the result by eye.** Tick **Overlay**. The names, the crater rings and the edge of the Moon must lie on what you see.

![Lunar coordinates locked, with names, crater rings and grid over the earthlit Moon](docs/images/manual-flash-coordinates.png)

*A real recording of the earthlit Moon after **Determine Lunar Coordinates**. The green line on the right says **Locked**, with the centre of the picture and the size of a pixel on the Moon. The rings and the yellow edge fit the picture.*

The coordinates then follow the drift of the Moon by themselves. They are lost when a cloud breaks the stabilization, or when you change the lock box. SeleneWatch then looks for them **once more by itself**, with the **Solver** you chose, as soon as the stabilization holds the Moon again. If this one try finds nothing, the line says why, and nothing more happens until you click the button.

**You can find them in Preview, before the watch.** **Start monitoring** opens a camera again, and so does a change of its settings that needs a new start. The stabilization then begins anew, and SeleneWatch finds the coordinates again by itself: it adds up another 120 frames, about 12 seconds with a camera of 25 frames a second. Until then the line says so, and a flash is treated as without coordinates. Here too there is one try.

**In the report.** The card of an event gives the place of its best flash, for example *at 2.73° N, 6.86° E, 41 km from Triesnecker*. **Event details ↗** has it for each flash, with an estimate of how far it can be off, and says how it was found. The distance is to the centre of the nearest crater with a name in SeleneWatch's list.

**After a flash.** Without locked coordinates, SeleneWatch tries to find the place from the frames of each clip when the clip is complete. It does not try this with the simulated camera and other test sources: they need the coordinates before the flash. This takes a little longer, and [Watch together](#watch-lunar-flashes-together-experimental) works best with the coordinates locked in advance.

**Solver** says who does the comparison:

| Solver | What it does | What leaves your computer |
| --- | --- | --- |
| **Local only** (start) | Uses the maps in the program | Nothing |
| **Local -> SkySolver fallback** | Asks the website skysolver.app if the local maps give no answer | One stretched picture, at most 1280 pixels wide or high |
| **SkySolver only** | Always asks the website | The same picture |

When SeleneWatch looks for the coordinates once more, after a new start or after a cloud, the website gets a new picture if this solver asks it.

The saved video frames are never changed or sent.

<a name="measuring-a-flash-for-another-station"></a>

### The flash page

Every flash trigger gets a page of its own with everything that was measured. You need it to judge the flash, to report it, or to compare it with another observer. In the nightly report, click **Event details ↗** and then **Open Flash Analysis**.

![The top of a flash page: the trigger frame and the light curve](docs/images/manual-flash-page-top.png)

*The page of a marked test flash. The numbers at the top: how far it stands out from the noise, its extra light in camera units, and on how many frames it is clearly there. The light curve is flat, jumps for three frames, and is flat again.*

1. **Trigger frame.** The green ring marks the flash. The brightness is measured inside a circle around it, and the ground just outside is subtracted. The circle stays at the same camera pixels.
2. **Flash evidence** shows three frames before and three after, and for a find of the faint search what the search measured. See [Flash evidence](#flash-evidence).
3. **Light curve.** One point for each saved frame. Move over the plot to read a value. The dashed line is 3 times the noise. Orange points reached the camera's largest value: there the flash was brighter than the camera can show. A mono camera has one curve, a colour camera one each for red, green and blue.
4. **Lunar position.** The added-up frames with the names of craters, and the place of the flash. Check that the names fit. The page finds the place with the maps in the program. **Solve lunar position (SkySolver)** or **Re-solve online (SkySolver)** sends that one picture to skysolver.app, and only when you click it. You can first drag a box to leave out a dark or bright edge.
5. **Measured summary.** Times, noise, camera settings, how the time was obtained, and warnings such as a missing frame or a test signal.

![The lunar position on a flash page, with crater names on the added-up frames](docs/images/manual-flash-page-position.png)

*The same page further down. The red mark is the test flash. The table below gives its place, the nearest named crater, and whether the size of the Moon fits your telescope.*

**To share a flash,** send the page itself (it is one file), or click **Download candidate CSV** for the measured values and **Download light curve CSV** for each frame. With `event.ser` another observer can check everything. For a magnitude, compare the flash with stars of known brightness, recorded with the same settings.

Always look at the original frames too (**Open in SeleneWatch**). Drift, a bright crater or a full pixel can disturb the numbers. One physical flash can have several triggers, each with its own page. A clip that you saved by hand has no page, because no place was detected.

### What it looks like

![The 17 March 2013 Mare Imbrium lunar impact flash, detected by SeleneWatch on NASA MSFC's public-domain telescope recording](docs/images/flash-nasa-2013.png)

*Sample data: a real impact, the flash of 17 March 2013 in Mare Imbrium. It was recorded by NASA's Marshall Space Flight Center (Meteoroid Environment Office) and published by NASA's Goddard Space Flight Center (`SVS 11806`, public domain). SeleneWatch played the recording and found the flash. The strip shows the quiet ground before, the start, the brightest frame, and the fading over 12 frames (0.37 s, strongest rise 81.3 σ).*

![A test flash on the Moon's dark side, as SeleneWatch saved it](docs/images/flash-test.png)

*Test data: a marked test flash on the unlit part of the Moon in a real recording, and the clip SeleneWatch saved (K 12). No real impact was recorded here.*

### Masking sensor defects

Some cameras have a small spot that misbehaves: a cluster of pixels that flickers, the shadow of a dust grain, or a faint reflection. In **Flashes** and **Shadows** you can leave such a spot out, just as a sky watch leaves out the roofs.

1. In Preview, find the spot. **Preview overlay → Sigma map** shows it lighting up when it fires.
2. Turn on **Draw mask** (in **Detection**, or **Mask** above the preview) and drag a rectangle over the spot, or click the corners of a shape and double-click to close it. Turn **Draw mask** off when done.
3. **Clear** removes every shape.

The mask stays on the same sensor pixels as the Moon drifts. With **Stabilize detection against drift/shake**, SeleneWatch skips a sample if any camera pixel used to calculate it falls under the mask. It keeps the background it learned before the Moon crossed the mask. Areas first seen under the mask need five clear samples before the detector can check them. Keep the shapes small because the detector cannot see a flash or shadow underneath. The saved frames keep the original pixels and `event.txt` records the mask.

**Flashes** and **Shadows** each keep their own mask, as each sky watch does. **Save…** on the **Profile** row keeps the mask with a profile when **Include mask** is ticked.

### Flash controls

| Control | What it does | Starting value |
| --- | --- | --- |
| **Watching** | **Flashes (Moon, earthlit side)** | — |
| **Watch together (experimental)…** | Opens the collaborative lunar flash watching window to host or join a private watch group, view confirmed multi-site hits on a live lunar map, or run local test nodes ([Watch lunar flashes together (experimental)](#watch-lunar-flashes-together-experimental)) | Standby |
| **Sensitivity K** | How far above its own noise a pixel must rise. The bar below it is for fine adjustment, in steps of 0.1 | 6 |
| **Measure noise level** | Measures how high the noise reaches and offers a K just above it. See [Setting K close to the noise](#setting-k-close-to-the-noise) | — |
| **Minimum / Maximum patch** | Connected pixels above K for a standard trigger | 8 to 400 |
| **Maximum box / patch** | How long and thin a patch may be | 4 times |
| **Allow a one-frame trigger** | A flash on a single frame triggers | On |
| **Stabilize detection against drift/shake** | Aligns each frame to sub-pixel precision inside the detector before checking for flashes (raw saved SER frames stay untouched). Uses your active Feature Lock box if set, otherwise follows the Moon in nearly the whole picture. Falls back cleanly to unstabilized detection if lock is lost. It serves all three checks: the faint search follows the Moon too. See [Following the Moon](#following-the-moon) | On |
| **Enhanced flash detection (experimental)** | Also check small spots that fall short of the minimum patch size | Off |
| **Minimum flash score** | Appears when enhanced detection is on. Lower values accept more spots and may add false triggers | 20 |
| **Faint search (experimental)** | While Monitoring, also searches the whole picture for flashes too faint for the detection. It saves a clip of each find, tells your group, and lists all finds in the nightly report. See [Possible faint flashes](#possible-faint-flashes-experimental) | On |
| **Ignore brighter than** | For all three checks: leaves out the sunlit side and its glare. **Off** watches every brightness | 30% |
| **Margin around it** | For all three checks: also leaves out this many pixels all round that area, up to 30. **No margin** leaves out only the area itself. | 8 px |
| **Determine Lunar Coordinates**, **Overlay**, **Solver** | Finds out which part of the Moon the camera sees, so that each flash gets its place. **Overlay** shows the names and the edge of the Moon to check it. **Solver** chooses the maps in the program or the website skysolver.app. See [Lunar coordinates](#lunar-coordinates) | Waiting for lock, Overlay on, Local only |
| **Reference time**, **Minimum noise** | How quickly the background is learned, and the smallest noise assumed | 2 s, 0.5 |
| **Mask** | Camera pixels left out: sensor defects such as a flickering pixel cluster, a dust shadow or a reflection. See [Masking sensor defects](#masking-sensor-defects) | None |
| **Preview overlay** | Shows on screen the pixels above K (**Sigma map**, blue to red at ≥ K), each pixel's frame-to-frame fluctuation (**Noise map**, deep blue = quiet/most sensitive to bright yellow = noisiest 5%/least sensitive, with an inline colour-bar legend), or — in **Flashes** when **Ignore brighter than** is enabled — the pixels excluded by that ceiling or by the drawn mask (**Excluded mask**) | None |
| **Profile** | Saves and loads named detection settings | — |
| **Pre-event history / Quiet tail / Maximum after trigger** (Settings → Capture & storage…) | How much of the clip is kept before and after | 5 s, 3 s, 10 s |
| **RAM ceiling / Disk reserve** (Settings → Capture & storage…) | The most memory for camera frames and what is worked out from them (the whole program uses more), and free disk space always left | 2048 MiB, 10 GiB |

### Following the Moon

**Stabilize detection against drift/shake** compares each place on the Moon with itself, while the Moon drifts or shakes in the picture. All three checks use it. In our tests, a drifting Moon without it cost flashes and brought many false finds. [What was measured](docs/three-searches.md#a-steadier-picture)

- **It is on from the start** in **Flashes**, in the window, in batch scans and on the command line. In **Shadows / crossings** it starts off.
- **Did you use an earlier version?** Your saved settings and profiles stay as they were. If the box is empty, tick it once: SeleneWatch remembers it.
- **It never changes the saved frames.** It adds about 2 ms for a frame of 1280×960. If **Processing** shows that your computer cannot keep up, switch it off.
- **When it loses the Moon,** the detection goes on without it.

### Setting K close to the noise

A low K finds fainter flashes. When K is too low, the noise itself triggers. The best place is just above the noise, and SeleneWatch can measure where that is.

1. Start the preview with the exposure and gain you will use, and wait until the detector has learned the background.
2. Click **Measure noise level**. It takes about 20 seconds. Click it again to stop.
3. Read the line below the button, for example *The noise reaches about K 2.7 with patches of 6 px.* The shaded part of both K bars shows the same level.
4. Click **Use K …** to take the K and the minimum patch it offers. The K is about 1 above the noise, and never below 3.5. Or move K yourself with the lower bar.

**A flash or a satellite during the measurement does not matter.** The measurement looks at what most frames have in common, not at the highest peak.

**The minimum patch.** Noise rarely makes several neighbouring pixels bright at once, so a larger patch allows a lower K. But a faint flash covers only a few pixels. In **Flashes**, SeleneWatch offers the pair that finds the faintest flash. It uses the width of a point of light from [Measure](#17-measure) when you have measured it, and otherwise 5.5 px. In the other watches it offers K only, because the minimum patch there depends on what you look for.

**Why not closer?** Moving air makes short bursts that 20 seconds may not show. On one of two real nights, a K only 0.4 above the noise would have triggered on such bursts several times a minute. With 1.0 that became rare. [What was measured](docs/noise-level.md)

**Expect more clips than with K 6.** A K this low also sees more birds, satellites, cloud edges and flickering bright ground. If too many clips are saved, raise K a little with the lower bar.

**Measure again** when you change the exposure or the gain, and when the seeing or the height of the Moon has changed.

The button works in Preview, not while Monitoring.

### Enhanced flash detection (experimental)

The standard detection wants a patch of several bright pixels. A small or faint flash may have only a few. This check looks at the light around each bright pixel and asks whether it has the shape of a small round spot. A flash with only five pixels above K can then trigger, even with a **Minimum patch** of eight.

**To use it,** tick **Enhanced flash detection (experimental)** in **Flashes**, or in **Results → Batch scan recordings…**. Leave **Minimum flash score** at 20. A lower score accepts more spots and more false ones. The score is measured on the whole spot. It is not the K of a pixel.

**Try it on a recording first,** with the option off and then on. In the report, open **Event details ↗** and look under **Triggers & evidence**:

| Label | Which check passed on the trigger frame |
| --- | --- |
| **Standard** | Only the standard detection |
| **Enhanced** | Only the enhanced check |
| **Standard + enhanced** | Both. It is one trigger |

The mask, the brightness limit, the largest size, the shape limit and the one- or two-frame rule stay in force. The check works with mono and RGB pictures, not with raw colour (Bayer). It looks at no more than 128 bright pixels on a frame, and the report marks frames that were too busy. It needs some computing time: watch **Processing** and the dropped frames at high frame rates.

[How it works and what was measured](FLASH_DETECTION.md#enhanced-flash-detection)

### Possible faint flashes (experimental)

A faint flash may have no bright pixel at all: its light is spread over many pixels, and each of them stands out only a little. This search adds up the light of the whole spot, so it can find fainter flashes. It finds bright and long ones as well. It does not use **Sensitivity K**. [How it works and what was measured](FLASH_DETECTION.md#possible-faint-flashes)

**It is on from the start,** beside the live detection, which goes on exactly as before. To switch it off, clear **Faint search (experimental)** in the **Flashes** panel before you start Monitoring.

Each find gets [a clip](#a-clip-of-each-find), and [your group](#watch-lunar-flashes-together-experimental) hears of it like of every other flash. After the watch, look for **Possible faint flashes** in the nightly report.

![The list of possible faint flashes with three test flashes](docs/images/manual-flash-faint-list.png)

*Test data: one bright and two faint marked test flashes. Each entry shows seven frames of the same place. The two faint ones are on one frame only, the third picture. The live detection missed both. Below the list the report says how many frames were searched and what was left out.*

Each entry has its time, its place in the picture and its score. The **score** says how far the whole spot stands out from the noise.

**One flash is recorded once.** A flash that the live detection caught is listed as well, and the entry leads to its clip under **Events**.

The search leaves out what cannot be a flash:

- **Spots that are too sharp.** Air and telescope blur all light from the Moon. A cosmic ray hits only a few pixels.
- **Hot pixels of the camera.** The search recognizes them by itself and uses the pixels beside them. It needs about 200 frames for one that appears during the watch.
- **Spots that move in a line.** These are satellites.
- **Light that stays** for most of a second or longer.
- **Flicker at bright edges.** Moving air makes the Moon's edge and bright craters flicker. The search learns how much each place flickers, and a spot must stand out from that.

Spots that come back at the same place are folded away at the end of the list.

**In a batch scan,** the same box is in **Results → Batch scan recordings…**, on the **Detection** tab. It is on there too, and it needs **Save clips and evidence**. Each recording's report has the list, and the batch report counts the finds.

**Leave Stabilize detection against drift/shake on.** The search then [follows the Moon](#following-the-moon) as it drifts through the picture. In a batch scan the box is called **Stabilize detection**.

**Set the width of a point of light if you know it.** The search needs to know how sharp a real flash can be. Without a width it assumes 5.5 px. With a sharper picture it then leaves out real flashes as too sharp. For a watch, use [Measure → Seeing](#seeing). For a batch scan, enter **Width of a point of light**. In one minute of a simulated recording with flashes about 3.3 px wide, the search listed 33 of 59 flashes with the assumed width, and 56 with the right one. When many spots are only a little too narrow, the report says so and suggests a width.

A [mask](#masking-sensor-defects), the ground above **Ignore brighter than** and the **Margin around it** are left out of this search too. When you change them during a watch, the change counts from the next frame. Ground that drifts out from behind a mask is searched after 40 frames, which the search needs to learn it.

**Expect false finds.** One telescope alone cannot tell a faint flash from noise. **A star close to the edge of the Moon** can also look like a flash when it twinkles. Look at the place on the Moon in the report: is it at the edge or outside? Then play the clip: does the spot come back? [An example](docs/three-searches.md#stars-beside-the-moon). A find becomes interesting when a second telescope saw light at the same second and at the same place on the Moon.

The search needs a mono camera. With a colour camera the report says that nothing was searched. It works beside the camera with low priority: if the computer is too busy, it skips frames, and the report says how many. If you have measured how wide a point of light is tonight ([Seeing](#seeing)), it looks for spots of that width. Otherwise it assumes 5.5 pixels.

#### A clip of each find

Each find gets a normal clip of the whole picture, with the place on the Moon, the light curve and the frames around the flash, as for any other flash. The clip is as long as you set it in **Settings → Capture & storage…**: **Pre-event history**, **Quiet tail** and **Maximum after trigger**.

- **In the report** it is an event with the badge **Faint search**, and a button of the same name shows only these. They are not counted as triggers. The list of possible faint flashes leads to the event, and the event back to the list.
- **When the live detection caught the same flash**, there is no second clip. The list leads to the one that is there.
- **When a spot comes back at the same place on the Moon**, each find still has a clip. The list says how many came before it.
- **Your group** gets your find as it gets [every other flash](#watch-lunar-flashes-together-experimental), about two seconds after it. When the live detection has already reported the flash, it is not sent again.
- **Disk:** a clip has the size of any other. With a camera of 1280 × 960 pixels at 30 frames a second and 8 bits that is about 300 MB. There is no limit on their number, only the **Disk reserve**. As for every other clip, Monitoring ends when it is reached.

**The search decides 40 frames after the flash.** At 25 frames a second that is 1.6 seconds, at 8 frames a second 5 seconds.

- **Every clip is saved about 46 frames later than without the search,** also one of the standard detection, because a faint find can still belong to it. At 25 frames a second that is 2 seconds, with exposures of one second about 46.
- **Below 4 frames a second your group hears of a faint find too late** to look for it in the frames of the last 10 seconds.
- **When Monitoring or a recording ends,** the search first looks at the last frames. With fewer than 27 frames after a spot it cannot see whether its light stays or flickers. Such a find has its clip and the remark "Only 8 frames after it" in the report, and your group does not hear of it.

**It needs more memory.** SeleneWatch keeps about 46 frames more than your **Pre-event history**, within the **RAM ceiling** (**Settings → Capture & storage…**). If they do not fit, a message says so when the watch starts:

- **The RAM ceiling is small for the faint search:** the clips begin less than the **Pre-event history** before the flash.
- **The RAM ceiling is too small for the faint search:** the flash has left memory before the search decides. Its finds get no clips and your group does not hear of them. The list in the report still has them, with a picture.

With the 2 GiB of the start this happens with large sensors in 16 bits, such as 6 megapixels and more. Give the program more memory, choose RAW8, or read only a part of the sensor.

### Watch lunar flashes together (experimental)

One telescope alone cannot prove a lunar impact flash. Two telescopes at different places can: if both have light at the same moment and at the same place on the Moon, it was not a satellite, a cosmic ray or noise in one camera. **Watch together** connects a small private group of observers during the night. Each telescope works on its own, and SeleneWatch compares what they find while you watch.

This also helps small telescopes. When one station sees a flash, the others search their own frames at exactly that place and time. They can find a flash there that was too faint for their own live detection.

![Live Events and lunar map during a simulated 6-node collaborative watch](docs/images/manual-collab-live.png)

*Simulated test data, not real impacts: the **Live Events** tab. Look at the map: the green flash was reported from five places, the two light blue ones were found by partners who searched their frames, and the amber one was seen from one place only.*

To open the window, click **Watch together (experimental)…** at the top of the **Flashes** panel, or choose **Session → Watch lunar flashes together (experimental)…**. A warning first reminds you that this is experimental: click **Continue** to open the window. While you are in a group, the window opens at once, without the warning.

**Experimental** means here: it was tested in software and with simulated stations on one PC, not yet with separate telescopes on a real night, nor with many observers.

**What the others see of you:** your nickname, a rough place name that you choose, your aperture, whether your station is watching, and your flash reports. **What stays with you:** your exact position, your camera's serial number, and all video. Nothing connects by itself: you host or join a group only when you choose to. Invite codes and access keys are never written into logs or reports.

#### How it works

One observer is the **host**. SeleneWatch on the host's PC runs a small server, and the others connect to it with an invite code. The host's own telescope joins like any other.

**What happens when a flash appears:**

1. **Station A detects a flash.** If its [lunar coordinates](#lunar-coordinates) are locked, it reports the time and the place on the Moon at once, usually within half a second. If not, it first sends an **early notice** with the time only. The place follows when the clip is saved and solved. If no place can be found, the notice is cancelled. A flash that only the [faint search](#possible-faint-flashes-experimental) finds is sent in the same way, but about two seconds after it.
2. **The other stations keep their frames.** A station in the **Recover** role saves its raw frames around that moment, about 3 s before and after, as a temporary copy. It keeps the last 10 seconds in memory, so a message that comes two seconds late is still in time. A fast camera with 16 bits can fill that memory sooner. The **Client** tab then says that the memory is too short, and a higher **RAM ceiling** helps.
3. **They look for it.** Each station searches its own frames at the reported place. It also searches quiet frames in the same way, to know how strong a chance find would be. [How the search works](FLASH_DETECTION.md#the-check-for-a-partners-flash)
4. **Everyone sees the result** on the map and in the list, within seconds.
5. **What was found is kept.** A station that finds the flash saves its frames as a normal clip. If it finds nothing, the temporary copy is deleted.

**Choose your role when you join:**

| Role | What your station does |
| --- | --- |
| **Recover** (start) | Reports its own flashes, and searches its frames for the flashes of the others |
| **Compare** | Reports its own flashes only |
| **Follow** | Only looks on. You need no telescope |

**When Recover is ready.** Your station must be Monitoring in **Flashes**, with **Determine Lunar Coordinates** locked, because it must know where to look. The **Client** and **My Station** tabs say if something is missing. Raw colour cameras cannot search for the flashes of others, because the search would mix the colours. They still report their own.

**What the colours on the map mean:**

| Shown as | Meaning |
| --- | --- |
| **Confirmed (≥2 sites)**, green | Two or more places reported it independently |
| **+Recovery**, light blue | One place reported it, and another found it when it searched its frames |
| **Co-located**, amber | Several reports, all from one place. They do not confirm each other: a satellite can glint for both |
| **Checked negative**, blue | One place reported it. Another looked and found nothing |
| **Single-site**, blue | Nobody else has a clear answer yet |

A dashed amber line joins events that could belong together: look at these yourself. A station never confirms its own report.

**Good to know:**

- Every flash that comes more than half a second after the one before gets its own report. If several spots appear within half a second, the strongest is reported.
- The search covers 1 second before and after the reported time (**Window ±**). It narrows to a quarter of a second when both stations have calibrated clocks. It also allows for the position errors of both stations.
- The temporary copies are in `<output>/collab_cache/`. They use at most the **Cache cap** and respect your **Disk reserve**.
- Test flashes never leave your PC ([chapter 9](#9-test-signals)).

The exact rules, limits and file formats are in [COLLABORATIVE_WATCHING.md](COLLABORATIVE_WATCHING.md).

#### Step by step

**To host a watch group:**
1. Open the **Server (Host)** tab, enter a **Group name**, keep **SQLite file (persistent)** selected (or pick **In-memory (fast)** for a throwaway run), and click **Start Hosting**.
2. Click **Generate Invite** for each observer you want to admit and share the **Server URL** and the single-use code. Observers outside your network need another address; see [Which address to use](#which-address-to-use).
3. As each observer joins, match their short **Verify Code** out-of-band and click **Approve** (or **Reject**). Click **Revoke** at any time to remove an observer.
4. To end the watch for everyone, click **Close Group**, or **Stop Server** to stop the server as well. See [How a watch ends](#how-a-watch-ends).

##### Which address to use

Under **Address / DB**, choose the address of your PC that the server uses, before you click **Start Hosting**. SeleneWatch remembers the address and the port.

- **`127.0.0.1 (this PC only)`** is reached only by programs on this PC: your own station, simulated stations, or a tunnel that runs here.
- **Another address of this PC**, for example `192.168.1.20 (Wi-Fi)`, is for observers in the same network or VPN, or for a port that your router forwards. Windows may ask once whether `SeleneWatchServer.exe` may use the network. Your own station uses this address too: click **Use in client**.

If the address is no longer there (another Wi-Fi, for example) or another program uses the port, SeleneWatch says so and does not start. It never moves to another address or port by itself.

Observers in other places can reach you in three ways. You set them up outside SeleneWatch:

| Way | Address to choose | What you share | Encrypted |
| --- | --- | --- | --- |
| **VPN** (such as Tailscale) that all observers join | This PC's address in the VPN | The **Server URL** | Yes, by the VPN |
| **Tunnel program** on this PC that gives an HTTPS address | `127.0.0.1` | The HTTPS address of the tunnel | Yes, up to the tunnel provider |
| **Port forwarded** by your router to this PC | This PC's address in your network | `http://`, your public address and the forwarded port | **No** |

A forwarded port sends everything as plain text, including invite codes, access keys and messages. Anyone who can read the traffic on the way can use them. Prefer a VPN or an HTTPS tunnel over the internet.

**To join as an observer:**
1. Open the **Client** tab, paste the **Server URL** and your single-use **Invite code**, enter a **Nickname** and a coarse **Site tag** (such as a city name, never exact GPS coordinates). Two telescopes at one place use the **same** site tag and different nicknames, because they do not confirm each other. Then pick your role (**Recover**, **Compare**, or **Follow**), and enter your **Aperture**.
2. Click **Join Group** and share the verification code with the host until approved.
3. In **Flashes**, leave stabilization on, lock **Determine Lunar Coordinates**, and start Monitoring so **Recover** mode and instant solved reports are active.
4. In **Live Events**, the **My field** column shows whether each flash fell inside your image, and at which pixel (x, y). It says **Unknown** until the lunar coordinates are locked. When you lock them, earlier flashes are filled in too, as long as stabilization has held since then.
5. Click **Disconnect** when you want to leave the watch. Monitoring continues.

**To try it without real cameras:**
1. Open the **Test Lab** tab and click **Launch 6-Node Demo Fleet**. SeleneWatch starts a local server, creates single-use invites, launches 6 real `SeleneWatchTestNode.exe` simulator processes across all three roles (5 sites plus 1 co-located pair), and auto-approves them.
2. Click **Bright Multi-Site Flash**, **Faint Flash (Recovery Check)**, **Simultaneous Dual Flashes**, **Co-Located Glint (1 Site)**, or **Click Moon Map to Inject Flash**, and pause or stop individual nodes to see how the group reacts.

#### What it looks like

These pictures come from a **simulated 6-node Test Lab run** (`Observer-1` joined locally alongside 6 `SeleneWatchTestNode.exe` processes; no real impact flashes were recorded). Four test flashes were injected: a co-located glint at one site (`#1001`, 10.3σ), a faint flash inside `Observer-1`'s locked FOV (`#1002`, 5.9σ), a flash that only Crete reported (`#1003`, 8.4σ), and a bright multi-site flash (`#1004`, 11.8σ) with an immediate report from `Observer-1`. `Observer-1` had no camera, so the answers of its own search are made up for the pictures.

[The picture at the start](#watch-lunar-flashes-together-experimental) shows the **Live Events** tab of the same run: `#1004` is confirmed (5 sites, 6 reports, 14.5σ), `#1002` and `#1003` are faint finds, and `#1001` is the co-located glint. **My field** says where each flash fell in the picture of `Observer-1`: `#1002` at pixel (640, 480), and `#1001` outside it. The lower right shows every report of the selected flash. The line under the map says what this station is doing.

![My Station tab with highlights, present tasks and history](docs/images/manual-collab-station.png)

*Simulated test data (**My Station**): the highlights are one confirmed flash and two faint flashes that this station found because its partners reported them. Under **Now**, its own flash is reported and its clip is still being saved. See [My Station](#my-station).*

![Server (Host) tab with pending approval, invite code, and approved roster](docs/images/manual-collab-server.png)

*Simulated test data (**Server (Host)**): hosting with **SQLite file (persistent)** selected, a freshly generated single-use invite code, one pending observer (`Guest-C11`, `site-west`, `recover`, `280 mm`) showing verification code `7CH-ZBU` awaiting **Approve** / **Reject**, and all 7 approved stations online.*

![Client (Observer) tab showing locked lunar coordinates and active Recover readiness](docs/images/manual-collab-client.png)

*Simulated test data (**Client**): `Observer-1` (`site-east`) connected in **Recover** mode (`235 mm`, **Window ±** `1.00 s`, **Cache cap** `5.0 GiB`), with **Determine Lunar Coordinates** locked and **Recovery holds: Active** ready to check partners' reports.*

![Test Lab tab running 6 local SeleneWatchTestNode simulator processes](docs/images/manual-collab-testlab.png)

*Simulated test data (**Test Lab**): 6 live `SeleneWatchTestNode.exe` processes with scenario buttons above and live status below. `Thess-180` is shown **Paused** (amber) with a **Resume** button while the other nodes stay connected.*

![Offline Client Evidence Report showing the 4 buckets and partner feedback table](docs/images/manual-collab-report.png)

*Simulated test data (`client_report.html`): the observer's own report, written when `Observer-1` disconnected. Look at the **TEST / PLAYBACK SESSION** banner, summary counts, embedded lunar map, bucket **1. Confirmed / Corroborated Hits With My Evidence** with the flash it reported (`EV-1004`) and the two it found in a check (`EV-1002`, `EV-1003`), and **Feedback Received on My Submitted Observations** listing all 5 partner reports for `EV-1004` with aperture, Δt, distance, coordinates, and peak σ.*

#### My Station

This tab shows what your station is doing, what it has done in this watch, and the highlights of the night. The map of the whole group stays beside it. The line under the map shows the present task from every tab.

**Highlights** has one line for each flash that several sites confirmed, and for each faint flash that a station found only because another one reported it. The newest flash is first. Click a line to select the flash in **Live Events** and on the map. The header counts both kinds, as **Confirmed** and **Faint finds**.

**Now** has one row for each flash that your station is working on, with its present step and for how long. The result stays for 10 seconds.

| Flash | Steps |
| --- | --- |
| Yours, coordinates locked | Sending the report → **Reported as EV-…**, saving the clip → clip saved |
| Yours, not locked | Sending the notice → Saving the clip → Finding the position → Sending the report → **Reported as EV-…**, or **Notice cancelled** with the reason |
| A partner's | Keeping our frames, waiting for its position → Waiting for our frames after the flash, or for our own report of this moment → Searching our frames → Sending the result → **Found**, **Possible (inconclusive)**, **Not seen** or **Could not check** with the reason. A clip of what was found is saved last. |

Above the rows you see whether your station is ready to check partners' flashes, or what is missing, for example *lunar coordinates are not locked*.

**History** lists everything of this group watch, the newest first. **Show** chooses what you see:

| Show | Lines |
| --- | --- |
| **All** | Everything |
| **Highlights** | When a flash was confirmed, or found by another station |
| **My flashes** | Your notices and reports |
| **Checks** | Partners' flashes that your station looked for, with the result, or why it did not look |
| **Clips** | Saved, or not saved |
| **Group** | What the others did, and the connection |
| **Problems** | Not sent, not saved, check given up, connection lost |

The tab keeps the last 2,000 lines, and they stay until you join another group. The session log has everything. If you host a group without observing in it, the tab shows the group's highlights and history.

A report or the result of a check that does not reach the server is sent again, up to 5 times in all. An early notice is not repeated, because it helps only at once.

If the connection is lost when a report or result is ready, SeleneWatch keeps it and sends it when the connection returns. Until then the row says **waiting for the connection**. If the group has closed meanwhile, or your watch ends first, it cannot be sent: **Problems** says so, and the flash stays in your own report.

When the connection returns, SeleneWatch also looks at what your partners sent in the meantime. It searches your frames for a flash that you missed in this way, if they are still in memory. That is at most the last 10 seconds, so it helps after a short interruption. After a longer one the result is **Could not check**.

#### How a watch ends

A group watch and monitoring are separate. You can stop monitoring to refocus or wait for clouds, and start again in the same group.

| What happens | Monitoring on this PC | Group watch |
| --- | --- | --- |
| You click **Stop monitoring** | Ends, with its nightly report. It first [finishes a partner's check](#stopping-monitoring-during-a-check). | Continues |
| The recording ends | Ends, with its nightly report | Continues |
| You click **Disconnect** | Continues | Ends for you |
| The host clicks **Close Group** or **Stop Server** | Continues | Ends for everyone. **Stop Server** closes the group first, so that the partners are told. |
| The host clicks **Revoke** for your station | Continues | Ends for you |
| You close SeleneWatch | Ends | Ends for you, and for everyone if you are the host |
| The connection is lost | Continues | Continues. SeleneWatch keeps trying to reconnect until you disconnect. Reports that were waiting are sent as soon as it succeeds, and flashes that partners reported meanwhile are checked. |

When the watch ends, SeleneWatch shows **Finishing the watch** and waits for work that had already begun: a flash clip being saved or solved, a check of a partner's flash, and your last reports to the group. This takes at most a minute. New flashes no longer belong to the watch. If you do not want to wait, click **Finish Now** (it takes the place of **Disconnect** or **Stop Server**). If you are closing SeleneWatch, a progress window shows the same, and it closes by itself.

If the host closes the group while your last flash is still being solved, that flash can no longer reach the group. It is in your own report, under **My Reports That Did Not Reach the Group**.

#### Stopping Monitoring during a check

In the **Recover** role, SeleneWatch may be checking a partner's flash when you click **Stop monitoring**. A check begins about 3 s after the flash, because it compares the flash with quiet frames before and after it. If your own station is still solving or reporting a flash from the same moment, the check waits for that first: when your report arrives, no check is needed.

SeleneWatch then shows **Finishing a partner's check…** and keeps monitoring until the check is done, so that a flash it finds goes into the right watch and its nightly report. It also waits for a flash that a partner has announced but not yet placed. New flashes from partners are not taken any more. This takes at most a minute; **Stop now** ends it at once.

A camera that disconnects, a recording that ends and a planned end of the session do not wait. A check that finishes later is dropped, with a note in the session log.

#### What a check tells you

In **Live Events** and in the reports, each check says what was searched and what was found:

- **strongest spot 6.0σ**: the strongest spot near the reported place, with the limit it had to pass. For a supporting signal you also see how far it was from the reported place.
- **nothing above the noise**: the place was searched, and nothing stood out.
- **not measured**: there was nothing to search, for example because the place was outside the image. The reason is given.

A flash counts as not seen only when your camera has frames of the whole search time. Otherwise the answer is **unable_to_check**, with the reason.

The search finds fainter flashes than **Sensitivity K** 6 with a **Minimum patch** of 8, because it looks for the shape of a point of light in one small place. We drew faint flashes, three pixels wide and three frames long, into copies of clips from two real Moon watches (80 mm and 8″ telescopes, 560 places for each brightness). The search found 99% of those whose brightest pixel was 6 times the noise, 89% at 5 times, about half at 4 times and 9% at 3 times. In 3,340 searches without a flash it found none.

#### What happens to the frames

| Result of the check | Your frames |
| --- | --- |
| A flash was found (**supporting_signal**) | Saved as a clip |
| A spot stands out, but the quiet frames are too noisy to be sure (**inconclusive**) | Saved as a clip. It does not count as a confirmation |
| Nothing was found, or it was a hot pixel | Deleted |
| Your own detector had already reported the flash | Deleted. Your own clip stays |
| The check was not possible | Deleted, and the reason is shown |

A clip has up to 2 s before and after the flash, and less with very large or fast cameras. The temporary copy is deleted only after the clip is on the disk. If the clip cannot be saved, SeleneWatch says so and keeps the copy until Monitoring stops.

Your own capture always comes first. If the memory or the disk is needed for it, or for a continuous recording, Recover gives up its copy, and the check says why. The **Client** tab shows how many of the last seconds are in memory. A partner's report that arrives later than that cannot be checked, unless a notice came before it.

#### Session logs and offline reports

The report is written once, when the watch ends. **Open Report** then opens it, in the **Server (Host)** tab for the group report and in the **Client** tab for your own; the status bar offers it too. Opening a report never changes it. During a watch, follow **Live Events** instead. **Open Log Folder** is always available, and the reports of earlier watches are in there.

If something had not finished in time, the report says at the top what is missing. If the report cannot be saved, for example because the disk is full, SeleneWatch keeps its data and shows **Save Report**, so that you can try again.

No videos are copied into `collab/`.

- **Host runs** save to `<output>/collab/host/host-YYYYMMDD-HHMMSS/` (or `<output>/collab/test-runs/host-YYYYMMDD-HHMMSS/` for the Test Lab demo fleet, marked simulated): `server.sqlite`, `server_audit.jsonl`, `host_session.jsonl`, `group_summary.json`, `events.csv`, `observations.csv`, and `group_report.html`.
- **Client runs** always save to `<output>/collab/client/watch-YYYYMMDD-HHMMSS-<group>/` (even in test or playback sessions, clearly labelled): `client_session.jsonl`, `evidence_index.json`, `my_evidence.csv` (with feedback summary columns), and `client_report.html` (4 evidence buckets plus **Feedback Received on My Submitted Observations**, with read-only links to existing clips). Every monitoring run that took part in the watch gets a `collab_summary.json`, which adds a **Collaborative Watch** section and footer link to its nightly `report.html`.

Your report keeps apart what you saw, what you looked for and did not see, and what you could not check. Only a flash that you reported, or found in a check, counts as **My Evidence**. A clip saved by a check is linked to the event that was checked.

`SeleneWatchTestNode.exe` writes no files itself.

#### Collaborative watching controls

| Control | What it does | Starting value |
| --- | --- | --- |
| **Phase + Earthshine** / **Grid** / **Landmarks** / **Error circles** | Toggle lunar phase shading, 30° lat/lon grid, crater/maria labels, and 95% error circles on the live map | All on |
| **Map: Auto** | Choose whether the map and event list follow the **Server view**, **Client view**, or whichever is active | Map: Auto |
| **Address / DB** (Host) | [Address of this PC](#which-address-to-use) and **Port** of the server (`0` takes any free port), group **Duration**, and database (**SQLite file (persistent)** or **In-memory (fast)**) | `127.0.0.1`, port `8787`, `6 h`, SQLite file (persistent) |
| **Generate Invite** / **Approve** / **Reject** / **Revoke** (Host) | Issue single-use expiring invite codes, approve joining stations by verification code, or revoke access immediately | `60 min` invite TTL |
| **Mode / Optics** (Client) | Join role (**Recover**, **Compare**, or **Follow**) and telescope **Aperture** (`40–2000 mm`) | Recover, `200 mm` |
| **Window ±** (Client) | Recovery search half-window (`0.50–2.00 s`; narrows to `±0.25 s` when both stations are calibrated) | `1.00 s` |
| **Cache cap** (Client) | Maximum disk space in `<output>/collab_cache/` for the temporary copies (`0.5–50.0 GiB`, respecting **Disk reserve**) | `5.0 GiB` |
| **Automatically share live Moon Flashes detections** (Client) | Share live detections in **Compare** or **Recover** mode off the frame path | On |
| **Close Group** / **Stop Server** (Host) | End the watch for everyone and save the group report. **Stop Server** then also stops the server. | Enabled while hosting |
| **Disconnect** (Client) | End the watch for your station, save your report and leave the group | Enabled while connected |
| **Finish Now** | Takes the place of **Disconnect** and **Stop Server** while a watch is finishing: save the report without what is still missing | Only while finishing |
| **Open Report** | Open the saved report of the watch that ended last (both Host and Client tabs). It shows **Save Report** when saving failed. | Enabled after a watch, until the next one starts |
| **Open Log Folder** | Open the folder with the logs and reports (both Host and Client tabs) | Enabled |
| **Launch 6-Node Demo Fleet** / **Random background detections** (Test Lab) | Start a local server and 6 `SeleneWatchTestNode.exe` simulators, optionally emitting random solo false alarms | Random on |

---

## Lunar Atlas

Switch to **Lunar Atlas** in the top **Mode** bar while previewing the Moon (live camera or a SER/AVI recording) to overlay crater rings, names, maria, mountains/valleys, historic landing sites, a 15° selenographic lat/lon grid, and a lunar North arrow directly on the live view.

To identify a still image, stop preview and drop one PNG, JPEG, TIFF, or FITS file onto the Atlas, or click **Open image…**. Click **Identify Moon** to solve it. The solver uses a copy up to 1,280 pixels on its longest side. You can zoom into the image at its original resolution, and the labels stay fixed on the photo.

TIFF accepts single-page 8- or 16-bit grayscale and color images. FITS accepts a primary image with 8- or 16-bit integer or 32-bit float samples, including stacks saved by SeleneWatch. The Atlas reads one plane as grayscale and three planes as RGB. The limit is about 67 megapixels for grayscale and 22 megapixels for RGB.

If you know when the photo was taken, enter it with **Capture UTC…**. The Atlas also reads a PNG's `DATE-OBS` text when it includes a UTC offset or `Z`. For FITS it uses the capture midpoint (`DATE-AVG`) or start (`DATE-OBS`) in UTC when available. The offline solver can use an image alone, and labels its coordinates **estimated (no UTC)** when it has no reliable capture time. **Start preview** switches the Atlas to the camera or recording.

![Lunar Atlas identifying lunar craters and LOLA topography offline](docs/images/manual-lunar-atlas.png)

*A recorded lunar video, identified offline in **Lunar Atlas**. Craters have rings, other features have names, and the arrow at the upper left points to lunar north. A click on **Aristoteles** opened its card: a NASA close-up with north up, its size and depth, how high the Sun stands there, a height profile from west to east, and what lies nearby.*

1. **Identify locally offline (or online via SkySolver).** As soon as the lunar view stops slewing and buffers at least 4 steady frames (about half a second), **Identify Moon** enables in the command bar and the **Lunar Atlas** panel so you can solve on demand. Choose **Solver** in the panel:
   - **Local (offline)** *(default)*: uses the capture UTC timestamp (and your site coordinates when entered in **Settings → Site and instrument…**) to render a shaded orthographic Moon from bundled public-domain NASA LRO/LOLA maps (`data/lunar_atlas/`) and matches your stacked frame locally with zero internet access and zero rate limits, falling back to albedo matching for Full Moon, small near-full disks, and clear earthshine. With a capture UTC, an albedo match is also scored against the shaded render of that time, so near-full close-ups beside the terminator, where craters still cast shadows, solve too. When a recording has no capture UTC (such as a legacy AVI without a timestamp sidecar), the solver tries the Sun at every phase and then fits the Sun's position and the libration to the image. Coordinates are labelled **estimated (no UTC)**, with the fitted libration shown, or `0°, 0°` when the image did not improve on it, and no Sun altitude is reported (both in Lunar Atlas and in `flash-<n>.html` / CSV exports). The same recording always gives the same fit. An undated solve takes longer, about 25 s for a crescent close-up on a desktop PC. The next undated recording of the session starts from the last fit, so further files from the same night take about 15–18 s.
   - **Local → SkySolver fallback**: tries the local offline solver first and falls back to `skysolver.app/api/v1/solve/moon` only if local matching is unclear (e.g. heavily blurred eclipses or dim earthshine).
   - **SkySolver (online)**: queries `skysolver.app/api/v1/solve/moon` directly (identifying itself as `SeleneWatch/<version>`, natural stretch first, falling back to enhanced earthshine CLAHE when dim, enforcing an 8-request/minute client rate limit and HTTP 429 backoff).
   Turning on **Auto-identify when telescope settles** runs at most one solve per settled view once the **2.5-second** steady countdown completes (measured across a seeing-tolerant window with slew hysteresis so brief gusts or gentle drift do not reset it). Nothing is sent online in **Local (offline)** mode, and online requests occur only when you select an online mode and click **Identify Moon** or enable auto-identify.
2. **Live drift tracking.** Once solved, SeleneWatch matches the solved reference against the current live frame (so labels are drawn only when the solve still matches the live view) and tracks live drift against that unchanged reference through seeing jumps up to **30% of frame width or height** per axis without extra solve calls. When a recording reaches its natural end after a solve, the overlay stays visible on the final frame for inspection. After a confirmed slew or sustained loss of match, stale labels are hidden immediately and **Auto-identify** waits for **2.5 seconds** of steady tracking on the new field (while keeping the previous reference in the background so a passing cloud that clears onto the same field restores lock automatically without re-solving). If your optics pixel scale is set (**Settings → Site and instrument…**), SeleneWatch checks the fitted km/px scale and warns if it disagrees.
3. **Inspect features live and keep the view clear.** Move the mouse over the solved Moon to read live selenographic latitude/longitude, NASA LOLA elevation, and local Sun altitude. Click a labeled crater, mare, mountain, valley, or landing site on its marker, ring, or name to open a floating feature card and update **Feature info**. The panel shows a north-up NASA LRO close-up, a west-to-east LOLA elevation profile, elevation and relief, local Sun and shadow direction and length, sunrise and sunset terminator ages, foreshortening, nearby features, and observer notes. Click empty space, press `Esc`, or click `×` to dismiss the card.

   The Atlas preview keeps the camera framing and the labels follow the terrain. Use **Tools → Guiding** to draw a lock box or start or stop guiding. The outline appears while you draw. Tick **Show guiding lock** under **Overlay layers** to show the completed box and tracked position. This option starts off. Guiding continues when you switch between Atlas and a lunar detection workspace during Preview. Returning to the same detection watch restores your **Stabilized view** choice.
4. **Save with recordings.** Keep **Save overlay & feature list with recordings** ticked (on by default) to save an annotated PNG (`lunar_atlas_overlay.png`) and full feature catalogs (`lunar_atlas.txt` and `lunar_atlas.json`) right beside `recording.ser` whenever you press **Record** in **Lunar Atlas** while settled and locked on a solved field. If you slew or pan the mount during the recording, the overlay export is skipped automatically (logged in `recording.txt`) so only `recording.ser` is kept. The `.ser` video itself always remains untouched raw frames for stacking.

### Lunar Atlas controls

| Control | What it does | Starting value |
| --- | --- | --- |
| **Open image…** | Opens one PNG, JPEG, TIFF, or FITS image for inspection. You can also drop the file onto the Atlas | Available with preview stopped |
| **Capture UTC…** | Sets the still image's capture time for the offline solver. Leave it blank if unknown | Capture time from the image if present |
| **Identify Moon** / **Clear** | Identifies the open image or stacks recent steady frames to identify the lunar field. **Clear** clears the active overlay | Identify is enabled once an image opens or four steady frames arrive |
| **Solver** | Chooses **Local (offline)** against bundled NASA LRO/LOLA maps, **Local → SkySolver fallback**, or **SkySolver (online)** | Local (offline) |
| **Auto-identify when telescope settles** | Runs one solve automatically each time the telescope settles for 2.5 seconds on a new field | Off |
| **Save overlay & feature list with recordings** | Writes `lunar_atlas_overlay.png`, `lunar_atlas.txt`, and `lunar_atlas.json` beside `recording.ser` when recording while locked and steady | On |
| **Overlay layers** | Toggles **Craters**, **Maria & basins**, **Mountains & valleys**, **Landing sites**, **Lat/Lon grid & N**, **Crater rings**, and **Show guiding lock** | All on except Show guiding lock (Off) |
| **Visible features in frame** | Lists visible catalog features in the solved field; click any row to inspect its LRO/LOLA details | — |

---

## Asteroid occultations

An asteroid passes in front of a star, and the star disappears for some seconds. Predictions say which star, when, and from where it can be seen. SeleneWatch helps you to point at the right star and records the minutes around the event. **It does not measure the event.** For that, open the video in a program made for it, such as PyMovie with PyOTE, or Tangra.

**Not yet tried on a real star.** All of it was tried with drawn stars, and the star catalogues were asked over the internet.

Press **Occultation** in the **Tools** bar. The window shows seven steps, and each says what was measured. It stays beside the main window, which you can go on using. You need a camera in **Preview**, and a [plate solver](#plate-solve-a-star-field) to find the star in the picture.

![The window of an occultation with its seven steps](docs/images/manual-occultation.png)

*Simulated: a drawn star at an invented place, and a mount simulator. The recording is switched on and waits for its time.*

1. **Star and time.** Type the star as the prediction names it: a number of UCAC4, TYC, HIP, HD or Gaia DR3, a proper name, or coordinates (J2000). Press **Look up**. Then enter the predicted time in UTC, and how long to record before and after it. SeleneWatch shows the brightness of the star, how high it will stand, and whether another star is so close that its light hides a part of the drop.
2. **Find it.** **Go to…** leads the telescope to the star, as it does [to the Moon and the planets](#go-to-the-moon-or-a-planet). Or point the telescope yourself. **Find it in the picture** solves the stars in view and marks yours with its name. Both are possible only before you press **Record it**. Do it again after you changed the camera, because a picture of another camera is forgotten.
3. **Exposure.** Set exposure, gain and region in the camera's panel. Choose the shortest exposure with which the star stands out in every frame, without being overexposed: the event cannot be timed much better than one exposure. A small region gives more frames each second and smaller files.
4. **Guiding.** Recommended, not a must. Connect the mount in the **Guiding** window. **Take a guide star** then chooses another star, because yours will vanish. Go on with **Calibrate** and **Start guiding**, as for the Moon ([chapter 6](#6-feature-lock-and-guiding)). While this window is open, guiding is offered with every watch.
5. **Clock.** SeleneWatch asks a time server how far the clock of your computer is off. It asks again shortly before and right after the recording.
6. **Delay of the camera.** A frame gets its time a little after its exposure, because it first travels through the camera and the cable. If you have measured this delay, enter it here. It can also be measured afterwards. It belongs to the settings with which you measured it: exposure, gain, the size and the place of the region, and the speed of the connection. When they differ now, SeleneWatch says so.
7. **Record.** Press **Record it**. The recording starts and ends by itself. You can close the window and still change the exposure until it starts. Leave **Preview** running and keep the star in the picture. While the recording waits, **Go to…**, **Find it in the picture** and the ordinary **Record** button are switched off, so that nothing can take its place. To use them, cancel the recording, and press **Record it** again afterwards.

**The name in the picture.** A full ring means that a star was seen at the calculated place, alone and about as bright as expected. A dashed ring marks only the calculated place, and the window says why. The mark follows the other stars, so it stays where it is while your star is gone. After a cloud, or when you choose another region of the camera, it comes back when at least three stars are recognised.

**What is saved.** The recording has its own folder under `recordings`, with these files beside `recording.ser`:

| File | What it holds |
| --- | --- |
| `occultation.txt` | The star, the predicted time, the first and the last frame, missing frames, the comparisons of the clock, the delay of the camera, and what to add to the times in the video |
| `star.png` | The solved picture of the star field, for finding the star again in the video |
| `star_marked.png` | The same picture with the name of the star |

- **The times in the video are not changed.** `occultation.txt` names three corrections: for the clock, for the delay of the camera, and to the middle of the exposure. It gives their sum only when all three are known.
- **The star catalogues.** The name or the place of the star is sent to star catalogues on the internet, and nothing else about you or your place. If none of the copies of Gaia answers, SeleneWatch takes brightness and neighbours from the star database of ASTAP on your computer.
- **Your own Gaia account** is optional. With a free account at the Gaia archive of ESA, enter it once under **Settings → Gaia account…**. SeleneWatch then asks ESA first. Windows encrypts the password, and it is sent to ESA only.
- **If Preview stops while the recording waits,** the recording is switched off and SeleneWatch says so. Start **Preview** and switch it on again.
- **To practise it** without a telescope, use the [stars of the simulated camera](#the-stars-of-the-simulated-camera). At the predicted time your star disappears for 5 seconds. Choose a star that is in the picture and a time a few minutes ahead.

---

## 6. Feature lock and guiding

For the Moon and the planets. Even with the mount tracking, the Moon drifts slowly across the sensor, and a mount's small errors add up over hours. The **feature lock** follows a crater or a planet's disk on the image, with or without a mount. **Guiding** sends the mount small corrections to keep it in place. Neither is used for the sky, except on a guide star during an [asteroid occultation](#asteroid-occultations).

![The feature lock and floating Guiding window on a lunar crater](docs/images/manual-guiding.png)

*Feature lock on a lunar crater in a recorded video, with the **Guiding** window (**Tools → Guiding**). The dashed box marks where it was locked, or where it was when guiding started. The green box follows the crater. The green dot in the round plot shows how far it has drifted. No mount is connected here.*

### Step by step

1. **Choose what to follow, if you want to.** You can skip this step: **Calibrate** chooses the box by itself, and that is a good choice most of the time ([more](#the-automatic-box)). To see the box first, open **View → Guiding** in Preview and click **Auto select**. To choose the place yourself, click **Draw lock box** and drag a box around a crater or other detail with contrast in both directions (not a straight limb or a flat sea). A planet (or a full-disk Moon or Sun): put the box around the whole disk with some dark sky; SeleneWatch automatically tracks it by **Disk centroid** rather than a fixed crater template ([section 6.1](#61-how-selenewatch-tracks-the-moon-sun-and-planets)). The box turns amber when the lock is briefly lost (clouds, a bump), and searches for it for **Lock lost after** (2 minutes unless you change it).
2. **Connect the mount.** Under **Mount**, choose **ASCOM telescope**, **Choose…** your driver, and **Connect**. Make sure tracking is on in the mount's driver: SeleneWatch never turns it on.
3. **Calibrate.** Press **Calibrate** (about a minute). Without a lock, it takes the automatic box first. SeleneWatch measures how the field drifts on its own, then moves the mount a little west, east, north (taking up declination backlash perpendicular to RA) and south, and learns which way each axis moves the image. If unsteady RA periodic error skews the measured axes between 20° and 45° off perpendicular, SeleneWatch projects declination perpendicular to RA (and notes it in the calibration readout) so guiding remains cross-talk-free; skew beyond 45° fails safely and logs the measured vectors to `guiding.txt`. Calibrate again after a meridian flip.
4. **Start guiding.** SeleneWatch keeps the Moon where it is at this moment. A calibration moves the picture, and so does your hand controller; neither is undone. To hold another place, stop guiding, move the telescope, and start again. **Tolerance** (3% of the frame's shorter side) is how far the feature may drift before a correction. Above the lock buttons, the live telemetry header (**Match score**, **Drift speed**, **Mount**) and the 2D **drift bullseye plot** show recent `(ΔX, ΔY)` offsets inside the tolerance circle so you can judge tracking stability at a glance. Secondary limits—**Give up at** (15%), **Aggressiveness**, **Max pulse**, and **Lock lost after**—sit inside the collapsible **Advanced guiding** section.

**What guiding never does.** It sends only guide pulses: no slews, syncs or parks. It stops by itself if the lock is lost, tracking stops, the mount flips, corrections stop working, or it would pulse too much. While guiding, a stop like this ends the session too ([1.8](#18-ending-a-session-by-itself)); stopping guiding yourself ends nothing. Every correction is recorded, and a candidate that happens during a correction is marked as such.

If frames stop arriving, **Waiting for fresh camera frames** shows how old the last frame is. Further pulses wait for a fresh measurement after settling. Stalled calibration stops and can be restarted explicitly. Guiding resumes if it finds a valid lock within **Lock lost after**, or ends the guided session when that period expires.

### Guiding controls

| Control | What it does |
| --- | --- |
| **Auto select** | Chooses the lock box as the stabilization does, nearly the whole picture: the Moon's edge, the terminator and all craters together. A planet is followed by its middle |
| **Draw lock box**, **Unlock** | Lock on a place that you choose, or release the lock; the readouts show the drift and its speed |
| **ASCOM telescope** / **Simulated mount**, **Connect** | The mount to guide (the simulated one for practice with the synthetic Moon) |
| **Calibrate**, **Start guiding** | Learn the mount's directions, on the automatic box if there is no lock; keep the Moon where it is now |
| **Tolerance**, **Give up at** | When corrections start (3%), and when guiding gives up (15%) |
| **Aggressiveness**, **Max pulse** | The share of the drift removed each time (85%), and the longest correction (3 s) |
| **Lock lost after** | How long a lost feature is searched for (2 min) |

### 6.1 How SeleneWatch tracks the Moon, Sun and planets

SeleneWatch aligns images in three places: **Guiding**, **Live detection stabilization** (**Stabilize detection against drift/shake** in the Detection panel), and **Time-lapse stacking**. Guiding and live detection stabilization share the same tracking engine and automatically pick between two methods based on what is inside the frame:

- **Disk centroid** — used when an isolated bright disk sits inside dark sky borders (planets such as Jupiter, Mars or Saturn, and for guiding also a full Moon or full Sun in a wide field). It tracks the geometric edge of the disk using a clipped-limb brightness weight, so planetary rotation (such as Jupiter turning over several hours), cloud-band changes, interior impact flashes and small shadow transits do not pull the centre away.
- **Feature Lock** — used when lunar terrain or craters fill the frame or the lock box. It matches the 2D crater pattern inside the lock box to sub-pixel precision.

| Task | How it tracks | Automatic or chosen by you? |
| --- | --- | --- |
| **Guiding** (mount corrections) | **Disk centroid** if your lock box encloses an isolated bright disk with dark sky borders; **Feature Lock** if your lock box lies on lunar terrain. **Auto select** chooses by itself | Automatic from the box you draw, or without a box |
| **Live detection stabilization** (on from the start in **Flashes**, off in **Shadows / crossings**) | **Feature Lock** using your guiding box if it sits on lunar terrain, or [nearly the whole picture](#the-automatic-box) if you drew no lock box; **Disk centroid** on an isolated bright disk too small to be the Moon, less than 600 pixels across (even if you drew a guiding box around the planet) | Automatic from the frame and guiding box |
| **Time-lapse stacking** (burst alignment and video) | **Moon** aligns stacks by shift and rotation. **Planet** centres each stack on the disk. **Fixed camera** skips alignment. | Chosen by you (**Target preset** in Time-lapse) |

**Drawing a guiding box on a planet vs. the Moon.** When guiding on Jupiter, Mars or Saturn, draw the lock box around the whole planet with dark sky around all four sides of the box. Both Guiding and Live detection stabilization recognize the isolated disk and track it by **Disk centroid**, while Time-lapse follows your **Planet** preset. When watching lunar craters or earthshine, draw the box on craters inside the lunar surface: both Guiding and Live detection stabilization use **Feature Lock** on your chosen crater.

**Drawing a lock box on earthshine when the sunlit side is overexposed.** When exposing for faint earthshine (5–15% of full scale), the sunlit crescent is intentionally clipped to full white. To keep guiding and live detection stabilization steady:
- **Best choice — a large box purely on the earthlit side (no saturated pixels):** Drag a box roughly **250–400 pixels** across spanning dark maria and brighter earthlit highlands, or a curved stretch of the **dark limb against dark sky**. SeleneWatch automatically bins boxes wider than 96 pixels down to ≤ 96×96 pixels, cutting pixel noise 3–4× so faint earthshine locks cleanly without glare bias.
- **If you include part of the overexposed sunlit side:** Keep **less than half of the box saturated** (more than 50% clipped pixels is refused) and frame a clear 2D shape—a **crescent horn (cusp)**, a **jagged, cratered section of the terminator**, or the **whole crescent** in a wide field (which guiding tracks by **Disk centroid**). Avoid placing the lock box across a smooth, mostly straight stretch of overexposed limb, which lacks detail along the edge and can be refused or drift slowly along the limb.
- **Often you need no box at all.** The stabilization takes nearly the whole picture by itself, and it held on the earthshine of both our test nights. **Auto select** in **Guiding** does the same for the mount. A box that you draw is used for both. Draw it large, and let it include the edge of the Moon.

<a id="the-automatic-box-of-the-stabilization"></a>

#### The automatic box

The stabilization without a lock box, and guiding with **Auto select**, use the same area. SeleneWatch matches nearly the whole picture: the edge of the Moon, the terminator and all craters together. Only a rim is left out, 1/20 of the picture's longer side and at least 40 pixels. Before, it chose one small patch of 128 pixels. On faint earthshine such a patch often has too little detail, and then nothing was stabilized. Measured on 21 clips of two real nights:

| Movement that is left, typical (rms) | No stabilization | Small patch, before | Nearly the whole picture, now |
| --- | ---: | ---: | ---: |
| 80 mm, 13 December | 0.8 px | 1.0 px | 0.5 px |
| 8-inch, 16 December | 2.2 px | did not hold | 0.7 px |

If the whole picture does not hold, for example because a cloud covers half of it, a small patch stands in.

**Multi-hour slow field rotation and changing lunar shadows.**
- **Disk centroid** is inherently unaffected by field rotation or planetary rotation over any session length.
- **Live detection stabilization** refreshes its **Feature Lock** reference periodically (while keeping the exact sub-pixel offset) so slow polar-alignment rotation and changing shadows over hours never break lock.
- **Guiding** with **Feature Lock** leaves its template untouched while correlation stays strong (85% or higher). If slow field rotation or changing shadows gently lower correlation into the 72–85% band for at least 5 seconds while locked, Guiding automatically refreshes the template (at most once every 5 minutes) while preserving the exact sub-pixel offset, preventing lock decay without introducing random-walk drift.

**How far live stabilization follows drift, and when it resets.**
- **A reserve.** Beside the whole picture, SeleneWatch keeps a small patch with much detail in reserve. If the first one fails on a frame, a good match on the second lets detection continue without restarting background learning. When the whole picture does not lock at all, two patches are kept. If you have chosen a guiding box, SeleneWatch stays with your choice.
- **Slow accumulated drift (32 px recentering, no blind reset):** while locked, **Live detection stabilization** follows slow drift smoothly until the shift reaches **32 pixels** in either axis. At 32 pixels it shifts the detector's learned background and noise maps in place by a whole number of pixels (an even number on raw Bayer colour sensors so the colour pattern stays aligned) and resets the accumulated shift back near 0. The interior keeps its learned noise model with no blind gap; only the newly exposed border strip starts learning fresh pixels. Because it keeps recentering every 32 pixels, slow drift is followed all the way across the frame. The automatic box stays in the middle of the picture and is taken anew as the Moon drifts. A box that you drew moves with the Moon until it nears the frame edge (template refreshes stop within 16 pixels of the edge for **Feature Lock**, and **Disk centroid** drops lock once the disk clips the edge or its visible area changes outside 65%–145% of its initial size).
- **Sudden frame-to-frame jumps (12 px/frame limit):** while locked, stabilization searches within **±16 pixels** of the previous frame's shift (**±32 pixels** while reacquiring) and rejects any single-frame jump larger than **12 pixels**.

**Safety when lock is lost.**
- **Guiding** tracks separately with a **±24 pixel** search window while locked (**±64 pixels** while searching) and rejects a **Disk centroid** frame if bright disk pixels touch the edge of the search window or frame (preventing a clipped planet from sending a wrong guide pulse) or if passing clouds change the visible disk area sharply, handing over to the normal **Searching** / **Lock lost** safety rules.
- **When you change the exposure in Preview,** guiding waits for twice the longer exposure plus 1 second, because a frame does not say which exposure it had. Then it goes on with the same lock. A planet may burn out and look larger: its middle stays the same.
- **Live detection stabilization** holds the last valid shift for up to **0.5 s** during brief dips or sudden jumps (such as a dark shadow crossing the lock region or a wind gust). If lock stays lost longer (clouds, a slew, or the tracked feature drifting off the frame edge), it cleanly resets only the detector reference—keeping the pre-event buffer and any open clip intact—logs `registration_lost` in `session.txt`, and continues running normal unstabilized detection until **3 consecutive consistent matches** re-lock cleanly (taking a fresh automatic box if no manual guiding box is set). It also waits like this while the Moon is so overexposed that no ground can be seen. Raw frames in `event.ser` are always saved untouched.

**Where to see the active mode.**
- **Guiding panel:** shows **Locked (Disk centroid)** or **Locked (Feature Lock)**.
- **Detection panel** (below **Stabilize detection against drift/shake**): shows what stabilization chose and why—`Disk centroid (isolated disk)`, `Feature Lock (using guiding box)`, `Feature Lock (automatic box)`, `holding last shift`, or `lost — running unstabilized`—along with the live shift in pixels.
- **Time-lapse panel** (below **Also watch for transits**): summarizes both the stacking preset (**Moon** shift & rotation or **Planet** disk-centred) and whether between-burst shadow watching is stabilized or unstabilized.
- **Main window status bar:** shows the active lock method beside `Lock:` (e.g. `Lock: Disk centroid, dx …`) and, whenever detection stabilization is ticked, a compact `Stab: Disk centroid` / `Stab: Feature Lock` / `Stab: lost (unstabilized)` readout so you can check both even when docks are collapsed.
- **Stabilized view button** (in the **View:** bar above the preview, beside **Histogram**): when **Stabilize detection against drift/shake** is ticked, toggle **Stabilized view** on to shift the live preview and any **Sigma map**, **Noise map**, or **Excluded mask** overlay with the detector. Clicks and drawn boxes map back to camera coordinates. The shift applies only to the display. [Lunar Atlas keeps the camera framing](#lunar-atlas).

---

## 7. Recording every frame

**Record** writes every frame, as the camera delivers it, to a SER video with each frame's time. It works in Preview and in Monitoring:
- **Unlimited**, or a number of frames after which it stops by itself. While recording, the button turns into a red **Stop** that shows how long the recording is.
- **Session → Schedule a recording…** records from a time you set, for a number of seconds, by the frames' own times. It starts and stops on the exact frames, while Monitoring runs. A recording that already runs keeps its end when you clear or change the schedule. The recording of an [asteroid occultation](#asteroid-occultations) runs in Preview instead. Pressing the recording's **Stop** button or hitting a write error or disk limit clears the schedule that started it. Start a little before the predicted time.

Camera settings lock from the Record request until the live recording closes. The sky exposure follower waits during this time. Display stretch, zoom and readbacks remain available. To change exposure, gain or framing, finish the recording, make the change, then record to a fresh file.

Recordings made while monitoring are kept with that session. Those made in Preview go under `recordings` in the output folder. If the disk gets too slow or too full, the recording stops cleanly and says why.

Undated SER and AVI files can still be played, scanned and copied. Reports show **Capture UTC unknown** with a relative offset, labelled estimated when the fallback frame rate was used. UTC scheduling needs a source with known capture UTC. For live capture, elapsed intervals follow a monotonic clock. If the PC clock jumps, frame UTC readings are retained and the session record flags the jump.

---

## 8. The report and the saved files

### The nightly report

Every Moon or sky monitoring session gets a folder of its own as soon as Monitoring starts, through midnight and through the exposure follower's restarts. When the session ends and its clips are written, choose **Open nightly report**, or later **Results → Open last nightly report**. The report is a page that opens in your browser, from the session's folder, without an internet connection.

![The report of a night of sky watching](docs/images/sky-report.png)

**Events and groups.** A long crossing is saved as several clips of at most 20 seconds; the report shows clips that belong together as one event. A later clip joins an event when the event is already a straight track by itself, and the light reaches the new clip on that line and at about the same speed. So stars that twinkle in two places, or shimmer at the horns of a crescent, do not become one crossing. Sky and shadow reports show four groups based on these measurements. In a lunar flash watch, use the [event buttons](#choosing-events-in-a-flash-watch).

| Group | What was measured | Usually |
| --- | --- | --- |
| **Brief** | All triggers within a fifth of a second and no light followed for longer | A meteor, a glint, a cosmic-ray hit, a flash, one blink of a strobe |
| **Moving** | A light that advances steadily along a straight line, through at least three separate places. In the sky, everything the detector saw in the clip counts, also a light it saw only once that could be traced further in the frames, and stars that twinkle elsewhere are left out. On the Moon, the line must hold most of the triggers, or follow one light from its trigger, frame by frame | An aircraft, a satellite or a meteor; on the Moon, anything crossing it |
| **Wide** | A large share of the frame changed at once | Lightning, headlights or a torch, a cloud, a fireball's flare |
| **Other** | Anything else, described: in one place for longer, or spread out and not along a line | Seeing, cloud, a flickering light |

At the top, sky and shadow reports say how many events of each group the session has. Each event says what was measured, with frame counts, for example *1 trigger, 21 px in a 6 × 12 box, followed on 2 frames over 0.033 s*.

**The Moon during this watch.** Reports of Moon watches say how high the Moon stood, how far away it was and how large its disk looked at the start and at the end, and why this changed. These numbers are calculated from the site and the time; nothing is measured in the frames. Pixels are given when the focal length and pixel size are entered. A watch shorter than 15 minutes gets the values of its start only. Without the site's latitude and longitude, or for a played recording without its own date, the section says why there are no numbers. The [report of a Moon time-lapse](#improving-it-afterwards) also measures the change in its pictures.

**Long crossings.** When a Sky clip reaches its limit, the next clip can follow the same light without repeating the previous frames. If the track is missing, the report says *detector track unavailable*. A missing track alone cannot establish that the light was brief.

**What the detector followed.** A meteor triggers once: on the frames after, the detector sees the same light, touching where it was a frame before, and follows it without triggering again. SeleneWatch keeps what the detector saw on every frame of a clip, and the group comes from that: how many frames it followed the light, for how long, and whether it moved along a straight line, for example *1 trigger, followed on 21 frames over 0.669 s along a straight line from (584, 600) to (476, 674) at 196 px/s*. With **Stabilize detection** on, the positions are fixed to the Moon, so the Moon's drift on the sensor is not motion. A light on one frame drawn out into a line at least 10 px long and three times longer than wide adds *a streak 31 px long on one frame*: a measurement, not a meteor. In the sky, a meteor is often too faint for the detector on its first and last frames. SeleneWatch then follows its path further in the frames of the clip, also when the light nearly goes out for a few frames and comes back. The text says on how many frames it was seen, and how many of them the detector had, for example *1 trigger, followed on 14 frames over 0.468 s (1 detected, 13 traced)*. Traced light lies on the path of something the detector saw. Nothing is traced under the mask, and only when the frames are at most 0.2 s apart. With fewer than five frames the speed is rounded and marked *about*. In the sky, a clip can also hold two moving lights, such as a meteor beside an aircraft. The one seen on more frames comes first, and the other follows as *another path on 5 frames over 0.134 s from (283, 453) to (259, 467) at 209 px/s*. The σ at the end of the text and the pictures are about the first one, also when something else in the clip was brighter, for example a particle that hit the sensor. The overview picture also measures each clip on its own. On the Moon its result is reported beside the detector's, for example *clip-only check saw activity on 22 frames over 0.702 s, moving 137 px*, and does not change the group. Clips saved by a version from before 14 December 2026 have no record of what the detector followed; the report groups them from the overview's measurement, as before. Its picture is the row of crops around it (before, during, after, and the change), so its shape shows; click it for the whole overview. **▶ Play GIF** plays its animation on the card (brief events play by themselves when there are few). An event made of several clips lists them, each with its own files.

**In a flash watch** the report also judges each flash. See [Flashes in the nightly report](#flashes-in-the-nightly-report).

**Finding an event and its evidence.** Before the cards, the **Findings index** lists every event in time order with its UTC time, group badge, strongest σ, pixels, triggers, clips and tags; click a row to jump to its card in the same tab. The cards sit side by side, as many as the window fits. Each card shows the whole overview (click it for the full picture in a new tab), **▶ Play GIF**, which plays the animated preview in its place, what was measured, the flash triggers counted by their assessments, the tags, one summary line, **Open in SeleneWatch**, **Open SER**, **Show in folder** and **Clip metadata**. A single-kind flash card adds the highest aperture peak SNR (or full-clip peak with its frame number when there is no 3σ range).

**Event details ↗** opens the event's own page in a new tab. **← Observing report**, **‹ Previous event** and **Next event ›** at the top and bottom move between events in the order of the report; the ← and → keys do the same. The page shows:

- **Pictures:** baseline, event peak, difference, the animated preview, and any frame comparison without a trigger.
- **Triggers & evidence:** each trigger frame's comparison at full size, then each trigger on that frame. The trigger's line also shows the stabilizer shift at that moment and how far the picture had moved since the frame before, whether it fell during a mount correction, the detector's threshold and pass (standard or Enhanced shadows motion, with the three frames of the path and its speed), and for a darkening the fall in ADU, or for a wide change its share of the frame. A flash trigger then has its **Flash Analysis**: the trigger picture with the aperture marked and enlarged 3× around it, the peak SNR (annulus), peak excess, 3σ photometric range and integrated 3σ excess (or the full-clip peak with its frame number when there is no 3σ range), the neighbouring light, the neighbour frames, any quality flags, the lunar position, a small light curve and buttons to each part of the page. When a faint find shares a clip with a live trigger, the overview marks it with a dashed box labelled `F016` and the event page folds it under **Also found in this clip by the faint search**.
- **Motion:** for a moving event, the fitted straight line and which triggers lie on it.
- **Recording:** the clip's frames, duration, completeness and SER size.
- **All files:** every file of the clip with its size.

An event of several clips shows its motion once, then each clip with its own sections. Every picture and link to a file opens in a new tab. The cards' pictures and previews are display copies written under `thumbs/`, and the event pages under `events/`, each time the report is made; the originals are unchanged and stay the linked files.

**Opening the files.** **Open in SeleneWatch** opens a SER clip in SeleneWatch's own [recording viewer](#the-recording-viewer). **Open SER** opens the clip in the program Windows uses for SER files, such as SER Player, and **Show in folder** opens Explorer with the file selected. A browser cannot hand a file on your disk to another program itself, so these links go through SeleneWatch: the browser asks once whether to open SeleneWatch, which opens the file or the viewer. For safety they open only video, image and text files inside a monitoring session's folder; the in-app viewer accepts only SER files. On a **Flash Analysis** page, the **← Nightly report** link opens the report in a new tab.

**Coverage, setup and guiding.** The report also shows the camera, optics, detector, timing and stream health configuration, when monitoring was running, the night's timeline, any guiding summary and drift plot, any watch time-lapse, and any candidate that could not be saved. Clicking a preview image, thumbnail or file link opens it in a new browser tab.

### Flashes in the nightly report

The report of a flash watch helps you go through the evening quickly: it measures each flash again in the saved frames, sorts the events, and shows the evidence. It never deletes anything. The labels are a help for your review, not a verdict.

![The events of a flash watch: selection buttons, the findings index and event cards](docs/images/manual-flash-report.png)

*Test data: a short watch of a real earthshine recording with three marked test flashes. Two are bright and on two frames. The faint one is on a single frame, and only the faint search found it. The buttons at the top choose what is shown. The table lists every event. The first card shows the whole picture with the flash marked, the frames around it, what the detector and the check of the neighbouring frames say, the test-signal mark and the place on the Moon.*

**A quick way through a night:**

1. Click **High confidence**, then **Review neighbouring light**. Look at each card.
2. For an interesting one, open **Event details ↗** and then **Open Flash Analysis** ([The flash page](#the-flash-page)). The card already gives its place on the Moon when that is [known](#lunar-coordinates).
3. Play the original frames with **Open in SeleneWatch**.
4. Look through **Other events** too. A real flash can last just one frame, and then there is little evidence in one recording.
5. Compare the time with another observer's.

#### Choosing events in a flash watch

| Button | Events shown |
|---|---|
| **All events** | Every event in the watch. This is the starting view. |
| **High confidence** | A **strong candidate** that also has light on the frame before or after: at least 4 σ in the aligned check. The camera pixel must not have fired before, and the clip must be complete and free of test signals. |
| **Review neighbouring light** | A frame before or after reaches 2 σ or more, so look closer. Also a strong candidate that **repeats at one place**. Check any sensor warning beside it. |
| **Moving objects** | Something crossed the Moon, or a trigger has the **moving track** label. A light followed across many frames can have just one trigger. |
| **Other events** | Events with a flash trigger outside those three selections, including flashes with too little evidence. |
| **Faint search** | Shown when there are any: events with a [possible faint flash](#a-clip-of-each-find). The button counts separate faint entries, not triggers. |

Each button counts events first, then flash triggers. An event with a crossing and a separate flash is in both selections. **All events** counts it once. The page address keeps your selection and place, so refresh and Back bring them back. Links open in a new tab, so the report stays where it is.

#### The label of a flash

For each flash trigger, SeleneWatch measures the frames of the clip at that place: on how many frames in a row there is light, when it was brightest, how much of the light is in one pixel, how many pixels are full, and whether it is a streak. It also looks for other spots on the same frame, and whether the same camera pixel fired earlier in the watch. The trigger's line says what was found, for example *one frame above the box threshold, both neighbours below or at it*. Several flashes in one event each have their own label. Each card counts them, for example *12 flash triggers: 1 strong candidate · 4 look like sensor hits · 7 unclassified; 2 repeat at one place*.

| Label | What was measured |
| --- | --- |
| **strong candidate** | Light at one place on two or more frames in a row, brightest on the first or second, with its centre steady within 1.5 px. No other spot on the frame, no streak, not on a moving track, and more than 8 px away from the glare |
| **looks like a sensor hit** | Light on a single frame, with both neighbouring frames checked, and a shape that light from the sky cannot have: [too sharp](#sharpness), or a streak |
| **moving track** | It lies where a moving light was at that time |
| **unclassified** | Too little evidence. For example, the recording ends right after the flash, or the flash is weak or on one frame only. It may still be real |
| **repeats at one place** (beside any of these) | The same camera pixel fired earlier in the watch. A hot pixel does this. So does one place on the Moon if the Moon stays still on the sensor. It keeps the flash out of **High confidence** |

![The page of one event, with its triggers, their labels and their measurements](docs/images/manual-flash-event.png)

*Test data: the page behind **Event details ↗** for the first of these marked test flashes. You see the overview, the frame before, the trigger frame, the frame after and the difference. Below are the trigger's label and measurements, and **Flash Analysis 1** with the light curve, the check of the neighbouring frames, the place on the Moon and the links to the full analysis page.*

**More about strong candidates.** A light that gets brighter over three or more frames is not one, because moving air can do this. The report then says *brightening over 3 frames before its peak*. The ends of a crescent also light up for a few frames, so flashes close to the glare are not strong candidates either. A slowly passing light can still get this label if there are too few positions to see its track.

**More about sensor hits.** Another spot on the same frame, or a pixel that fired before, is reported but is not enough for this label. In **All events**, events in which every checked flash looks like a sensor hit are folded away at the end. Events with neighbouring light or a crossing stay visible.

**More about moving tracks.** SeleneWatch fits a path through at least three positions of a light and checks each flash against it. It also looks across the whole watch for three or more flash triggers on one straight line at a steady speed, each within 10 s of the next. A satellite that glints now and then can do this. The line under the trigger gives the numbers, for example *On one line across the watch: 5 triggers on one straight line from (549, 561) to (503, 562) at 11 px/s, 1.0 s apart, over 4.0 s*. *Its own spot check* then says which label the flash had alone. The label does not say what crossed the Moon.

**The brightness check.** The report adds up the light in a box of 5 × 5 pixels around the brightest pixel and compares it with earlier frames. *Positive excess* counts only the pixels that got brighter. *Net* also subtracts those that got darker. Both are in camera units (ADU). If *net* on the trigger frame is not above the threshold in that line, the flash stays unclassified.

#### Flash evidence

A flash of one frame may have left a little light on the frames beside it, too faint to see. **Flash evidence** on the flash page looks for it. The section is open from the start. Click its title to fold it.

![Seven frames around a test flash, with their readings](docs/images/manual-flash-evidence.png)

*A marked test flash of three frames. The ring marks the same place on the Moon on all seven frames. Before the flash the readings are near 0. On the trigger and the two frames after it they are above 70 σ, then the light is gone.*

- **The number below each picture** is the brightness of a spot 3 pixels wide at that place, in units of the local noise (σ). Below 0 means a little darker than usual.
- **The plot** leaves out the trigger, so that faint changes stay visible.
- **Aligned background removed:** the normal look of the place is subtracted. What is left is noise, and the flash. All seven pictures use the same brightness scale.
- **Aligned lunar surface:** the same places before anything is subtracted. Features of the Moon look alike where there is no flash.
- **Compare with the background:** the average of the three frames before and of the three after, and a typical and the strongest quiet frame of the clip. If your flash's neighbours look no better than the strongest quiet frame, they prove nothing.
- **Mark the expected position** switches the ring on and off.

**For a find of the faint search,** the section begins with what the search itself measured: the number of the find, its score, and whether the score comes from one frame or from three frames together, with their numbers. It also says how wide a point of light the search looked for, and about how wide this spot is.

- **search** below a picture is what the faint search read on that frame, in units of its own noise. It looks for a spot of another width, so the number differs from the one above it. A dash means that there is no reading of this frame.
- **in the score** and an orange border mark the frames that the score comes from. A band marks them in the plot.
- **With three frames,** the two before the trigger are part of the score. Light on them is then no second, independent sign. The page and the report say so.
- **When the frames beside the flash cannot be compared,** for example because the clip ends too soon, the page gives the reason, and the readings of the search are still there.

**Neighbouring light below 2 σ** means that both frames beside the trigger are below 2 σ. **limited flash evidence** means that the clip does not have enough suitable mono frames, or could not be aligned. Without alignment, the readings stay at the same camera pixel and there are no averages. A small rise and fall can also happen by chance.

#### Sharpness

Light from the Moon passes through moving air and the telescope, so a point of light is always blurred over a few pixels. A particle that hits the sensor can light up a single pixel. So a spot on one frame that is sharper than tonight's blur is marked as a possible sensor hit, and it is never a strong candidate.

- **Tell SeleneWatch how wide a point of light is tonight:** **Measure on the Moon's limb** or **Estimate from typical seeing** in [Measure → Seeing](#17-measure). It is **Off** each time the program starts.
- **Without it,** the limit comes from your telescope, if you entered aperture, focal length and pixel size. The line then says *no seeing width*. Without these too, a point of light is taken to be at least 1 px wide. Then at most 58% of its light is in one pixel; a hot pixel has 60% or more there.
- **The limit is careful:** it allows for a measured width that is twice too large, and never asks for more than the telescope can show. So a real flash is not called too sharp.
- Only mono cameras are measured. With a colour camera the trigger says *not measured*.

`event.txt` records the width, where it came from, and the limit.

**At the end of a long clip.** A flash that starts on the very frame where a clip reaches **Maximum after trigger** or its memory limit begins the next clip. So the frames after it are measured too, and it is listed once.

**Older watches.** When you make a report again, SeleneWatch looks for moving tracks in the saved positions, also across clips. A track replaces the saved label. Old clips may have no label. Your original files stay unchanged.

### The recording viewer

![The recording viewer, stopped on a frame with a test flash](docs/images/manual-recording-viewer.png)

*Test data: the clip of a marked test flash, stopped on the frame with the flash, the small white spot near the middle. The two dots on the timeline mark the range for export. **White level** was lowered to show the dark side.*

**Open in SeleneWatch** opens the SER clip in a separate viewer window. The recording is only read; nothing in the clip folder changes.

- **Playback:** **▶ Play** / **⏸ Pause**, step one frame with **◀** and **▶**, and **Loop selected frames** to repeat the Start–End range while playing. Click or drag on the timeline bar to seek. The timeline's two handles drag the export range; **Start frame** and **End frame** show it as frame numbers counting from 1, and **Set start** / **Set end** move the nearer end to the frame shown. Playback follows the recorded frame rate without skipping frames, and warns if the computer cannot keep up.
- **Zoom and pan:** use the mouse wheel to zoom and drag to move the picture, or click **Fit**, **100%**, **200%** or **400%**. At 100%, one recording pixel is one screen pixel.
- **Stretch & brightness:** **Auto stretch black/white** picks levels from the first frame's 0.1–99.9% range; untick it to set **Black level** and **White level** yourself. **Stretch curve** chooses **Gamma** (with **Gamma**) or **Asinh (colour-preserving)** (with **Asinh stretch**). Higher asinh values lift faint detail smoothly without washing out colour.
- **Crop for GIF and SER:** tick **Draw crop** and drag a rectangle on the preview, or leave it uncropped. **Clear** removes the crop.
- **Animated GIF:** the GIF keeps the rectangle's size on screen at the zoom at which you drew it (at 200%, a 40-pixel crop becomes 80 pixels wide); the readout shows the crop and GIF sizes and warns if you drew it below 100% or changed the zoom afterwards. Choose **GIF frame rate** and click **Export GIF…**; the Save dialog suggests a `*_clip.gif` file beside the recording, and you choose the final path. The GIF uses the selected Start–End frames, the current stretch and the crop. An uncropped GIF is limited to 800 pixels wide.
- **Unprocessed SER:** click **Export SER…** to copy the crop of the selected Start–End frames to a new, smaller SER file. It has the recording's own pixel values, at their own size, and the time of each frame. The stretch and the zoom are not used. The Save dialog suggests a `*_part.ser` file beside the recording. The line above the button says how large the area and the file will be. With a raw colour recording, the area grows to whole 2 × 2 cells of the camera's colour grid, so that the colours stay right. The copy says nothing about where it was cut from, so keep the original.
- **Uncompressed AVI:** some programs, including several that look for lunar impact flashes, read AVI and not SER. Click **Export AVI…** to copy the selected Start–End frames to one AVI file at full size. The Save dialog suggests a `*_export.avi` file beside the recording. The crop, **Gamma** and **Asinh** are not used. The line above the button says what happens to the pixels, how many frames there are and about how large the file will be. You can cancel while it is being written.

  | Control | Starts at | What it does |
  | --- | --- | --- |
  | **Colour camera** (raw colour recordings) | **Colour** | **Colour** calculates a colour picture from the camera's Bayer grid. **Raw mosaic (grey)** keeps the camera's own values, with the grid visible, for programs that read only monochrome AVI. |
  | **Grey format** (grey pictures) | **24-bit (most players)** | Both choices hold the same values. 24-bit plays in Windows' own player and is three times larger. **8-bit grey (smaller)** is what planetary capture programs write, but Windows' own player does not show it. |
  | **Use Black and White levels** (recordings above 8 bits) | Off | AVI holds 8 bits. Off, the camera's full range is reduced to 8 bits. On, only the range between **Black level** and **White level** is, which keeps more steps in faint detail and clips everything outside it. Every frame is treated the same, so a flash keeps its brightness relative to the other frames. |

  An 8-bit mono recording keeps every pixel value. AVI has no time for each frame, only a frame rate, so a `*_export_times.csv` file beside it lists each frame's UTC time and marks gaps. Keep the SER: it is the original record. Files above about 1 GB use the OpenDML form of AVI, which some old programs cannot read; export a shorter range for those.

### What is in the output folder

```text
<output folder>/
    events/moon/ and events/sky/
        session-<UTC start>/
            report.html              the nightly report
            events/                  one page per event (event-0001.html, …), made with the report
            thumbs/                  display copies of pictures for the cards and event pages (derived)
            session.txt              monitoring intervals, detector settings and stream health
            candidates.txt           every candidate, saved or not, and every setting change
            guiding.txt              the lock and every guide correction (when used)
            autotune.txt             Limb width and noise level measured in Preview (when used)
            collab_summary.json      optional Collaborative Watch sidecar linking client_report.html
            clips/<UTC>/             one clip: see below
            recordings/<UTC>/        recordings made while monitoring
            timelapse/               the slow sky watch's time-lapse
            faint_meteors.txt        what the search for faint meteors found, and how long it searched (when used)
            faint/                   possible faint flashes: faint.txt with all values and the clip of each, and a picture for each (when used)
    collab/                          collaborative watching logs & offline reports (no videos copied)
        host/host-<UTC>/             Host runs (server.sqlite, server_audit.jsonl, host_session.jsonl, group_report.html, CSV/JSON)
        test-runs/host-<UTC>/        Test Lab demo fleet host runs (marked simulated; no videos)
        client/watch-<UTC>-<group>/  Client runs (client_session.jsonl, evidence_index.json, my_evidence.csv, client_report.html)
    collab_cache/                    temporary copies for Recover (deleted after each check, on stop and on exit)
    agent/                           made for your own AI agent (when used); you can delete it at any time
        pictures/                    pictures of the live image that it looked at
        trials/                      its trials: one folder for each, like a watch or a time-lapse
    recordings/<UTC>/                recordings made in Preview (`recording.ser`, `frames.txt`, `recording.txt`; plus, when a mount is connected, `guiding.txt` with the state of the guiding at the start and every guide pulse sent during the recording; plus `occultation.txt`, `star.png` and `star_marked.png` for an [asteroid occultation](#asteroid-occultations); plus `lunar_atlas_overlay.png`, `lunar_atlas.txt`, `lunar_atlas.json` when recorded in Lunar Atlas with an active solve). Replaying an undated file names the folder with the current UTC time (`recorded_at_utc`), keeps the source frame intervals in `recording.ser` anchored at save time, and records capture UTC as `unknown` in `recording.txt`. The last line of `recording.txt` is `complete: yes` only when the video, `frames.txt` and `recording.txt` were all written. If the frame list fails, the recording ends, and the video is kept.
    timelapses/<UTC start>/
        stacks/                      each stack, as 32-bit FITS (`TESTDATA` in the header when test frames are in it)
        stacks_long/                 the stacks with the long exposure, when there are two exposures
        timelapse.txt                capture settings, stacks, skipped bursts, and why capture ended; a stack made from test frames has `contains_test_signal=yes`
        sharpening_profile.json     valid overlap and initial processing settings
        raw/                         optional lossless SER bursts
        sharpened_<profile>_<UTC>/   new folder for each processing run
          sharpened/                 processed FITS stacks
          timelapse.mp4, timelapse.gif, timelapse.ser  selected exports
          sharpening_profile.json   applied processing and export settings
          processing.json           alignment points, zones and reference, stacks kept by hand, shake before and after
          report.html               Moon only: the Moon's distance and size during the time-lapse, first and last picture
        transits/                    crossings saved during a Moon time-lapse
          report.html                nightly transit report
    timelapses/<UTC start>_combined/ made by Combine the two exposures: the joined stacks in stacks/, and a timelapse.txt that names both files of each
```

**Each clip** holds:

| File | What it is |
| --- | --- |
| `event.ser` | The frames as the camera delivered them, untouched, each with its time. This is the evidence. Missing only when you chose [evidence without videos](#evidence-without-videos) for a recording. |
| `event.txt` | Everything known about the clip: the camera and its settings, the site and instrument, the clock check, each trigger and its measurements (for a flash, what the frames show at its place and the mark that follows; for a faint find, also what the search read on each frame), the patches the detector passed on each frame and which of them it followed from one frame to the next (`patch:` lines), in the sky the faint light traced on the same path (`streak_trace:` lines), the mask, guiding, each frame's time and any gap, whether it holds a test signal, `collab_origin:` when promoted from a collaborative recovery check, and its group. |
| `00_overview.png` | The overview picture: what changed and where, the frames around it, and what was measured. The row of crops follows the light the detector followed from the strongest trigger, or in a **Moving** clip of the sky the light that moves. In the sky, a dashed blue mark named **traced** shows where a traced path begins or ends. In a clip of faint finds only, the text and the crops are about the find with the highest score. For viewing only. |
| `01_baseline.png`, `02_event_peak.png`, `03_diff_annotated.png` | The frame before, the strongest frame, and the difference. In a **Moving** clip of the sky, the strongest frame of the light that moves. For viewing only. |
| `04_event_preview.gif` | A short animation from just before to just after, at most 10 frames. For viewing only. |
| `comparison-<frame>.png` | Full-frame context and matching crops before, during and after an automatic trigger. The signed difference compares the trigger with the preceding source frame. Red marks darkening and blue marks brightening. The report shows the first six as thumbnails on the card (the rest under **More frame comparisons**) and links each trigger to its own picture. |
| `flash-<n>.html` | Offline light curve, **Flash evidence**, measured summary and CSV export for each localized automatic lunar flash trigger. |

**If SeleneWatch closes unexpectedly**, finished clips, the journal's lines, finished stacks and recordings up to their last second are kept. A clip that was still being written is listed as pending.

---

## 9. Test signals

With **View → Testing tools** on, the **Test flash** bar adds a known signal to the live or recorded frames, so you can see what your settings catch. Click on the image, choose a kind and press **Inject blip**:

| Kind | What it imitates |
| --- | --- |
| **Bright flash** | An impact flash: a small, round flash in one place |
| **Dark transit** | A soft round shadow moving slowly |
| **ISS silhouette (transit)** | The ISS crossing the sunlit Moon, at its real speed for the stream's frame rate: its outline of truss, solar arrays and modules, opaque, smeared by its motion and softened by the seeing. Its length defaults to the ISS about 45° up at your image scale (41″) |
| **Moving streak (meteor)** | A fast bright streak |
| **Blinking mover (aircraft)** | A slow light with a strobe |
| **Lightning** | The whole frame brightening |

Every frame a test signal touches is marked as test data, and so is every clip that contains it. In a [group watch](#how-a-watch-ends), test flashes stay on your PC: partners get no notice and no report of them, and a check never counts them as evidence. You can therefore test your sensitivity during a watch. To try a group watch with invented flashes, use its **Test Lab**. Nothing is added while a recording runs. Turn testing tools off before observing for real.

### The simulated camera

With **View → Testing tools** on, **Source** also offers **Simulated camera (testing)**. It shows the Moon as your own telescope would show it and reacts to exposure, gain, offset, format and region of interest like a real camera. You can practise a whole evening indoors: set the exposure, calibrate and guide, add test flashes, or try [your agent](#110-letting-your-ai-agent-set-up-a-watch-experimental).

![The Moon in the simulated camera](docs/images/manual-simulated-camera.png)

*Two simulated pictures, with an 80 mm telescope of 580 mm and an ASI120MM. Left: four days after new Moon, exposed for the dark side. Right: half Moon, exposed for the sunlit part. Both are a little brightened here. The Moon comes from NASA's maps.*

The usual camera controls are in its panel. Below them, **Simulated telescope and sky** holds the rest:

| Control | What it does | Starts at |
| --- | --- | --- |
| **Picture** | **Moon**, or **Stars** for [plate solving](#the-stars-of-the-simulated-camera) | **Moon** |
| **Aperture**, **Focal length** | The telescope. More aperture gives more light and a sharper picture. | Your **Site & instrument** |
| **Camera angle**, **Mirrored, as by a star diagonal** | How the camera sits. Guiding has to find it out by calibration. | 0°, off |
| **The Moon's phase of now**, **Phase** | The real phase, or one that you choose. The side that the Moon turns to us is always the one of now. | Now |
| **Seeing**, **Speed of the air** | How wide a point of light is, and how fast the picture shakes and boils | 3″, 1 × |
| **Noise** | 1 is the noise that light and sensor really have | 1 × |
| **Scattered light** | The glow of the sunlit part over the dark side. Haze gives more. | 1 × |
| **Mount drift**, **Dec backlash** | For the simulated mount: how fast the Moon moves away, and the slack in the gear | 0.10 and 0.25″/s, 0″ |
| **Polar axis too high**, **Polar axis too far east** | For the stars only: how crooked the mount stands, in arcminutes. Negative is too low, or too far west. | 0′, 0′ |
| **Centre the Moon** | Puts the Moon back to the middle of the sensor | |

**The camera** is one of five, all mono: ASI120MM, ASI174MM, ASI178MM, ASI533MM or ASI2600MM. The ASI120MM was measured on real recordings, the others follow the maker's data. The ASI2600MM draws 26 megapixels. That needs a fast computer and much memory, and like the real camera it gives only 3.5 full frames a second. There are no colours, planets, clouds or satellites, and no stars beside the Moon.

**Lost frames are real.** The simulated camera does not lose frames on purpose. Like a real one, it goes on while SeleneWatch is busy, keeps a few frames, and then loses some and counts them (**SDK drops**). Many of them mean that this computer cannot keep up with these settings: use fewer pixels, a longer exposure, or switch **Enhanced flash detection (experimental)** off.

**The picture moves with the mount** that you choose under **Guiding**: with the **Simulated mount**, or with an **ASCOM telescope** when you choose the simulator of the ASCOM Platform. ASCOM calls every mount a telescope, so its list shows this one as **Telescope Simulator for .NET** (`ASCOM.Simulator.Telescope`). The picture then follows its pulses and slews. It never follows a real mount. **Press Connect under Guiding first:** only then does SeleneWatch open the simulator, and until then the picture stands still. After **Disconnect** the Moon stands in the middle again. Two settings of that simulator matter:

- **Switch its tracking on.** It is off after every start, and the Moon then runs out of the picture.
- **Lower its guide rate.** With the usual 15″ per second, SeleneWatch refuses to calibrate at normal frame rates, because one pulse would move the picture too fast. 10″ per second worked with an 80 mm telescope of 600 mm.

**How real is it?** The light and the noise of the dark side were measured on clips of two evenings in December 2026, with an 80 mm and an 8-inch telescope and an ASI120MM. Other phases, telescopes and cameras are calculated. NASA's maps have one point for about 1.3 km on the Moon, so the finest details look soft at long focal lengths.

#### The stars of the simulated camera

With **Picture: Stars** the camera shows the star field where a simulated telescope points, at the present time and at your place. You can then try [plate solving](#plate-solve-a-star-field) indoors, also by day. It needs three things:

1. **[ASTAP](https://www.hnsky.org/astap.htm) with its star database D50,** chosen under **Settings → Configure plate solving…**. The stars come from that database on your PC. SeleneWatch does not bring one along.
2. **Your place** under **Settings → Site & instrument…**.
3. **A mount simulator of ASCOM or EQMOD** under **Guiding**, connected and with its tracking on. The stars appear after **Connect**. SeleneWatch's own **Simulated mount** is not enough, because it does not know where it points. A real mount is never read.

The line below the controls says what is missing, or that the picture follows the simulator. Start **Preview**, set an exposure of about one or two seconds, and choose **Settings → Configure plate solving… → Test plate solving…**.

- **The field must be large enough.** A field of 0.5° × 0.5° was always solved, and most fields of 0.3° × 0.2°. A field of 0.2° × 0.16°, an ASI120MM at 1280 mm, was not.
- **During a slew you see the sky without stars,** and for a moment after it, until the new field is drawn. Below the horizon there are no stars at all.
- **A crooked mount:** set **Polar axis too high** and **Polar axis too far east**. The simulator still believes that it stands perfectly, so the solved position differs from the one that it reports, as with a real mount before its polar alignment.
- **Left out:** star trails, the Moon and the planets, and a tube that bends.

#### Practise a polar alignment

With the simulated stars and a mount simulator you can go through the whole [polar alignment](#polar-alignment-assistant) at your desk, also by day. No real mount moves. You set how crooked the simulated mount stands, so you can see whether the assistant finds it.

1. Prepare the camera as above: **Picture: Stars**, ASTAP, your place, and the mount simulator under **Guiding**.
2. Set **Polar axis too high** and **Polar axis too far east**, for example 30′ and −45′. Start **Preview** with an exposure of about one second. There are no stars yet: they come when the simulator is connected in the next step.
3. Press **Polar alignment** in the **Tools** bar. The window says **Simulation**. Press **Connect**, then **Prepare the simulator**. That gives the simulator your place, switches its tracking on and turns it to pole home. The simulator keeps your place afterwards. If it refuses the place, the window says so beside **Home position**: enter your latitude and longitude in the simulator's own setup, or switch on **Allow Site Writes** in EQMOD.
4. Press **Check home and review slews** and go on as with a real mount: confirm, approve each slew, and wait for the three solves.
5. In the last window, turn the **Simulated knobs** as the assistant asks. Each press moves the axis by 1′, 10′ or 1°, and a button that you hold down repeats. The two values in the camera's panel change with them: when both are near 0, the simulated mount stands straight.

- **To practise the two steps** of a [very crooked mount](#if-the-mount-is-more-than-5-off-two-steps), set for example 300′ too high and 600′ too far east. The simulated knobs then turn the whole tripod. After step 1 press **Measure again**, and **Prepare the simulator** in the run window.
- **To see a failed solve,** tick **Hide the stars, as clouds would**, in the run or beside the knobs. Clear it, and retry.
- **For a new run,** press **Measure again** and there **Prepare the simulator**.
- **To practise [Go to…](#go-to-the-moon-or-a-planet),** press it in the **Tools** bar with the same preparations, connect the simulator under **Guiding** first, and press **Prepare the simulator** in the window. It works by day too, but the target must be at least 10° high at your place. The drawn sky has no Moon and no planets. For a planet the window says at the end how far the middle of the picture is from it. For the Moon press **Solve again here** after the last slew.
- **To practise guiding afterwards,** first point the simulator away from the pole. There a pulse in right ascension hardly moves the picture, so **Calibrate** says that the mount does not respond.
- **The button stays grey** without the testing tools, with **Picture: Moon**, with a real camera, or when a real mount or SeleneWatch's own **Simulated mount** is chosen. Its tooltip says what is missing.
- **It cannot show** how a real mount, its driver, its cables and its knobs behave. The assistant for real mounts therefore stays switched off.

Every file made with this camera says that it is test data, also the stacks of a time-lapse and the `timelapse.ser` made from them.

---

## 10. Troubleshooting

| Problem | What to try |
| --- | --- |
| The camera is not listed under **Source** | Check the cable and the maker's driver, press **Refresh cameras**, and look at **Settings → Camera support…**. For QHY, Player One and ToupTek, choose the maker's 64-bit library there. |
| **Start monitoring** is greyed out | The stream is stopped or finished, or a change of mode is under way. |
| A recording is refused | Compressed AVI files cannot be read. Convert to SER or uncompressed AVI. |
| *Reading the recording's index* | A large AVI without an index is being read through once; Preview starts when it is done. |
| The output folder is refused at Start | The drive is missing or cannot be written. Reconnect it or choose another folder under **Settings → Output folder…**. |
| A recording stops: *disk too slow* or *disk reserve* | Use a faster local disk, a smaller region of interest or a lower frame rate, or free some space. |
| *RAM ceiling* or *writer busy* messages | Shorten **Pre-event history** or **Maximum after trigger**, use a smaller region of interest, or raise the **RAM ceiling**. |
| The sky watch triggers all night on one star | Check that **Learn a patch after** is on (20 s). |
| Too many candidates on the Moon | Raise K (12 or more for shadows on the sunlit side), keep **Ignore brighter than** on for flashes, or adjust the patch limits. The **Sigma map** overlay shows what passes K. |
| The shadows watch misses the ISS or satellites | Check that **Allow a one-frame trigger** is ticked ([chapter 4](#4-shadows-crossing-the-moon)). |
| The lock is refused: *one direction only* | Lock on a crater, not a straight limb or a flat sea. |
| Calibration fails, or guiding stops | Check that tracking is on, that guide pulses move the image, and calibrate again after a meridian flip. |
| A time-lapse skips periods: *processing fell behind* | Lengthen the interval, shorten the capture window, keep fewer frames, or crop. |
| A time-lapse warns *possible cloud* | The stack is still kept; drop such stacks later with the quality filter in **Process time-lapse…**. |
| The phone's status page does not open | Check the phone is on the same Wi-Fi and that the dialog says **On**. If Windows asked about the network and it was refused, allow SeleneWatch under **Windows Security → Firewall & network protection → Allow an app through firewall**. If the computer's network is set to *Public*, set it to *Private*. If the computer has a new address, scan the code again. |
| *Not running: port 8080* | Another program uses that port: choose another **Port** and scan the new code. |
| The page says *The key is wrong* | A new key was made: scan the code again. |

---

## 11. What has been tested

| Area | How far it has been tested |
| --- | --- |
| **Watching the sky** | Automated tests with a synthetic sky and test signals, and **all-night use outdoors with a ZWO ASI120MM Mini**: meteors, aircraft, satellites and short flashes caught, a horizon mask, the exposure follower, and the report of the night |
| **Time-lapses** | Automated tests of stacking, alignment, rotation, planets, FITS files, processing and export, recordings of the Moon and planets from 2010 to 2019, and **Moon time-lapses at the telescope** |
| **Shadows crossing the Moon** | Automated tests; test shadows added to five recordings of the sunlit Moon (no false trigger at K 12); test ISS silhouettes at their real size and speed on two of them (caught 23 times out of 24 with one frame, the default since then; never with two); public-domain NASA lunar and solar ISS transit sequences replayed at K 12 (both saved as Moving crossings). **Waiting for a real crossing at the telescope** and a predicted transit recorded on schedule |
| **Impact flashes** | Automated tests, test flashes added to real lunar recordings to measure the faintest caught, and NASA MSFC's public-domain 17 March 2013 Mare Imbrium lunar impact flash recording replayed through the flashes watch (detected across 12 frames, 81.3 σ). Used on two real earthshine watches, with telescopes of 80 mm and 8 inches. **Get ready** so far only with the simulated camera. [What was measured](FLASH_DETECTION.md#what-was-measured). **Waiting for a flash confirmed by two telescopes** |
| **Watch lunar flashes together (experimental)** | Go server conformance tests (7 golden vectors, stale-notice quota isolation, TTL clamping, `410 Gone` cursor expiry, revocation, unpruned audit export), local 6-node `SeleneWatchTestNode.exe` simulator fleet, live notice-burst simulation, C++ `collab_cache/` scratch disk-hold & 4-guard recovery check on synthetic drifting frames (raw SER round-trip, faint Gaussian recovery, quiet negative, 1-px cosmic-ray and hot-pixel rejection), and end-to-end Host/Client/nightly report generation with zero leaked bearer tokens. **Waiting for a real multi-site night at separate telescopes** |
| **Lunar Atlas** | Automated tests of offline NASA LRO/LOLA plate solving, libration/ephemeris projection, phase-correlation live drift tracking, LOLA elevation profiles, camera-framing/guiding-lock integration, and packaged `--check-lunar-maps` verification; tested on real lunar recordings (a close-up of the Alps, full-disk lunar captures) |
| **Polar alignment** | Automated tests of visibility planning, refraction, five-view checks, knob feedback, live preflight/checklists, mounts up to 15° off, slow serial preflight, and supervised moves with a scripted mount. Whole alignments with drawn stars, ASTAP and the ASCOM mount simulator, in both hemispheres and up to 14° off: every error that was set was found and corrected. **Switched off in this release: waiting for a physical mount** |
| **Go to… (Moon and planets)** | Automated tests with a scripted mount: a Sync that is taken, refused or ignored, a mount up to 40° off, a start at the pole and elsewhere, a change of the pier side, corrections, **STOP** in every step, a lost stop command and wrong readings. Whole runs with drawn stars, ASTAP and the mount simulators of ASCOM and EQMOD, from pole home and with a mount more than 1° crooked: after one approval they ended within 7′ of the Moon and within 2′ of the planets. The planets agree with NASA's JPL Horizons to 1.5′ on 24 test dates. **Switched off in this release: waiting for a physical mount** |
| **Asteroid occultations** | Automated tests: names of stars, star catalogues that answer, fail or are silent, seven star fields drawn from ASTAP's star database, clouds, and guide stars in mono and raw colour frames. Whole recordings of a drawn star that disappears for two seconds: the star was gone in the right frames. **Waiting for a real star, a measured camera delay, and a video opened in PyMovie and Tangra** |
| **Guiding** | Automated tests with a simulated mount, drift followed on lunar recordings, and the ASCOM simulator. **Waiting for a whole night of guiding under the Moon** |
| **Cameras** | ZWO ASI120MM Mini on the bench (8 and 16 bit, half-hour runs) and outdoors; QHYCCD 5L-II colour and ToupTek cameras tested on hardware. Player One with automated tests and its library found on Windows; **waiting for a real camera** |
| **Measure** | Automated tests with known pixel values, a recorded crescent and simulated lunar edges. **Focus**: drawn skies, a pretended camera, saved clips of one night blurred by calculation, and one evening with a real lens. **The fixed exposure and the new search wait for the next one** |
| **Reading recordings & AVI export** | 352 AVI and SER files from 2010 to 2019 read, with FireCapture's times; uncompressed AVI export (**Export AVI…**) tested across mono, raw mosaic, Bayer colour, 10–16-bit reductions, OpenDML > 1 GB, and real 8-bit SERs up to 2.5 GB verified frame-for-frame identical and played in Windows Media Player. **Waiting for checks in ALFI / LunarScan and a real colour camera recording** |
| **Batch scanning & CLI (`SeleneWatchCli`)** | Automated tests for desktop **Results → Batch scan recordings…** (selective folder/file inspection, batch execution, and per-recording reports) and CLI single files, recursive folders, watch-folder exclusion, `--scan-only` vs full clip parity, crossings on AVI, `K` just above the measured noise (quiet recordings, recordings full of flashes, and recordings too short to measure), lunar edge-artifact filtering, profiles/config overrides, and `--resume`; verified on public-domain NASA ISS transit and lunar impact flash sequences, real planetary folders, and packaged Release smoke checks |
| **Your AI agent (experimental)** | Automated tests, and setups of **Flashes**, **Shadows / crossings** and **Time-lapse** by an agent with only the copied text, with the simulated camera at Moon phases of 3 to 10 days, with the simulated mount, the ASCOM simulator and without a mount. **Waiting for a night under the Moon** |
| **The window** | Automated tests of the window offscreen, and tests on the real Windows desktop |

The design, the measurements and the history of each feature are recorded in [implemented features.md](implemented%20features.md) and [docs/](docs/).

---

## Annex A. How colour cameras are handled

A colour astronomy camera places a tiny red, green and blue filter grid (a **Bayer mosaic**) over its pixels, so each pixel records only one colour. Turning that grid into a full-colour red-green-blue image is called **debayering**.

SeleneWatch keeps raw evidence files untouched and debayers only for viewing and for finished stacked or presentation outputs.

### Raw capture from the camera

- **Raw mosaic only.** SeleneWatch captures raw 8-bit (**RAW8**) or 16-bit (**RAW16**) Bayer frames directly from ZWO, QHY, Player One and ToupTek cameras. Camera-driver debayering, image flips and driver dark subtraction are turned off so the pixel values and the colour grid stay unaltered.
- **Region of interest (ROI).** When a crop starts on an odd row or column, SeleneWatch shifts the recorded Bayer pattern (`RGGB`, `GRBG`, `GBRG` or `BGGR`) to match pixel `(0, 0)` of the cropped frame.
- **Binning.** Raw colour cameras are currently limited to **bin 1** until camera-specific colour binning layouts are verified.

### Live screen preview

- **Show Bayer colour** (in **Tools → Display**, on by default) debayers a copy of each frame for the screen using a fast 3×3 neighbourhood colour interpolation.
- Turning **Show Bayer colour** on or off, or changing the display stretch, affects only the screen. Saved raw recordings and the detector are never altered.

### Detection, stabilization and guiding

- **Detection** runs directly on the raw Bayer mosaic without debayering. Each pixel is compared with its own history, so the fixed brightness differences between adjacent red, green and blue pixels cancel out.
- **Stabilization** shifts and recenters the detector's reference in even (2-pixel) steps on raw Bayer frames, keeping red, green and blue pixels aligned with the learned background.
- **Watch together:** a raw colour camera detects and reports flashes, but cannot search for a partner's flash (**Recover**), and has no **Enhanced flash detection** and no search for possible faint flashes. All three compare neighbouring pixels, which here have different colours.
- **Feature lock** bins a raw Bayer mosaic 2×2 before measuring image shift, so the colour grid does not disturb subpixel tracking.
- **Compensate for star drift** finds each star in whole 2×2 colour cells, then measures its position separately in the red, the two green and the blue pixels and averages the four. The colour balance of the sky and of the star does not move the result. In simulated raw colour sequences this placed the stars as precisely as on a mono camera (about 0.01 pixel spread in steady seeing).

### What each saved file contains

| Output | Raw Bayer or debayered colour? | Notes |
| --- | --- | --- |
| **Continuous recording** (`.ser`) | **Raw Bayer** | Exact delivered pixels, with the Bayer pattern stored in the SER header (`ColorID` 8–11). SER players and stackers debayer it on playback. |
| **Event evidence** (`event.ser`) | **Raw Bayer** | Untouched camera frames plus the Bayer pattern in the SER header and `event.txt`. |
| **Event preview pictures** (`01_baseline.png`, `02_event_peak.png`, `04_event_preview.gif`) | **Debayered colour** | Viewing aids rendered from copies of the clip frames. |
| **Lunar / planetary time-lapse stacks and videos** (`stacks/*.fits`, `sharpened/*.fits`, `timelapse.mp4`, `timelapse.gif`, `timelapse.ser`) | **Debayered colour** | Sharpness scoring reads raw green pixels directly; kept burst frames are debayered with edge-aware demosaicing into 3-channel 32-bit float FITS stacks, colour MP4/GIF videos and 8-bit RGB `timelapse.ser`. |
| **Lunar / planetary time-lapse raw bursts** (`raw/*.ser`, optional) | **Raw Bayer** | Original unmodified camera frames stored as raw Bayer SER. |
| **Sky time-lapse** (`frame_NNNNN.png` and `timelapse.mp4`) | **PNG: Raw Bayer**; **MP4: Debayered colour** | Each PNG keeps the camera's raw samples (with the Bayer pattern logged in `frames.txt`); `timelapse.mp4` is auto-stretched and debayered for playback. |

---

## Annex B. Command-line scanner (`SeleneWatchCli`)

`SeleneWatchCli.exe` ships beside `SeleneWatch.exe` in both the installer and the zip package. It lets you check a single `.ser` or uncompressed `.avi` recording—or scan an entire folder tree recursively—from PowerShell or Command Prompt without opening the window.

The CLI and **Batch scan recordings** share the detector, optional K tuning, lossless clip writer, light-curve **Flash Analysis** pages and reports. The CLI leaves your saved GUI settings unchanged.

### Batch scanning in the desktop app

If you prefer a graphical workflow over typing command-line flags, open **Results → Batch scan recordings…**. The dialog drives the bundled `SeleneWatchCli.exe` in a separate child process so your live camera session and saved GUI settings are never affected.

![Batch scan recordings dialog listing folders and SER/AVI metadata](docs/images/manual-batch-scan.png)

*The **Recordings** tab with three sample recordings in two folders. Each line shows the format, the duration, the picture size and the number of frames. Untick what you do not want to scan.*

![Batch scan recordings Detection tab with Auto-tune K and lunar artifact filtering](docs/images/manual-batch-detection.png)

*The **Detection** tab configured for **Shadows / crossings** with per-recording **Auto-tune K**, **Stabilize detection** and **Filter out lunar edge artifacts**.*

![The Detection tab for Flashes with the three checks and what they share](docs/images/manual-batch-flashes.png)

*The **Detection** tab for **Flashes**, with the same three checks as in the panel. **Auto-tune K for each recording**, **Also choose the minimum patch** and **Faint search (experimental)** are on, and the **Width of a point of light** is 3.3 px.*

| Tab | What you configure |
| --- | --- |
| **Recordings** | Choose a root folder and click **List recordings** to discover `.ser` and `.avi` files recursively (grouped by folder with format, bit depth, duration, resolution, and frame count), then uncheck any folders or files to skip. |
| **Detection** | Choose **Flashes** or **Shadows / crossings**, adjust **Sensitivity K**, enable **Auto-tune K for each recording** (with its measuring time, and **Also choose the minimum patch** for Flashes), patch size/shape limits, one- or two-frame confirmation, stabilization, background learning, a **Mask**, and watch-specific filters (**Enhanced flash detection (experimental)**, **Faint search (experimental)**, **Width of a point of light** and **Ignore background brighter than** for Flashes; **Large-darkening frame share** and **Filter out lunar edge artifacts** for Shadows / crossings). |
| **Output** | Choose the batch output folder, tick **Resume an interrupted batch in this folder** when continuing a stopped run, toggle **Save clips and evidence** (leave off for a fast scan-only sweep with reports and counts only), untick **Save the video of each clip (SER)** to save disk space, toggle **Open report when finished**, and set clip timing, offline lunar plate solving on Flash Analysis pages, RAM ceiling, disk reserve, and fallback FPS. |

Step by step:

1. Open **Results → Batch scan recordings…**. In **Recordings**, choose a root directory and select **List recordings**. SeleneWatch searches subfolders and groups the files by folder. The list shows the container, pixel format, bit depth, duration, resolution and frame count. Unreadable files show the reader's error.
2. Clear the check box beside any folder or file you want to skip. The selection starts with every readable file checked. You can scan recordings from several folders in one batch.
3. In **Detection**, choose **Flashes** or **Shadows / crossings**. Start with that watch's standard settings or adjust sensitivity K, patch size and shape, one- or two-frame confirmation, stabilization, background learning and minimum noise. Flashes has a brightness ceiling. Shadows / crossings has the large-darkening share and the lunar edge-artifact filter. **Auto-tune K for each recording** measures the noise of each recording first and scans with a K just above it. See [How auto-tune chooses K](#how-auto-tune-chooses-k). For Flashes, **Also choose the minimum patch** lets it choose that too. **Mask** leaves out part of the picture, such as a clock written into it. Type the shapes, or play the recording in the main window, draw the mask there, and click **Use drawn mask**. The mask is the same for every selected recording.
4. In **Output**, choose where the reports go. The default is a new batch folder under your SeleneWatch output folder. **Save clips and evidence** also writes lossless clips and individual evidence reports. With it off, the batch writes results and candidate counts only. You can set the fallback frame rate for files without time information, the RAM ceiling, and the clip timing and disk reserve for evidence. Flashes can also run the offline lunar solver on saved Flash Analysis pages. If you change the fallback rate, list the recordings again to refresh their durations.
5. Select **Start batch scan**. The window shows progress as each recording finishes. **Open batch report** shows the overall counts, settings, **Open in SeleneWatch** (for SER recordings), **Open SER** / **Open AVI** and **Show in folder** links for each source recording, and a link for every recording with a result. **Stop after this recording** finishes the current file and writes a partial report. To continue, list the same files, choose the original selections and settings, select the same output folder and check **Resume an interrupted batch in this folder**.
6. After a batch finishes, the **Recordings** table shows each file's result in its **Status** column. Use **All**, **None**, **With candidates**, or **Errors** below the list to re-select a subset—for example, run a fast scan-only sweep first, click **With candidates**, enable **Reuse each recording's K from the last scan** (on **Detection**) and **Save clips and evidence** (on **Output**), and select **Start batch scan** again. When using the default output folder, SeleneWatch automatically opens a fresh timestamped batch folder so earlier results stay intact; if you chose a custom folder, click **New folder** beside **Browse…**.

### Evidence without videos

When a recording has many events, the clips can take more space than the recording itself. Untick **Save the video of each clip (SER)** (**Output** tab), or use `--no-clip-video`. For a recording you play in the main window, untick **Save the video of clips from recordings** in **Settings → Capture & storage…**.

Each clip then keeps everything else: its report, pictures, light curves, measurements and place on the Moon. Only `event.ser` is not written. The event page and `event.txt` say which frames of which recording it was, for example *no video saved: frames 480 to 1379*, counting from 0.

**Keep the recording.** It is then the only place that has the frames. If you need the video of one event later, scan the recording again with videos on.

A camera's clips always keep their video, whatever you choose, because its frames are nowhere else. So do clips of a recording played in a loop, and clips with a test flash drawn into them. Fast sky's meteor filter also needs the video, so its clips keep it.

### Common commands

```powershell
# 1. Fast scan-only sweep over a folder tree (no clips written yet)
SeleneWatchCli.exe scan D:\Captures\Moon --recursive --watch crossings --scan-only --output .\out\sweep

# 2. Measure the noise of each recording and scan with a K just above it
SeleneWatchCli.exe scan D:\Captures\Moon --recursive --watch flashes --auto-tune-k --scan-only --output .\out\flashes

# 3. Re-run a promising recording in full mode to save lossless SER clips, overviews and report.html
SeleneWatchCli.exe scan D:\Captures\Moon\night1.ser --watch flashes --k 7 --min-pixels 6 --output .\out\night1

# 4. Measure the noise of a recording and print the K it recommends
SeleneWatchCli.exe tune D:\Captures\Moon\night1.ser --watch flashes

# 5. List named detection profiles saved in the GUI
SeleneWatchCli.exe profiles
```

### Watches and settings order

Choose a watch with `--watch` (`-w`):

| Value | Aliases | What it checks |
| --- | --- | --- |
| `flashes` (default) | `moon-flashes`, `moon_flashes` | Brief brightenings on the Moon's dark side (earthshine) |
| `crossings` | `shadows`, `transits`, `moon-shadows`, `moon_shadows` | Dark silhouettes crossing the sunlit Moon |
| `sky` | `sky-fast`, `sky_fast` | Fast sky events (meteors, lightning, fireballs) |
| `sky-slow` | `sky_slow` | Slow and faint sky changes (aurora, airglow) |

Settings are layered in read-only order:

1. Starting defaults for `--watch`.
2. At most one optional base: `--use-saved` (your saved GUI settings), `--profile "<name>"` (a named GUI profile), or `--config <file.json>` (a JSON file using SeleneWatch's detection field names).
3. Explicit command-line overrides.

For a JSON config, use numbers for numeric fields and `true` or `false` for switches. The scanner names invalid fields before opening a recording. It checks relationships such as the minimum and maximum patch size after applying command-line overrides.

### Main options

| Option | Meaning |
| --- | --- |
| `-r`, `--recursive` | Scan subfolders for `.ser` and `.avi` files. Automatically skips `--output` and any existing SeleneWatch watch or clip folder (containing `session.txt` or `event.txt`). |
| `--input-list <file.json>` | Add files or folders from a UTF-8 JSON array of paths. Relative paths start at the JSON file's directory. |
| `-o`, `--output <dir>` | Folder for the batch summary files and (in full mode) per-recording watch folders. Defaults to a timestamped `selenewatch-cli-...` folder in the current directory. |
| `--scan-only` | Run detection and record every candidate in the batch report without writing `.ser` clips, overviews, GIFs, or per-recording watch folders. |
| `--keep-empty` | In full mode, keep empty per-recording watch folders even when zero candidates were found. |
| `--resume`, `--skip-existing` | Keep completed results from `<output>\batch_summary.json` and retry failed or changed recordings. Use the same scanner version, watch, mode and effective settings. |
| `--stop-file <path>` | Finish the current recording and write the batch so far when this file appears. Remove the stop file before resuming. |
| `--k <value>` (or `--sigma`) | Threshold `K` in noise units. With `--auto-tune-k` it is used only for recordings whose noise cannot be measured. |
| `--min-pixels <n>`, `--max-pixels <n>`, `--max-box-ratio <r>` | Object size and shape limits (`--max-pixels` and `--max-box-ratio` apply to dark patches when `--watch crossings` is selected). |
| `--one-frame` / `--two-frame` | Require one passing frame or two consecutive passing frames to trigger. |
| `--enhanced-shadows` / `--no-enhanced-shadows` | Enable or disable [enhanced shadow detection](#enhanced-shadow-detection-experimental) in crossings. Enabling it turns on stabilization. Omit `--no-stabilize` when enabling it. |
| `--enhanced-flashes` / `--no-enhanced-flashes` | Enable or disable [enhanced flash detection](#enhanced-flash-detection-experimental) in Flashes. |
| `--min-flash-score N` | Set the minimum fit score for Flashes, from 0.01 to 1000000. Defaults to 20. Setting the score alone leaves the switch unchanged. |
| `--ref-time <sec>`, `--min-noise-adu <adu>` | Background learning time constant and minimum pixel noise floor. |
| `--no-warmup` | Turn off the initial learning period (`min(ref-time, 15 s)`) for very short test clips. |
| `--ignore-above <0..1>` | `flashes` only: ignore pixels whose background is brighter than this share of full scale (`0` turns the ceiling off). |
| `--ignore-margin <px>` | `flashes` only: also ignore this many pixels all round that area, 0 to 30 (default 8; `0` adds no margin). |
| `--darkening-share <0..1>` | `crossings` only: share of pixels falling at once to trigger a large darkening (`0` is off). |
| `--stabilize` / `--no-stabilize` | Moon watches only: turn shift stabilization on or off. It starts on for `flashes` and off for `crossings`. |
| `--brightening-share`, `--release-seconds`, `--star-drift` | Sky watches only. |
| `--mask <text-or-file>` | Any watch: camera pixels left out, as shapes of `x,y` corners separated by spaces, shapes separated by `;` (for example `40,20 46,20 46,26 40,26`). |
| `--faint-search` | `flashes` and `sky` in full mode only: also list [possible faint flashes](#possible-faint-flashes-experimental) or [faint meteors](#faint-meteors-experimental) in each recording's report, and save a clip of each. |
| `--point-width <px>` | `flashes` only, in full mode or with `--auto-tune-patch`: how wide a point of light is in the recording, at half its height, 1 to 50. Used by `--faint-search` and `--auto-tune-patch` (which otherwise assume 5.5) and by the check for sensor hits. |
| `--no-clip-video` / `--clip-video` | Full mode: leave out, or save (default), the `.ser` video of each clip. See [Evidence without videos](#evidence-without-videos). |
| `--auto-tune-k` | Measure the noise of each recording first, and scan with a `K` just above it. See [How auto-tune chooses K](#how-auto-tune-chooses-k). |
| `--auto-tune-patch` | `flashes` only: also choose the minimum patch, for the faintest flash. It turns on `--auto-tune-k`. `--point-width` makes the choice fit your telescope. |
| `--filter-lunar-artifacts`, `--keep-lunar-artifacts` | Crossings only. Drop candidates that the edge of the view, the lunar limb or ground moved by the seeing explains, before counting or clip capture, or save and label them. Dropping them is the default. |
| `--auto-tune-seconds <sec>` | How long to measure after background learning (default: `20` s), and at least 100 frames. |
| `--tune-once`, `--tune-from <file>` | Tune `K` once and use it for the whole batch: on the first recording that is long enough to measure, or on the recording you name. A recording that comes before it and is too short is scanned with the `K` that is set. |
| `--k-from <file.json>` | Reuse each unchanged recording's `K` (and the minimum patch that `--auto-tune-patch` chose) from a previous `batch_summary.json`, skipping auto-tune for those files. Recordings not listed in the file or changed on disk use the current command's `--auto-tune-k` or `--k`. |
| `--history-seconds`, `--post-seconds`, `--max-post-seconds`, `--memory-mib`, `--disk-reserve-gib` | Clip duration and safety limits for full mode. |
| `--fallback-fps <fps>` | Nominal frame rate when a file stores neither timestamps nor a frame rate (default: `30`). |
| `--no-lunar-solve` | Skip offline NASA lunar plate solving on Flash Analysis pages in full mode. |
| `-q`, `--quiet`, `--json` | Reduce console progress or print `batch_summary.json` directly to `stdout`. |

### How auto-tune chooses K

Auto-tune looks for a K just above the noise, as **Measure noise level** does in the window ([Setting K close to the noise](#setting-k-close-to-the-noise)):

1. It plays the start of the recording and learns the background, with the same stabilization, mask and brightness limit as the scan.
2. For 20 seconds it notes on every frame how high the noise reaches, for patches of 4 to 8 pixels and for your minimum patch.
3. From most of the frames it works out how high the noise reaches. Flashes, satellites and birds hardly change this, so a recording with many events works too.
4. It adds 1.0 for safety, because moving air makes short bursts. The result is never below K 3.5.
5. The scan then starts from the beginning of the recording.

**When the noise cannot be measured,** for example because fewer than 100 frames are left after learning, SeleneWatch scans the recording with the `K` you set. The report says so. The `tune` command and `--tune-from` report an error instead, because there the measurement is all you asked for.

A learning period longer than the recording leaves nothing to scan. Use `--no-warmup` for short clips when you want to check their first frames.

**Changed since version 2026.12-03.** Earlier versions tried a few values of K and took the first one without any trigger. A recording with many flashes then got a K far too high, or was not scanned at all and marked `needs_manual_k`. That result, its exit code `3`, `--auto-tune-max-k` and `--short-recording-fallback` no longer exist. Remove them from your scripts.

### Frames with limited patch search

**Limited patch search** means that too many pixels changed to check every small patch. SeleneWatch still checks quieter areas where possible. It ignores partial shapes that touch an omitted patch. The batch report counts these frames under **Frames with limited patch search** (`limited_frames` in JSON and CSV). Check that count even when there were no candidates. A quiet result on those frames can miss events in the busiest areas.

### Live commands for an agent

`SeleneWatchCli live --code CODE …` talks to the window that is open now. The code comes from [**Ask my agent…**](#110-letting-your-ai-agent-set-up-a-watch-experimental). Each command prints one JSON document with `ok`, and with `problem` when something was refused. The window does what its own buttons and boxes do, so a value out of range is refused with its limits.

| Command | What it does |
| --- | --- |
| `help` | All commands with their options |
| `status` | What is set and running now, and all changes of the agent |
| `look` | Saves a picture of the live image and gives its path |
| `measure` | Brightness and noise of an area, and how wide a point of light is |
| `preview` | Starts the live picture |
| `camera` | Exposure, gain, offset, format and region of interest, or finds the exposure for an area |
| `lock` | Locks on the automatic box or on one of its own, releases the lock, or suggests three small places |
| `guide` | Connects the mount you chose, calibrates, turns guiding on or off, or measures for a minute how well it holds |
| `mask` | Leaves an area out of the search |
| `detect`, `timelapse` | The settings of the two panels |
| `noise` | **Measure noise level** |
| `trial` | Tries the settings for 20 seconds to 5 minutes, or takes one burst of a time-lapse |
| `wait` | Waits for a command that takes longer than 90 seconds |

The exit code is `0` when the command was done and `1` when it was refused or no window answered.

### Batch outputs and exit codes

`SeleneWatchCli inspect <file-or-folder> --recursive` lists recording metadata as JSON. It uses the same reader and folder exclusions as `scan`.

In `--output`, the scanner replaces `batch_summary.json` after each recording. It writes the HTML and CSV reports at the end of the batch. Run with `--resume` to continue an interrupted batch or rebuild missing batch reports, even when all recordings are complete. Resume checks each input's path, size and modification time. It keeps the original `--tune-once` or `--tune-from` calibration. If the calibration recording changes or the checkpoint comes from an older CLI without this resume information, use a new output directory.

- `batch_report.html` is the top-level report for the batch. It gives overall counts, footage scanned, effective settings, then one section per recording with its result, measurements, measured noise, direct **Open in SeleneWatch** (for SER), **Open SER** / **Open AVI** and **Show in folder** links (opening in the viewer, SER Player or Explorer through SeleneWatch), and, when one was saved, **Open evidence report**. In full mode the recording's event cards are on this page, as in the nightly report, each with **Event details ↗** to its event page; in scan-only mode its candidate rows are shown there. Every link to a file opens in a new tab.
- `recording-reports/*.html` is a compact recording-details page linked from the batch report in a new tab: the recording's result, format, file details, direct source links and measured noise. Findings and candidates stay on `batch_report.html`.
- In full mode each recording's watch folder also holds `events/`, one page per event, and `thumbs/`, the display copies for its cards and pages (both derived; the originals stay in `clips/`).
- `batch-inputs.json` records the selected files when you start a batch in the desktop app (and `batch-k-from.json` records reused `K` values when enabled). Keep them with the JSON checkpoint to resume from the window.
- `batch_summary.csv` — one row per recording (status, frames, span, `K`, candidate count, clips saved, report link, notes/errors, minimum patch, noise level).
- `batch_candidates.csv` — one row per detected candidate (recording, onset/trigger frame index, UTC time, rise/fall kind, pixels, peak sigma, coordinates and bounding box).
- `batch_summary.json` — machine-readable record with software version, effective settings, measured noise levels, and all candidates.

Exit codes for scripts:

| Exit code | Meaning |
| --- | --- |
| `0` | Completed cleanly (every recording `ok` or resumed). |
| `1` | A recording could not be read or processed, a clip was refused by the disk reserve or failed to save, a report could not be written, or the batch could not resume. A failed export keeps the candidates and any clips already saved. |
| `2` | Invalid command-line arguments or incompatible watch options. |
| `4` | Stopped between recordings and saved the batch so far. |
