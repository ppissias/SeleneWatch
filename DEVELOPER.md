# SeleneWatch Developer Guide

This guide covers the principles the code follows, the design rules and patterns that come from them, building SeleneWatch from source, running automated tests and manual hardware probes, the code layout, and packaging a release. It is for developers and coding agents. The principles guide changes; the other sections describe the current code. Pending design and refactoring work is in [DESIGN-IMPROVEMENTS.md](DESIGN-IMPROVEMENTS.md), and pending functionality in [features.md](features.md).

The user-facing feature name is **Time-lapse**. Introductions may describe planetary rotation, changing lunar shadows, or a sunset filmed from a fixed camera. Technical instructions describe frame selection, alignment, and stacking directly.

- For what the application does, see [README.md](README.md).
- For operating instructions at the telescope, see [MANUAL.md](MANUAL.md).
- For the architecture, the evidence rules, the time model and thread ownership, read [PROJECT_DESCRIPTION.md](PROJECT_DESCRIPTION.md) before changing the codebase. The rules below link to its sections rather than repeat them.
- For licensing and feature tracking, see [AGENTS.md](AGENTS.md).
- Keep workstation paths, installed tool versions, available hardware, and local archive locations in the ignored `local environment.txt` at the repository root, if you need a local reference.

## Contents

1. [Principles and design rules](#1-principles-and-design-rules)
2. [Design patterns in use](#2-design-patterns-in-use)
3. [How to add](#3-how-to-add)
4. [Working rules](#4-working-rules), including [Reporting issues and code reviews](#reporting-issues-and-code-reviews) and [Writing the user documentation](#writing-the-user-documentation)
5. [Technology stack](#5-technology-stack)
6. [Prerequisites](#6-prerequisites)
7. [Configuring and building](#7-configuring-and-building)
8. [Camera SDK and mount build options](#8-camera-sdk-and-mount-build-options)
9. [Running tests and manual probes](#9-running-tests-and-manual-probes)
10. [Code organization and extension boundaries](#10-code-organization-and-extension-boundaries)
11. [Building a release](#11-building-a-release)

---

## 1. Principles and design rules

Scientific correctness and preservation of valid results constrain every design change: the [evidence rules](PROJECT_DESCRIPTION.md#4-evidence-rules) change only by an explicit, recorded decision. Within that constraint, the maintainer's goals for the code, in order:

1. **Readable code.** A reader should understand a class from its name, its header comment, and its fields. Prefer plain, direct code over clever generality.
2. **A clear application design with clear boundaries.** Each piece of mutable state has one authoritative owner. Each directory has one job, and its dependencies point one way.
3. **No abstraction or engineering without a real need.** An interface normally needs two implementations or a test seam that is actually used; an explicit listener or ownership boundary can also justify one. A layer needs a responsibility of its own. A compatibility path needs a caller that still uses it. Remove unused machinery after identifying the contracts it protects. Fewer classes or files alone do not make a design simpler.
4. **A few chosen design patterns, applied consistently.** They are listed in [Design patterns in use](#2-design-patterns-in-use), with when to use each. Reach for one of them before inventing a structure; consistency does not justify an unnecessary abstraction.
5. **One implementation of each behaviour.** Code that must give the same result is written once and called from every place that needs it: the preview's "Would trigger" and auto-tune measure with the detector's own code, not a copy. A second implementation is acceptable when it has a reason of its own, such as bounded memory, speed or a different measurement; it then gives that reason in its header comment, and a test pins the two together where they must agree. Share the step, not a framework.

The design rules that follow from them, each with what checks it: the build or a test where one exists, otherwise review. The tests check selected boundaries and outcomes; they do not prove thread confinement or every ownership rule.

| Rule | Checked by |
| --- | --- |
| **The evidence rules hold.** A frame is stored as it arrived, with what is known and unknown about its time and loss ([§4](PROJECT_DESCRIPTION.md#4-evidence-rules)). | Review; the SER, session-record and camera tests check what each file records |
| **A published frame is never changed:** one writer, then many readers ([Frame ownership](PROJECT_DESCRIPTION.md#frame-ownership)). | The compiler: `FramePtr` points to a `const Frame` |
| **Nothing on the frame path waits** for the disk, the window or the mount ([Threads and ownership](PROJECT_DESCRIPTION.md#threads-and-ownership)). | The overload, writer-failure and full-disk tests; otherwise review |
| **Overload is counted and shown, never skipped silently** ([Overload policy](PROJECT_DESCRIPTION.md#overload-policy)). | The capture and overload tests |
| **One owner for each piece of mutable state,** and a worker uses settings copied when it takes them (each trigger keeps the values it used). | The detection and session tests; otherwise review |
| **A watch's saved settings are read and written only through `settings/watch_settings`,** the one place that knows their QSettings keys; the detection settings' fields are listed once there, for the watch and for named profiles. | The `watch_settings` test, in the registry and in a portable `.ini`, including the keys earlier versions wrote |
| **The processing core has no Qt Widgets.** Everything below the window builds and tests without one. | The build: `selenewatch_core` links only Qt Core and Qt Gui; the `dependency_rules` test |
| **Each folder under `src/` has one job, and its dependencies point one way** ([Code organization](#10-code-organization-and-extension-boundaries)). | The `dependency_rules` test |
| **Every header and class under `src/` has a high-level comment** (Principle 1: readable code). | The `dependency_rules` test |
| **Vendor SDK headers stay in one `*_sdk.cpp`** behind the family's `*_api.h`. | Review, and the builds without SDKs |
| **The mount is sent only guide pulses,** and a stop of tracking at the end of a session the observer chose; nothing SeleneWatch sends can leave it moving ([Mount guiding](PROJECT_DESCRIPTION.md#mount-guiding)). | The guiding tests with `SimulatedMount` |
| **Collaborators are passed in and listeners are explicit.** No singletons, service locator, global event bus or mutable static application state. | Review |
| **Evidence is written as it arrives; derived files are replaced only when complete.** SER files, the fragmented MP4 and the text journals grow frame by frame and line by line, so a crash or power cut keeps what was captured. A report or summary that is rewritten (`report.html`) is written beside and swapped in (`QSaveFile`). | The SER, time-lapse (an unclosed MP4 still plays) and report tests |
| **Every output names the program that wrote it** (`software:` in `event.txt`, `recording.txt` and `timelapse.txt`). | The session-record tests |
| **Logic is testable without the window.** A decision with several steps is a pure function the window or a worker carries out. | The core suites run without a window; the `ui` suite drives the real window offscreen |
| **Tests never touch the observer's settings or output.** | The `ui` suite uses its own settings name and temporary folders; the E2E script sets `SELENEWATCH_SETTINGS_NAME` |
| **One implementation of each behaviour** (principle 5). | Review. The Preview's "Would trigger" readout is the live detector's own summary, and auto-tune's watches run `FlashDetector` itself |

**Avoid:** splitting a class or file by line count; replacing a large window with an equally large controller; a generic event bus or making every object observable; moving detection off the source thread before a measurement shows the need; copying pixel buffers to hand frames on; an interface before its second implementation; keeping large image buffers for later convenience; a compatibility path for settings nobody has saved.

## 2. Design patterns in use

Reach for one of these before inventing a structure.

| Pattern | Use it when | Where |
| --- | --- | --- |
| Adapter behind a narrow API, with a fake | Code talks to hardware or a vendor SDK | `ZwoApi`, `QhyApi`, `PlayerOneApi`, `ToupTekApi` (each with a `Fake…Api` in `tests/`); `Mount` with `SimulatedMount` and `AscomMount`; `FrameSource` |
| Family panel | The window must handle a camera family without naming it | `CameraFamilyPanel`: Source entry, discovery, requested settings, the source it makes, readbacks and live controls |
| Publish once, read-only after | Data crosses threads | `FramePtr` (`std::shared_ptr<const Frame>`) from a `FramePool`; a clip copies pointers, not pixels |
| Newest value wins | A slow reader follows a fast stream | `LatestFrameSlot` for the preview; the guider's one-slot mailbox |
| Bounded queue to one worker | Slow work (disk, encoding) must not hold up the frame path | `EventWriter`, `RecordingWriter`, `SkyTimelapse` (two frames); what does not fit is counted and reported |
| Bands of rows, put together in order | A pass over a large picture is too slow for one core, and a measurement shows it | `forEachRowBand` in `core/row_bands.h`, for `FlashDetector` and `FaintFlashSearch`. A band writes only its rows. The tests compare one band with several, value by value (`rowBandsForTests`) |
| Explicit notifications | The core tells the window something | `Session::Notifications`: named callbacks, queued to the window's thread |
| Status snapshot | The window shows a worker's state | `status()` returns a value struct taken under the worker's lock: `RecordingWriter::Status`, `SkyTimelapse::Status`, `GuiderStatus`, `TuneWatchStatus`, `TimelapseStatus` |
| Pure decision function | A procedure of several steps decides its next move | `nextCameraStep` and `refineGain` (auto-tune), `decideSkyExposure` (the exposure follower), the guide step, `sky_schedule`: the window or a worker carries the step out, and tests run the decision without a camera |
| Settings of a watch | A value is saved per watch | `settings/watch_settings`: one function pair per kind of setting (`savedDetectionSettings` / `saveDetectionSettings`, …); the window asks it and hands the values to the panels and the session |
| Settings copied at admission | A worker uses settings the observer can change | The detector's settings are copied before each frame, a trigger keeps the values it used, a time-lapse keeps its interval |
| Plain-text record of every output | Anything is saved | `event.txt`, `recording.txt`, `timelapse.txt` as `key: value` lines; `session.txt` as `<UTC> <event> key=value` lines, written through `metadata_text` |
| Vendor header isolation | A vendor SDK is used | Its header is included in one `*_sdk.cpp`; the rest of the code sees the family's `*_api.h` |

## 3. How to add

Short recipes for the common additions. Each follows a pattern above.

**A camera family.**
1. Write the family's `*_api.h` boundary and its `*_sdk.cpp`, the only file that includes the vendor header; load an observer-installed DLL through `cameras/vendor_runtime`.
2. Write its `FrameSource` in `cameras/`, reporting what the camera can and cannot say about time, loss and sample packing ([Camera support](PROJECT_DESCRIPTION.md#camera-support)).
3. Write a `Fake…Api` in `tests/` and a test suite against it; the tests never open hardware.
4. Write its `CameraFamilyPanel` and register it with `addCameraFamily`; the window names no family.
5. Add the CMake option, [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md), [Section 8](#8-camera-sdk-and-mount-build-options) and MANUAL.md.

**A command for the observer's agent.**
1. Add it to `LiveAgent` (`ui/live_agent_commands.cpp`). It calls what the button calls; a refusal says why and what the limits are.
2. Describe it in `live_agent_help.cpp`, and in the text for the agent where it belongs in the order of work.
3. No name, place or serial number in its answer. Slow work goes to a worker (`liveOnWorker`), and a change is written down with `record`.
4. Test it in `agent_ui_tests.cpp`, and add it to the table in MANUAL.md, Annex B.

**A detection setting.**
1. Add the field to `DetectionSettings` with its default in `target_defaults.h`, and its check in `valid()`.
2. Use it in `FlashDetector`; a trigger records the value it used.
3. Add it to the one field list in `settings/watch_settings.cpp` (`detectionFields` and `detectionFromFields`), which saves it with the watch and in named profiles; give it a control in the Detection panel.
4. Test it in the detection suite, and describe it in MANUAL.md.

**A watch** (something to look for, such as the slow sky of Feature-35).
1. Add it to `Watch` with its target, name and defaults (`target_defaults.h`).
2. Give it its group of saved settings in `settings/watch_settings.cpp` (and say there which settings it shares), its named-profiles group, and its entry in the Detection panel's list.
3. Record it on `monitoring_start` in `session.txt`, and extend the window test that checks each watch keeps its own settings.

**An output file or a `session.txt` line.**
1. Write it through the writer that owns that folder, never from the window or the frame path.
2. Use the plain-text record: `key: value` lines, the `software:` line, UTC from `metadata_text`.
3. List it in MANUAL.md, and check it in a session-record or capture test.

**Lunar edge artifacts.** The crossings detector labels fresh reference strips, moved ground and matched limb motion before accepting a patch. The filter, on by default for the Moon's shadows since Feature-85, rejects that patch before capture and CLI counts. With stabilization, `referenceAge_` counts for how many frames each reference pixel has been in view: it is not searched below five and is *fresh* until it has about a second, and what is out of view is forgotten at the same pace. A patch is *moved ground* when too few of its pixels are darker than all the reference within three pixels of them (`movedGround` in `flash_detector.cpp`, [measured here](docs/shadow-motion.md#the-night-of-16-december-2026-feature-85)). Lunar K comparison detectors receive the same frame shift as the live detector and discard a measurement on a reference reset. The writer groups automatic triggers by their exact frame number when making the comparison images.

**Fixed camera time-lapses (Feature-68).** The preset shares the existing burst cadence, selection, FITS and optional raw SER writers, and video export. It skips both phase correlation within bursts and registration between stacks. Kept frames are combined in camera coordinates. The session ignores feature locks and lunar anchor boxes for burst processing. FITS headers and the session log record `fixed_camera`. The capture panel stores its cadence and burst size under `timelapse/fixedCamera` and shares the stop controls.

**Time-lapse capture and processing.** `TimelapseSession` writes one original FITS stack per completed burst, optional raw SER bursts, and a capture log. On stop it saves the overlap used for processing. The profile file in the capture folder seeds **Process time-lapse** with the preset's tone defaults and zero sharpening. The processing dialog also reads older sessions and can reopen a processed folder to rebuild video from its FITS stacks.

**The Moon in the reports (Feature-99).** [moon_position](src/sky/moon_position.h) is the program's only lunar theory: Meeus chapter 47 with all its terms, seen from the WGS84 ellipsoid. The plate solver's libration, the end of a session and the reports use it. On ten dates from 2016 to 2026 and three observatories it stays within 13 km and 0.02° of JPL Horizons; `sky_extras` keeps ten of these values. [moon_report](src/recording/moon_report.h) writes the calculated table for the nightly report and for the time-lapse report.

[moon_size](src/timelapse/moon_size.h) measures the change in the stacks. The sharpest stack from the middle third is solved with `LocalLunarSolver`. Up to 60 stacks are matched to it with the tile alignment, which gives a position for each piece of ground. The calculated libration is taken out; ground with the Sun below 12° or seen at a slant is left out, because shadows and the limb look like a change of size. A robust fit gives a turn, a shift and a stretch, and the stretch is read along the vertical and across it. A smooth curve through all stacks gives the change and its standard error. Only the stacks of the capture will do: tile alignment removes the change, so `writeTimelapseReport` looks for the folder with `timelapse.txt` above a processed one. `resharpenTimelapseSession` writes the report last, and a report that fails leaves the run as good as it was. The `moon_report` suite draws a Moon that shrinks and flattens by other amounts than the calculated ones, and the measurement must return the drawn ones.

**Time-lapse quality graph, absolute filter and alignment exclusion zone (Feature-87).** The processing dialog's `StackQualityPlot` widget (in `ui/widgets/stack_quality_plot`) draws the stacks' `QUALSCOR` values with kept, dropped, overridden and selected marks and emits the clicked stack. `QualityFilterMode::AbsoluteMinimum` keeps stacks at or above `minQualityAbsolute`; `evaluateStackQualityFilter` in `video_exporter` is the single decision shared by preview and export (manual overrides and the keep-the-sharpest safety still apply). In absolute mode the graph shows a draggable threshold line and its excluded count. Exclusion zones are rectangles in reference-stack pixels: no alignment point's square may touch one (Feature-96 allows several). `VideoToneSettings::minQualityAbsolute` is saved in the profile JSON; missing keys default to zero. Feature-91 removed Feature-87's automatic deconvolution blur size matching (`matchDeconvolutionBlurSize`, `AutoBlurTarget`, `SharpeningSettings::matchBestBlurSize` and `auto_blur_sizes.txt`); profiles carrying an old `matchBestBlurSize` key still load because unknown JSON keys are ignored.

**Tile alignment and alignment points (Feature-96).** `StackAlignment` in [alignment_points](src/timelapse/alignment_points.h) holds every choice under **Re-align** and travels unchanged from `ResharpenDialog::currentAlignment()` to the preview, `RealignOptions` and `processing.json`; comparing two of them decides whether a cached preview is still right. `AlignmentPointEditor` holds the observer's points and zones with undo, without any widget. `alignmentPoints` in [stack_processor](src/timelapse/stack_processor.cpp) is the one place that chooses points on the reference: those placed by hand, or `tileGrid`, an even grid over lit ground. `realignStackToReference` returns every point with an `AlignmentPointState`, which `PreviewWidget::setControlPoints` draws and explains. [tile_alignment](src/timelapse/tile_alignment.h) matches the points (pyramidal Lucas–Kanade on locally evened brightness, checked both ways and against the neighbours), fits one whole-image map, joins what is left into a smooth `TileField` in three passes from wide to narrow, and gives one `cv::remap` map, so a stack is interpolated once. `StackAlignment::placedPoints` that are set but empty (**Clear all**) are not the same as unset (automatic). Tiles never fall back to the whole image. A stack that finds fewer points than `StackAlignment::pointsNeeded`, which is 3 or a quarter of the usable ones, keeps its saved alignment and is listed in `notAligned` (Feature-138). In the window this mode is called **Multi-point (tile alignment)**. [processing_record](src/timelapse/processing_record.h) writes `processing.json` into each processed folder; the exporter recomputes the common valid area from it for the stacks kept now, which is why a rebuilt video has no black edge. Stacks carry their valid area in the FITS keys `VALIDX`, `VALIDY`, `VALIDW` and `VALIDH`; `stackValidMask` works it out for older files. Shake is measured by `measureShake` at points judged by a field made without them. Probe modes: `tile-stacks SESSION OUT.txt` and `tile-burst RECORDING OUT_DIR` compare methods on real data and write only to the output given.

**Tiles inside a burst and rebuilding from raw SER (Feature-96).** In the window: **Multi-point alignment in each burst**. `stackBurst` takes a `BurstAlignment`. With `tiles`, [burst_tiles](src/timelapse/burst_tiles.h) measures all kept frames first, so that a square can be compared with the same square in the other frames and a passing bird takes no part, and then gives one coordinate map per frame; the mean and the clipping pass read the original pixels through it. `TimelapseSession::stackFrames` reserves the working memory from the session's budget and answers `timeForTiles`: when the worker would not be free for the next burst, the burst keeps the single shifts already measured. `BurstStackResult::logFields` and `alignmentName` word the outcome for `timelapse.txt` and the FITS header (`BURSTALN`, `BURSTPTS`). [raw_rebuild](src/timelapse/raw_rebuild.h) makes the stacks of a session again from `raw/*.ser`. It trusts only the areas and file names in `timelapse.txt`, never guesses, and writes to a new folder. Capture and rebuild put stacks onto each other through the same `StackRegistration`, and a test compares their pixels.

**After histogram (Feature-91).** Below the After preview, `HistogramPlot` receives a 256-bin histogram of the displayed After image from `displayedImageHistogram`, with the shares at 0 and 255 and the median in a stats label; `updatePreview` refreshes it with every sharpening, stretch or brightness change.

**Processing load (Feature-77).** `Session::onFrame` times synchronous work with a steady clock and passes one sample per completed callback to [ProcessingMonitor](src/session/processing_monitor.cpp). The first frame supplies a time origin. For cameras the denominator is observed completion spacing. Synthetic input supplies the requested interval and real-time replay uses its scheduled interval. Fast replay contributes only to mean work. A bounded rolling window publishes a copy for the desktop and phone. Flash fits are included in detector time, so subtract them when presenting a separate stage. Preserve acquisition timestamps and drop counters. No scheduling or detector decision depends on these measurements.

The session record stores elapsed work and budget sums on `monitoring_stop` so resumed intervals can be combined by weight. Near-limit changes use host UTC for the report timeline. Test with `SessionRecordTest` using an artificial steady clock, then check synthetic Preview and fast replay. At the telescope compare delivered FPS, gaps, SDK counters and evidence writing at the same camera settings. A busy callback cannot establish the camera's requested rate or the cause of an SDK drop.

**Enhanced shadow detection (Feature-76).** The Shadows watch reads `enhancedShadows` and enables stabilization with it. `FlashDetector` collects up to 4,096 eligible falling pixels at K = 6 during the standard scan. It reuses the component search after standard decisions, with a six-pixel minimum, the moved-ground test and up to 32 additional limb checks. The extra search never protects or updates the reference. `ShadowMotion` tests three locked frames in native coordinates, retaining reference boxes to reject continuations. It uses the frame interval clock for the eight-pixel interpolation test. Settings changes, rearming, recentering, loss of lock, source gaps and incomplete searches break the path. On a matching patch the standard trigger wins. A motion-only trigger records the first frame as onset and the third as confirmation. The session, batch and nightly reports count `skipped_shadow_frames` separately from source drops. See [measurements and limitations](docs/shadow-motion.md#sharing-the-standard-measurements).

**Enhanced flash detection (Feature-76).** The Flashes watch alone reads `enhancedFlashes` and `minFlashScore`. `FlashDetector` computes optional fits before patch admission. An above-K component can pass the minimum area check by its fit, with the other geometry limits unchanged. Both tests share confirmation, reference protection, rearming and clip capture. `FlashEvidence` follows a trigger into the journal and reports. The fit limit and raw Bayer fallback are counted separately from limited patch searches and dropped frames. See [measurements and limitations](docs/matched-flashes.md).

**Export crop and MP4 quality (Feature-70).** The processing dialog maps a drawn crop to full FITS coordinates and records its dimensions in screen (device) pixels, from `PreviewWidget::frameRegionScreenSize`, so the export matches what was on the screen on a scaled display (Feature-84). The exporter uses those dimensions even if the user later zooms or pans. If final overlap clips the selection, the exporter reduces the dimensions in proportion to the remaining area. It bases the tone and target mask on the full processing area, then crops and scales the tone-mapped float pixels for FFmpeg. GIF uses the requested dimensions, MP4 uses even dimensions, and SER uses its overlap setting. The run profile saves the crop and its size. The reader also accepts profiles with an earlier scale or fit width. Named profiles carry MP4 quality and applying one retains the current crop. Medium uses the existing OpenH264 settings. High and Very high use finer quantization and more frequent keyframes with the same H.264 output format.

**Time-lapse sharpening and preview zoom (Feature-84).** `applyLinearSharpening` in [stack_processor](src/timelapse/stack_processor.cpp) runs, in order: pre-denoise; deconvolution; wavelets; unsharp mask; halo guard. With **Sharpen brightness only**, a colour stack's steps run on its Rec.709 luminance and the result is put back with the pixel's colour ratios. Deconvolution is Lucy–Richardson (optionally with Dey et al.'s total-variation term) or Wiener, with a Gaussian, Moffat or star-image blur (`loadPsfImage`), and clamps to the input's local range at strong edges when deringing is on. The wavelet noise floor is per layer: three times the image noise (MAD of the finest layer over its white-noise ratio) times that layer's ratio from `waveletNoiseRatios`, which are computed from the B3 kernels for doubling or linear steps. `measureLimbPsf` fits a blurred step (erf) by Levenberg–Marquardt to profiles across the lit limb and reports the median sigma and quartiles. Profiles without the Feature-84 keys load with the shared noise threshold, colour per channel, no halo guard and no deconvolution, so they reproduce their earlier output. The preview and `exportTimelapseFromFits` (through its `UnsharpenedStackReader`) take stretch levels from the unsharpened reference stack, so sharpening does not change brightness. `PreviewWidget` zoom counts screen (device) pixels per image pixel: geometry and pan stay in logical pixels and scale by `layoutScale() = zoom / devicePixelRatio`; the `preview_scaled_125` and `preview_scaled_150` tests run `zoomCountsScreenPixels` at those scale factors. Set `SELENEWATCH_SHARPEN_FITS` (and optionally `SELENEWATCH_SHARPEN_OUT`) to run `sharpeningTimesOnARealStackIfGiven` on a real stack.

**Star-field solving (Feature-78, phases 1 and 1B).** [PlateSolveSettingsDialog](src/ui/plate_solve_settings_dialog.cpp) reads the [shared settings](src/settings/plate_solve_settings.cpp) once. Save writes both paths, the preference and solving options under `plateSolve`, retaining the original keys. File checks look for ASTAP tiles beside the executable and for Watney index and data files under a simple `quadDbPath` in the adjacent configuration. These hints do not gate solving. Test receives a copy of the draft. Changes in the test window, including manually entered coordinates, never write back.

The modal [PlateSolveDialog](src/ui/plate_solve_dialog.cpp) accepts a fresh, settled Preview packet from one run. The ordinary sky exposure follower waits. Each family queues only exposure through its existing live request path, leaving the editor and saved settings intact. The dialog waits for camera readback after each change and requests the starting readback again on completion, failure or cancellation. The SDK settling estimate does not identify individual exposures. A camera disconnect can prevent verified restoration.

[The worker](src/sky/plate_solve.cpp) measures candidate peaks above the median and median absolute deviation. For fewer than 30 it tries four times the exposure if the background is low. A background above 45% or over 1% near clipping takes priority and divides exposure by three. Stop on reversal, a limit or six changes. A private FITS file streams bottom row first in unsigned 16-bit native intensity. Each solver runs as a separate process with its own deadline (90 seconds by default). Check its exit, its own success flag and the new tangent-plane WCS including scale against any hint. ASTAP takes image height, Watney takes half the diagonal. Optional fallback uses the same temporary FITS once with a distinct WCS output path. Cancellation prevents retry. No mount commands, online fallback, solver binaries or build options are involved.

The `plate_solve` suite runs a fake solver subprocess, checks the FITS with CFITSIO and exercises automatic trials and restoration. To also run the installed program, set `SELENEWATCH_SOLVE_EXE` to its absolute path, `SELENEWATCH_SOLVE_FITS` to an unsigned monochrome FITS star field and `SELENEWATCH_SOLVE_HEIGHT` to the field height in degrees. Set `SELENEWATCH_SOLVE_WATNEY=1` for Watney only. Run `SeleneWatchPlateTests externalSolver -o -,tap` with the Qt environment below and compare the reported centre and scale to the reference.

For a nearby search set `SELENEWATCH_SOLVE_RA` and `SELENEWATCH_SOLVE_DEC` in J2000 degrees. Set `SELENEWATCH_SOLVE_FULL=1` to prevent ASTAP downsampling. ASTAP takes hours and south pole distance, Watney takes degrees. Reject matches outside the requested 3° cone using the spherical separation, including across zero RA. Set `SELENEWATCH_SOLVE_FALLBACK` to the other executable's absolute path to test both on the same exposure.

**Horizon and sky visibility (Feature-78, phase 2).** [HorizonDialog](src/ui/horizon_dialog.cpp) is a modal draft for one saved site. Save keeps the window open. The field positions and start delay are transient. [Horizon](src/sky/horizon.cpp) stores the two cyclic profiles, clockwise blocked sectors, margin and visible azimuth endpoints as one JSON value under `site/horizons`. The key hashes the trimmed site name and location at the precision of SiteDialog (five decimal places and whole metres). It excludes instrument and observer. Records with four elements retain their original full azimuth range. Records of older versions can have a seventh element, whether the telescope may move through hidden sky; it is read past and not kept, because the map no longer limits travel (23 December 2026). The handles update the two whole-degree boxes. The complement of their clockwise interval uses the same blocking and margin calculation as sectors without changing the sector list. The special range 0° to 360° adds no restriction. Equal endpoints prevent saving.

Import validates a complete list before replacing either edge. Edge interpolation uses true azimuth. Test the extrema over the azimuth margin, including interior vertices, and apply the vertical margin. A point on a limit is excluded. Empty profiles default to 0° and 90°. This is independent of every camera mask. Both setup dialogs use [control help](src/ui/widgets/control_help.cpp) for clickable information, tooltips and What's This. The horizon tests exercise dragging, north wrap, upper edge import, the start delay slider, repeated saves, closing and loading earlier settings.

`visibilityTrial` projects an ideal polar axis onto the local sky. Positive turns increase hour angle. The elapsed time contributes 360° per sidereal day. For spacing below 5° the UI suggests another field as a planning hint. [Sky schedule](src/sky/sky_schedule.cpp) also supplies azimuths, with the Moon's from `moon_position`. The four samples, daylight indication and chart margin do not certify a path. There is no mount interface, solver or capture dependency here. The `horizon` suite covers interpolation, malformed imports, site isolation, timing, both hemispheres, sample azimuths against offline Astropy calculations and the editor. Set `SELENEWATCH_HORIZON_SHOTS` to an existing scratch directory to save the Obstructions and plan tabs, the night-time assistant and the five How it works steps.

**Knob adjustment (Feature-78, phase 3).** [PolarAlignmentDialog](src/ui/polar_alignment_dialog.cpp) opens only after a completed live run, with the run's accepted samples and the capture of the last view. It sends no mount commands. Each refresh opens PlateSolveDialog for one result, using the shared solver preferences, and requires a live frame whose estimated exposure started after the request and verified exposure restoration. Everything that comes and goes keeps its place (`keepPlace`), so the picture never moves while the knobs are turned. The large summary (total error, trend against the previous solve, Within goal) and the knob line come from the same `axisAdvice` result as the detailed text, so they cannot disagree. The manual mode, in which the observer pointed the mount and confirmed each view, was removed on 14 December 2026 together with its watched-turn trigger and the search for other fields. Since Feature-82, three solves within goal also show the closing summary and **Measure again**, which closes the window with `PolarAlignmentDialog::kMeasureAgain`. MainWindow then opens a fresh supervised run with the same plan and returns after any other result.

**Exposure and gain during a run (Feature-127).** The assistant's windows are modal and lock the main window. A click there could stop the Preview, disconnect the mount or start guiding, and each ends a run. [PolarCameraBox](src/ui/polar_camera_box.h) therefore offers Exposure and Gain in the run window and the adjustment. It writes to the same `CameraSettingsEditor` as **Camera settings**, so the change takes the usual way to the camera and is saved as usual. A readback during a solve cancels that solve (`PlateSolveDialog::readback`). So the box keeps a change while an image is taken and solved, and both windows ask `settled()` before each image. `MainWindow::cameraAnswer_` says until when a sent change may still be read back.

**Adjustment feedback (4B).** After the planned solves a single-shot timer schedules one capture two seconds after the last result. PlateSolveDialog stays hidden during feedback. Its event loop keeps the parent responsive to pause and close until the worker and exposure restoration finish. An unconfirmed restore blocks further measurements. Pause, failure or staleness hides the lines in the picture and breaks the confirmation streak. Two solves outside the model band confirm a reversal. The default 3′ goal needs three consecutive measurements within the goal including the model allowance. The fitted axis alone predicts tracking. [PolarProjection](src/ui/polar_projection.cpp) uses native, top-left pixel coordinates and a reduced auto-stretched display image. Inverse base rotations project an unsaturated peak onto the two new tangent planes. The display is approximate and uses the mean pixel scale. No between-solve motion is inferred.

**Planning and verification (4C).** Search both signs in descending whole-degree half arcs from 45° to 10°. Reuse checkPolarRoute. The planner explains the answer with checkPolarRoute at the next whole degree in the same direction, so the observer sees the first blocked point. Five views halve step size and double the number of intervals. Fit the first, middle and last views. Reject either held-out centre farther than 10″ in angular radius from that small circle. This provisional threshold assumes stable optics. Each fresh adjustment solve still references the last original view.

[Polar geometry](src/sky/polar_alignment.cpp) uses host UTC at frame arrival minus half the exposure as an approximate midpoint. It compares elapsed UTC with the steady clock. Precess the J2000 centre and image-up vector to date (IAU 1976) and rotate to local east, north and up with mean sidereal time, using UTC for UT1. This omits nutation and camera latency. Apply [Saemundsson refraction](https://www.mikrocontroller.net/attachment/466580/NREL_SPA.pdf#page=12) once to the field, invert it for hints and leave the geometric pole and scheduler unchanged. The normal to the plane through the three centres estimates the axis. Check both measured turns and image rotation about that axis. Report angular distance to the visible pole separately from the physical altitude and azimuth changes. For each refresh rotate the last original view about the fitted axis by elapsed sidereal motion. In the base frame an altitude change preserves east and an azimuth change preserves height. Invert those constraints using the new centre and reject poorly conditioned views. Use roll only to check consistency. Estimate RMS by projecting independent 1″ tangent errors onto the chord plane normal and dividing each by its triangle height. Include a conservative allowance for refresh conditioning. An independent repeat discards the samples.

The `polar_alignment` suite uses fixed simulated sky solutions generated independently with ERFA in both hemispheres. It checks signs, adjustments, rejection of inconsistent data and stale feedback. The `plate_solve` suite opens the assistant from the main window with a simulated live camera and checks the equipment lights and that Start needs a mount. These tests establish no field accuracy.

**Polar alignment assistance (Feature-78, phase 4 in progress).** Switched off in releases until it has been tested on a real mount, and on in the source since 31 December 2026: see [Versioning](#versioning). When `kPolarAlignmentEnabled` in [mainwindow.h](src/ui/mainwindow.h) is false, the Tools button and the Session action are disabled, their tooltip says that the assistant is still under test, and `openPolarAlignment()` returns at once. **Practice (Feature-124)** opens the same windows with drawn stars and a mount simulator: `MainWindow::polarPractice()` asks for the testing tools, the simulated camera with **Picture: Stars** and a driver that `isAscomSimulator` knows. `PolarPlan::simulated` then goes through the whole run. It changes the wording, leaves out the check of the Sun, and makes the solver take only `testSource` frames, as a real run takes only others. Before every slew the run asks again, and also whether the connected mount itself is a simulator (`GuideStatus::mountIsSimulator`). `kPolarSimulationEnabled`, beside the other constant, takes the practice out of a release. The top tool and Session action share MainWindow::openPolarAlignment. [HorizonDialog](src/ui/horizon_dialog.cpp) is the **Polar alignment assistant**: it owns the draft, the six-row readiness checklist (camera, plate solving, mount, home position, observing site, planned views) and the single **Check home and review slews** button, which emits `startRequested`. Start is enabled only when the draft is valid, Start in is Now, the solver is configured or passed, MainWindow reports the mount ready (connected, equatorial, unparked, tracking, idle guiding and a live connection number) and the camera live, the mount reading at pole home and the site match, and checkPolarRoute and the departure checks pass at the current time. Otherwise the line under it gives the first reason. The run window repeats every check, so the planner's gate is guidance only. Configure reuses the plate solving settings dialog and its installation checks. A successful solve belongs to the current Preview run and solver settings only. Connect uses the driver already selected by Guiding and the same MainWindow::onConnectMount. The assistant never creates a second driver object.

**Automatic views and home-only start (Feature-82).** `recommendedPolarViews` searches View 1, direction and equal RA steps together, ranks candidates by turn size, meridian clearance, window edges, altitude and spacing, and checks at most 48 with the full departure route. The planner shows the rank and a plain description, names a plan skipped by the driver's prediction, and offers `Find another plan` / `Adjust views`; the chart marks Home and the dashed line to View 1. The plan is provisional until a fresh mount reading and, with a live connection, the read-only driver prediction (`SetupPrediction`, `PredictedFlip`) pass. The preflight rebuilds the prediction query from each fresh reading so it follows tracking drift; a missing prediction is reported separately and blocks the start. The home and site rows use `homeProblem` and `siteProblem`. The site row offers **Copy saved coordinates** and, when mount coordinates are valid, **Use mount's coordinates**, which emits `siteFromMountRequested`; MainWindow moves the saved horizon to the updated site key and saves the site. The map does not limit travel: pole home and transit may cross hidden sky and keep only the limits of altitude and meridian, while each planned view, settled field and the adjustment period use the opening. The live dialog has no start-at-View-1 path: two confirmations (the pole-home picture and one safety acknowledgement), **Check home again** and **Slew from home to View 1**.

The table and chart share `blockedReason`, which rewords SkyOpening::obstruction and the 15° rule in plain words. [PolarGuideDialog](src/ui/polar_guide_dialog.cpp) (**How it works**) draws five fixed pictures and reads no equipment. [polar_visuals](src/ui/polar_visuals.h) holds what the windows share: one colour per stage (`PolarStage`), the Home → View → Adjust strip and the pole-home drawing, used by the run window and by How it works. Keep a stage's colour the same everywhere.

Guider::requestPointing returns a future for a single optional [ASCOM read](src/mounts/ascom_mount.cpp). All COM work stays on the owning thread. The UI polls without blocking. Compare site angles within 0.05° and UTC within five seconds (`siteProblem` reports site issues separately from clock and tracking). `homeProblem` accepts pole home at rest (declination within 0.1° of the pole, hour angle within 1° of ±90°) or, against an earlier verified home reading, an hour angle that has followed sidereal tracking (15.041°/h) since then within 1°. [PolarTurn](src/mounts/polar_turn.cpp) tracks relative RA in the same driver system, including wrap, for each commanded turn. It fails the turn if the pier side is unknown or changes, the coordinate system changes, declination changes by over 0.1°, motion reverses by over 0.2°, the driver falls behind by over three seconds or the turn takes over three minutes. It requires three seconds within 0.5° of target with slewing off and RA stable within 0.02°.

**The commands of a slew (Feature-78).** `Mount::liveMotion` is the only way to them. `AscomMount` offers it for a driver chosen in Guiding that reports `AlignmentMode` 1 (polar) or 2 (German); the mount simulators of ASCOM and EQMOD take the same path. The mode is reread with each state poll, and `DestinationSideOfPier` refuses a change of mode. A polar mount reports `PierSide::NotApplicable`; a German mount must report its side and predict the same side at the destination. `GuideStatus::liveConnection` carries the connection number, and every approved reading carries it as `MountPointing::setupConnection`: `Guider::requestSetupTurn` and `requestSetupDeparture` refuse a reading of another connection. `requestSetupTurn` accepts one 5°–45° relative RA turn at fixed declination. West is positive. Two stable readings with advancing UTC and a same-side destination are required. On cancellation or a failed command reply the guide thread attempts one abort and looks for stable coordinates, advancing UTC and slewing off for at least one second. An unconfirmed stop blocks further turns on that connection. A blocked COM call can delay the abort and all subsequent reads.

**Go to… (Features 129 and 143).** `Guider::requestSlew` sends one slew to any place. It takes the way of a polar turn through `performSetupTurn`: the same two stable readings, the same abort and the same check of the standstill. Two things differ. [GotoWatch](src/mounts/slew_watch.h) judges the readings instead of `PolarTurn` (both are a `SlewWatch`): the way there is the mount's own, so only age, clock, tracking, a limit of five minutes and the arrival count. And the side of the pier may change, but only as the approved reading said: `requestPointing(SlewTarget)` puts the driver's prediction into `MountPointing::destination` (`Unknown` when the driver has none), and the guide thread asks once more before it sends the command. After a stop that nobody could confirm, `abortSetupTurn` sends the abort again each time. `Guider::requestSync` tells the mount its place through the same narrow way (`SetupMotion::sync`) and reads the position back; a driver's error or a reading more than 0.1° away is a refusal. [GotoRun](src/session/goto_run.h) holds the steps: read the mount, solve, read it again, ask for the side, wait for the approval, read once more, Sync, read, slew, and from the start again until the target is near the middle. Up to `kCorrections` short corrections on the same side of the pier need no new approval. [aimAt](src/sky/target_aim.h) takes the smallest turn from the mount's reading to the solved place for its error everywhere. That works at the pole too, where a right ascension says nothing and no Sync is sent, and it is exact near the target. [planet_position](src/sky/planet_position.h) gives the planets, [equator](src/sky/equator.h) turns J2000 into the equator of today and back and says where a place stands in the sky. In practice [TelescopeFollower](src/simulation/telescope_follower.h) recognises a Sync: the simulator gives another place without a slew, and the drawn picture stays. [mainwindow_mount.cpp](src/ui/mainwindow_mount.cpp) holds what this window and the polar alignment share: `MountRun`, its conditions and its callbacks. `kGoToEnabled` in [mainwindow.h](src/ui/mainwindow.h) opens the tool for real mounts. It is on in the source while the maintainer tries it, and [off in a release](#versioning). The manual describes the release. `polarPractice()` opens it for practice, whatever the switch says. The suite `goto` uses a scripted mount with a limited speed; `goesToTheTarget` in `simulated_sky_ui` goes the whole way with ASTAP and the simulator of ASCOM or EQMOD. EQMOD's takes the test's place only with **Allow Site Writes** in its setup.

**The run (Feature-78 4D.3).** [PolarSequence](src/session/polar_sequence.h) is a single-owner controller. Poll without blocking on driver futures. Every move needs its own approval, and a plan belongs to one connection. Keep polling after STOP until the result is known. An exposure must start after the solve request and match its attempt number. On failure, retry at the same field only after a new position check. The controller checks pointing after the solve and feeds the accepted samples to [measurePolar](src/sky/polar_alignment.cpp). It is complete after the last view, or after the second one when that already shows an error for the rough step.

The mount must start tracking at pole home with an hour angle within 1° of ±90°. The initial relative move goes toward the meridian by at most 80° on the same pier side. This assumes bounded travel on each axis. The first slew may change declination. Later slews use the original fixed-declination checks. The driver's reported coordinates cannot establish counterweight position or physical clearance.

**Large errors, in two steps (Feature-125).** `kPolarRoughDegrees` (5°) and `kPolarLargestDegrees` (15°) in [polar_alignment.h](src/sky/polar_alignment.h) are the borders. One rotation carries the camera pose of view 1 into that of view 2, and its axis is the axis of the mount (`axisBetween`: the sum of a × b over the three camera axes). So two solved centres with their image angles are enough for a rough error, and the turn is checked around that axis and not around the true pole. The mount only tracks afterwards, so its axis stays fixed as seen from the camera, whatever the tripod does: `followPolar` turns the axis back out of a single new solve. [PolarAlignmentDialog](src/ui/polar_alignment_dialog.cpp) shows this rough step when `PolarCorrection::rough()` is true, stops by itself at 2°, and leads to **Measure again**. The uncertainty comes from the image angles, about 0.1° for 1′ of scatter, so the window shows tenths of a degree.

Three checks look at different things, and only the last two know of the error of the axis. The mechanical checks of a slew use the position that the mount reports, which a crooked tripod does not change: arrival within 1°, pier side, meridian, altitude and the planned openings. `measurePolar` compares the solved views with each other and with where a mount with this axis should look (8°). `checkPolarTarget` predicts the next view in the sky; after one view that is a guess, so the run window only mentions it. A solved field needs 5° of altitude, but it need not lie in the open sky of the map: it was visible. The solver always gets a hint and searches from there outwards: `SolveOptions::searchDeg` is 30° in the run and the rough step and 8° beside the knobs. It never searches the whole sky, which once gave a field that was not there.

**Supervised live alignment (Feature-78 4D.5).** The maintainer approved live slews on 13 December 2026 for any ASCOM equatorial mount, with warnings, a checklist and an approval for each slew. The hour angle (from `SiderealTime`) is needed to leave pole home, and every run departs from home. The run carries an optional verified home reading; `checkedPolarDeparture`, `PolarSequence::checked` and the guide thread's `requestSetupDeparture` all accept the same sidereal-tracking drift rule for it. [PolarSequenceDialog](src/ui/polar_sequence_dialog.cpp) takes the `PolarAlignmentDialog::Input` from MainWindow, solves through the normal Preview path, shows the pole-home picture, a single safety acknowledgement and a **Check home again** action, and hands the samples and last capture to the `PolarAlignmentDialog` constructor. This checklist disappears when the run starts. A failed reading keeps a ticked confirmation but disables the action. The status and log note when the hour angle followed sidereal tracking since the verified home check; the site line uses the same formatted coordinates as the planner. A banner in the stage colour names the current step, the strip marks finished steps, and each solved view shows its centre, its distance from the mount's reported position and a thumbnail. The log is under a collapsed Details section. Closing the window never disconnects the observer's mount. The second way to a mount, a fixed EQMOD simulator with invented solves that only tests opened, was removed on 28 December 2026 (Feature-125).

The `setup_turn` suite covers the run with the scripted mount of [tests/scripted_mount.h](tests/scripted_mount.h): a stale or zero connection number is refused, a reconnect invalidates an approval at unchanged coordinates, leaving home without an hour angle is refused before any command, and Feature-82 adds home and site boundary checks, drift-aware tracked home acceptance and live departure after drift, departure and turn diagnostics, and travel through hidden sky with a hidden pole, a blocked target, a drifting final field, no command for a blocked view and stop or driver failure during motion. Feature-125 adds whole runs of a crooked mount ([tests/crooked_mount.h](tests/crooked_mount.h)), a mount that is too crooked and a solve that no mount can explain. With `SELENEWATCH_TEST_ASCOM_SIM`, `telescopeSimulator` sends the commands to a mount simulator: departure from home, refusal at 46°, a turn, an abort and a disconnection. The scripted mount has hooks for destination prediction flips, missing predictions, sidereal drift and sequence geometry under other faults. `SeleneWatchPolarTests liveChecklist` checks the live controls in both hemispheres, `livePreflight` checks prediction failure, a predicted flip and rechecks without movement, `recommendedViews` covers the planner search and `alignmentDone` the closing summary; `SELENEWATCH_POLAR_SHOTS` saves images of them. `SeleneWatchHorizonTests assistantChecks` covers the planner checklist, a map that hides the pole, site copy/use actions and a skipped flip. No automated test drives a physical driver.

The one-minute departure and three-minute RA limits in `core/polar_timing.h` include the guide thread's preflight and settling. `PolarTurn` checks the monotonic deadline from submission and compares the device clock against the later origin reading. The estimated interval between solves still predicts view times. A nonzero arc covers at least the full turn limit. Check again at approval with current pointing and time.

The live assistant and the planner use the same relative-turn checks. [checkPolarArc](src/sky/polar_alignment.cpp) covers all sums of planned turn and tracking drift between the two times. Samples are at most 0.2° apart in RA. Add half a segment and 1° to the margin, expanding azimuth near the zenith. Reject meridian proximity, low fields, twilight and blocked openings. These are conservative tests of an ideal RA arc. They cannot establish driver travel, mechanical limits or stopping distance.

The `polar_alignment` suite covers a wall and roof spike between clear endpoints, the pole-home path, read failures, settled turns, whole scripted runs through the run window (`runWindow`, three views for the knobs and two for the tripod), the rough step (`followsTheTripod` with a tripod that is turned and tilted, `roughStep` with its window) and the knob adjustment with pause, overshoot and reversal. Driver coordinates, tracking, commands and limitations are defined by the [ASCOM telescope interface](https://ascom-standards.org/newdocs/telescope.html).

## 4. Working rules

These apply to everyone, including coding agents.

- **Never overwrite the observer's saved settings or output.** Tests use their own settings name and temporary folders. An observing run may be live from `out\build\release`: check before building or running anything there.
- **Discuss a fix before implementing it,** and show its effect on real data or a real camera where it touches detection or capture.
- **Separate refactoring from behaviour changes.** A refactoring keeps behaviour, saved settings and file formats; a change to them needs an explicit decision and its own commit.
- **Document every new type** with a header comment covering its responsibility, and any ownership, units or threading contract; update it when behaviour changes.
- **Keep documentation current in the same change:** behaviour in MANUAL.md, design in this guide or PROJECT_DESCRIPTION.md, pending work only in features.md or DESIGN-IMPROVEMENTS.md.
- **Run the full test suite — including GUI E2E — after significant changes and before releases:** after implementing significant changes and before every release, run `tests\regression_test.ps1` (the Release build, the complete `ctest` suite, the real Windows GUI end-to-end test and the group watches) and inspect the screenshots in its log folder (checking first that no live observing run is using `out\build\release` or the desktop).
- **Diagnostic programs and test output** go in a scratch folder or the ignored `out\`, never in tracked files. Manual probes that are kept belong in `tools/`.
- **Commits:** descriptive messages with the validation in the body; stage only your own changes; never put private details or the observer's location in a commit message, a screenshot or a tracked file.

### Reporting issues and code reviews

The maintainer prefers issues reported in this way, in a review, in `features.md` and in conversation. [Feature-95](implemented%20features.md#feature-95--code-review-22-december-2026) is an example.

- **Describe each issue in the same four parts,** in plain words:
  - **When it happens:** the situation in which an observer meets it, and how likely that is.
  - **What happens:** the effect on the observation, the saved files or the partners, not only on the code.
  - **How to reproduce it:** the steps or the test. Say whether it was reproduced or found by reading the code.
  - **Fix:** the proposed change, and how SeleneWatch behaves afterwards.
- **Check whether each case is realistic, and leave out those that are not.** Ask whether an observer could meet it with real equipment and normal use. Do not propose a fix for a case that is only theoretical. List it in one line with the reason, so that it is not reported again.
- **Propose simpler functionality where it would solve the problem.** The maintainer is in favour of reducing complexity and wants to hear such proposals while a solution is being worked out. Before adding code for a special case, ask whether the feature could do less, or work in one way instead of several, so that the problem cannot occur. Say what the observer would lose and what would become simpler, and put it beside the direct fix. The maintainer decides; do not remove functionality without that decision.
- **Group a large review by functional area,** such as reports, recovery checks, hosting or polar alignment, not by file or by severity alone. Merge issues that share a cause into one fix, and give the order in which to do the work.

### Writing the user documentation

The README, the MANUAL and the website are read by observers, most of them not programmers. They should be able to read them with pleasure and understand them the first time.

- **Lead with what the observer can do,** in one order, the same in the README, the MANUAL and the website: watching the sky, capturing lunar and planetary video, exploring the Moon with Live Lunar Atlas, lunar and planetary time-lapses, shadows crossing the Moon, and lunar impact flashes. Keep the introductory workflow links in this order and preserve existing manual anchors. For each: what it is for, how it works in a few sentences, the steps, what the result looks like, and a table of its controls with their starting values.
- **Plain words.** Short sentences, one idea to a paragraph, everyday words before technical ones. Explain a term the first time it appears ("K: how far above its own noise a pixel must rise"), and prefer "the frames from just before and after" to "the pre-event ring buffer". Name each control exactly as the window shows it, in bold.
- **Say what was measured, and no more.** No selling words ("powerful", "seamless"). Give numbers with their scope ("on two recordings, 23 of 24 test crossings"). A detection is a candidate, never a discovery. Say what has been tested and what still waits for a real night or a real camera.
- **The README is brief, the MANUAL complete.** The README says what SeleneWatch does, shows each use with one picture, lists the other features in a line each, and says how to get it and how far it has been tested. Defaults, limits, every control and the files belong in the MANUAL, which the README links to. How the flash detection works, and what was measured, is in [FLASH_DETECTION.md](FLASH_DETECTION.md): change it with the detection code.
- **Every picture shows the feature and says what it is.** Prefer a real capture. Without one, make test data through the application's own path (the probe's `inject-clip`). Say so in the caption: *Test data*, what was added, and that no real event was recorded. Label sample data as sample data. A caption says what to look at.
- **Nothing private or incidental.** No recording file names or paths in the text, the captions or the pictures; remove an overview's source line before using it. Output file names only where the observer needs them, in the MANUAL's chapter on the saved files. Never the site's position.
- **Keep it true as the code changes.** A change of behaviour updates the MANUAL in the same change. A fact (a default, a limit, a measurement) is stated once in detail and linked from elsewhere, not repeated.
- **Keep the links working.** The window opens MANUAL sections by their heading's anchor (the startup tips, checked by the `ui` suite), and the README and the website link to them too. When a heading changes, update all three, and check that every image exists and every anchor resolves. Use plain Markdown in the MANUAL, which the window shows with its own viewer: no HTML layout.
- **Newest video tutorial first.** List video tutorials newest first in both the README (Video tutorials and Documentation table) and the website (`Tutorial.tsx`), keeping thumbnails in sync across both repositories.

---

## 5. Technology stack

| Area | Choice |
| --- | --- |
| Language | C++20 (`/W4 /permissive- /utf-8` on MSVC); optional pure Go 1.27+ (`CGO_ENABLED=0`) for `SeleneWatchServer` / `SeleneWatchTestNode` |
| User interface | Qt 6 Widgets (`Core`, `Gui`, `Widgets`; dynamically linked under LGPLv3); `Qt6::Network` for startup release checks, opt-in SkySolver, phone status (`selenewatch_remote`), and opt-in collaborative watching (`selenewatch_collab`) |
| Platform | Windows x64 |
| IDE / compiler | Visual Studio (2026 / MSVC v14.51 toolset) |
| Build system | CMake + Ninja (`CMakePresets.json` + `CMakeUserPresets.json`) |
| Testing | Qt Test + CTest (`Qt6::Test`, offscreen platform for window/UI tests) + Go `go test` (`collab_server`) + Python `unittest` (`collab_python`) |
| Evidence & recorded input | Built-in SER reader/writer, uncompressed AVI 1.0 / OpenDML 2.0 reader/writer, CFITSIO 4.7.0 (32-bit float FITS stacks & stills), Qt PNG previews |
| Cameras | Optional per-family vendor SDK adapters (`cameras/`) behind `CameraFamilyPanel` |
| Mount | Late-bound Windows COM against installed ASCOM Platform (`SELENEWATCH_WITH_ASCOM`); simulated mount for tests |
| Image & video processing | Plain C++ loops for real-time detection and feature lock; OpenCV 4.14.0 (Apache-2.0) for time-lapse demosaicing/alignment/sharpening and offline lunar plate solving; external LGPLv3 FFmpeg 9.0 for MP4 and GIF export |
| Collaboration server | Optional pure-Go `/v1` HTTP/JSON server (`server/`) with `modernc.org/sqlite` persistence (Feature-93) |

The processing core (`selenewatch_core`) links only `Qt6::Core` and `Qt6::Gui`, with no dependency on Qt Widgets or Qt Network, so it builds and tests without a window.

---

## 6. Prerequisites

1. **Visual Studio** with the **Desktop development with C++** workload and CMake support.
2. **Qt 6** built for your **MSVC 64-bit** toolchain, including **Qt Widgets** and **Qt Network** (do not use a MinGW Qt kit).
3. **Ninja** (supplied with Visual Studio or Qt Tools).
4. **OpenCV 4.14.0**, **CFITSIO 4.7.0**, and **FFmpeg 9.0 LGPL shared** (`SELENEWATCH_OPENCV_DIR`, `SELENEWATCH_CFITSIO_DIR`, `SELENEWATCH_FFMPEG_DIR`; see [Section 8](#8-camera-sdk-and-mount-build-options)).
5. **Optional camera SDKs** (kept outside the repository; see [Section 8](#8-camera-sdk-and-mount-build-options)). Without any camera SDK configured, SeleneWatch still builds and runs with the Synthetic source and SER/AVI recordings.
6. **Optional Go 1.27+ toolchain** (`SELENEWATCH_GO_ROOT`), required to build `SeleneWatchServer.exe`, `SeleneWatchTestNode.exe`, and run the `collab_server` Go conformance tests. With Python 3.10 or newer on the PC, CMake also registers `collab_python`, the tests of the [Python client](clients/python/README.md).
7. **Optional WiX Toolset 3** binaries (`bin\candle.exe`, `bin\light.exe`), required only to generate the `.msi` installer during release packaging.

---

## 7. Configuring and building

### Using CMake presets (Visual Studio or CLI)

[CMakePresets.json](CMakePresets.json) expects `QTDIR` in the environment, and [CMakeUserPresets.json](CMakeUserPresets.json) is tracked in Git as a reference setup providing:

- **Configure presets:** `Debug-x64` (`out/build/debug`) and `Release-x64` (`out/build/release`).
- **Build presets:** `Debug-x64`, `Release-x64`, and `Release-packages`.
- **Hidden helper presets:** `Qt-Default` (sets `QTDIR`), `Camera-SDKs` (sets all four `SELENEWATCH_*_SDK_DIR` paths), and `Release-Tools` (sets `SELENEWATCH_WIX_ROOT`).

On another machine, update those paths in `CMakeUserPresets.json` or remove `Camera-SDKs` and `Release-Tools` from the presets' `inherits` lists to build without external SDKs or WiX. Use the ignored `local environment.txt`, if present, for local paths and environment setup.

**In Visual Studio:**

1. Open the repository folder.
2. Select **Debug (x64)** (or **Release (x64)**) as the configure preset.
3. Configure, build, and run **SeleneWatch**.

**From a developer PowerShell** (with MSVC, Qt, CMake, and Ninja on `PATH`):

```powershell
cmake --preset Debug-x64
cmake --build --preset Debug-x64
.\out\build\debug\SeleneWatch.exe
```

When launching the non-packaged `SeleneWatch.exe` outside the IDE, ensure `%QTDIR%\bin` is on `PATH` and `QT_PLUGIN_PATH` points to `%QTDIR%\plugins`.

### Standalone CLI configuration (without presets)

You can configure any subset of options in a separate build directory. For a ZWO-only Release build on Windows x64, replace the directory placeholders with your local paths.

```powershell
cmake -S . -B out/build/zwo-release -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH="$env:QTDIR" -DSELENEWATCH_ZWO_SDK_DIR="<ZWO SDK directory>" `
  -DSELENEWATCH_OPENCV_DIR="<OpenCV build directory>" `
  -DSELENEWATCH_CFITSIO_DIR="<CFITSIO directory>" `
  -DSELENEWATCH_FFMPEG_DIR="<FFmpeg directory>"
cmake --build out/build/zwo-release
ctest --test-dir out/build/zwo-release --output-on-failure
.\out\build\zwo-release\SeleneWatch.exe
```

---

## 8. Camera SDK and mount build options

Camera SDKs stay outside the repository. Each adapter is enabled when its CMake cache variable is non-empty:

| CMake variable | Expected layout | Build & runtime behavior |
| --- | --- | --- |
| `SELENEWATCH_ZWO_SDK_DIR` | `include/ASICamera2.h`, `lib/x64/ASICamera2.lib`, `lib/x64/ASICamera2.dll`, `license.txt` | Links against the import library and copies `ASICamera2.dll` plus `licenses/ZWO-ASI-SDK.txt` into the build directory and release packages. |
| `SELENEWATCH_QHY_SDK_DIR` | `include/qhyccd.h` | Compiles against headers only; discovers and loads the user-installed x64 `qhyccd.dll` on demand at run time (`cameras/vendor_runtime`). |
| `SELENEWATCH_PLAYERONE_SDK_DIR` | `include/PlayerOneCamera.h` | Compiles against headers only; loads `PlayerOneCamera.dll` on demand (user choice, program folder, or N.I.N.A. / 64-bit SharpCap installs). |
| `SELENEWATCH_TOUPTEK_SDK_DIR` | `inc/toupcam.h` | Compiles against headers (`TOUPCAM_NOIMPORTS`); loads `toupcam.dll` on demand (user choice, program folder, or N.I.N.A. / 64-bit SharpCap / ToupTek ASCOM driver installs). |
| `SELENEWATCH_OPENCV_DIR` | `OpenCVConfig.cmake` (or `x64/vc16/lib/OpenCVConfig.cmake`), `x64/vc16/bin/opencv_world4140[d].dll` | Required for time-lapse demosaicing, phase-correlation/ECC alignment, stacking, and sharpening; copies the runtime DLL into build and release outputs. |
| `SELENEWATCH_CFITSIO_DIR` | `include/fitsio.h`, `lib/cmake/cfitsio/cfitsioConfig.cmake`, `bin/cfitsio.dll` | Required for 32-bit float FITS reading/writing (`CFITSIO::cfitsio`); copies `cfitsio.dll` into build and release outputs. |
| `SELENEWATCH_FFMPEG_DIR` | `bin/ffmpeg.exe` + LGPL shared DLLs, `LICENSE.txt` | Bundles external LGPLv3 `ffmpeg.exe` + shared DLLs for time-lapse MP4 (`libopenh264`) and GIF export. |
| `SELENEWATCH_WITH_ASCOM` | Boolean (default `ON` on Windows) | Links `ole32` and `oleaut32` for late-bound COM against the installed ASCOM Platform. Requires no ASCOM SDK at build time. |
| `SELENEWATCH_GO_ROOT` | Folder holding `bin/go.exe` (also checks `$ENV{GOROOT}/bin` and `C:/dev/tools/go/bin`) | Builds pure-Go `SeleneWatchServer.exe` (shipped in Release packages with `licenses/Go-and-sqlite-LICENSE.txt`) and local dev tool `SeleneWatchTestNode.exe`, both also with the `SeleneWatch` target alone, and registers `collab_server` and `go_notices` in CTest. Without Go, set `SELENEWATCH_PACKAGE_WITHOUT_SERVER` to `ON` to make packages; the package check refuses them otherwise, because such a release cannot host a group watch. |
| `SELENEWATCH_WIX_ROOT` | Folder holding `bin/candle.exe` | Enables `.msi` generation in Release packaging (also reads `$ENV{WIX}`). Without it, packaging creates only the `.zip`. |

See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for the license analysis explaining why `ASICamera2.dll` ships with builds while QHY, Player One, and ToupTek DLLs remain user-installed runtimes.

---

## 9. Running tests and manual probes

### Capture state and cancellation

`Session::resetCapture` clears capture history together with the lunar stabilizer, star tracker and registration clock. Use it at stream, camera, watch and time-lapse boundaries. Detector-only changes during tracking keep their own reset path.

`AutoTuneWatch` records the active request ID under the same lock as the pending request and published status. Cancellation before the first frame clears busy immediately. Only the source thread releases an active measurement. Progress, completion and flash requests must still belong to the current ID. The noise measurement (Feature-109) copies the live detector and runs the copy at K 6 without the enhanced checks. Live it uses at most half of the processing time and skips frames; offline it uses every frame. Its memory allowance includes the glare map when the ceiling and margin are both enabled, and it does not start when the RAM ceiling leaves no room.

With the ToupTek SDK enabled, the `touptek` suite loads a test-only DLL by explicit path to exercise orientation failure after a successful open. The next open checks that the real adapter closed the handle exactly once. The test DLL is excluded from installation.

### Time-lapse capture and processing

`RawBurstFrame` is the only burst input. The source scores a sampled region, using green sites on Bayer sensors. The stacker converts selected raw crops to linear floats, debayers with the original sensor phase and stacks at fixed or aligned coordinates.

The burst collector scores and plans the padded region before allocating crop storage. It reserves the full replacement while the old entry is still charged. Optional raw SER copies own their pixels and leave camera buffers available. The sky time-lapse holds up to two queued source references and one in progress. A video allocation failure leaves PNGs and their journal active.

### Sampling and frame measurements

**Get ready (Feature-131).** [flash_ready](src/ui/flash_ready.h) judges the eight steps from a plain struct of facts, so every rule can be tested without a window. [FlashReadyDialog](src/ui/flash_ready_dialog.cpp) only shows the result and says which button was pressed. [mainwindow_ready.cpp](src/ui/mainwindow_ready.cpp) gathers the facts twice a second from what the window holds already, and each button does what a control elsewhere does. It keeps two results that the panels forget: the brightness of the drawn area and the noise level, each with the exposure and the gain of that moment, so that the list can say **measure again**. `resetMeasurements()` clears both. Nothing is measured for the list, and nothing is saved.

**Asteroid occultations (Feature-144).** [OccultationWatch](src/ui/occultation_watch.h) holds one run together: the star, its mark, the recording in Preview, the comparisons of the clock and the files. It goes on while its window is closed, and `locked()` keeps the mode and the schedule from being changed under it. While its recording waits, nothing else may record or move the telescope: `Session::requestRecording` refuses, and the buttons are switched off. A solved picture is forgotten when the frames come from another camera, or from drawn stars instead of real ones. [StarWatch](src/session/star_watch.h) follows the star on a thread of its own and takes the newest frame only. It uses [star_finder](src/sky/star_finder.h): the name is decided once, on the solved picture, and after that the *other* stars of each frame say where the star is, so the mark holds while the star is gone. [occultation_steps](src/ui/occultation_steps.h) judges the seven steps from a plain struct of facts, as **Get ready** does, and [OccultationDialog](src/ui/occultation_dialog.h) only shows them. [mainwindow_occultation.cpp](src/ui/mainwindow_occultation.cpp) gathers the facts twice a second and does what a button asks. While the window is open or the recording is switched on, guiding is offered with every watch, on a star that `guideStar` chooses, and `Guider::allowFastPulses` lifts the limit of the pulse speed, which protects the searches of Monitoring. The writer thread saves the text and the pictures ([occultation_note](src/recording/occultation_note.h)) before it reports the end of the recording. `SimulatedSky::occult` hides one drawn star for a while, exactly to the part of an exposure. The suite `occultation` records a drawn event with ASTAP's stars and looks for the drop in the video; without ASTAP this one test is skipped. `SELENEWATCH_SIMULATED_PICTURES=<folder>` saves pictures of the window and of the marked star.

**Feature-73.** The preview Measure tool lives in `mainwindow_measure.cpp` and `measure_panel.cpp`. It rasterizes a rectangle or polygon with `DetectionMask::fill` into a separate selection. At most one histogram job at a time reads an immutable frame, with a 250 ms refresh interval. It counts all native samples, including Bayer values. Stale results are discarded when the area or source changes. The Seeing tab reuses the limb worker and `Session::setPointWidth`. Desktop camera tuning and K suggestions were retired. Batch and CLI K tuning still use the detector.

**Focusing a wide lens (Feature-147).** Three parts, each testable without the next. [star_focus](src/sky/star_focus.h) measures the width of a star with a Gaussian window that takes the size of the star step by step, and finds the stars that are good for it. [FocusGuide](src/sky/focus_guide.h) decides: which exposure to try, which star to take, when readings agree and what they mean. It has no thread, window or camera. [FocusRun](src/ui/focus_run.h) brings it the newest frame through one worker and asks the Session for the exposure, and [FocusTab](src/ui/focus_tab.h) only shows. [mainwindow_focus.cpp](src/ui/mainwindow_focus.cpp) says when it may be used and ends it when that is over. The exposure is a loan: `Session::borrowExposure` and `returnExposure` use the same mechanism as the second exposure of a planet's time-lapse, so `restoreExposure` asks the camera until it has the observer's value again. A recording that is to begin ends the loan and waits for it, and a live edit by hand calls `keepExposure`. The guide sets the exposure once for a star (`fitExposure`), before the first width counts. Widths are compared only within one exposure, so a change by hand starts them anew. An overexposed star stays usable, because its smallest width is still at the best focus. Hot pixels are taken out only to find a star. They are never taken out to measure or follow one, because a very sharp star would vanish too. `SELENEWATCH_FOCUS_PRACTICE=<folder>` keeps the drawn practice recording of `star_focus`, `SELENEWATCH_FOCUS_CLIPS=<folder of clips>` runs the search on saved clips, which are only read, and `SELENEWATCH_FOCUS_PICTURES=<folder>` saves pictures of the tab from `focus_ui`.

Sampled brightness, temporal noise, clip overviews and detection use `sampleGrid` to cover Bayer phases. A masked pick can be replaced inside the same cell. A small selected area keeps every eligible pixel. The overview uses its configured floor for an empty grid. A fractional flash fit rejects any contributing reference pixel in the glare margin. Spot checks require a complete trigger frame and stop at a layout change or gap.

### Monitoring folders and nightly reports

Before arming Monitoring, the context thread reserves a watch directory with `createUniqueOutputFolder`, the same helper the recorder uses. It releases the request lock during disk access so Preview can continue. The source checks for a camera edit at the next frame or idle checkpoint before using the prepared path. A cancelled request releases only an empty directory. A camera restart within a watch reuses its folder. The sky time-lapse writer creates its subfolder as its first queued job. Failure there stops only the optional time-lapse output. A terminal frame or journal failure drains pending frames without writing them and keeps the finish request. If a PNG was saved before its journal entry failed, the problem record preserves the entry and the writer leaves the PNG in place.

The event writer puts journals at its root and clip folders under the clips directory. The recorder uses the watch's recordings directory during Monitoring and the output root's recordings directory during Preview. Report finalization follows both writers' queued work. Monitoring boundaries in session.txt use host UTC, with elapsed time measured on the steady clock. Candidate timestamps use source UTC, including during replay. Undated trigger and frame records use `unknown` with `relative_s`, and `timing_estimated=yes` when the fallback rate was used. `Frame::intervalTime()` selects live monotonic time or replay cadence for elapsed work. Monitoring records `utc_clock_step` when consecutive live UTC readings differ from monotonic elapsed time by at least 100 ms.

`Session::finishingWork()` reads the recording, clip and report queues, sky time-lapse, and outstanding solve work after capture ends. The window disables capture starts while work remains, and `MainWindow::showClosingSession` says what it is ([Feature-137](implemented%20features.md#feature-137--closing-a-watch-and-coordinates-after-a-cloud)). The report of a watch that ends (`closeWatch`) is written after the open solves of its clips. A report written again later does not wait, because clips of a running watch would wait behind it in the writer. `EventWriter::shutdown` cancels open solves before it writes what is left. Source notifications check their acquisition generation, and clip results carry the originating run identity. Camera adapters check `cameraSettingsEditable()` before applying queued live controls. The session keeps a pending recording request through an already applied edit's settling period.

The Session associates a scheduled recording with the schedule revision it started from. An explicit recording stop or a writer failure clears that revision. A replacement schedule may have arrived while the old recording was still running or finishing.

Feature-75 carries `patch_track` on automatic patch triggers, including continuations whose trigger frame belongs to the preceding Sky clip. Track numbers survive detector resets. Patch centres account for reference recentring. Subtract `sensor_offset` from trigger box centres for motion fits only, keeping sensor positions for crops and spot measurements. Earlier clips use their recorded shift when locked, and the frame and peak identify the track. A missing expected track cannot establish a Brief classification.

Feature-79 tests the trigger and neighbouring frames against the same signed 5 × 5 sum threshold. The trigger records the positive sum, net sum, threshold and availability of adjacent frames. A failed trigger-frame check leaves zero confirmed frames and no local label. A one-frame sensor-hit assessment needs both adjacent frames. Feature-92: only the spot's shape makes a sensor hit (sharper than the `SharpnessLimit`, or a streak); another spot on the frame and `pixel_fired_before` are facts, and the repeat no longer blocks Strong. Strong also needs the brightest lit frame within `kMaxRisingFrames` (1) of the first. Without a point width the limit is the diffraction limit, or `kNarrowestPointPixels` (1 px, 58 % in one pixel), so sharpness is always tested on a mono clip; `point_width:` records the limit either way. `spot_saturated_px` counts 5 × 5 box pixels at full scale on the trigger frame, a fact only. `EventCapture` starts the next Moon clip with a new flash first seen on the frame that fills the open clip (`fullReason`), instead of leaving it as that clip's last frame and repeating it as a continuation.

For Moon flashes, `ClipDescription::onMovingTrack` indexes the input triggers in their original order. A retained point must fit both the line and the position predicted at its time within max(3 px, 5% of track length). For a followed patch, match the triggering frame and sensor peak as well. The writer saves `spot_label=moving_track` for matches and keeps all local measurements. The report checks both the clip and the combined event, including older clips with enough positions. It uses the resulting label for badges, filters and ranking. An overview run alone supplies no trigger membership.

To regenerate a report without starting acquisition, run `SeleneWatch.exe --nightly-report "<watch folder>"` with the usual Qt runtime. The generator reads the journal and sidecars and atomically replaces report.html. Legacy clips can be grouped under clips with their original candidates.txt at the watch root. Missing stop times appear as unknown coverage. It groups each clip again from `event.txt` with `recording/clip_groups` (Feature-46), the code the overview uses when the clip is written, from the triggers and the `patch:` lines that record what the detector followed (Feature-75; clips without them fall back to the overview's run on the `overview:` line), and puts consecutive clips of one event together. [Report generator](src/recording/nightly_report.cpp); the shared finding-card pieces and clip grouping live in [report_cards](src/recording/report_cards.cpp) (Feature-86). Its **Open SER** and **Show in folder** links become `selenewatch:` links, which Windows hands to `SeleneWatch.exe --open-link "<link>"`: it checks the file with `recording/report_links` (known types, inside a watch folder), opens it with its program or in Explorer, and exits. Feature-89 adds `selenewatch:view` for SER files: the same `--open-link` entry point opens `ClipViewerDialog` instead, without starting the main window. The program registers that link for the current user at each start, except under `SELENEWATCH_SETTINGS_NAME`.

Feature-86 gives every report type one top-level page with the same event card (nightly report for Moon flashes, shadows, Sky and the transit watch; CLI `batch_report.html`), with a findings index before the cards. Feature-88 makes the card compact (the whole overview, facts, tags, one summary line, **Event details ↗** and the clip's links) and moves the evidence to one page per event, `events/event-NNNN.html` in the watch folder, numbered in time order, with Previous and Next in the gallery's order (`galleryBlocks` in [report_cards](src/recording/report_cards.cpp)). `writeEventPages` rewrites every page with the report and removes pages of events that are gone. Display copies are derived JPEGs written at report time under `thumbs/`: `<clip>__<stem>.jpg` (longest side 320 px, under 60 KB) for the Pictures thumbnails, `<clip>__00_overview_card.jpg` (640 px) for the card, and `<clip>__flash-N_page.jpg` (720 px) with `<clip>__flash-N.json`, the Flash Analysis numbers for the event page, both remade when the page changes (cache version `kDigestVersion = 3`). All links to another page or file, including `selenewatch:` links and Flash Analysis back links, carry `target="_blank" rel="noopener"`; only in-page `#` anchors and the event pages' navigation bars stay in the tab. The batch report embeds each recording's cards when its watch folder has clips, shows scan-only candidate rows per recording, and keeps `recording-reports/*.html` only as a compact details page; the duplicate global candidate table is gone. Report tests cover thumbnails and links in `manual_capture`, `cli`, `sky_extras` and the JS state hash.

### Automated suite (`CTest`)

With Qt's `bin` directory on `PATH` and `QT_PLUGIN_PATH` set:

```powershell
ctest --test-dir out/build/debug --output-on-failure
```

- [CMakeLists.txt](CMakeLists.txt) registers 62 CTest suites covering source dependency directions (`dependency_rules`), saved watch settings (`watch_settings`), core/session/ring/memory (`core`, `display_capture`, `manual_capture`, `session_record`), file formats (`ser`), detection (`detection`, `faint_flashes`, `overview`, `sky`, `darkening`, `sky_extras`, `registration`, `auto_tune`), sky setup (`plate_solve`, `horizon`, `polar_alignment`), time-lapse and AVI/GIF export (`timelapse`), a planet's two exposures from the camera to the joined picture (`two_exposures`), tile alignment, alignment points and processed folders (`alignment`), the Moon's distance and size in the reports (`moon_report`), guiding and simulator turns (`guiding`, `setup_turn`), slews to the Moon, the planets and a star (`goto`), the list of preparations (`flash_ready`), the names of stars and what the catalogues answer (`star_lookup`), the stars of a frame, the mark and the guide star (`star_finder`), the width of a star and the advice while a lens is turned (`star_focus`), the same in the window with the exposure that is borrowed and given back (`focus_ui`), the window, the run and the video of an occultation (`occultation`), Lunar Atlas (`lunar_atlas`), camera boundaries and runtime discovery (`zwo`, `qhy`, `playerone`, `touptek`, `vendor_runtime`, `camera_probe`), GUI widgets and DPI scaling (`preview`, `preview_scaled_125`, `preview_scaled_150`, `ui`), startup release check (`release_check`), phone status page (`remote`; listens on loopback only, so no firewall asks), the simulated camera with its Moon and its guiding (`simulated_camera`), its stars and where a crooked mount looks (`simulated_stars`), the same in the window (`simulated_sky_ui`), the commands of the observer's agent in the real window through the real pipe (`agent`), offline CLI scanner (`cli`), and collaborative lunar flash watching (`collab`, the frames kept for a partner's flash and the search in them in `collab_recover`, what the My Station tab shows in `collab_station`, late and invalid server answers in `collab_client`, the end of a group watch, partner checks and test flashes in `collab_end_*`, and, when Go is configured, the `collab_server` Go conformance tests and `go_notices`: a licence notice for every Go module in the server).
- Feature-55 writes an offline read-only light curve and CSV export page (`flash-<n>.html`) per localized lunar flash trigger after the SER closes. The event writer measures native channel samples with a sigma-clipped annulus background, separates aperture and annulus ceiling flags, embeds an aligned stretched clip stack (CLAHE + glare-flattened JPEGs) and runs the bundled offline local lunar solver (`display/local_lunar_solver`, NASA LRO/LOLA nearside maps) when applicable, while retaining optional client-side SkySolver fallback (`skysolver.app/api/v1/solve/moon`) with scale-mismatch checking and crater overlay verification, streams the measurements into the embedded HTML template, and records errors in the clip metadata. Feature-88 moved the light curve and its headline numbers (baseline, excess and its noise, the 3σ range, peak, integrated excess and the flags) from the page's script to [flash_light_curve](src/recording/flash_light_curve.cpp): the writer stores them per channel under `photometry` in the page's data, the page only shows them and builds the CSV files from them, and the report reads them, or works them out with the same function for a Flash Analysis page saved before. The sums keep the order the page's script used, so the CSV files are unchanged. The nightly report links available pages in numeric trigger order. The manual capture suite checks injected counts, embedded solve stacks, hot-pixel clipping and separate ceiling flags, multi-trigger baselines, provenance fields, Mono16 alignment, Bayer and RGB channels, frame gaps and test marks.
- `manual_capture` checks that a Moon time-lapse saves a transit in an idle gap, delays the next burst for its clip, and finishes an open clip at Stop, and includes it in the Feature-37 nightly transit report. The report counts the intervals watched between bursts. The suite also checks that ending before the first burst produces an empty report. `timelapse` covers grace expiry and cadence. `ui` covers live Preview watch changes, settings, and the Moon-only transit controls.
- Camera tests run against deterministic boundary implementations (`FakeZwoApi`, `FakeQhyApi`, `FakePlayerOneApi`, `FakeToupTekApi`) and never open physical hardware.
- Feature-54 runs the live sky tracker and detector against simulated fixed-tripod streams in `sky`. The cases vary image scale and seeing, on mono and raw RGGB frames, and report the registration error against the known motion. They check continued detection, loss, coasting through a brief loss and recovery, a camera-fixed mask, sky that comes into view learning before it triggers, and three minutes with and without a slowly turning field. The brightness follower meters the unmasked portion of the original exposure.
- Window and offscreen rendering tests set `QT_QPA_PLATFORM=offscreen` and isolate QSettings under a test namespace.
- CTest invokes Qt Test targets with `-o -,tap` so test output reaches stdout on Windows even when launched without an attached console.
- **Optional real archive data (`test_data/`, gitignored):** Placing real `.avi` / `.ser` recordings and matching FireCapture `.txt` logs (`Moon_221449.avi`, `Mars_222831.avi`, `Moon_171311.ser`) into `test_data/` at the repository root enables `TimelapseTest::realArchiveRecordingsIfPresent()`; when `test_data/` is absent, the test skips cleanly via `QSKIP`.
- **Real Windows GUI end-to-end test (`tests/gui_e2e_test.ps1`):** Launches the real built `out\build\release\SeleneWatch.exe` visibly on Windows using Windows UI Automation with isolated settings (`SELENEWATCH_SETTINGS_NAME=SeleneWatchGuiE2ETest`) and a temporary output folder. It exercises Moon Preview, profile saving, bright and darkening clips, Sky area measurements and clips, Fixed camera capture, processing and video rebuild, Moon time-lapse on a real lunar AVI, and a group watch on this PC with the simulated stations of the Test Lab (join, a bright and a faint flash, the highlights and history of **My Station**, and leaving the group; then joining again, monitoring in the group, removing a station and **Close Group** with both reports and the group's section in the nightly report). At the end it lets an agent in with the simulated camera: the warning, the copied text, `SeleneWatchCli live` with a trial, and **Stop agent**. It puts back the text that was on your clipboard, but not a picture. It checks that **Open Report** can be used, but does not press it, because that opens a page in your browser; `collab_end_observer` tests what it opens. It saves verification screenshots to `out\gui-e2e\`.

#### Flash170201 replay regression

Download **Additional file 4** from the paper by Masahisa Yanagisawa and Fumihiro Kakinuma and extract `Flash170201.ser` into the repository's ignored `test_data/` directory. Leave the dark frames and comparison stars in the archive. The recording contains a lunar flash candidate documented at zero-based frame 50. [Paper and supplementary files](https://link.springer.com/article/10.1186/s40623-022-01575-9)

Run `python tools/prepare_flash170201_replay.py` to prepare `test_data/Flash170201_replay_20s.ser`. The helper verifies the original, preserves its pixels and frame order and adds 24 copies of its first 40 frames in a separate file marked as test data. Including the first pass through those frames, the replay has 20.30 seconds of prelude at the nominal 49.26 fps recorded in the source header. The source has no frame timestamp trailer.

The `cli` suite checks each file when present. The original is too short to measure its noise: it is scanned with K 5 as set, without warm-up, to reach frames 50 and 51. The padded replay uses 12-second auto-tune and normal warm-up. It must choose K=5 and trigger on frames 1010 and 1011. Both scans set the 49.26 fps fallback rate and turn off the brightness ceiling for this crop. Each scan must save one clip and an evidence report in a temporary directory. The padded clip must carry the test-source mark. Missing fixtures are reported as skipped. The regression uses local files only.

#### Moon watch replay of 13 December 2026

Nine clips from the maintainer's own Moon watch, under `test_data/moon-20261213/` with each clip's `event.txt`: two satellite crossings, a strong dark-side point, two quiet dark-side backgrounds and four clips of shimmer at the crescent's edge and horns. The [fixture notes](docs/moon-replay-20261213.md) list them with their settings and SHA-256 prefixes. They are local only: `event.txt` names the observer and the site.

`CliTests::moon20261213Replay` scans each clip in full mode with the K and ceiling live when it was recorded and checks the candidate count, the Moving group and speed of the crossings, the position of the dark-side point and that shimmer is never Moving and never labelled strong. The horn clip is a known exception, marked as an expected failure. Replay the clips as recorded: 5 s of lead covers the 2.05 s warm-up, and a looped lead adds false triggers when it contains a guide pulse. The test takes about 3.5 minutes in Debug and skips clips that are absent. `tools/flash_bench/moon-20261213.json` injects dark-side spots into the background clips.

#### Extended NASA and NELIOTA detector recordings

The NELIOTA recordings (`test_data/neliota/FDS_moon_1.avi` and `FDS_moon_2.avi`) are credited in the README's Acknowledgements. NELIOTA's terms allow personal, non-commercial use with a direct reference to the site, and forbid redistributing the material or publishing works derived from it without prior written permission. Keep the videos and the extended SERs made from them local: do not commit them, and do not put their frames or overviews in the documentation or on the website unless NELIOTA has agreed in writing.

The [detector baseline](docs/detector-baseline.md) describes the replay settings and the Phase 2 comparison. For the extended files use `tools/flash_bench/nasa.json` on all four SERs. Check the original short AVI separately because the extended NELIOTA lead-in omits the original lock interruption.

Automatic feature tracking keeps a second non-overlapping template from the same reference when available. It shares the anchor, recentering and refresh. Only a failed or implausible primary match prompts the second search. Both use the same quality and displacement limits. Explicit guiding boxes and disk tracking retain their existing paths.

Detector noise, auto-tune area noise and sky exposure use a deterministic two-dimensional sample grid with alternating Bayer positions. The detector skips masked interpolation footprints in both measurement and learning. The reference age map also tracks unseen points behind a lunar mask. Rearming clears compact and frame-wide episodes while retaining the learned background.

At sparse overflow the detector counts pixels in up to 16 × 16 tiles. It skips the densest tiles until the retained pixels fit the original budget and discards components touching omitted pixels. Full-frame triggers retain their separate count. Ordinary CLI results record `limited_frames`. The two limb paths share a budget of 32 fits per frame. Candidate records carry `limb_unchecked` and `patch_search_limited` when applicable.

With the NASA impact SER and `neliota/FDS_moon_2.avi` present under `test_data/`, run `python tools/extend_detector_recordings.py`. It creates background and single-original-flash variants under `test_data/extended/`; `manifest.json` records source frames, event locations, cadence, synthetic timestamps, hashes and pixel-verification results. The generated SER files remain local and are not committed. The original short NELIOTA AVI remains untouched as a separate regression case. The generator refuses to replace existing outputs.

#### Earthshine crescent with glare (Feature-74)

The source is one image series from an earthshine telescope, credited in the README's Acknowledgements. The file used is `2456045.7861532MOON_B_AIR.fits.gz`:
- 100 frames, 512 × 512, from an Andor DU897 camera, B filter;
- exposures of 0.117 s, one every 0.42 s, starting 2012-04-27 20:50:22 UTC.

The telescope records the sunlit crescent and the earthshine in the same frame, with the crescent's scattered light spreading into the sky. In the original frames:
- the sky sits at the camera's bias, 396 counts;
- the earthshine is about 3 counts above it;
- the crescent reaches 44,048 counts;
- no pixel is at 0 or saturated.

`test_data/earthshine_crescent_glare.ser` is a 16-bit SER made from these frames for testing. It is not an observing recording:
- the levels are stretched so the earthshine sits at about 4–5 % of full scale and the crescent saturates, which clips the sky to 0;
- the frames are replayed at 30 fps (33 ms apart), starting at the original UTC;
- the stretch is not scripted in this repository.

`auto_tune` (`aRealCrescentsGlareHaloIsLeftOut`) and `ui` (`measureOnARealCrescentShowsTheEarthshineHistogram`) use it when present and skip otherwise.

### Which tests to run, and when

One command runs them all, one after the other, and ends with one table (about 18 minutes; measured on the maintainer's PC). Start it from the developer PowerShell:

```powershell
tests\regression_test.ps1                     # build, ctest, the desktop test and five group watches
tests\regression_test.ps1 -Only seven,wrong   # only these: build, tests, desktop, three, seven, wrong, real, python
```

- **Result:** `REGRESSION TEST PASSED` and exit code 0. 1: a part failed. 2: nothing failed, but the PC was too busy for a group watch, so that part is *not valid* and must run again. 3: not started, for example because SeleneWatch is running.
- **A failed part** shows its first failed checks at once. Its whole log, the screenshots and `summary.txt` are in `out\regression\<time>\`; the pages of the group watches are named in the table.
- **`real`** needs two recordings that are not in the repository (see [below](#the-group-watch-scenario)), and **`python`** needs Python 3.10 or newer. Without them they say *not here*, which is no failure.
- **Keep your hands off** the mouse and the keyboard while `desktop` runs, about a minute and a half.
- **To add a test**, add it to one of the parts. A new part is one line in `$allParts` and one in the `switch`.

There are two levels of GUI testing:

| Level | What it is | Runs | When |
| --- | --- | --- | --- |
| **Offscreen UI suite** (`ui`, `preview` in CTest) | Qt Test drives the real `MainWindow`, docks and dialogs without showing them (`QT_QPA_PLATFORM=offscreen`): saved settings, confirmations (raw SER), closing during a time-lapse, processing and export, profiles, zoom, Moon/Sky clips written on disk | Every `ctest` run, and `packaging\make_release.ps1` | After every change |
| **Real Windows GUI E2E** (`tests/gui_e2e_test.ps1`) | The built Release `SeleneWatch.exe` on the real desktop, driven through Windows UI Automation | By hand; takes a few minutes and opens a visible window (do not use the mouse or keyboard while it runs) | **After every significant change** (especially to the window, docks, dialogs, threads, tracking, time-lapse or packaging) and **before every release** |

```powershell
cmake --build --preset Release-x64
# Add -SkipRealData when test_data\Moon_221449.avi is not present.
powershell -ExecutionPolicy Bypass -File tests\gui_e2e_test.ps1
```

The E2E script prints `GUI E2E TEST PASSED` and leaves screenshots in `out\gui-e2e\`, or in the log folder of `regression_test.ps1`; look at them, because a screenshot can show a layout problem that no assertion checks. Its settings and output folder are temporary, so your own settings are not touched.

### The simulated camera and the agent

These suites (`simulated_camera`, `simulated_stars`, `simulated_sky_ui`, `agent`) run without hardware. With ASTAP and its database D50 in `%ProgramFiles%\astap`, `simulated_stars` also lets ASTAP solve seven drawn star fields; without them it says so and skips that test. Some tests do more when a variable is set:

| Variable | What it does |
| --- | --- |
| `SELENEWATCH_TEST_ASCOM_SIM=<ProgID>` | `simulated_camera` also calibrates and guides with this ASCOM simulator. Switch its tracking on, set its guide rate to 10″ per second and point it away from the pole first: a practised polar alignment leaves it there, and a pulse in right ascension then moves almost nothing. With tracking on, and pointing above the horizon, `simulated_stars` and `simulated_sky_ui` follow it as well: the window solves the field and compares it with the simulator's position. `simulated_sky_ui` also practises whole polar alignments, slews to the Moon and a whole occultation in the real windows, and STOP, clouds and a lost connection. `setup_turn` sends single slews. The practice takes ten minutes. It gives the simulator an invented place, and its own back at the end |
| `SELENEWATCH_TEST_GUIDE_SECONDS=600` | Guides this long instead of 20 seconds. Set `QTEST_FUNCTION_TIMEOUT=900000` too, because Qt Test ends a test after five minutes |
| `SELENEWATCH_SIMULATED_PICTURES=<folder>` | Saves what the simulated camera draws, the stars as well, the windows of a practised polar alignment, and the window and the marked star of an occultation |
| `SELENEWATCH_AGENT_PICTURES=<folder>` | `agent` saves pictures of the window |
| `SELENEWATCH_READY_PICTURES=<folder>` | `flash_ready` saves pictures of **Get ready** |
| `SELENEWATCH_AGENT_HOLD=<seconds>` | `SeleneWatchAgentTests holdsAWindowForAnAgent` opens a window with the simulated camera and a bad start, and writes the copied text to `SELENEWATCH_AGENT_PROMPT`. Give that text to an agent and let it work. The other variables are explained above that test |

**The simulated stars calculate the sky by themselves** (`simulation/star_direction`), although `sky/polar_alignment` has the same formulas. That is on purpose: with shared formulas, an error in them would cancel itself out in every simulated polar alignment. Both are compared with positions from ERFA. Do not merge them.

**After a change of a live command, do the work again as an agent that has only the text.** Any place where it must guess is a gap in the command, its answer or the text.

### Manual CLI probes

Treat original archive recordings as read-only inputs. Write probe output to a scratch directory. The ignored `local environment.txt` can hold paths to recordings on your machine.

These targets are built alongside the application and are never executed by CTest:

| Target | Purpose | Docs / notes |
| --- | --- | --- |
| `SeleneWatchProbe` | Runs detection, rearming, overview, darkening, lock, registration, and ASCOM/simulated guiding against explicit recordings or synthetic loops (`guide-sim`, `ascom`, etc.). `iss INPUT OUTPUT.json LENGTH[,LENGTH...]` counts ISS crossings at their real speed with the shadows watch's two-frame default and with a one-frame trigger (Feature-48). `inject-clip INPUT OUTPUT_ROOT CONFIG.json` plays a recording through the application's own Monitoring path with one marked test signal, for documentation pictures of test data. `flash-bench INPUT OUTPUT.json PLAN.json [--matched SCORE \| --enhanced SCORE]` compares independent flash injections with a continuous control. `--matched` measures [offline flash fits](docs/matched-flashes.md) without changing capture decisions. `--enhanced` runs the integrated detector with reference protection and confirmation. `faint-search [--draw] [--score S] [--width PX] [--ignore SHARE] RECORDING...` runs the [faint search](docs/fainter-live-detection.md) (Feature-100) over recordings, prints what it finds and the time per frame. `--draw` draws flashes of known height and width into private copies first, and counts how many are found. `camera-load OUTPUT CAMERA [--monitoring] [--live] [--raw16]` prints how long SeleneWatch works on each frame of a simulated camera (`ASI120` to `ASI2600`) and how many are lost (Feature-130). The frames are drawn beforehand, or meanwhile with `--live`. Measure on a quiet computer. `star-drift INPUT OUTPUT.json [STARS_DRIFT [FRAME_LIMIT]] [--slow]` runs Fast or Slow Sky with drift compensation off and on. A drift speed adds synthetic stars and trails to the input in memory. | Use explicit paths. See the [detector baseline and replay plans](docs/detector-baseline.md). |
| `SeleneWatchCameraProbe` | ZWO hardware inspection, bench capture, and unattended soak testing (`inspect`, `bench`, `soak`). | [docs/camera-soak.md](docs/camera-soak.md), [docs/zwo-validation.md](docs/zwo-validation.md) |
| `SeleneWatchQhyProbe` | QHY runtime version check, inspection, and bench/soak tool (`version`, `inspect`, `bench`, `soak`). | [docs/qhy-development.md](docs/qhy-development.md) |
| `SeleneWatchRuntimeProbe` | Checks dynamic runtime discovery/version without opening a camera: `SeleneWatchRuntimeProbe qhy\|playerone\|touptek [DLL]`. | Used to verify QHY, Player One, and ToupTek runtime DLL loading. |
| `SeleneWatchFlashReplay` | Rebuilds the **Flash Analysis** pages (`flash-N.html`) of a saved Moon watch from each clip's own `event.ser` and `event.txt` with the current `writeFlashPhotometry`, including the neighbour-light evidence and the lunar solve: `SeleneWatchFlashReplay <watch-folder> [--clip <name>]...`. It reads the SER and metadata only and replaces the selected clips' pages, so back up old ones first. Like the live capture, it writes a Flash Analysis only for a brightening trigger of a watch without darkening, and leaves other clips untouched. A one-off tool: it is not maintained and will be retired. | [Lunar flash evidence](#lunar-flash-evidence) |

---

### Lunar flash evidence

Feature-81 runs in `writeFlashPhotometry` after closing the SER. The earlier `checkSpot` still tests consecutive light in a fixed sensor box, shape, drift and glare. The second check in `flash_neighbours.cpp` estimates faint companions using a 3 px FWHM Gaussian at the trigger core. It fits native mono samples at offsets from `measureFrameShiftToReference`. The photometric measurement (fixed-sensor control background, noise, fitted amplitudes and support) keeps the Feature-81 definition. For the Flash Analysis display, Feature-90 aligns the control frames and the seven sequence frames to the trigger frame (bilinear sampling), builds an aligned per-pixel control median, and stores aligned background-removed residual tiles in `sequence[].tile`, `before`, `after` and `examples`, plus the seven aligned raw surface tiles in `surface` with a shared display range `surfaceLow`/`surfaceHigh` (0.5–99.5% of the six surrounding frames plus 5% padding). The trigger never enters the two three-frame averages. Any unreliable shift or displacement over 4 px switches the sequence to sensor coordinates without stacks or a confidence rating; controls that fail alignment fall back to zero shift.

Take up to 75 frames per side, stopping at an index gap or a layout change. Reserve offsets −6 through +6. Use at least 24 other samples for each pixel's median and subtract the local median residual in a 7–11 px ring. Estimate noise at the fixed sensor position from the larger of scaled MAD and clipped sample deviation. The background count is a local comparison, not a significance test across a night. The Flash Analysis page shows two titled rows with explanations (aligned background removed at one shared ±7σ scale, and aligned lunar surface at one shared range of the six surrounding frames), followed by the existing **Compare with the background** means and control tiles at the shared residual scale.

Only committed sheets contribute `flash_support_<n>` to `event.txt`, using the one-based analysis number. The report joins that support to the same trigger's verdict after the event track fit. High confidence requires a strong verdict at a pixel that had not fired before and +4σ aligned support on a complete non-test clip. The +2σ review threshold preserves sensor warnings. The report does not reread SERs. The `session_record` and `manual_capture` suites check alignment, stacking, gaps, unreliable measurements and mixed events.

For a watch saved by an earlier build, `SeleneWatchFlashReplay <watch-folder>` rebuilds the Flash Analysis pages from the clips' own `event.ser` and `event.txt` with the current photometry, so the pages match what today's build writes. The SER, `event.txt` and the other clip files are only read; back up the old `flash-*.html` pages first when they must be kept. Clips with no brightening trigger (darkening, wide or manual triggers only, or a watch with darkening on) are skipped, as the live capture writes no Flash Analysis for them. The tool is a one-off for watches saved before the current pages: it is not maintained, will be retired, and should not be extended.

**What a page and an overview show of a faint find (Feature-135).** `FaintFlashSearch` keeps the source index of each reading (`FaintFlash::lightFrames`), because a live watch can skip frames. `FaintFind::readings` carries those from two before the trigger to three after it, and `framesOfScore` names the frames of the score, or none when one of them is not known. `event.txt` has them as `faint_readings=<frame>:<σ>,…` with `faint_search_width_px`, and the page as `faint_search` in its data. `flash_review.html` shows them before the neighbour check can end with a reason, and matches them to the pictures by frame number. In `event_writer.cpp`, `featuredTrigger` chooses the one trigger that the caption, the crops, the baseline, the peak preview and the GIF are about: an automatic one first, otherwise the faint find with the highest score. `OverviewRequest::FaintSpot` tells `makeClipOverview` to take the crops at the find and not to look for a run of changed pixels: a faint find is below K, and the run would follow the bright edge of the drifting Moon. The suites `overview`, `faint_flashes` and `manual_capture` cover this.

**Clips and reports of the faint search (Feature-104, Feature-112, Feature-113, Feature-126).** The search has one switch, and its finds are treated like those of the live detection. Every find of `FaintFlashWatch` asks for a clip (`FaintFind`), 40 frames after the flash, and before its strip and its lines are written, so that a slow disk does not cost the clip (Feature-146). `Session::applySaveRequests` takes the requests on the source thread, and `EventCapture::saveFaint` answers (`FaintClipAnswer`):

| Answer | When | `faint.txt` |
| --- | --- | --- |
| Own | A clip begins from the ring, as long before and after the flash as any other | `clip id=… result=own` |
| Joined | The open clip has the frames, or begins a little later; it then goes on until the quiet tail after this flash | `result=joined` |
| Held | The live detection caught the same flash | `result=held` |
| Gone | The flash has left memory. The RAM ceiling is too small | `result=none reason=left_memory` |

- **Memory:** the ring keeps `FaintFlashWatch::kLookBack` frames more than the history (`FrameRingBuffer::setLookBack`), and a clip that ends waits as many frames before it is written, because a find can still belong to it. When the ceiling does not allow that, `Session::warnAboutFaintSearchMemory` says so in the window, in the report and in `session.txt`.
- **The trigger** is a `ClipTrigger` of kind `Faint` on the flash's brightest frame. `FaintFind::litBefore` leads back to its first lit frame, which is the time that a group gets. It is not counted as a trigger in the window or the report: a find has its own number.
- **The group** hears of it through `Session::Notifications::faintFlashFound` and `MainWindow::onFaintFlashFound`: at once with locked coordinates, otherwise a notice and then a report after the solve, as for a live detection. `FlashMoment` tells whether the live detection has already told of the same moment. `writeFlashPhotometry` puts the finds into `FlashSolveOutcome`; where both searches have a moment, the live detection's measure stands.
- **A partner's flash** that the group asked about (Feature-93) has one clip as well: `Session::useFaintClip` lets the clip of the search serve the group's event, with a `group_check` line in `session.txt`, and `Session::clipOfGroup` answers a find that a clip saved for the group already has.
- **Endings:** when Monitoring ends, `Session::finishClips` lets the search decide about its last frames first, and then ends the clip. It waits at most one second with a live camera, and until the search is done at the end of a recording. A find with fewer than `FaintFlashSearch::kLeastAfter` frames after it then has `endedAfter`: it is saved with a remark, and neither `MainWindow::onFaintFlashFound` nor `writeFlashPhotometry` gives it to a group. A group watch that ends waits for it too (`CollabRecoveryBridge::faintSearchDelay`, `CollabDialog::acceptsFlash`).
- **The report** ties list and events together by the find's number (`linkFaintFinds`), and folds away finds at the same place on the Moon (`ground_x`, `ground_y`).

The `faint_flashes`, `manual_capture`, `lunar_atlas` and `collab_end_*` suites and the scenario `three` cover this.

**Clips without video (Feature-106).** `videoLeftInRecording` in [event_writer](src/recording/event_writer.cpp) decides it for a clip: the setting `CaptureSettings::recordingClipVideo` is off and every frame of the clip is one of the played recording, unchanged and played once. `event.txt` then has `video_not_saved: first_frame=… last_frame=…`, which the report shows. Anything that needs the frames of a finished clip must cope with a missing `event.ser`.

**AVI export (Feature-94).** The viewer's **Export AVI…** calls `exportSerClipAvi` in [clip_avi](src/timelapse/clip_avi.cpp) on a worker with its own `SerReader`; `planClipAvi` decides the pixel conversion, rate and size for both the viewer's summary and the export. 8-bit mono, RGB and raw mosaics are copied; deeper samples and Bayer colour go through `toneMapFrameToImage` with gamma 1 and fixed levels. `AviWriter` in [avi_writer](src/recording/avi_writer.cpp) writes plain AVI 1.0 (`idx1`) while the file fits in one 1 GB RIFF part and OpenDML parts beyond it. Windows Media Foundation opens an 8-bit palette AVI but cannot render it (also FireCapture's and FFmpeg's), so grey is stored as 24-bit unless the observer chooses 8-bit. The AVI and its times CSV are `QSaveFile`s, so a cancelled export leaves nothing. To try a real recording, set `SELENEWATCH_AVI_SER` and `SELENEWATCH_AVI_OUT` (a scratch path) and run `SeleneWatchTimelapseTests aviExportOfARealRecordingIfGiven`; it compares every frame that should be identical.

**Flashes pre-solve & dark-side earthshine solver.** In **Flashes** (Preview or Monitoring) with **Stabilize detection against drift/shake** locked (even without mount guiding), **Determine Lunar Coordinates** stacks 120 stabilized frames off the frame path and solves them via the selected **Solver** (`Local only`, `Local -> SkySolver fallback`, or `SkySolver only`, stored in `flashes/lunarSolverMode`), keeping a live `LockedLunarSolve` that tracks cumulative drift and recomputes libration at flash onset. The **Overlay** toggle beside the button draws the fitted limb, 15° grid, and major landmarks over the Flashes preview. Inside `LocalLunarSolver` (`display/local_lunar_solver.cpp`), dark-side earthshine stacks mask saturated sunlit crescents, suppress vertical column striping on the solver copy only, flatten smooth glare, and fall back to curved dark-limb + maria matching when optics scale is missing or mismatched. While locked, Flash Analysis pages and immediate collaborative `report` messages use the locked coordinates directly without waiting for a post-clip solve; losing the stabilization falls back cleanly to post-clip solving. A solve belongs to one stabilization. When the camera is opened again (`startStream`, for Monitoring or changed settings) or a cloud breaks the lock, the window drops it and sets `flashesSolveAgain_` to `Wanted`. As soon as the stabilization is locked, it determines the coordinates anew; when the stack goes to the solver, the state is `Trying`. That is the one try: whatever comes of it, or when it is interrupted, nothing more happens by itself ([Feature-132](implemented%20features.md#feature-132--the-coordinates-stay-with-the-watch), [Feature-137](implemented%20features.md#feature-137--closing-a-watch-and-coordinates-after-a-cloud)). The nightly report works out the place of each flash from the Flash Analysis (`flashPlace` in `recording/report_cards.cpp`) in the same way as the page itself.

**Polar alignment rough-start & Measure stability fixes.** `PolarSequence` keeps the 1° arrival check against the mount's own commanded destination and hints View 2+ live solves from the solved sky (`nextPolarField`); its 8° comparison and the blind search on retry gave way to Feature-125. It hands `HorizonDialog`'s verified pole-home reading into `PolarSequenceDialog` so sidereal-drift acceptance survives planner dwell, pads horizon azimuth and altitude separately in `Horizon::opening`, and allows slow serial ASCOM preflight in `Guider::performSetupTurn`. In **Measure**, a completed limb seeing width and Measure area carry across the Preview → Monitoring live-camera reopen when frame layout and scale are unchanged, failed re-measurements keep the previous valid width, and `limbBoxProblem` enforces the 72 × 24 px minimum without deleting out-of-bounds saved boxes.

The offline report saves the selected view, open details and scroll position in the address hash (Feature-86; `#view=…&y=…&open=…`), so refresh and Back restore them offline. After changing the report script, load the report with a state hash, click a filter, an index row and a card's Play GIF, and reload. Check the highlighted button, visible cards, count, expanded details and scroll position. The `manual_capture` suite covers overlapping views, track sources and sensor warnings.

### Meteor filter

Feature-80 runs the [read-only classifier](src/recording/meteor_filter.cpp) after each new capture when **Only keep meteors** is ticked. The offline `--meteor-review` gallery that replayed the classifier on a past night was removed in Feature-88: the live filter is the only place the app runs it, and the nightly report shows its decisions. `Reject` means that the clip was checked and shows no fast track. `Review` means that it could not be checked. It is written so to `meteor.txt` and shown in the report as *Uncertain*. A meteor's streaks on successive frames can get separate track IDs, because each is further from the last than the detector joins. So every streak that was detected on one frame is compared with the raw frames beside it, whatever else the clip holds, for at most 32 streaks. Its place must be dark three frames away: this leaves out stars and blinking aircraft. A streak that hardly stands out there, because its light was there three frames away too, is a `Reject` as well. The activity in the overview has no say: it covers the whole picture, and in a noisy sky it never confirmed a single hit. The report and classifier share [event metadata parsing](src/recording/event_metadata.cpp) and the [sky path fit](src/recording/clip_groups.cpp) (`skyPaths`, Feature-145). Each path is judged by its own points, so a star on the same frames cannot hide a meteor. A fast path of the `streak_trace:` lines is one more reason to keep a clip, never one to remove it. These lines come from [streak_trace](src/recording/streak_trace.cpp), which `EventWriter` runs on the frames of a sky clip before it writes `event.txt`, so they do not depend on the video being saved. The live policy is sampled when the Fast sky watch opens. Only the writer can request removal, for a completed clip with successful pending and final journal entries. One worker reads from disk, with no pending queue. If busy, keep the clip. Report generation waits for that worker. The report distinguishes a committed rejection from actual removal by checking the SER. A retained clip without a review remains visible.

### The group watch scenario

`SeleneWatchScenario` plays a short group watch from the camera to the report (Feature-97). It is not part of `ctest`. Run it after changes to Watch together, detection or clips, and before every release. Do not run it during an observing run or beside a build, and play one night at a time. `tests\regression_test.ps1` runs `three`, `seven`, `wrong` and `real`. The program is built with everything else when Go is installed, and is not in the packages.

```powershell
out\build\release\SeleneWatchScenario.exe three out\watch-scenario    # three stations, about 100 seconds
out\build\release\SeleneWatchScenario.exe seven out\watch-scenario    # a normal night with seven stations, a little over 3 minutes
out\build\release\SeleneWatchScenario.exe wrong out\watch-scenario    # a night on which much goes wrong, a little under 4 minutes
out\build\release\SeleneWatchScenario.exe real out\watch-scenario     # two telescopes with recordings of the real Moon, a little under 2 minutes
out\build\release\SeleneWatchScenario.exe camera out\watch-scenario   # from which brightness a flash is detected, or found when told
out\build\release\SeleneWatchScenario.exe check out\watch-scenario\<run>   # examines the files of a run again
```

- **Result:** exit code 0 passed, 1 failed, 2 not valid (the PC was too busy, or a station was not ready), 3 wrong use, 4 the recordings of `real` are not here. `result.html` in the run's folder has a row for each flash and a column for each station. Only the last three runs are kept.
- **Not valid is not a failure**, and says nothing about the program: frames were missing near a flash, or a simulated camera drew a flash more than 100 ms too late. Close other work and run it again.
- **How it works:** the program starts the real server, and itself once for each station: the real window, offscreen, with a simulated camera, its own settings and its own output. The observer's settings and output are not used.
- **To add a flash or a station**, extend `watchWithThreeStations`, `watchWithSevenStations` or `watchWhereMuchGoesWrong` in `tests/watch_scenario_main.cpp`. A flash's strength is the height of its brightest pixel in multiples of the noise, in a 200 mm telescope. What each station must do follows from that, its aperture and its field. The program refuses a flash whose outcome would depend on chance.
- **What goes wrong** is a list of `PlannedTrouble` in the plan: a line that is silent or cut, a program that is killed, Monitoring stopped for a while, a station that the host removes. `ScenarioPlan::answer` says what each station must then do. In `wrong` the window of Athens-200 hosts; in the others the test program does.
- **With the real Moon** (`real`): two clips of the maintainer's own watches, an 80 mm and an 8-inch telescope with the same camera, are in `test_data\group-watch\` on the maintainer's PC only, because they name the observer. The scenario makes a recording of 92 s from each: quiet frames forwards and backwards, the real event of the clip once at its planned time, and flashes drawn into copies. The last 10 frames before the event are not repeated, because it may already show on them. Two windows play them. The recordings (3.3 GB each) are deleted afterwards. The reports say TEST / PLAYBACK, use the PC's clock, and the Moon is solved for the date of the frames. For other clips, change the geometry, the quiet frames and the settings in `watchRealRecordings`. Times are compared within 0.7 s, because playback is not as exact as the simulated camera.
- **The faint search (Feature-126):** in `three`, two flashes are too faint for every detection, and the faint search must find and report them. The first is only in the sky of Volos-200, and its clip is open when the bright flash comes. The second is in the sky of Volos and Patras, which must confirm each other. The faint search is switched off at the stations that must find a flash only when told (`ScenarioTelescope::faintSearch`), because otherwise it would depend on the noise who is first. A plan in which that is open is refused (`faintSearchFinds`).
- **My Station (Feature-98):** each station writes its highlights and history to `my_station.json` before its window closes. The checks compare them with the drawn flashes and with the session log.
- **To add a check**, extend `tests/watch_scenario_checks.cpp`, and try it with `check` on a saved run.

**With the Python client** (Feature-101): `clients/python/tests/simulated_watch.py` plays a group watch of three SeleneWatch windows, one of which hosts, and two Python stations, in about two minutes. It uses the simulated stations of this program (`--station`), and compares SeleneWatch's files with its own plan. Run it after changes to the protocol, the server or the Python client.

```powershell
python clients\python\tests\simulated_watch.py out\build\release out\python-watch
```

Run `ctest --test-dir out/build/release -R sky_extras --output-on-failure` for the synthetic retention cases and the optional [local Geminid replay](docs/sky-replay-20261214.md). The desktop E2E test opts in for the synthetic sky watch and checks that marked recordings survive.

## 10. Code organization and extension boundaries

### Build targets and directories

- `selenewatch_core` (static library): everything under `src/` except `cli/`, `remote/`, `ui/` and `app/`. Depends on `Qt6::Core` and `Qt6::Gui` only.
- `selenewatch_cli` (static library): `src/cli/`: option parsing, read-only settings resolution, recursive `.ser`/`.avi` discovery, offline `Session` + `AutoTuneWatch` runner, atomic batch report writers (Feature-62), and `live`, which passes a command of the observer's agent to the open window (Feature-119). Links `selenewatch_core`, and `selenewatch_remote` for that pipe (no Qt Widgets).
- The CLI holds a lock on the batch output directory while it runs. The JSON checkpoint stores effective settings, completed rows with input file facts, and any shared calibration. Resume compares the settings and loads completed rows before retrying files. Each completed attempt commits JSON, and the final pass regenerates the CSV and HTML reports. CLI config validation uses the saved detection field list and reports invalid values to the caller. Saved GUI settings keep their compatibility fallback.
- Feature-65 starts the shipped CLI from `BatchScanDialog` with `QProcess`. `inspect` shares recording discovery and metadata with `scan`. The dialog writes the checked paths to `batch-inputs.json` and uses a temporary stop marker for a cooperative stop between recordings. The CLI writes the batch index and per-recording result pages with the same base styles as the evidence reports. Full-mode evidence stays in the folders owned by the clip writer. The optional fixed K for very short recordings uses the same minimum span as `chooseK`. It is recorded as a fallback in JSON and reports, and does not change background learning.
- `selenewatch_remote` (static library): `src/remote/`, the status page for a phone (Feature-47). Depends on `Qt6::Core`, `Qt6::Gui` and `Qt6::Network`, and on `selenewatch_qrcodegen`, Project Nayuki's MIT QR code generator, compiled unmodified from `third_party/qrcodegen/`.
- `selenewatch_collab` (static library): `src/collab/`, the asynchronous `/v1` HTTP/JSON collaborative lunar flash watching client, message/event types, and local `SeleneWatchServer` / `SeleneWatchTestNode` process managers (Feature-93). Depends on `selenewatch_core`, `Qt6::Core`, and `Qt6::Network` only (no Qt Widgets).
- `SeleneWatchServer` & `SeleneWatchTestNode` (optional Go executables, built when `SELENEWATCH_GO` / Go 1.27+ is present): `server/`, standalone pure-Go (`CGO_ENABLED=0`) `/v1` coordination server with SQLite persistence (`modernc.org/sqlite`) and local multi-mode test-node simulator CLI.
- `selenewatch_ui` (static library): `src/ui/`: `MainWindow`, preview widget, docks, dialogs (including `CollabDialog`, `CollabMoonMapWidget` and `CollabStationPanel` for Features 93 and 98, and `AcknowledgementsDialog` and `AboutDialog` with embedded `LICENSE` and logos), and camera family panels. The top-level menus separate the current run (`Session`), saved-output and post-processing actions (`Results`), workspace presentation (`View`), persistent configuration (`Settings`), and guidance (`Help`).
- `SeleneWatch` (executable): `src/app/`: the GUI entry point (`main.cpp`) and the Windows resource script (`selenewatch.rc`).
- `SeleneWatchCli` (executable): `src/cli/cli_main.cpp` and `src/cli/selenewatch_cli.rc`: the shipped Windows console executable for headless scanning of single recordings and recursive folders.

Lunar Atlas keeps the current lunar watch in Preview. `MainWindow` suppresses the detector's display shift and automatic lock box while Atlas is active. `PreviewWidget` draws the guiding lock according to the Atlas preference and shows an active drawing outline independently. The Atlas tracker continues to use published frames in camera coordinates (Feature-63).

Feature-67 lets the stopped Atlas own a decoded still image. Its worker reads PNG and JPEG with Qt, TIFF with the codec in OpenCV, and FITS with CFITSIO. Still-image FITS decoding shares the stack file reader and retains physical samples before forming a display stretch and a solve image. It uses UTC `DATE-AVG` or `DATE-OBS` when available. The still uses the same natural and CLAHE stretches as live solving. The worker bounds the solve image at 1,280 pixels on the longest side and projects the result onto the original image dimensions. The still belongs to the Atlas workspace and never enters the acquisition session, tracker or recorder. Opening a replacement, changing capture UTC or starting preview invalidates the previous solve generation. The offline solver uses explicit capture UTC when available and searches scale without the active camera's optics settings.

All application code is under `src/`, one folder per job (Design-2). `src/` is the include root, so an include names the folder: `#include "cameras/zwo_api.h"`. Paths in this guide such as `cameras/vendor_runtime` are under `src/`. The folders, from the bottom up; each uses only the folders listed for it:

| Folder | Job | May use |
| --- | --- | --- |
| `core/` | `Frame`, `FramePool`, `MemoryBudget`, bands of rows on several cores (`row_bands.h`), the test-signal mark (`blip.h`), stream and site descriptions, what is watched (`Target`, `Watch`, `CaptureSettings`) | — |
| `display/` | Frames to images for the screen and clip overviews (`preview_image`, `display_settings`), plus Lunar Atlas projection, ephemeris/libration, and offline local lunar plate solver (`lunar_atlas`, `local_lunar_solver`), and the mark of a chosen star (`star_mark`, Feature-144) | core, sky |
| `detection/` | `FlashDetector`, shared 9×9 PSF spot fitter (`flash_spot_fit.h`), its settings, results and mask, each watch's defaults (`target_defaults.h`) | core |
| `capture/` | `FrameRingBuffer`, clip assembly (`EventCapture`), the clip (`event_clip.h`) | core, detection |
| `recording/` | SER/AVI readers, `AviWriter` (Feature-94), FireCapture `.txt` log reader, SER event & continuous writers, `output_paths`, `metadata_text`, `frame_timing`, `clip_overview`, `clip_groups` (a clip's measured group and events), `streak_trace` (faint light of a sky clip on the path of what the detector saw, Feature-145), `spot_checks` (what a flash clip's frames show at each trigger, Feature-79), collaborative scratch disk holds (`collab_hold_store`) and 4-guard recovery checker (`collab_recovery_checker`, Feature-93), the nightly report and its `report_links`, the Moon's table in the reports (`moon_report`, Feature-99), what is known about an occultation beside its video (`occultation_note`, Feature-144), FFmpeg encoding (`ffmpeg_video`) | core, capture, detection, display, sky |
| `sources/` | `FrameSource` interface, `SyntheticFrameSource`, `RecordingSource` | core, recording |
| `cameras/` | Per-vendor SDK wrappers (`*_sdk.cpp`), sources (`*_source.cpp`), `vendor_runtime` DLL discovery, and shared `raw_camera_layout.h` | core, sources |
| `sky/` | Sun and Moon directions and times (`sky_schedule`), the Moon's distance, size and orientation (`moon_position`, Feature-99), site visibility (`horizon`), the exposure follower (`sky_exposure`), local star-field solving (`plate_solve`), the reader of ASTAP's star database (`star_catalogue`), from the name of a star to its place (`star_lookup`), the stars of a frame, which one is the chosen star and where it is in the frames after that (`star_finder`, Feature-144), how the light of stars is read from a frame (`star_light`), the width of a star and which one is good for focusing (`star_focus`), what its width means while the lens is turned (`focus_guide`, Feature-147), polar alignment geometry (`polar_alignment`) and the width of a point of light from the Moon's limb, bright or earthlit (`point_spread`, Feature-79, Feature-110) | core, detection |
| `autotune/` | Shared area/brightness statistics (`auto_tune`) the measuring watches beside the live detector: noise level, brightness and flash check (`auto_tune_watch`), and the exposure of a planet and of a spot beside it (`planet_exposure`, Feature-141). The noise level itself and the K suggested from it are in `detection/noise_level` | core, detection, sky |
| `mounts/` | The `Mount` boundary, `SimulatedMount`, `AscomMount` | core |
| `simulation/` | The simulated camera (Feature-118): the sensors, the Moon with seeing and noise, the camera behind `ZwoApi`, and the reader of the ASCOM simulator's position. Its stars (Feature-124) and where a crooked mount looks (`star_direction`) | core, cameras, display, mounts, sky |
| `guiding/` | `FeatureLock`, `LockTracker`, `Calibrator`, `Guider`, `GuideController` | core, mounts, recording |
| `timelapse/` | `TimelapseSession`, CFITSIO 32-bit float FITS I/O (`fits_io`), OpenCV burst stacking/alignment/sharpening (`stack_processor`, with `stack_image`), tile alignment (`tile_alignment`), the observer's points and zones (`alignment_points`), what a processed folder remembers (`processing_record`), saved stack processing and export (`video_exporter`), viewer GIF/AVI export (`clip_gif`, `clip_avi`), the change of the Moon's size and the time-lapse report (`moon_size`, `timelapse_report`, Feature-99), `timelapse_settings`, the slow sky's `SkyTimelapse` | core, display, guiding, recording, sky |
| `settings/` | Each watch's settings and the watch chosen last (`watch_settings`, the only code that knows their QSettings keys), observing site, named site presets and NTP clock-check settings (`site_settings`), named detection profiles, shared plate-solving preferences, the measured delay of each camera (`camera_delay_settings`) and the observer's Gaia account with its encrypted password (`gaia_account`, Feature-144) | core, detection |
| `session/` | `Session` (the frame path from source to capture, preview and guider), the star of an occultation in the live frames (`star_watch`, Feature-144), test-signal injection, the clock check, the end of a session | all of the above |
| `cli/` | Offline CLI argument parser, recording discovery, batch runner, batch JSON/CSV/HTML reports, `live` for the observer's agent (Feature-119), and `SeleneWatchCli.exe` entry point (Feature-62) | core, display, detection, autotune, recording, remote, sources, settings, session |
| `remote/` | The read-only status page for a phone (Feature-47): the snapshot, its JSON and page, and the answer to a request (`status_page`), the server on Qt Network (`status_server`), this computer's addresses and the QR code (`phone_link`). The window fills the snapshot from what it shows. Also the way in for the observer's agent, a local pipe with a code (`agent_link`, Feature-119) | — |
| `collab/` | Collaborative lunar flash watching `/v1` types, event confirmation tiers, asynchronous HTTP/long-poll client, session audit logger and offline HTML/CSV/JSON report generator (`collab_session_log`), where a reported flash falls in this station's image (`collab_field`), what this station is doing and has done for the My Station tab (`collab_station_activity`), and local `SeleneWatchServer` / `SeleneWatchTestNode` process managers (Feature-93; see [COLLABORATIVE_WATCHING.md](COLLABORATIVE_WATCHING.md) and [docs/collab-protocol-v1.md](docs/collab-protocol-v1.md)) | core |
| `ui/widgets/` | Small reusable widgets (`ElidedLabel`, `FlowLayout`, `ReadoutLabel`, `WheelGuard`, control help) | core |
| `ui/cameras/` | `CameraFamilyPanel` and one panel per family, the shared settings editor, the runtime chooser | core, sources, cameras, simulation, ui/widgets |
| `ui/` | `MainWindow` (with `mainwindow_atlas.cpp`, `mainwindow_measure.cpp`, `mainwindow_focus.cpp`, `mainwindow_mount.cpp`, `mainwindow_ready.cpp`, `mainwindow_session_end.cpp` and `mainwindow_remote.cpp`), its docks and dialogs (`CollabDialog` keeps the end of a group watch in `collab_dialog_watch_end.cpp`, and the checks of partners' flashes and this station's own notices and reports in `collab_dialog_checks.cpp`; each step is told to `CollabStationActivity`, which `CollabStationPanel` shows) | everything except app |
| `app/` | `main.cpp` and `selenewatch.rc` | core, recording, session, ui |

The `dependency_rules` test reads every `#include` under `src/` and fails on one the table does not allow, on a folder that is not in it, and on Qt Widgets outside `ui/` and `app/`; its table and this one change together. Outside `src/`:

| Directory | Job |
| --- | --- |
| `server/` | Standalone Go `/v1` collaboration server (`SeleneWatchServer`), local simulator CLI (`SeleneWatchTestNode`), OpenAPI 3.1 schema (`openapi.yaml`), and conformance test vectors (Feature-93) |
| `clients/python/` | A client for the `/v1` protocol in one Python file without dependencies, with examples and tests, for people who want to take part with their own program (Feature-101). SeleneWatch does not use it, and it is not in the packages |
| `packaging/` | CPack/WiX rules, post-build `.zip` verification script, Qt notice generator, release script |
| `tests/` | Automated Qt Test suites and deterministic vendor fakes |
| `tools/` | Manual probe executables and experimental prototypes (such as `translation_estimator`); they include each other as `tools/…` |
| `docs/` | Feature validation reports, soak tool documentation, and machine-readable benchmark JSON files |
| `icons/` | The program's icons |

### Patterns and third-party obligations

The patterns to follow when adding code (frame ownership, camera family panels, vendor header isolation and the others) are in [Design patterns in use](#2-design-patterns-in-use). Preserve BSD-2-Clause licensing for SeleneWatch code, keep Qt 6 dynamically linked, keep un-redistributable vendor SDKs out of the repository and release packages, and update [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) whenever a dependency changes ([AGENTS.md](AGENTS.md)).

---

## 11. Building a release

### Versioning

Releases are named `YYYY.MM-NN`: the year, the month, and the release number within that month (for example `2026.11-01` is the first release of November 2026). Set `SELENEWATCH_RELEASE` once at the top of [CMakeLists.txt](CMakeLists.txt). From there CMake generates `selenewatch_version.h` (with the Git revision), populating:

- the window title and **Help → About SeleneWatch**;
- the executable's Windows file properties (`src/app/selenewatch.rc`);
- the `software:` line in every `event.txt` and `recording.txt`;
- the CPack package filenames.

**Before you build the packages that are published,** look at the switches in [mainwindow.h](src/ui/mainwindow.h). `kPolarAlignmentEnabled` and `kGoToEnabled` are `true` in the source since 31 December 2026, while the maintainer tries both on a real mount. What nobody has tried on a real mount stays off in a release, so ask the maintainer before you build one.

Tag the release commit `vYYYY.MM-NN` (e.g. `v2026.11-01`).

Publish a **stable GitHub Release**, marked as the latest release, for that tag; pushing a tag alone does not publish a release. Feature-20 checks `https://api.github.com/repos/ppissias/SeleneWatch/releases/latest` once after normal startup. It compares the year, month, and monthly release number with the compiled `SELENEWATCH_RELEASE`; both `vYYYY.MM-NN` and `YYYY.MM-NN` tags are accepted. Drafts, prereleases, malformed versions, equal/older versions, and failed checks produce no notice. A newer version shows a button at the top-right corner of the menu bar, opening the fixed SeleneWatch releases page.

`release_checker.h/.cpp` owns this asynchronous check, its four-second overall deadline, and a bounded response. It belongs to the UI library, with no network dependency added to the processing core. Qt handles HTTPS certificate verification; release packages use the Windows Schannel TLS backend. No GitHub credentials or observing data are sent. Isolated package/GUI test launches (`SELENEWATCH_SETTINGS_NAME`) skip the startup request. The `release_check` CTest suite supplies fake Qt network replies for version, HTTP, malformed-data, response-size, and timeout checks; the `ui` suite checks the top-right button and browser destination without opening a browser.

### What a release contains

The Release build's `package` target invokes CPack using [packaging/package.cmake](packaging/package.cmake) to produce two packages in `out\build\release\package`:

| Package | Behavior |
| --- | --- |
| `SeleneWatch-<version>-win64.zip` | Unpacks into a `SeleneWatch-<version>-win64` folder and runs directly from there. |
| `SeleneWatch-<version>-win64.msi` | Installs per-user (no administrator rights) in `%LOCALAPPDATA%\SeleneWatch` with a Start-menu entry, an optional Desktop shortcut (checked by default), and a "Launch SeleneWatch" option on completion. Newer installers upgrade older ones while preserving the `events` folder on upgrade and uninstall. |

Both packages contain:

- `SeleneWatch.exe` and `SeleneWatchCli.exe` (plus `SeleneWatchServer.exe` when built with the Go toolchain)
- Required Qt DLLs and plugins collected by `windeployqt`, including `platforms/qwindows.dll`, `platforms/qoffscreen.dll` (for headless CLI overview rendering), `Qt6Network.dll` and `tls/qschannelbackend.dll` for HTTPS release checks (excluding Qt Svg, OpenSSL/certificate-only TLS backends, translations, and software OpenGL)
- Visual C++ runtime DLLs (`InstallRequiredSystemLibraries`; Universal CRT comes from Windows 10/11)
- `ASICamera2.dll` (when configured with `SELENEWATCH_ZWO_SDK_DIR`)
- `opencv_world4140.dll`, `cfitsio.dll`, and external LGPLv3 `ffmpeg.exe` + FFmpeg shared DLLs (`avcodec-63.dll`, `avdevice-63.dll`, `avfilter-12.dll`, `avformat-63.dll`, `avutil-61.dll`, `swresample-7.dll`, `swscale-10.dll`)
- `LICENSE.txt`, `README.md`, `MANUAL.md`, `FLASH_DETECTION.md`, `CAMERA_SETTINGS_GUIDE.md`, `COLLABORATIVE_WATCHING.md`, `THIRD_PARTY_LICENSES.md`
- `icons/selenewatch-256.png` and `docs/images/` (logo and documentation screenshots referenced by `README.md` and `MANUAL.md`)
- `licenses/` contains Qt's LGPLv3/GPLv3 license text (`Qt-LICENSE.txt`), generated third-party notices for shipped Qt libraries (`Qt-third-party-notices.txt`), `ZWO-ASI-SDK.txt` (when built with ZWO), `OpenCV-LICENSE.txt`, `OpenCV-third-party/` (the notices of the libraries built into OpenCV, from its `etc/licenses`, without its FFmpeg plugin's), `CFITSIO-LICENSE.txt`, `FFmpeg-LICENSE.txt`, `QR-Code-generator-LICENSE.txt`, and `Go-and-sqlite-LICENSE.txt` (when built with Go).

Tests, probes, and QHY / Player One / ToupTek vendor files are never shipped. Debug builds have no `package` target.

### Packaging commands and automated verification

Building the `Release-packages` preset creates both packages and immediately runs [packaging/check_package.cmake](packaging/check_package.cmake) / [packaging/check_package.ps1](packaging/check_package.ps1), failing the build if any check fails:

- expected binaries, licenses, docs, `Qt6Network.dll`, and `tls/qschannelbackend.dll` are present in the `.zip`; unused Qt Svg and OpenSSL/certificate-only TLS backends are absent;
- `SeleneWatchServer.exe` is present (unless `SELENEWATCH_PACKAGE_WITHOUT_SERVER` is `ON`), and `licenses/Go-and-sqlite-LICENSE.txt` has a notice for the Go version and every Go module in it;
- every DLL imported by any shipped `.exe`/`.dll` (`dumpbin /dependents`) is in the package or Windows `System32`;
- the packaged `SeleneWatch.exe` launches cleanly on Qt's offscreen platform with only its own folder and Windows directories on `PATH`.

**From Visual Studio:** select **Release (x64)** as configure preset and **Release: .zip and installer** (`Release-packages`) as build preset, then choose **Build → Build All** (switch the build preset back to **Debug (x64)** or **Release (x64)** for normal work).

**From developer PowerShell:**

```powershell
cmake --preset Release-x64
cmake --build --preset Release-packages
```

**Using the release script** ([packaging/make_release.ps1](packaging/make_release.ps1)), which refuses a dirty Git working tree, configures Release, runs the full `ctest` suite, and builds `Release-packages` (pass `-AllowDirty` for a trial `-dirty` package):

```powershell
packaging\make_release.ps1
```

### Release checklist

1. Update `SELENEWATCH_RELEASE` in [CMakeLists.txt](CMakeLists.txt), verify feature status in [README.md](README.md) / [PROJECT_DESCRIPTION.md](PROJECT_DESCRIPTION.md) / [MANUAL.md](MANUAL.md), and commit.
2. Run `packaging\make_release.ps1` (it runs the full CTest suite, including the offscreen UI tests).
3. Run `tests\regression_test.ps1` with `test_data\` present, and check the screenshots of the desktop test (see [Which tests to run, and when](#which-tests-to-run-and-when)).
4. Install the generated `.msi` once on a machine, launch SeleneWatch from the Start menu, and verify **Help → About SeleneWatch** and **Help → Acknowledgements**.
5. Tag the release commit (`git tag vYYYY.MM-NN`) and publish both packages with their SHA-256 checksums.

When upgrading Qt, regenerate the shipped Qt third-party notices from the new Qt documentation directory and commit the updated [packaging/licenses/Qt-third-party-notices.txt](packaging/licenses/Qt-third-party-notices.txt):

```powershell
powershell -File packaging\make_qt_notices.ps1 -QtDocs C:\dev\tools\Qt\Docs\Qt-<version> -QtVersion <version>
```

When upgrading Go or a module of `server/go.mod`, build the server and write its notices again. The `go_notices` test fails until then. Update the table in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) too:

```powershell
powershell -File packaging\make_go_notices.ps1 -Go C:\dev\tools\go\bin\go.exe -Server out\build\release\SeleneWatchServer.exe
```
