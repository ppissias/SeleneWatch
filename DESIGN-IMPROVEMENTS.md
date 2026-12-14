# Design improvements

This file lists design, refactoring and code-quality work for SeleneWatch: changes to how the code is organised, not to what the application does. New or changed functionality is in [features.md](features.md). The principles, design rules and patterns these items serve are in [DEVELOPER.md](DEVELOPER.md#1-principles-and-design-rules); the architecture is in [PROJECT_DESCRIPTION.md](PROJECT_DESCRIPTION.md).

Every item is a proposal until the maintainer decides on it. Refactorings keep behaviour, saved settings and file formats; a change to any of them needs an explicit decision. Check each item with the full CTest suite, and with the real-window E2E test when it touches the window.

When an item is completed, move its whole section, unchanged, to [Completed](#completed) at the end of this file and add its outcome and checks below it; describe the resulting design in DEVELOPER.md or PROJECT_DESCRIPTION.md. Like `implemented features.md`, the completed part is an append-only record.

## Pending work

| ID | Change | Size |
| --- | --- | --- |
| [Design-3](#design-3-one-flow-for-the-camera-panels-that-load-the-observers-dll) | One flow for the camera panels that load the observer's DLL | Medium; deferred until a fourth such camera family |
| [Design-4](#design-4-evidence-integrity-output-provenance-and-atomic-file-writes) | Evidence integrity, output provenance and atomic file writes | Small–Medium (correctness fixes) |
| [Design-5](#design-5-state-lifecycle-stabilizer-resets-and-frame-path-non-blocking-fixes) | State lifecycle, stabilizer resets and frame-path non-blocking fixes | Medium (correctness & frame-path fixes) |
| [Design-6](#design-6-zero-copy-frame-handoff-and-bounded-memory-in-time-lapse-and-resharpendialog) | Zero-copy frame handoff and bounded memory in time-lapse and `ResharpenDialog` | Medium–Large |
| [Design-7](#design-7-single-owner-for-persisted-settings-theme-state-and-image-scale) | Single owner for persisted settings, theme state and image scale | Medium |
| [Design-8](#design-8-one-implementation-for-sampling-frame-helpers-glare-margin-folders-batch-schema-and-unicode-map-loading) | One implementation for sampling, `Frame` helpers, glare margin, folders, batch schema and Unicode map loading | Medium |
| [Design-9](#design-9-remove-duplicate-preparedburstframe-pipeline) | Remove duplicate `PreparedBurstFrame` pipeline and test the live `RawBurstFrame` path | Small–Medium |
| [Design-10](#design-10-remove-verified-dead-code-and-fix-stale-header-comments) | Remove verified dead code and fix stale/contradictory header comments | Small |

### Design-3. One flow for the camera panels that load the observer's DLL

**Deferred by the maintainer (2026-11-22): not now; revisit when a fourth camera family that loads the observer's DLL is added.** `QhyCameraPanel`, `PlayerOneCameraPanel` and `ToupTekCameraPanel` (170–210 lines each) build the same widgets and run the same refresh, inspect, read-back and enable flow; Player One and ToupTek differ in about 50 lines once the names are swapped. A change to that flow must be made three times (principle 5).

**Possible change.** A base panel for families whose DLL the observer installs, holding the widgets and the flow, with each family supplying its listing, inspection, settings and read-back text (the template method pattern, which DEVELOPER.md does not list yet). **Against it:** the three families' profile and settings types differ, so the base needs either per-family hooks for nearly every step or a template; the ZWO panel would stay outside it; and the window tests check each panel's controls by name. Worth deciding when a fourth family that loads its DLL is added, or when the flow next changes.

### Design-4. Evidence integrity, output provenance and atomic file writes

*Proposed on 14 December 2026 following a full-codebase audit of `src/` against DEVELOPER.md §§1–2 and PROJECT_DESCRIPTION.md §§4–6 (at commit `8438dc7`). Pending review.*

Six correctness and evidence-provenance gaps where a display aid, crash, or rewrite can invalidate or mislabel observing outputs:

1. **Uncaught `MemoryLimitError` on clip display PNGs fails an already-written `event.ser`** ([src/recording/event_writer.cpp](src/recording/event_writer.cpp#L1382-L1490), [L1131-L1134](src/recording/event_writer.cpp#L1131-L1134); [src/display/preview_image.cpp](src/display/preview_image.cpp#L122-L127); Evidence Rules §4.3 & §4.7). After `event.ser` is closed, `writeOverview`, `writeFrameComparisons`, `writeFlashPhotometry` and `preparePreviewGifFrames` all catch exceptions so *"A review aid must not cost the evidence"* (`L1391`). Rendering `01_baseline.png`, `02_event_peak.png` and `03_diff_annotated.png` (`L1433-L1490`) calls `frameToPreviewImage` / `makeBudgetImage` with no `try/catch`; clearing `clip.frames` at `L1431` does not guarantee freed `MemoryBudget` while ring, pool or overlapping clips hold those `FramePtr`s. An uncaught `MemoryLimitError` skips `complete: yes` in `event.txt` and logs `not_saved=RAM limit reached` in `candidates.txt`.
2. **`SerWriter::updateCount()` omits `SeleneWatch TEST DATA` after mid-recording test blips** ([src/recording/ser_writer.cpp](src/recording/ser_writer.cpp#L179-L228); [src/recording/recording_writer.cpp](src/recording/recording_writer.cpp#L526); Evidence Rule §4.6). `append()` sets `testSource_ = true` when a test blip arrives mid-recording, and `RecordingWriter` calls `updateCount()` once per second for crash safety, but `updateCount()` only updates `FrameCount` at offset 38 — offset 42 (`Observer`) is updated only in `finish()`. A crash after a mid-recording blip leaves a valid, replayable SER containing injected test pixels without the `TEST DATA` mark.
3. **`lunar_atlas_overlay.png` hardcodes `"Solve: SkySolver"` even for offline local NASA solves** ([src/recording/recording_writer.cpp](src/recording/recording_writer.cpp#L75) vs. [src/display/lunar_atlas.cpp](src/display/lunar_atlas.cpp#L1711-L1713), [L1814-L1816](src/display/lunar_atlas.cpp#L1814-L1816); Principle 5 & provenance). `writeLunarAtlasFiles()` unconditionally stamps SkySolver onto the PNG caption even when `view.path.startsWith("local")`, contradicting `lunar_atlas.txt` and `lunar_atlas.json`.
4. **`SkyTimelapse::close()` writes `timelapse.txt` non-atomically and omits `software:`** ([src/timelapse/sky_timelapse.cpp](src/timelapse/sky_timelapse.cpp#L292-L308) vs. [src/timelapse/timelapse_session.cpp](src/timelapse/timelapse_session.cpp#L1119-L1122); DEVELOPER.md §1 output rules). Opens `timelapse.txt` with `QFile` (`WriteOnly | Truncate`) instead of `QSaveFile` and omits the required `software: SeleneWatch <version>` line.
5. **Non-atomic `remove`-then-`rename` replacement in FITS and FFmpeg exports** ([src/timelapse/fits_io.cpp](src/timelapse/fits_io.cpp#L286-L309); [src/recording/ffmpeg_video.cpp](src/recording/ffmpeg_video.cpp#L125-L132), [L210-L216](src/recording/ffmpeg_video.cpp#L210-L216), [L249-L255](src/recording/ffmpeg_video.cpp#L249-L255); DEVELOPER.md §1 & Principle 5). Both delete the target before renaming a fixed `.tmp` path (and delete `.tmp` on failure), and `encodeStreamWithFfmpeg` duplicates `moveTempFileIntoPlace` inline twice. Rebuilding a FITS stack, MP4 or GIF in place can destroy the existing file on crash or Windows file-lock contention.
6. **`ToupTekSource::run()` can move `frameIndex` backwards if sequence telemetry disappears mid-stream** ([src/cameras/touptek_source.cpp](src/cameras/touptek_source.cpp#L236-L257); Evidence Rule §4.4). After any dropped frame (`index > delivered`), a later frame with `!result.sequence` sets `f->frameIndex = delivered` without advancing past `index` or clearing `previousSequence`, breaking monotonic frame indices and gap tracking.

**Proposed change.** Catch `MemoryLimitError` / write failures on clip preview PNGs in `EventWriter::writeClip` and record a note in `event.txt` instead of failing the clip; update offset 42 in `SerWriter::updateCount` whenever `testSource_` or `undated_` changed since start; share the solver attribution label with `lunar_atlas.cpp` in `writeLunarAtlasFiles`; write `SkyTimelapse`'s `timelapse.txt` via `QSaveFile` with `software: SeleneWatch <version>`; write FITS via `QSaveFile` and replace `moveTempFileIntoPlace` (and its two inline copies) with a single Windows-safe atomic replacement (`ReplaceFileW` / `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING` fallback, or `QSaveFile` for in-memory writes) that preserves the target on failure; in `ToupTekSource::run`, keep `index` monotonic (`index = std::max(index + 1, delivered)`) and clear `previousSequence` (or surface unknown loss telemetry) if sequence telemetry disappears.

**Checks.** New targeted unit tests in `ser`, `session_record`, `timelapse`, `touptek`, and `sky_extras` covering mid-recording blip + `updateCount()`, PNG `MemoryLimitError` after `event.ser` close, local-solve overlay caption, `SkyTimelapse` `software:` line, atomic FITS/FFmpeg overwrite, and ToupTek missing-sequence monotonicity.

### Design-5. State lifecycle, stabilizer resets and frame-path non-blocking fixes

*Proposed on 14 December 2026 following the codebase audit (at commit `8438dc7`). Pending review.*

Five state-ownership, resource-leak and frame-path bugs (Principle 2 & PROJECT_DESCRIPTION.md §6):

1. **`AutoTuneWatch::cancel()` leaves `busy_` stuck `true` permanently if called before `onFrame()` picks up `pending_`** ([src/autotune/auto_tune_watch.cpp](src/autotune/auto_tune_watch.cpp#L34-L102)). `start()` sets `pending_` and `busy_ = true` while `request_` is empty. If `cancel()` runs before the next frame arrives (e.g., during a 1–2 s sky exposure or quick watch switch), `cancel()` clears `pending_` and leaves `busy_ = true`; the next `onFrame()` sees `!request_`, skips `finish()`, and never resets `busy_ = false` — permanently blocking the sky exposure follower, polar alignment / plate solving, camera restore, and auto-tune actions until the stream stops.
2. **`ToupTekSdk::open()` leaks the camera handle if `TOUPCAM_OPTION_UPSIDE_DOWN` fails** ([src/cameras/touptek_sdk.cpp](src/cameras/touptek_sdk.cpp#L135-L143); [src/cameras/touptek_source.cpp](src/cameras/touptek_source.cpp#L82-L100)). `handle_` is assigned before `Toupcam_put_Option(..., TOUPCAM_OPTION_UPSIDE_DOWN, 0)` throws; neither `ToupTekSource::inspect()` nor `open()` closes it, wedging the adapter with *"A ToupTek connection is already open"* until restart.
3. **Stabilizer is not reset alongside `capture_.reset()` on two `Session` transitions** ([src/session/session.cpp](src/session/session.cpp#L1156-L1182), [L1453](src/session/session.cpp#L1453), [L1673-L1689](src/session/session.cpp#L1673-L1689); [src/detection/flash_detector.cpp](src/detection/flash_detector.cpp#L513-L530)). Non-transit time-lapse entry (`L1453`) and `onSettingsChanged()` (`L1677`, when `settling <= 0` or the next frame arrives after `settlingUntil_`) reset `capture_` without `resetStabilizer()`, feeding a stale template and bogus `dt` into `stepStabilizer()` while `FlashDetector` initializes a fresh reference.
4. **Synchronous disk I/O on the source (frame) thread when arming Monitoring** ([src/session/session.cpp](src/session/session.cpp#L145-L153), [L202](src/session/session.cpp#L202), [L944](src/session/session.cpp#L944); [src/timelapse/sky_timelapse.cpp](src/timelapse/sky_timelapse.cpp#L72-L81)). `openWatch()` synchronously runs `QDir().mkpath()` / `parent.mkdir()` and `SkyTimelapse::start()`'s `QDir().mkpath()` on the source thread during `applyModeRequest()`, unlike `RecordingWriter::start()` which defers directory creation to its writer thread.
5. **`FlashDetector::workingBytes()` omits `glare_` allocation** ([src/detection/flash_detector.cpp](src/detection/flash_detector.cpp#L1302-L1311) vs. [L1228-L1239](src/detection/flash_detector.cpp#L1228-L1239); caller [src/autotune/auto_tune_watch.cpp](src/autotune/auto_tune_watch.cpp#L199)). Omits the `pixels`-byte `glare_` map allocated whenever `ignoreAboveShare > 0 && ignoreMarginPixels > 0` (default for `Watch::MoonFlashes`), undercounting per-row auto-tune RAM (~8.3 MB per 4K copy) on masked MoonFlashes watches.

**Proposed change.** Clear `busy_` in `AutoTuneWatch::cancel()` when `!request_` (or unconditionally in `onFrame()` when handling `cancelled` with `!request_`); close `handle_` on throw in `ToupTekSdk::open()`; call `resetStabilizer()` at `session.cpp:1453` and `session.cpp:1677`; pre-create or defer Monitoring watch-folder and `SkyTimelapse` directory creation off the source thread (keeping the session folder path allocated before arming or created on the writer thread); include `glare_` in `FlashDetector::workingBytes()`.

**Checks.** New unit tests in `auto_tune`, `touptek`, `registration`/`session_record`, and `detection` (`workingBytes` vs. actual `MemoryBudget` charge on a masked MoonFlashes detector); full CTest suite.

### Design-6. Zero-copy frame handoff and bounded memory in time-lapse and `ResharpenDialog`

*Proposed on 14 December 2026 following the codebase audit (at commit `8438dc7`). Pending review.*

Three violations of DEVELOPER.md §1 ("Avoid: copying pixel buffers to hand frames on", "Avoid: keeping large image buffers for later convenience") and §2 ("Publish once, read-only after: `FramePtr`"):

1. **`SkyTimelapse::offer()` copies full pixel buffers on the source thread under `mutex_` and outside `MemoryBudget`** ([src/timelapse/sky_timelapse.cpp](src/timelapse/sky_timelapse.cpp#L88-L124); caller [src/session/session.cpp](src/session/session.cpp#L1504) already holds `const FramePtr published`). Allocates an unbudgeted `std::make_shared<Frame>()`, copies 15 fields (omitting `sourceDroppedFrames`), and runs `data.assign(...)` on the source thread while holding `mutex_`.
2. **`TimelapseSession::onFrame()` + `captureRawBurstFrame()` allocates and copies raw ROI pixels on the source thread before heap admission or `MemoryBudget` checks** ([src/timelapse/stack_processor.cpp](src/timelapse/stack_processor.cpp#L428-L525); [src/timelapse/timelapse_session.cpp](src/timelapse/timelapse_session.cpp#L270-L346)). `captureRawBurstFrame()` copies the cropped pixels before scoring sharpness (which reads only `raw.data`) and before `TimelapseSession::onFrame()` checks `heapHasRoom || beatsWorst` and `tryReserveBurstMemory()`. Once a burst heap is full, every rejected frame still copies up to 16 MB on the source thread only to discard it immediately.
3. **`ResharpenDialog` retains 7+ unmanaged float `FitsImage` copies (~600–900 MB at 4K RGB) and reads up to 120 FITS files synchronously on the GUI thread** ([src/ui/resharpen_dialog.h](src/ui/resharpen_dialog.h#L98-L131); [src/ui/resharpen_dialog.cpp](src/ui/resharpen_dialog.cpp#L1169), [L1551-L1592](src/ui/resharpen_dialog.cpp#L1551-L1592), [L1647-L1677](src/ui/resharpen_dialog.cpp#L1647-L1677), [L2286-L2290](src/ui/resharpen_dialog.cpp#L2286-L2290), [L2642-L2704](src/ui/resharpen_dialog.cpp#L2642-L2704); duplicates reference probing in [src/timelapse/video_exporter.cpp](src/timelapse/video_exporter.cpp#L312-L324)).

**Proposed change.** Pass `FramePtr` into `SkyTimelapse::offer(const FramePtr&)` (zero-copy, budgeted, keeping `sourceDroppedFrames`); split sharpness scoring out of `captureRawBurstFrame()` so `TimelapseSession::onFrame()` scores first, checks heap admission and `tryReserveBurstMemory()`, and only copies ROI pixels for admitted frames; in `ResharpenDialog`, share `std::shared_ptr<const FitsImage>` instead of deep-copying identical best/loaded/reference images, load sharpened FITS only when needed, free `cachedAlignedResult_.aligned` on invalidation, release transient preview buffers during `onApplyAll()`, and move multi-file clear-reference probing onto a shared core helper run off the GUI thread.

**Checks.** `sky_extras`, `timelapse`, and `ui` (`ResharpenDialog`) suites plus memory-budget regression test for burst rejection and `SkyTimelapse` handoff.

### Design-7. Single owner for persisted settings, theme state and image scale

*Proposed on 14 December 2026 following the codebase audit (at commit `8438dc7`). Pending review.*

Three single-owner / explicit-wiring gaps (Principles 2, 4 and 5):

1. **Three conflicting image-scale (`arcsec/px`) precedence rules in `MainWindow`** ([src/ui/mainwindow.cpp](src/ui/mainwindow.cpp#L2956-L2961) `solvePreview` lets live `camera->pixelSizeUm()` override `site.pixelSizeUm`; [src/ui/mainwindow_autotune.cpp](src/ui/mainwindow_autotune.cpp#L917-L928) `tuneImageScale` uses `camera->pixelSizeUm()` only when `site.pixelSizeUm <= 0`; [src/ui/mainwindow_atlas.cpp](src/ui/mainwindow_atlas.cpp#L683-L684), [L808](src/ui/mainwindow_atlas.cpp#L808), [L1141](src/ui/mainwindow_atlas.cpp#L1141) and [src/ui/mainwindow.cpp](src/ui/mainwindow.cpp#L3974) ignore `camera->pixelSizeUm()` altogether). Switching binning or leaving Site pixel size blank yields different scales across Plate Solve, Auto-tune, Lunar Atlas and ISS test-blip sizing. *(Needs explicit maintainer call on the one precedence rule — e.g. site override vs. live camera pixel size × binning.)*
2. **Scattered `QSettings` ownership outside `src/settings/` and timer-driven `QSettings` polling** ([src/ui/mainwindow.cpp](src/ui/mainwindow.cpp#L2695-L2738), [L2581-L2583](src/ui/mainwindow.cpp#L2581-L2583), [L3001-L3002](src/ui/mainwindow.cpp#L3001-L3002), [L3163-L3276](src/ui/mainwindow.cpp#L3163-L3276), [L364](src/ui/mainwindow.cpp#L364); [src/sky/site_presets.cpp](src/sky/site_presets.cpp#L24-L75); [src/sky/horizon.cpp](src/sky/horizon.cpp#L194-L218); [src/timelapse/timelapse_settings.cpp](src/timelapse/timelapse_settings.cpp#L532-L577); [src/recording/output_paths.cpp](src/recording/output_paths.cpp#L160-L181); [src/ui/mainwindow_session_end.cpp](src/ui/mainwindow_session_end.cpp#L99-L101), [L217-L238](src/ui/mainwindow_session_end.cpp#L217-L238); [src/ui/mainwindow.cpp](src/ui/mainwindow.cpp#L2884-L2893)). `ObservingSite` persistence is duplicated between `mainwindow.cpp` (`site/name`) and `sky/site_presets.cpp` (`site`), `time/ntp*` and `output/*` keys are split across multiple files/layers, `autotune/limbBox` is written in `mainwindow.cpp` and read/removed in `mainwindow_autotune.cpp`, and `MainWindow` hits `QSettings` every 1 s (`checkSessionEnd`) and every 250 ms (polar alignment readiness).
3. **Mutable global static UI theme state including a static `QPalette` GUI object** ([src/ui/widgets/theme.cpp](src/ui/widgets/theme.cpp#L12-L23); [src/ui/widgets/theme.h](src/ui/widgets/theme.h#L18-L25); [src/ui/widgets/workspace_mode.h](src/ui/widgets/workspace_mode.h#L57-L60)). `gCurrentTheme`, `gSavedOriginal`, `gOriginalStyleName` and `QPalette gOriginalPalette` violate the no-mutable-static-state rule, couple tests process-wide, and construct/destroy a `QPalette` outside `QApplication`'s lifetime (unsupported in Qt).

**Proposed change.** Introduce one `effectiveObservingSite()` / `effectiveImageScale()` helper in `MainWindow` with one documented precedence rule; move `ObservingSite` / NTP / site-preset / horizon / output-folder / timelapse-profile `QSettings` key ownership into `src/settings/` (keeping every existing key backward-compatible) and cache `site_` / `plateSolveSettings_` in `MainWindow` so 250 ms and 1 s timers never re-open `QSettings`; move `gOriginalPalette` and active theme storage onto a `QApplication` dynamic property (or explicit `ThemeState` passed from `MainWindow` / destroyed on `QCoreApplication::aboutToQuit`) so no Qt GUI object lives at static storage duration.

**Checks.** `watch_settings`, `horizon`, `plate_solve`, `ui`, and new `site_settings` round-trip tests preserving all existing registry/`.ini` keys.

### Design-8. One implementation for sampling, `Frame` helpers, glare margin, folders, batch schema and Unicode map loading

*Proposed on 14 December 2026 following the codebase audit (at commit `8438dc7`). Pending review.*

Six Principle-5 / Principle-4 duplications where concrete drift or platform bugs already exist:

1. **1-D stride sampling causing Bayer channel bias in `auto_tune.cpp` and `clip_overview.cpp`** ([src/autotune/auto_tune.cpp](src/autotune/auto_tune.cpp#L161-L184) `sampleArea`, [L227-L249](src/autotune/auto_tune.cpp#L227-L249) `TemporalNoise::add`; [src/recording/clip_overview.cpp](src/recording/clip_overview.cpp#L192-L200) vs. [src/core/sample_grid.h](src/core/sample_grid.h), [src/sky/sky_exposure.cpp](src/sky/sky_exposure.cpp#L53-L77)). Linear strides hit only 2 of 4 Bayer photosites on even-width sensors (making auto-tune disagree with `skyLevel()` on the same frame), and `clip_overview.cpp:196-197` falls back to measuring masked pixels when `grid.empty()`.
2. **Fragmented `Frame` pixel/layout/metadata helpers with real divergence:**
   - Layout check: [src/recording/spot_checks.cpp](src/recording/spot_checks.cpp#L50-L52) checks only `width`, `height`, `format` (omitting `significantBits`, `alignment`, `bayer`, `data.size()`); [src/recording/event_writer.cpp](src/recording/event_writer.cpp#L348-L352) omits `data.size()`; three other files check all 7 fields.
   - Pixel decoding: [src/core/frame_intensity.h](src/core/frame_intensity.h#L7-L24) is reimplemented in 8+ files (`flash_detector.cpp`, `preview_image.cpp`, `lunar_atlas.cpp`, `clip_overview.cpp`, `flash_photometry.cpp`, `feature_lock.cpp`, `auto_tune.cpp`, `frame_stabilizer.cpp`, and [src/session/star_drift_tracker.cpp](src/session/star_drift_tracker.cpp#L34-L44) which omits high-bit alignment shifting).
   - Also duplicated: `fullScale`/`maximumCode` (5 copies), `midtones()` (`clip_overview.cpp:99-104` vs. `preview_image.cpp:79-84`), `bayerName` (`sky_timelapse.cpp:36-47` vs. `frame.h:142-158`), `captureUtcText` inlined (`sky_timelapse.cpp:219`, `timelapse_session.cpp:1156-1157`), test-frame predicate (3 copies), `median`/`quantile` (7+ copies), `boundedEvenSize` (`ffmpeg_video.cpp:135-147` vs. `event_writer.cpp:421-431`), and `separationArcmin` (`polar_sequence_dialog.cpp:35-41` using less stable `acos(dot)` vs. `polar_alignment.cpp:26`).
3. **`FlashDetector::fitFlashes()` bypasses `aboveCeiling()` (`glare_` margin) on bilinear sub-pixel neighbours** ([src/detection/flash_match.cpp](src/detection/flash_match.cpp#L194-L205) vs. [src/detection/flash_detector.h](src/detection/flash_detector.h#L216-L219)). Checks `mean_[p] > ceiling_` on neighbours `b`, `c`, `d` instead of `aboveCeiling(p, ceiling_)`.
4. **Duplicate unique-folder creation with inconsistent concurrent-`mkpath` retry protection** ([src/recording/recording_writer.cpp](src/recording/recording_writer.cpp#L23-L48) retries `mkpath` 5 times vs. [src/recording/event_writer.cpp](src/recording/event_writer.cpp#L42-L67), [L1700-L1706](src/recording/event_writer.cpp#L1700-L1706), [src/timelapse/timelapse_session.cpp](src/timelapse/timelapse_session.cpp#L34-L45), [src/timelapse/video_exporter.cpp](src/timelapse/video_exporter.cpp#L34-L45)).
5. **Duplicated path canonicalization and batch JSON schema between `BatchScanDialog` and `src/cli/`** ([src/ui/batch_scan_dialog.cpp](src/ui/batch_scan_dialog.cpp#L78-L87), [L653-L741](src/ui/batch_scan_dialog.cpp#L653-L741), [L888-L909](src/ui/batch_scan_dialog.cpp#L888-L909) vs. [src/cli/cli_options.cpp](src/cli/cli_options.cpp#L25-L34), [src/cli/cli_report.cpp](src/cli/cli_report.cpp#L740-L845), [src/cli/cli_runner.cpp](src/cli/cli_runner.cpp#L476-L525)).
6. **`LocalLunarSolver::loadMaps()` uses `cv::imread(std::string)` instead of `QFile` + `cv::imdecode`** ([src/display/local_lunar_solver.cpp](src/display/local_lunar_solver.cpp#L691-L692) vs. [src/display/lunar_atlas.cpp](src/display/lunar_atlas.cpp#L599-L621)). Fails on Windows ANSI code pages when `%LOCALAPPDATA%\SeleneWatch` contains non-ANSI characters in the user profile path.

**Proposed change.** Switch `sampleArea`, `TemporalNoise::add` and `clip_overview`'s noise floor to `sampleGrid()`; add shared `Frame` helpers (`sameFrameLayout`, `frameMaxCode`, `isTestFrame`, `isRawBayer`) in `core/frame.h` / `core/frame_intensity.h` and reuse `frameIntensity`, `bayerPatternName`, `captureUtcText`, `midtones`, `boundedEvenSize` and `polarFieldDistance`; use `aboveCeiling(p, ceiling_)` in `flash_match.cpp`; extract one retry-safe unique directory helper in `recording/output_paths`; extract shared batch JSON / `normalizePathKey` helpers into `recording/` or `settings/` so `cli/` and `BatchScanDialog` share one schema; load NASA maps in `LocalLunarSolver::loadMaps()` via `QFile` + `cv::imdecode`.

**Checks.** `auto_tune`, `overview`, `detection`, `session_record`, `lunar_atlas`, `cli`, `ui`, plus regression tests for Bayer `sampleArea` parity with `skyLevel`, `flash_match` glare-margin exclusion under sub-pixel shift, `spot_checks` layout mismatch rejection, and non-ASCII map directory loading.

### Design-9. Remove duplicate `PreparedBurstFrame` pipeline

*Proposed on 14 December 2026 following the codebase audit (at commit `8438dc7`). Pending review.*

[src/timelapse/stack_processor.h](src/timelapse/stack_processor.h#L43-L54), [L97-L106](src/timelapse/stack_processor.h#L97-L106) and [src/timelapse/stack_processor.cpp](src/timelapse/stack_processor.cpp#L22-L40), [L113-L127](src/timelapse/stack_processor.cpp#L113-L127), [L527-L638](src/timelapse/stack_processor.cpp#L527-L638), [L1270-L1285](src/timelapse/stack_processor.cpp#L1270-L1285) keep a ~150-line parallel pipeline (`PreparedBurstFrame`, `prepareBurstFrame`, `burstFrameToMat`, `stackBurst(PreparedBurstFrame)`, `maxCodeFor`/`shiftFor`) duplicating the live production pipeline (`RawBurstFrame`, `captureRawBurstFrame`, `rawBurstFrameToMat`, `stackBurst(RawBurstFrame)`, `maxCodeForRaw`/`shiftForRaw`). Zero production callers exist in `src/` or `tools/` — only `tests/timelapse_tests.cpp` calls it, so tests exercise a different code path than live captures (Principles 3 & 5).

**Proposed change.** Migrate `tests/timelapse_tests.cpp` to `captureRawBurstFrame` / `stackBurst(RawBurstFrame)` and delete `PreparedBurstFrame`, `prepareBurstFrame`, `burstFrameToMat`, the `PreparedBurstFrame` `stackBurst` overload, and the duplicate `maxCodeFor`/`shiftFor` helpers.

**Checks.** Full `timelapse` suite passing against the live `RawBurstFrame` path.

### Design-10. Remove verified dead code and fix stale header comments

*Proposed on 14 December 2026 following the codebase audit (at commit `8438dc7`). Pending review.*

Pure cleanup of verified unused machinery (Principle 3) and contradicted header comments (Principle 1):

1. **Dead functions, methods and write-only fields (zero production callers/readers across `src/` and `tools/`):**
   - `measureStarWidth` ([src/sky/point_spread.h](src/sky/point_spread.h#L39), [src/sky/point_spread.cpp](src/sky/point_spread.cpp#L233-L320); test-only after Feature-79 dropped star mode — confirm whether to remove its test too)
   - `encodeImagesWithFfmpeg` ([src/recording/ffmpeg_video.h](src/recording/ffmpeg_video.h#L73-L78), [src/recording/ffmpeg_video.cpp](src/recording/ffmpeg_video.cpp#L400-L418))
   - `measureTargetBrightness` ([src/timelapse/stack_processor.h](src/timelapse/stack_processor.h#L172), [src/timelapse/stack_processor.cpp](src/timelapse/stack_processor.cpp#L2224-L2232))
   - `AutoTuneWatch::settledOnce_` ([src/autotune/auto_tune_watch.h](src/autotune/auto_tune_watch.h#L153))
   - `TimelapseSession::postStatus()` ([src/timelapse/timelapse_session.h](src/timelapse/timelapse_session.h#L184), [src/timelapse/timelapse_session.cpp](src/timelapse/timelapse_session.cpp#L615-L624))
   - `RecordingWriter::active()` ([src/recording/recording_writer.h](src/recording/recording_writer.h#L112), [src/recording/recording_writer.cpp](src/recording/recording_writer.cpp#L251-L255))
   - `LunarFeatureSurfaceData::imageSpanKm` ([src/display/lunar_atlas.h](src/display/lunar_atlas.h#L356)), `LunarAtlasTracker::latestFrame()` & `clearLock()` ([L413-L423](src/display/lunar_atlas.h#L413-L423)), `Impl::prevScale` ([src/display/lunar_atlas.cpp](src/display/lunar_atlas.cpp#L1202)), internal-only header export `lunarSurfaceDistanceKm` ([src/display/lunar_atlas.h](src/display/lunar_atlas.h#L312))
   - Always-false `MainWindow::lunarAtlasDimmed_` and dead `if (atlas.dimmed)` branch ([src/ui/mainwindow.h](src/ui/mainwindow.h#L732), [src/ui/mainwindow_atlas.cpp](src/ui/mainwindow_atlas.cpp#L386-L962), [src/display/lunar_atlas_painter.h](src/display/lunar_atlas_painter.h#L71))
   - Write-only `GuidingSummary::speedPxPerFrame` and `calibrationPulses` ([src/recording/nightly_report.cpp](src/recording/nightly_report.cpp#L384-L455))
   - Redundant test-only wrappers `FlashDetector::lastBrightCount()` and `onsetFrameIndex()` ([src/detection/flash_detector.h](src/detection/flash_detector.h#L119-L120))
   - Unused public accessors & post-`a5a2787` leftovers: `FrameStabilizer::activeLockRegion()` ([src/session/frame_stabilizer.h](src/session/frame_stabilizer.h#L68)), `AutoTunePanel::pointWidthMode()` ([src/ui/auto_tune_panel.h](src/ui/auto_tune_panel.h#L118)), `CameraSettingsEditor::roiConstraints()` ([src/ui/cameras/camera_settings_editor.h](src/ui/cameras/camera_settings_editor.h#L65)), `PreviewWidget::pixelSelectionEnabled()` ([src/ui/preview_widget.h](src/ui/preview_widget.h#L49)), `TipsDialog::tipCount()` ([src/ui/tips_dialog.h](src/ui/tips_dialog.h#L34)), unused `#include "mounts/mount.h"` in [src/ui/polar_alignment_dialog.h](src/ui/polar_alignment_dialog.h#L4).
2. **Stale or contradictory header comments:**
   - [src/recording/clip_overview.h](src/recording/clip_overview.h#L25-L26) (*"nothing is held from learning"* vs. `hold = true` in `clip_overview.cpp:220-238`)
   - [src/recording/clip_groups.h](src/recording/clip_groups.h#L157) (*"within 2 s"* vs. `kContinuationSeconds = 1` in `clip_groups.cpp:32`)
   - [src/detection/flash_detector.h](src/detection/flash_detector.h#L17) (`FlashDetector::observe()` → `analyze()`)
   - [src/recording/spot_checks.h](src/recording/spot_checks.h#L114) (missing `"moving_track"`)
   - [src/sky/polar_alignment.h](src/sky/polar_alignment.h#L8), [L77](src/sky/polar_alignment.h#L77) and [src/ui/plate_solve_dialog.h](src/ui/plate_solve_dialog.h#L18) (references to manual/simulator-only polar modes removed in `a5a2787`)
   - [src/timelapse/timelapse_session.cpp](src/timelapse/timelapse_session.cpp#L335-L336) (evicted `rawFullFrame` pool comment vs. `copyRawFrame()` standalone allocation)
   - [src/timelapse/timelapse_session.h](src/timelapse/timelapse_session.h#L248) (`consecutiveSkips_` listed under *"Worker-only session state"* while read/mutated on both source and worker threads under `mutex_`).

**Checks.** Debug & Release builds with `/W4`, `dependency_rules`, and full CTest suite.

## Completed

### Design-2. Source folders by job

**Decided by the maintainer (2026-11-22).** About 60 headers and sources sit at the repository root beside the documents, mixing the processing core, the window and its widgets. PROJECT_DESCRIPTION.md §11 sketched a target layout without adopting it.

**Change.** All code moves under `src/`, one folder per job, with `src/` as the include root, so `#include "cameras/zwo_api.h"` and the other existing folder paths stay as they are. The folders, from the bottom up:

| Folder | Job |
| --- | --- |
| `core/` | The frame and its pool, the memory budget, the test-signal mark, stream and site descriptions, what is watched (`Target`, `Watch`, `CaptureSettings`) |
| `display/` | Converting frames to images for the screen and the clip overviews (`preview_image`, `display_settings`) |
| `detection/` | `FlashDetector`, its settings, results, mask and each watch's defaults |
| `sources/` | `FrameSource`, the synthetic and recorded sources (unchanged) |
| `cameras/` | One adapter per camera family (unchanged) |
| `capture/` | The ring of recent frames, clip assembly (`EventCapture`) and the clip |
| `recording/` | Readers and writers of SER, AVI and the text records, the nightly report (unchanged) |
| `sky/` | Sun and Moon times at the site, the exposure follower, site presets |
| `autotune/` | Auto-tune's decisions and its measuring watches |
| `mounts/` | The `Mount` boundary, `SimulatedMount`, `AscomMount` (moved out of `guiding/`) |
| `guiding/` | Feature lock, calibration, the guider |
| `timelapse/` | Lunar and planetary time-lapses, the sky time-lapse, video export (unchanged) |
| `settings/` | What is saved between launches: named detection profiles, each watch's settings (Design-1) |
| `session/` | `Session`, the frame path from source to capture, preview and guider; test-signal injection, the clock check, the end of a session |
| `ui/`, `ui/cameras/`, `ui/widgets/` | The window, its docks and dialogs; the camera family panels; small reusable widgets |
| `app/` | `main.cpp` and the Windows resource script |

Dependencies point one way: `ui` and `app` may use everything; `session` uses the processing folders; nothing below `ui` includes a window header. **A test reads every `#include` under `src/` and fails on a dependency that is not allowed**, so the directions in the table stay true. `tests/`, `tools/`, `docs/` and `packaging/` stay at the root.

**Checks.** A pure move: `git mv` and include paths only, no other code change, so history follows each file. The full CTest suite on Debug, the Release build and package, and the new dependency test.

**Outcome (2026-11-22).** Done in two commits. The first is the pure move: `git mv` of 185 files into the folders above, the include paths rewritten from the new root, test helpers included from their own folder, and the CMake lists; no other code change. The second:

- **A cycle the move made visible.** `recording/event_writer.cpp` used `timelapse/video_exporter` for the event preview GIF, while `timelapse` uses `recording`. The FFmpeg encoding that is not about time-lapses (`findFfmpegExecutable`, `Mp4Stream`, `encodeStreamWithFfmpeg`, `encodeImagesWithFfmpeg`, `encodeEventPreviewGif`) moved, unchanged, to `recording/ffmpeg_video`; `timelapse/video_exporter` keeps the time-lapse video and re-sharpen. `guiding` uses `recording` (the guide log goes through the event writer), which the table allows.
- **The `dependency_rules` test** reads every `#include` under `src/` and fails on an include its table does not allow, on a folder missing from the table, and on Qt Widgets outside `ui/` and `app/`. A deliberately wrong include (`core/blip.h` including `ui/mainwindow.h`) made it fail with that line named.
- **The table** is in DEVELOPER.md, *Code organization*, with each folder's allowed dependencies; PROJECT_DESCRIPTION.md §11 shows the layout.
- `tools/` and `tests/` stay at the root; the probes include each other as `tools/…` from the repository root.

**Checks run.** Debug build of every target after each commit; the full CTest suite on Debug, 24 of 24 suites passed (the 23 before and `dependency_rules`). **Not run:** the Release build and package, and the real-window E2E test. The Release build in `out\build\release` is the one used for observing, so it was left for the maintainer to rebuild.

**Checks run later (2026-11-22), after Design-1 and Design-3's deferral (commit 0efff9a).** `packaging\make_release.ps1` on a clean tree: the Release build of every target, the full CTest suite on Release (25 of 25 passed, including the offscreen `ui` and `preview` window suites), and both packages (`.zip` and `.msi`) with their checks. The real-window E2E test (`tests\gui_e2e_test.ps1`) on the Release build: GUI E2E TEST PASSED, all four scenarios including the real lunar AVI; its screenshots were checked.

### Design-1. One owner for a watch's saved settings, and the code review's findings

**Decided by the maintainer (2026-11-22).** A code review on 22 November 2026, against the principles in DEVELOPER.md, found these. Each keeps behaviour and every saved setting that an observer can have.

1. **A watch's saved settings have no single owner** (principle 2). Where each watch's settings live in QSettings is decided in five places: `detectionKey`, `captureKey`, `followKey` and `savedWatch` in `mainwindow.cpp`; `watchKey` in `detection_profiles.cpp`; the `watchName(…) + "/autotune/longestExposureMs"` key in `mainwindow_autotune.cpp`; and the `skySlow/timelapse/…` literals in `setupDetectionPanel`. The window also reads and writes every field itself (`savedDetectionSettings`, `saveDetectionSettings`, `savedCaptureSettings`, `saveCaptureSettings`, `loadSkyExtras`, `saveSkyExtras`), about 150 lines of persistence in a 2,900-line window.
   **Change:** a `WatchSettings` module in the core library (no Widgets) owns the key scheme and loads and saves, per watch, its detection settings, capture settings, exposure follower, time-lapse and auto-tune longest exposure, and the watch chosen last. The window asks it and hands the values to the panels and the session. A test checks each watch's keys round-trip and that the keys an observer already has are read unchanged.
2. **The detection settings' field list is written four times** (principle 5): QSettings load and save in the window, and JSON to and from in the named profiles. A field added to one and not the others would be lost silently.
   **Change:** one field list, used by both the watch's saved settings and the named profiles.
3. **The slow sky's auto-tune longest exposure is saved under `sky_slow/`**, while its other settings are under `skySlow/`. One watch, two prefixes.
   **Change:** `skySlow/autotune/longestExposureMs`. No release has the slow sky yet (Feature-35, 22 November 2026), so no observer has the old key and no compatibility path is needed (principle 3).
4. **`MainWindow` keeps the target twice** (principle 2): `target_` is always `watchTarget(watch_)`, set in two places beside it.
   **Change:** keep only the watch; the target is derived from it.
5. **The exposure follower's and the slow sky's time-lapse settings are declared in a window header** (`SkyExtras` and `WatchTimelapse` in `detection_panel.h`), though the core's saved settings and the session use them.
   **Change:** declare them with the watch's saved settings, in the core library.
6. **The guider has its own copy of `utcText`** (principle 5), identical to the one in `recording/metadata_text`, which the guide log's other times use.
   **Change:** the guider uses the shared one.

**Considered and not proposed.** Splitting `MainWindow` into more files by size (the "Avoid" list); a settings framework over QSettings; moving the time-lapse panel's own saved settings out of the panel (it is their only reader and writer).

**Checks.** The full CTest suite; the window test that each watch keeps its own settings; a new round-trip test of every watch's keys.

**Outcome (2026-11-22).** All six done, in one commit after Design-2:

1. **`settings/watch_settings`** (in the core library) owns the keys of each watch's saved settings and loads and saves them: the watch chosen last, detection settings (with the sky's mask), capture settings, the exposure follower, the slow sky's time-lapse, auto-tune's longest exposure, and the named-profiles group. The keys are derived from one group per watch (the Moon's flashes at the root, `moonShadows/`, `sky/`, `skySlow/`), with the shares written out once: both Moon watches keep the Moon's capture settings, and a Moon watch reads the fast sky's follower. The window's helpers became `saveDetectionPanel`, `saveCapturePanel`, `saveSkyExtrasPanel` and `showSkyExtras`, which move values between the panels and the module; `mainwindow.cpp` lost about 150 lines.
2. **One field list** (`detectionFields`, `detectionFromFields`) serves the watch's settings and the named profiles. The profiles' JSON keeps the same keys and values.
3. The slow sky's longest exposure is `skySlow/autotune/longestExposureMs`.
4. `MainWindow` keeps only `watch_`; `target()` derives the target.
5. `SkyExtras` and `WatchTimelapse` are declared in `settings/watch_settings.h`; the Detection panel includes it.
6. The guider uses `utcText` from `recording/metadata_text`.

**Checks run.** Debug build of every target; the full CTest suite on Debug, 25 of 25 passed. The new `watch_settings` suite runs each test in the registry (the program's default store) and in a portable `.ini` (values come back as text): every watch's settings round-trip and stay apart; the keys earlier versions wrote are read unchanged; named profiles store the same fields and read back as saved; invalid values read as the watch's defaults. The window test that each watch keeps its own settings passed unchanged. **Not run:** the Release build and the real-window E2E test.

**Checks run later (2026-11-22), after Design-1 and Design-3's deferral (commit 0efff9a).** `packaging\make_release.ps1` on a clean tree: the Release build of every target, the full CTest suite on Release (25 of 25 passed, including the offscreen `ui` and `preview` window suites), and both packages (`.zip` and `.msi`) with their checks. The real-window E2E test (`tests\gui_e2e_test.ps1`) on the Release build: GUI E2E TEST PASSED, all four scenarios including the real lunar AVI; its screenshots were checked.
