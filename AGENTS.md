# SeleneWatch

SeleneWatch watches the Moon and the sky through a camera, for hours and mostly unattended, and saves the original frames around anything that happens. Its purpose is **evidence**: an observer, or a second telescope, must be able to trust what was saved, when it happened, and what is not known about it. A detection is a candidate, never a discovery.

This file is the big picture. Keep it in mind for every change. The details are in the documents under [What to read](#what-to-read).

## How it fits together

One `Session` runs the whole path of a frame. The window and `SeleneWatchCli` both use it, so what the observer sees live and what a batch scan finds come from the same code.

```text
camera, simulated camera, recording or synthetic source
  └─ Session::onFrame (source thread): a requested test flash is drawn in, then the frame is PUBLISHED: read-only for everyone
       ├─ RecordingWriter    continuous recording, when it is on
       ├─ SkyTimelapse       time-lapse beside the slow sky watch, while Monitoring
       ├─ FrameStabilizer    when it is on, measures once how far the Moon moved, for all searches; the frame itself is never shifted
       ├─ FaintFlashWatch    faint search on its own thread, Flashes watch, while Monitoring; asks for clips
       ├─ FaintMeteorWatch   search for faint meteors on its own thread, Fast sky events, while Monitoring; asks for clips
       ├─ EventCapture       ring of recent frames + FlashDetector → clip → EventWriter → report
       ├─ CollabHoldStore    frames kept for partners' flashes, in the Recover role
       ├─ AutoTuneWatch      noise level for K, when asked
       ├─ Guider             newest frame only → guide pulses to the mount
       └─ preview slot       newest frame only → window, and from there OccultationWatch, which follows the star of an occultation
```

- **Modes:** `Preview` (detection runs, nothing is saved by itself), `Monitoring` (clips and journals), `TimeLapse` and `Stopped`. In `TimeLapse` a frame goes to `TimelapseSession` instead, which stacks bursts and, with two exposures, asks the camera for the exposure of the next burst, and the shadows detector may watch for transits in the gaps; the guider and the preview go on as before.
- **Watches:** Moon flashes, Moon shadows, fast sky, slow sky. Each has its own saved settings.
- **Three checks look for flashes** in the same frames: standard detection, enhanced detection and the faint search. They share the mask, **Ignore brighter than**, its margin and the stabilization. One flash gets one recording, whichever of them finds it.
- **A clip can start in six ways:** the detector, **Save now**, a faint find that the live detection did not catch, a find of the search for faint meteors, a partner's flash (Recover), and the transit watch of a time-lapse. All of them end in `EventWriter`.
- **Watch together:** the window passes flashes from `Session` to `CollabDialog`, and `CollabClient` sends small messages to the Go server. No video is sent. SeleneWatch, the server and the Python client share one protocol.
- **The observer's AI agent** prepares a watch: `SeleneWatchCli live` → `AgentLinkServer` → `LiveAgent` in the window, which calls what the buttons call. A trial is Monitoring into a folder of its own.
- **The nightly report** is built from the saved files, not from memory. What was not written to a file cannot appear in it.
- **Time-lapse processing** (`ResharpenDialog`) works on saved stacks after the capture. It shares its stacking and alignment code (`stack_processor`, `tile_alignment`) with the live time-lapse.

## Check every change against this list

Several of the most serious problems found in reviews were not errors inside the new feature. The feature worked, but one of these had been forgotten. Go through the list before writing code, and again before committing.

| Ask | Why |
| --- | --- |
| **Evidence:** does it alter pixels, frame times, gaps or journals, or claim more than was measured? | The [evidence rules](PROJECT_DESCRIPTION.md#4-evidence-rules) change only by a recorded decision. |
| **Test flashes:** does it handle `hasTestFlash` and `isTestFrame`? | A test flash is marked in every file, is never sent to a group, and never counts as evidence. |
| **Time:** does it work with a live camera, a dated recording, an undated recording and a loop? | `timestampKnown` and `replayed` tell them apart. An unknown time stays unknown; it is not zero and not "now". See the [time model](PROJECT_DESCRIPTION.md#5-time-model). |
| **Modes and watches:** what does it do in each mode and watch, during a continuous recording, and in `SeleneWatchCli`? | A feature that works in one combination can fail in another. |
| **Three flash checks:** does it treat all three alike, and is one flash still saved once? | The faint search once ignored the mask and used a margin of its own. |
| **Place:** does it mean a place on the Moon or on the camera? | The mask, hot pixels and sensor hits stay with the camera. Learned brightness, flicker and coordinates follow the drifting Moon. |
| **All clips:** does it hold for the six ways a clip can start, and for a clip without `event.ser`? | Clips from Recover once lacked facts and ignored **Disk reserve**. The video of a clip from a recording can be [left in the recording](implemented%20features.md#feature-106--evidence-without-videos). |
| **Colour:** raw Bayer, RGB, and 8 and 16 bits? | Some searches work only on mono frames. Then say so in the window; do not fail silently. |
| **Frame path:** can the source thread ever wait for a disk, the window, the mount or the network? | Camera frames would be lost. Use a bounded queue to a worker, and count what does not fit. |
| **Window:** is slow work (solving, decoding, large pictures, waiting for a process) in a worker? | The window must stay usable during the night. |
| **Memory and disk:** is it charged to the one **RAM ceiling**, and does it respect **Disk reserve**? What if the disk is slow, asleep or full? | The capture always comes first; extras give way. |
| **Ending:** what if Monitoring stops, the camera disconnects, the group changes or the program closes while work is pending? | A late result must never land in another watch, group or report. See `Session::finishingWork` and `runId`. |
| **More than one:** two flashes in one clip, two at the same place, two partners at once? | Each needs its own identity, time and result. |
| **Group watch:** what will partners see? | Protocol document, server, Python client and tests change together. |
| **Settings:** saved only through `settings/watch_settings`, per watch, with older saved values still read? | The observer's settings are never lost. |
| **Output:** are the report, the event page, the batch report and the MANUAL's list of files up to date? | The observer meets the result there. |
| **Privacy:** can the observer's place or name reach a file in the repository, a picture, a commit or a partner? | Partners get only a coarse place name. |
| **Simpler:** could the feature do less, or work in one way instead of several? | The maintainer prefers less complexity and wants to hear such proposals. |

## Decisions that stand

The maintainer decided these. Do not propose the opposite again without new facts.

- **Early notices stay** in Watch together. They let a small telescope keep its frames and support a flash that it would never have detected alone. ([Feature-95, fix 3](implemented%20features.md#fix-3--a-check-must-belong-to-one-event-one-group-and-one-watch))
- **An uncertain find is kept, and confirms nothing.** Recover saves the frames of a possible find as "inconclusive". "Not seen" needs frames of the whole search time. ([Feature-95, fix 5](implemented%20features.md#what-was-built-for-fixes-5-and-10-and-h7d))
- **The report of a group watch is written once, when the watch ends.** ([Feature-95, fix 1](implemented%20features.md#fix-1--one-final-report-when-the-watch-ends))
- **Reports say what was measured, not what it might have been.** Guessed kinds were tried and were mostly wrong. ([Feature-46](implemented%20features.md#feature-46--a-nightly-report-that-shows-what-was-measured))
- **Suspicious spots are labelled, not thrown away.** Many real faint flashes last one frame. ([Feature-79](implemented%20features.md#feature-79--fewer-false-flash-candidates-on-an-earthlit-crescent))
- **Keep flashes outside the lunar disk.** Position relative to the limb is for review only. It never removes, hides or downgrades a candidate. ([Feature-142](features.md#feature-142--flash-persistence-motion-and-the-lunar-limb))
- **No further lines on the flash page for now.** The light left in the next exposure, the movement and the distance to the Moon's edge were proposed and set aside. The σ values, the light curve and the nightly report show nearly all of it. ([Feature-142](features.md#feature-142--flash-persistence-motion-and-the-lunar-limb))
- **The three flash checks stay side by side, and a find of any of them is treated alike.** Standard detection always runs, the faint search is on from the start, enhanced detection is an option. Each find gets a clip of the same length, however many there are, and the group hears of each flash once. Only a faint find that the end of the frames left with too few frames after it is saved with a remark and not sent. The faint search decides 40 frames after a flash, so its message comes later. On mixed clips only the presentation differs (dashed marks and folded faint finds on the event page); clip length, group messages, filters and counts stay alike for all three checks. ([Feature-126](implemented%20features.md#feature-126--faint-finds-like-all-other-finds), [Feature-112](implemented%20features.md#feature-112--three-checks-side-by-side-and-one-recording-for-each-flash), [Feature-113](implemented%20features.md#feature-113--the-faint-search-always-saves-clips-and-one-margin-for-all-three-checks), [Feature-133](implemented%20features.md#feature-133--hot-pixels-in-the-faint-search-and-how-faint-finds-appear-in-clips))
- **Flash overviews and evidence.** A faint flash opener uses the same brightening overlay as an automatic flash, and its small pictures stay at the find. In a clip of faint finds only, the text and all pictures are about one find, the one with the highest score. **Flash evidence** opens expanded in **Flash Analysis**, shows the readings of the faint search itself and marks the frames of its score, without a second fit. The search's own count of lit frames is not shown. ([Feature-135](implemented%20features.md#feature-135--flash-evidence-for-faint-finds))
- **The choice about videos holds for all three checks.** All clips use the same time before and after the flash. There are no small recordings beside the clips. ([Feature-126](implemented%20features.md#feature-126--faint-finds-like-all-other-finds), [Feature-123, fix 6](features.md#third-review-and-decisions-27-december-2026))
- **Only keep meteors keeps only likely meteors.** A clip that was checked and shows no fast track loses its video. One that could not be checked keeps it. A few false ones are fine: no stricter rule, because it could lose real meteors with a wider field or a faster camera. ([Feature-80](implemented%20features.md#only-likely-meteors-keep-their-video-31-december-2026))
- **Sky clips are joined like the Moon's.** A later clip joins only an event that is a straight track by itself, at about the same speed. Inside one sky clip, a steady motion through at least three places makes it **Moving**, whatever twinkles elsewhere, and a second moving light is named too. This replaces the decision of 14 December 2026 to keep the sky's own rules. ([Feature-145](features.md#what-was-built-for-part-1-of-feature-145-1-january-2027))
- **A faint streak is traced through its sky clip, and the text says so.** The writer looks in the frames in memory for light on the path of what the detector saw. Such a path makes the clip **Moving**, with "1 detected, 13 traced". The detector's own lines stay as they are. The pictures and the σ of a **Moving** sky clip are about the light that moves, also when a particle hit was brighter. For **Only keep meteors** a path is one more reason to keep a video, never one to remove it. ([Feature-145](features.md#what-was-built-for-part-2-of-feature-145-1-january-2027), [after the night of 1–2 January](features.md#after-the-night-of-12-january-2027))
- **The live search for faint meteors adds frames together and limits nothing.** With a fast camera, 25 to 50 searched pictures a second are made of all its frames, and a line names the exposure that would give about 30. There is no limit for the frame rate. Its limit is 11 σ for three pictures together, chosen by counting on saved clips. In the watch it is off at first. A clip with such a find keeps its video, and the find is a trigger of its own also when the detector saw the same light. A lost frame does not make it learn the sky again. There is no pause after many finds, unless a counted night shows that it is needed. ([Feature-148](features.md#what-was-built-in-step-3-2-january-2027))
- **Lost coordinates are looked for once.** After a cloud, or when the camera is opened again, SeleneWatch tries once with the solver the observer chose. If that fails, it does nothing more by itself. ([Feature-137](implemented%20features.md#feature-137--closing-a-watch-and-coordinates-after-a-cloud))
- **After Stop, the window shows that it is still closing,** and the report waits for the place of the last flash. ([Feature-137](implemented%20features.md#feature-137--closing-a-watch-and-coordinates-after-a-cloud))
- **What is not watched is set in one place.** **Ignore brighter than** and its margin apply to all three checks exactly as the observer set them. ([Feature-113](implemented%20features.md#feature-113--the-faint-search-always-saves-clips-and-one-margin-for-all-three-checks))
- **Get ready only shows.** The list of preparations never blocks **Start monitoring** and changes nothing by itself. Its first step is always the place and the telescope. ([Feature-131](implemented%20features.md#feature-131--get-ready-for-a-flash-watch))
- **The program measures the noise, the observer chooses K.** **Measure noise level** offers a K; the starting settings stay K 6 with 8 pixels. No other advice on detection settings by the program. An AI agent gives none for an earlier night. ([Feature-109](implemented%20features.md#feature-109--k-close-to-the-noise-a-fine-bar-the-measured-noise-level-and-auto-tune), [Feature-103](implemented%20features.md#feature-103--the-faintest-flash-you-would-catch-now), [Feature-102](features.md#feature-102-decisions))
- **Focusing a wide lens comes before setting up the meteor watch.** In **Measure → Focus**, any exposure that gives a steady reading of the star is right. SeleneWatch looks for a star and such an exposure itself when a button is pressed, up to about 200 ms, and puts the observer's exposure back at the end, and before anything is recorded. It sets the exposure once for a star, before the lens is turned, with room for a sharper star. Then the exposure stays, also when the star gets overexposed. It says **Close to best seen** and never claims the best focus. Afterwards the observer chooses the watch exposure and gain and measures the background separately. ([Feature-147](features.md#after-the-first-evening-with-a-real-lens-2-january-2027))
- **The focus meter for the telescope only reports.** In the watches of the Moon and in **Time-lapse** it shows the present width of the Moon's edge or of a star, the best one and a graph. It starts by itself, changes no camera setting and gives no advice. The **Focus** tab of the sky watches stays as it is. ([Feature-149](features.md#feature-149--a-focus-meter-for-the-telescope))
- **An agent may set everything in a live setup, and the observer starts the watch.** It sees the picture, the measured noise and a trial, so it may also choose K. There is no command that starts a watch, and no **Put my settings back**. The agent may calibrate and start guiding, and only that guiding goes on after the observer's start. ([Feature-119](implemented%20features.md#decisions-of-the-maintainer-on-feature-119))
- **Guiding uses the automatic box of the stabilization.** **Calibrate** takes it by itself when there is no lock; **Start guiding** does not. **Start guiding** keeps the Moon where it is at that moment ([Feature-128](implemented%20features.md#feature-128--guiding-starts-where-the-moon-is)). **Draw lock box** stays for a box of the observer's, and only such a box replaces the one of the stabilization. ([Feature-121](implemented%20features.md#feature-121--the-automatic-box-also-for-guiding))
- **The obstruction map says what the camera can see.** It does not limit where the telescope travels. ([Feature-95, fix 8](implemented%20features.md#decision-on-fix-8-23-december-2026))
- **While observing, the mount gets only guide pulses,** and a stop of tracking at the end if the observer chose it. Slews exist only in supervised polar alignment, each with its own approval, and in **Go to…**, with one approval for a run. Neither works during a watch. The one planned exception, small checked GoTos on alt-azimuth mounts, is not built. ([Mount guiding](PROJECT_DESCRIPTION.md#mount-guiding), [Feature-71](features.md#feature-71--guiding-on-alt-azimuth-mounts))
- **Polar alignment, Go to… and Occultation are opened from the Tools bar only,** not from the **Session** menu. In a narrow window they show only their icons. ([Feature-144](features.md#what-was-done-about-the-implementation-review-of-feature-144-1-january-2027))
- **The polar alignment assistant and Go to… are switched on in the source** (`kPolarAlignmentEnabled`, `kGoToEnabled`) since 31 December 2026, because the maintainer is trying them on a real mount. If a release is built before that, the maintainer says so and both go off. Ask before building one. Practice needs drawn stars, a mount simulator and the testing tools, checked again before every slew. A simulated picture never moves a real mount. ([Feature-124](implemented%20features.md#feature-124--a-simulated-sky-for-the-polar-alignment-assistant), [Feature-116](implemented%20features.md#feature-116--stabilization-on-from-the-start-polar-alignment-switched-off-and-missing-credits))
- **A mount simulator opens only after Connect.** Choosing the simulated camera starts no other program. ([Feature-124](implemented%20features.md#decisions-of-the-maintainer-on-feature-124))
- **Go to… is built for real mounts.** It may change the side of the pier, and the warning says so. ([Feature-129](implemented%20features.md#feature-129--go-to-the-moon))
- **Go to… has one approval and one Sync for a whole run.** The observer may start from any place. The mount decides whether it takes the Sync: SeleneWatch has no limit of its own and only warns when the mount is far off. After a refused Sync there is no slew. EQMOD keeps each Sync as an alignment point, so there is only one, and none close to the pole. ([Feature-143](features.md#feature-143--go-to-the-moon-and-the-planets))
- **An asteroid occultation stays easy:** choose the star, go there, record. Guiding is recommended and never required, and other programs measure the video. It is recorded in Preview, switched on by the observer after pointing, and the settings stay free until it starts. While it waits, **Go to…**, solving and the ordinary **Record** are switched off. A star gets its name only when place and brightness fit. While its window is open, guiding on another star is offered with every watch, without the limit of the pulse speed. A Gaia account of the observer's is optional. ([Feature-144](features.md#feature-144--asteroid-occultations-go-to-the-star-know-it-and-time-it))
- **A crooked mount is aligned in two steps.** Up to 5° off, the knobs. From 5° to 15°, first the whole tripod after two views, then a new run for the knobs. Above 15° the run ends and says how to turn the mount. ([Feature-125](implemented%20features.md#feature-125--polar-errors-up-to-15-in-two-steps))
- **The main window stays locked during a polar alignment.** A click there could end the run. **Exposure** and **Gain** are offered in the two alignment windows instead. ([Feature-127](implemented%20features.md#feature-127--exposure-and-gain-during-a-polar-alignment))
- **Re-aligning a time-lapse has three choices:** Off, **Feature box** (moves the whole picture) and **Multi-point (tile alignment)**. One shift and turn from many points is gone, and so is taking over the choices of an earlier result. A stack that finds fewer than a quarter of its points keeps its saved alignment, stays in the video and is named. ([Feature-138](implemented%20features.md#feature-138--one-multi-point-alignment-for-time-lapses))
- **Two exposures in a time-lapse are for planets only.** Not for the Moon and its earthshine, to keep it simple. The planet keeps its high gain and very short exposure; the long one, at the same gain and at most 0.9 s, is for the moons. Each interval has one short and one long burst. Guiding goes on during the long exposure, on the middle of the overexposed disk. **Find the exposures…** only measures and shows, and changes the camera only when a button is pressed. A moon is judged by its signal-to-noise in the stack, never by the histogram. All of it is built and tried with drawn planets; an evening with a real planet is [still to come](features.md#work-plan-for-part-b). ([Feature-141](features.md#feature-141--hdr-time-lapse-of-a-planet-and-its-moons))
- **No automatic protection of moving shadows** in tile alignment. The observer draws exclusion zones or removes points. ([Feature-96](implemented%20features.md#feature-96--tile-alignment-for-steadier-sharper-lunar-time-lapses))
- **Review findings that were set aside** are listed with their reasons under [Not now](implemented%20features.md#not-now). Read the list before reporting a finding.

When the maintainer makes a decision of this kind, record it in the feature's section and add one line here.

## What to read

Read these before changing code: [evidence rules](PROJECT_DESCRIPTION.md#4-evidence-rules), [time model](PROJECT_DESCRIPTION.md#5-time-model) and [architecture](PROJECT_DESCRIPTION.md#6-architecture), then [principles](DEVELOPER.md#1-principles-and-design-rules), [patterns](DEVELOPER.md#2-design-patterns-in-use) and [working rules](DEVELOPER.md#4-working-rules). After that, read what belongs to the area:

| Area | Code under `src/` | Read |
| --- | --- | --- |
| Impact flashes, faint flashes, noise level, **Get ready** | `detection/`, `capture/`, `session/`, `autotune/`, `ui/flash_ready*` | [FLASH_DETECTION.md](FLASH_DETECTION.md); before changing a check, [the measured comparison](docs/three-searches.md) |
| Shadows | `detection/` | [docs/darkening-trigger.md](docs/darkening-trigger.md), [docs/shadow-motion.md](docs/shadow-motion.md) |
| Watch together | `collab/`, `recording/collab_*`, `ui/collab_*`; also `server/`, `clients/python/` | [COLLABORATIVE_WATCHING.md](COLLABORATIVE_WATCHING.md), [docs/collab-protocol-v1.md](docs/collab-protocol-v1.md) |
| Time-lapse | `timelapse/`, `ui/resharpen_dialog` | [MANUAL section 3](MANUAL.md#3-time-lapses-of-the-moon-and-the-planets) and the time-lapse entries of [How to add](DEVELOPER.md#3-how-to-add) |
| Guiding, polar alignment, Go to… | `guiding/`, `mounts/`, `sky/`, `session/polar_sequence`, `session/goto_run`, `ui/mainwindow_mount.cpp` | [Polar alignment](PROJECT_DESCRIPTION.md#polar-alignment), [Mount guiding](PROJECT_DESCRIPTION.md#mount-guiding) |
| Lunar Atlas and solving | `display/`, `ui/lunar_atlas_*` | [MANUAL, Lunar Atlas](MANUAL.md#lunar-atlas), [Code organization](DEVELOPER.md#10-code-organization-and-extension-boundaries) |
| Asteroid occultations | `sky/star_*`, `session/star_watch`, `recording/occultation_note`, `ui/occultation_*`, `ui/mainwindow_occultation.cpp` | [MANUAL, Asteroid occultations](MANUAL.md#asteroid-occultations), [Feature-144](features.md#the-design-that-is-built) |
| Focusing a wide lens or a telescope | `sky/star_focus`, `sky/focus_guide`, `sky/focus_meter`, `ui/focus_*` including `ui/focus_meter_tab`, `ui/measure_panel`, `ui/mainwindow_focus.cpp`, `ui/mainwindow_focus_meter.cpp` | [MANUAL, Focus](MANUAL.md#focus), [Focusing a telescope](MANUAL.md#focusing-a-telescope), [Feature-147](features.md#what-was-built-for-feature-147-1-january-2027), [Feature-149](features.md#what-was-built-for-feature-149-2-january-2027) |
| Cameras | `cameras/`, `ui/cameras/` | [Camera support](PROJECT_DESCRIPTION.md#camera-support), "A camera family" in [How to add](DEVELOPER.md#3-how-to-add) |
| The observer's agent | `ui/live_*`, `ui/agent_dialog`, `ui/mainwindow_agent.cpp`, `remote/agent_link` | [MANUAL 1.10](MANUAL.md#110-letting-your-ai-agent-set-up-a-watch-experimental), [Feature-119](implemented%20features.md#feature-119--your-agent-sets-up-the-watch) |
| Simulated camera | `simulation/`, `ui/cameras/simulated_camera_panel` | [MANUAL, The simulated camera](MANUAL.md#the-simulated-camera), [Feature-118](implemented%20features.md#feature-118--a-simulated-camera-with-a-real-looking-moon), [Feature-122](implemented%20features.md#feature-122--more-cameras-in-the-simulator-and-lost-frames-that-are-real), [Feature-124](implemented%20features.md#feature-124--a-simulated-sky-for-the-polar-alignment-assistant) (stars) |
| Reports and saved files | `recording/` | [MANUAL section 8](MANUAL.md#8-the-report-and-the-saved-files) |
| Batch scans | `cli/`, `ui/batch_scan_dialog` | [MANUAL, Annex B](MANUAL.md#annex-b-command-line-scanner-selenewatchcli) |

- **Open work** is in [features.md](features.md). Open design work is in [DESIGN-IMPROVEMENTS.md](DESIGN-IMPROVEMENTS.md); an item there is a proposal until the maintainer has decided it.
- **The reasons behind finished work** are in [implemented features.md](implemented%20features.md). It is very long: search it for the feature's number or name, and do not read it from the start.
- **Build, test and release** instructions are in [DEVELOPER.md](DEVELOPER.md#9-running-tests-and-manual-probes). If present, `local environment.txt` holds workstation paths, tool versions and test-data locations. Keep that file local.

## Working rules

- **Check for an active observing run** before building or running from `out/build/release` or starting desktop tests. Never overwrite the observer's settings or output. See [Working rules](DEVELOPER.md#4-working-rules).
- **Follow the maintainer's principles** in [DEVELOPER.md](DEVELOPER.md#1-principles-and-design-rules): readable code, clear boundaries, no abstraction without a real need, a few patterns applied consistently, one implementation of each behaviour.
- **Keep the documents true in the same change:** [README.md](README.md), [MANUAL.md](MANUAL.md) and [DEVELOPER.md](DEVELOPER.md) for controls, build options and packaging; this file when the picture above, the list or a decision changes.

## Features

- **Explicit IDs.** Proposals and completed work have IDs such as `Feature-104`.
- **"How it fits" comes before code.** Every new feature in [features.md](features.md) has a short section with this name, which the maintainer reads first:
  1. What the observer gets, in one or two sentences.
  2. Where it joins the picture above, and which existing code it uses instead of writing its own.
  3. The rows of the list above that matter for it, with an answer to each. One line names the rows that do not apply.
  4. What could be left out to keep it simpler.
- **Preserve full detail in history.** When a completed feature moves from [features.md](features.md) to [implemented features.md](implemented%20features.md), move the whole section, with specifications, review notes, reasons and acceptance criteria. Do not condense it. That file is an append-only record of what was built and why.
- **User documentation** (README, MANUAL, website) follows [Writing the user documentation](DEVELOPER.md#writing-the-user-documentation): plain words, the observing workflows in the same order, only what was measured, and every picture labelled for what it is.

## Commits and reviews

- **Always commit verified work.** Stage only your own changes, commit with a descriptive message and a validation summary, and push, unless a design or decision point needs the maintainer first.
- **Credit AI assistance** with a `Co-Authored-By:` trailer and a brief note in the commit body.
- **Reviews** report findings with evidence: the affected code and the practical consequence for the observer, in the form described in [Reporting issues and code reviews](DEVELOPER.md#reporting-issues-and-code-reviews). If there are none, say "No actionable findings" and name any limits on what was verified. Apply fixes only when the maintainer asks.

## Licensing and third-party dependencies

SeleneWatch is open source under the **BSD 2-Clause ("Simplified") License**.

1. **Preserve the project license.** All original code stays under BSD-2-Clause. Do not modify or replace `LICENSE` without explicit approval.
2. **Qt.** Use Qt 6 under its open-source LGPLv3 terms, linked dynamically.
3. **Avoid incompatible dependencies.** Prefer permissive licenses (BSD, MIT, Apache-2.0) and LGPL-compatible libraries. Do not introduce GPL-only Qt modules or other strongly copyleft dependencies without discussing the implications and obtaining approval.
4. **Track dependencies** in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md): version, license, official source and obligations. This includes Qt modules, camera SDKs, image-processing libraries and incorporated third-party code.
5. **Respect attribution.** Preserve copyright notices and required license texts. Do not copy external source code without checking its license.
6. **Before distributing binaries,** verify all dependency licenses. For LGPL-covered Qt libraries, ensure the notices, license texts, availability of the corresponding Qt source, and users' ability to replace the libraries with compatible modified versions.
7. **Report the trade-offs** when a dependency brings significant licensing restrictions, and propose alternatives, rather than introducing it silently.
