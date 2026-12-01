# SeleneWatch features

Open proposals, ideas not yet proposed, and what remains to check in the field. What is already in the program, with its full design and review history, is in [implemented features.md](implemented%20features.md). When moving completed features to `implemented features.md`, append them in full detail without removing or condensing specifications, review notes, or design decisions.

On 21 November 2026 every feature whose software was complete moved there: Features 5, 8, 9, 10, 12, 13, 14, 16, 17, 18, 22 to 26 and 28 to 31, and Feature-32 once it was built the same day. Feature-33 to Feature-44 followed on 22 November 2026, Feature-45 to Feature-49 on 23 November 2026, Feature-50 on 24 November 2026, and Feature-51 on 25 November 2026. Their remaining checks at the telescope or on hardware are listed under [Field validation](#field-validation) at the end of this file.

## Contents

| Feature | Focus | Status |
| --- | --- | --- |
| [Feature-27 — Detector tuning, capture status and nightly review](#feature-27--detector-tuning-capture-status-and-nightly-review) | Explain detector feedback, show what is being saved, review a night's coverage and candidates, and validate tuning on earthshine | Item 3 (nightly review) implemented; items 1 and 2 proposed |
| [Feature-57 — Lunar Atlas tracking review](#feature-57--lunar-atlas-tracking-review) | Verify the tracking fixes and record remaining problems at the settling boundary and in overlay updates | Review complete. Follow-up open. |
| [Feature-58 — Local lunar solver review](#feature-58--local-lunar-solver-review) | Check offline solving, the coordinates saved in flash reports, and solver failure and fallback behavior | Review complete. Follow-up open. |
| [Ideas not yet proposed](#ideas-not-yet-proposed) | Work set aside in earlier features, waiting for data, hardware or a decision | Not proposed |
| [Field validation](#field-validation) | Checks of implemented features that need the sky, a mount or a camera | Open |

## Feature-27 — Detector tuning, capture status and nightly review

*Proposed on 21 November 2026 following a review of the observing workflow.*

The existing observing modes fit three different jobs. Monitoring preserves unexpected events and their lead-up, Record covers the full interval of a predicted event, and Time-lapse stacks selected frames to show gradual change. Display stretch lets the observer examine faint earthshine while the SER retains the original samples. Keep those choices. This proposal addresses what the observer needs to know while tuning, during capture and the following morning.

### 1. Explain what the sensitivity trace measures

The quick start advises raising K above the ten-second peak trace. The slider help says a mark beyond K would trigger. A single noisy pixel can produce that mark. The detector also tests connected patch size and shape and, when selected, confirmation on a second frame. Following the current advice can cost sensitivity even when the detector was already rejecting the peaks. In the terminator replay, K=6 recovered four of five marked flashes. K=24 produced a quiet control run and recovered one of five. These are results for that particular recording. [Quick start](README.md) · [Slider help](src/ui/detection_panel.cpp) · [Replay measurements](docs/reference-and-manual-validation.md)

Update the trace label, help and observing instructions to explain the peak in pixel-noise units. Direct observers to **Would trigger** for the detector's actual decision and to a marked test flash to check recovery at a chosen position, amplitude and duration. This wording correction can ship independently of Feature-26.

### 2. Say what is being saved

An observer can press **Record** in Preview and see “capture OFF” above a running recording readout. Name the two activities explicitly. For example, while a SER is being written in Preview, show **Automatic event clips off · Continuous recording on**. In Monitoring, show whether automatic clips are armed and whether a continuous recording is also running. Keep recording failures visible. [Mode banner](src/ui/mainwindow.cpp) · [Observing modes](MANUAL.md)

### 3. Make the first event-browser view a night in chronological order

After a patrol, the observer already has an overview, a short animation and raw frames for each saved clip. The harder question is “When was I watching, and which candidates deserve another look?” Show Monitoring intervals and known interruptions alongside the candidates. For example, a sky-follower exposure change briefly restarts Monitoring. A quiet interval, a known interruption and a candidate whose clip could not be saved should each be identifiable. Where older logs establish only the start of an interval, show its end as unknown. [Sky patrol and saved outputs](MANUAL.md)

Let the observer step through candidates using the existing overviews and animations, open the original clip, and mark a candidate for follow-up. Store that decision beside the evidence. Start with the candidate log and clip metadata. Record any missing Monitoring boundaries needed to establish coverage for future nights.

**Implemented for nightly review.** Each intentional Moon or Sky monitoring run owns its logs, triggered clips, continuous recordings and offline HTML report. The finished report is offered in the main window and can be reopened from the Session menu. Coverage, events grouped by what was measured (Feature-46), clip previews, trigger outcomes and follow-up marks support morning review. The other Feature-27 proposals and lunar field calibration remain open. [User manual](MANUAL.md)

### Field validation and acceptance

- In Preview, use an isolated above-K pixel that fails the configured minimum patch size. The trace shows the peak and the detector reports no candidate. The quick start and in-app help explain both readings consistently.
- Exercise Preview and Monitoring with continuous recording both on and off. In each combination the banner correctly names both activities, including after recording stops or fails.
- Review a watch with zero candidates and a watch containing a known interruption, a saved clip and an unsaved candidate. The observer can account for each outcome, open a saved preview and find their follow-up mark after reopening the night.
- Make a representative earthshine recording the next lunar validation milestone. Replay the same span with candidate settings under consideration for Feature-26. Count candidates and clips requiring review on the original data. In separate marked trials, report flashes recovered out of those injected, with their positions, amplitudes and durations. Use both measurements when choosing an observing profile. [Open lunar calibration work](docs/feature-9-validation.md)

---

## Feature-57 — Lunar Atlas tracking review

*Reviewed on 1 December 2026 at `b690271`.* [Implementation and original review](implemented%20features.md#feature-57--lunar-atlas-tracking-and-settling)

The windowed correlation now works on copies in both the tracker and the solve stacker. The stacker also skips frames with weak matches or large shifts. The tracker checks the saved terrain before declaring a slew, keeps the old reference through a loss of match, and hides its labels after three bad anchor samples. In the same 30-second, real-time ping-pong replay used for the first review, the revised tracker stayed locked for all 1,051 samples across three simulated solve points, continuing past both reversals in each run. The earlier implementation stayed locked for 206 of those samples and differed by up to 41 native pixels from a fresh-reference comparison. The revised tracker agreed with that comparison at the precision recorded by the probe. [Windowed correlation and stacker](src/display/lunar_atlas.cpp#L102) · [Tracker](src/display/lunar_atlas.cpp#L1079)

### Open findings

- **P2 — A solve can start on the first frame of a pan.** The five-second timer continues through a single moving sample, and the same sample can enter **Settled · ready** and request auto-identification even though it was excluded from the steady stack. In a direct tracker check, a 28 px jump at 5.000 s reported 36.1 px/s and requested an automatic solve from the earlier buffered field. A second 28 px jump at 5.128 s put it in **Moving**. Tolerate an isolated wobble by preserving elapsed progress, but require a new steady sample before enabling either identify button or spending an automatic solve attempt. [Settling state](src/display/lunar_atlas.cpp#L1173) · [Automatic solve admission](src/ui/mainwindow_atlas.cpp#L224)
- **P2 — Subpixel drift can accumulate without moving the drawn overlay.** The window compares each new shift with the last measured shift and advances that comparison value even when it skips the repaint. A steady 0.2 px per sample can therefore leave the drawing behind indefinitely while the coordinate readout follows the new position. Compare against the last shift actually rendered, and test that small steps add up to a redraw and keep the drawing and cursor readout in agreement. [Overlay update](src/ui/mainwindow_atlas.cpp#L168) · [Cursor readout](src/ui/mainwindow_atlas.cpp#L475)
- **P2 — A solve for different frame dimensions can be accepted at zero drift.** When a current frame is supplied and its dimensions differ from the solve reference, the comparison is skipped and the same success path used for the identical frame is taken. A 192 × 160 reference paired with a 256 × 160 current frame returned `matched=true`, correlation 1 and **Locked**. Reject geometry changes when applying an in-flight result. Keep the zero-shift success for an explicitly identical reference. [Result matching](src/display/lunar_atlas.cpp#L932)
- **P3 — Natural playback completion clears a valid Atlas overlay.** This is an existing Atlas integration issue. The stream cleanup preserves the overlay only for the reason `recording ended`, while the natural end handler calls it with the default `stopped`. That also discards a pending result, which matters more with the startup wait and a local solve that can take several seconds. Check a short recording that reaches the end during solving and one that reaches it after a valid solve. Define separately whether a clip shorter than the five-second startup gate can be solved from its final frame. [Cleanup](src/ui/mainwindow.cpp#L3863) · [Natural end handler](src/ui/mainwindow.cpp#L4257) · [Default argument](src/ui/mainwindow.h#L342)

## Feature-58 — Local lunar solver review

*Reviewed on 1 December 2026 at `b690271`, including the shared EventWriter solver and faster flash-report path.* [Implementation and original verification](implemented%20features.md#feature-58--local-offline-lunar-plate-solver-lunar-atlas--flash-reports)

### Correctness findings

- **P1 — Later flash triggers are projected through the first trigger's frame.** The clip builds one stack aligned to the first qualifying trigger and embeds the same solved view in every worksheet. Each worksheet projects its own raw trigger pixel into that common stack using only the image-size ratio. Any drift or registration shift between trigger frames gets interpreted as a different lunar position. In a controlled clip with two triggers on the same point and a 32 px translation between them, the actual report code placed them **237 km apart**. The report needs the transform from each trigger frame into the stack, or a stack centered on that trigger. If registration fails for a trigger, leave its coordinates unavailable. The same mapping is used by the online re-solve in the worksheet. [First-trigger stack](src/recording/flash_photometry.cpp#L207) · [Common trigger mapping](src/recording/flash_review.html#L446) · [Offline coordinates](src/recording/flash_review.html#L636)
- **P1 — Unknown capture time can produce apparently verified coordinates with no accuracy qualification.** The undated path fixes the apparent disk-center longitude and latitude at zero. Matching can adjust scale, rotation and translation, but the result still uses that assumed lunar orientation. A controlled full-disk image with known orientation passed as solved with and without UTC. Without UTC, the score was 0.606, high enough for the **verified** verdict, while the returned positions differed by about **21 km at disk center** and **62 km** at two points three-quarters of the way to the limb. The reviewed legacy AVI also solved with an assumed zero orientation. For blind shaded results, the trial illumination is additionally published as the Sun position and feeds the local Sun altitude readout. Mark these coordinates and lighting as estimates in Atlas and its exports. Flash worksheets and CSV need a clear accuracy qualification or unavailable coordinates until the capture time or viewing geometry is known. [Undated geometry](src/display/local_lunar_solver.cpp#L659) · [Verdict and solar metadata](src/display/local_lunar_solver.cpp#L901) · [Flash worksheet embedding](src/recording/flash_photometry.cpp#L242)
- **P2 — Near-full disks below about 418 px diameter fall outside the default scale search.** Above 97% illumination the solver skips the optics-guided shaded branch. The albedo branch matches against a radius of 480 px and only tries camera scales at or below 1.0. With a maximum accepted affine scale of 2.30, a correct match needs a camera radius of at least about 209 px in the stack. In a controlled near-full disk test with the correct optics scale supplied, a 290 px disk failed while otherwise equivalent 470 px and 650 px disks solved with correlations of 0.903 and 0.919. Extend the albedo scale search and use the optics setting in that path. [Fit limits](src/display/local_lunar_solver.cpp#L767) · [Scale search](src/display/local_lunar_solver.cpp#L860)
- **P2 — Cached template geometry can differ from the geometry reported in the solve.** A cache hit can reuse an image rendered with a disk-center longitude or latitude up to 0.25° away from the newly requested orientation. The transform is fitted to the cached image and `cand.eph` then takes the new request's orientation. When those differ, the reported projection is no longer the projection used by the feature match. Return the geometry of the actual rendered template or render again when the accuracy target requires it. Test that solving the same frame through cold and warm caches gives equivalent landmark positions. [Template cache](src/display/local_lunar_solver.cpp#L344) · [Candidate geometry](src/display/local_lunar_solver.cpp#L822)
- **P2 — Local acceptance and fallback use different confidence rules.** A weak candidate with a best-to-runner-up ratio of 2.1 can pass the local fallback gate and then be rejected by the common display gate, which requires 2.2. In **Local → SkySolver fallback**, this ends in **Low confidence match** without trying SkySolver. Also, a local candidate marked `solved` bypasses ambiguity checks entirely, and the runner-up calculation omits rotation when deciding whether two fits are distinct. Use one acceptance decision for the local result, fallback and display, and check ambiguous fits before publishing coordinates. [Fallback decision](src/ui/mainwindow_atlas.cpp#L315) · [Display acceptance](src/ui/mainwindow_atlas.cpp#L359) · [Runner-up and solve verdict](src/display/local_lunar_solver.cpp#L686)

### Operational findings

- **P2 — A local solve exception can exit the application.** The detached thread runs OpenCV, map loading and image allocations without an exception boundary. An exception escaping this thread terminates the process. Clearing Atlas invalidates callbacks but leaves the work running, and the worker retains a raw application pointer for completion. Give the work an owned lifetime and report failures through the normal solve result, including when a solve is superseded or the application closes. [Solve worker](src/ui/mainwindow_atlas.cpp#L284)
- **P2 — Flash solving delays the evidence writer and allocates outside the shared image budget.** The event writer still performs local solving synchronously while the active clip occupies writer capacity. Reuse saves map loading and some rendering, but descriptors, alignment and verification still run in the only writer during bursts. The resident albedo and two slope planes alone take about 92.5 MiB per loaded solver, before temporary render images and descriptors. Atlas and the writer can each own one. Benchmark realistic back-to-back lunar clips under a constrained memory budget. Check that optional solving leaves full-rate evidence recording and writer completion responsive. [Event writer path](src/recording/event_writer.cpp#L1019) · [Map and cache storage](src/display/local_lunar_solver.cpp#L335) · [Writer admission](src/recording/event_writer.cpp#L535)
- **P3 — The package check should require the reference maps.** The trial Release ZIP contained both maps and their attribution, and passed the package startup check. The required-file list omits the maps and the startup check never invokes the lazy solver. A future packaging omission can therefore pass while **Local (offline)** is unusable on the observer's machine. Check the three packaged reference files and exercise one local solve from an unpacked build with the repository outside the lookup path. [Install rules](packaging/package.cmake#L24) · [Package check](packaging/check_package.ps1#L30) · [Map lookup](src/display/local_lunar_solver.cpp#L312)

### Verification

- The Windows Release build and all 27 CTest suites passed, including the existing Lunar Atlas and flash worksheet checks. The trial Release ZIP passed its check and contained the NASA data. The optional online test was skipped and no observer footage was uploaded.
- The dated lunar close-up solved at 0.342 km/px with a correlation of 0.855. A short stack from the earlier ping-pong AVI solved in blind shaded mode with a correlation of 0.654. These are matching scores for those inputs. At five public epochs in 2015, the core ephemeris agreed with NASA's hourly geocentric samples within 0.030° per sub-Earth coordinate, 0.042° per sub-solar coordinate, 16 km in distance and 0.012 percentage points in illumination. [NASA hourly ephemeris](https://svs.gsfc.nasa.gov/vis/a000000/a004200/a004236/mooninfo_2015.json)
- Add regression checks for registered multi-trigger coordinates, undated result provenance, small full disks, and landmark position error. The current close-up test checks that a named crater is somewhere inside the frame. Use known crater centers at several distances from the limb to measure the placement that observers see. [Current offline solver tests](tests/lunar_atlas_tests.cpp#L818)

---

## Ideas not yet proposed

Work that earlier features set aside. None is designed yet; each would become a numbered feature when the observer asks for it or the data shows the need.

| Idea | Raised in | Waiting for |
| --- | --- | --- |
| Measure the flash width from the blur of the Moon's limb, instead of the typical seeing | Feature-30 | — |
| Watch the Moon's flashes and shadows at the same time | Feature-31 | The observer's decision ("not yet") |
| Start a session by itself: at dusk, or when the Moon rises above an altitude | Feature-32 (**Watch from dusk to dawn** removed) | The observer's interest; it would extend **Ends** |
| Register frames against field shift before detection | Feature-9, Feature-5 | Implemented as [Feature-50](implemented%20features.md#feature-50--optional-runtime-sub-pixel-registration-for-stabilized-detection) ([Stage 1 benchmark](docs/stabilized-detection-benchmark.md)) |
| Guiding: refresh the lock template over a session; alt-azimuth mounts | Feature-8 (open decisions) | A real session whose lock score decays; an observer with an alt-azimuth mount |
| Binning above 1 for colour cameras (ZWO, Player One) and for QHY | Feature-10, Feature-16 | Hardware checks of the Bayer cell and the binned data |
| A GPS time reference | Feature-10, Feature-14 | A camera or receiver with GPS |
| One machine-readable clip record beside `event.txt` | [Project description](PROJECT_DESCRIPTION.md), open decisions | A decision on the format |
| Predicted ISS and satellite transits, and a transit tracker | Feature-13, Feature-5 | A real transit recorded first (see below) |
| Leave out a fresh detector's first seconds when Monitoring starts without a Preview before it (on a recording, Feature-48's runs saved a clip in the first second) | Feature-48 | Whether it happens at the telescope, where Monitoring follows Preview |
| Time-lapse: multi-point lunar alignment, wavelet sharpening, PNG copies of the stacks | Feature-18 | — |
| More camera families | Project description, stage 12 | An observer with the hardware |

---

## Field validation

What each implemented feature still needs outside the tests. Grouped by the kind of session, so that one night can cover several rows. Details are in each feature's own section in [implemented features.md](implemented%20features.md).

| Session | Feature | What to check |
| --- | --- | --- |
| Camera indoors | Feature-10 | QHY camera: native layout and bits, colour orientation, getters, Stop, unplug and reconnect, sustained frame rate. ZWO: a physical unplug. |
| Camera indoors | Feature-16 | A Player One and a ToupTek camera: RAW8 and RAW16 stream, bit placement, a clip opens in Siril with the right size, depth and times, drops are reported. Needs someone who owns one. |
| Camera indoors | Feature-25 | A slider drag in Preview reaches the camera once per pause. |
| Camera indoors | Feature-26 | Auto-tune's gain step and the readback check after **Apply**. |
| Camera indoors | Feature-30 | The ZWO and QHY report their pixel size, so the flash width needs only the focal length. |
| Mount indoors | Feature-8 | Connect through the ASCOM chooser in the window; EQMOD with the observer's mount. |
| Mount indoors | Feature-32 | EQMOD stops tracking at a scheduled end and after guiding is lost; **Lock lost after** feels right for passing clouds. |
| Laptop | Feature-23, Feature-28 | The main window and the auto-tune window at 125 % scaling: nothing cut off, box labels readable. |
| Moon, earthshine | Feature-27 | A representative earthshine recording: the next lunar validation milestone, which the rows below share. |
| Moon, earthshine | Feature-9 | Faint limit and false-candidate rate on earthshine, the sunlit limb and the terminator; whether one K serves both halves of the Moon. |
| Moon, earthshine | Feature-5 | Auto-stretch shows earthshine detail on a 16-bit recording. |
| Moon, earthshine | Feature-26 | On a replay: the suggested K stays quiet over a known span, and marked test flashes are recovered (Done-when 3). |
| Moon, earthshine | Feature-30 | The suggested minimum patch and the footprint on real earthshine. |
| Moon, earthshine | Feature-31 | The flashes watch with **Ignore brighter than** leaves out the sunlit side and keeps the earthshine. |
| Moon, earthshine | Feature-8 | Guiding under the Moon: the drift readout and `guiding.txt` agree with what the mount did; whether the lock score decays. |
| Moon, any phase | Feature-10 | An hour on the Moon with each camera: frame rate, drops, detector cost, candidates and write rate. |
| Moon, any phase | Feature-12 | The observer reviews the overviews of real lunar clips. |
| Moon, sunlit | Feature-13, Feature-31 | A real transit (plane or ISS) caught by the shadows watch with its defaults (K 12, 20 px). |
| Moon, sunlit | Feature-45 | The shadows watch on a live sunlit stream: no candidate from a brightening, the readouts, trace and sigma map follow the deepest fall, and Maximum patch / Maximum box / patch change the shadow limits. |
| Moon, sunlit | Feature-14 | A predicted ISS transit recorded with a schedule. |
| Night sky | Feature-26 | Auto-tune in full darkness: the follower's limits and gain ceiling. |
| Moon, earthshine | Feature-34 | **Tune camera** on a real camera: the rounds it takes, the dark rounds, and the gain chosen by noise; ideally with a camera that has a high-conversion-gain mode. |
| Night sky | Feature-34 | **Tune camera** in full darkness: exposure to the watch's longest, then gain, then the comparison by noise. |
| Night sky | Feature-35 | A night with each sky watch: the fast one at 40 ms on meteors, the slow one's detection defaults (background over 10 s, release after 60 s) on real frames. |
| Night sky, fixed tripod | Feature-54 | Record a raw sequence at 400–800 mm on a tripod, with a mono and a raw colour camera. Replay the same span with **Compensate for star drift** off and on (`SeleneWatchProbe star-drift INPUT OUTPUT.json` counts both), count candidates and known trails, and check lock recovery through clouds and at slow-watch exposures. Include a bright masked foreground and compare the saved frame pixels to the source. Synthetic stars on capped-camera dark frames from both cameras already gave 0 false candidates with compensation on. |
| Night sky | Feature-36 | The slow sky's time-lapse from dusk with the follower on: the frames, the video's stretch through the night, and the disk use. |
| Night sky | Feature-46 | **Open SER** and **Show in folder** from a real report in Edge or Chrome after a Release start: the browser's prompt, the SER player opening the clip, Explorer selecting it. |
| Night sky | Feature-46 | The groups over more nights: brief events kept apart from aircraft crossings, a long crossing shown as one event, a meteor on three frames or more (moving), and the Moon's watches. |
| Moon, sunlit | Feature-49 | A night on the sunlit Moon with the shadows watch's one-frame default: how often seeing, a flicker or a bird makes a one-frame dark candidate, and a real ISS or satellite crossing caught. |
| Any session | Feature-47 | **Status on your phone** at the telescope: the Windows firewall's question, the QR code read by the phone's camera, the page over Wi-Fi through a night (lock lost, clips, the session's end), `<name>.local` on the observer's phones, and Tailscale away from home. |
| Overnight | Feature-18 | A Moon and a planet time-lapse at the telescope. |
| Moon, sunlit | Feature-37 | A Moon time-lapse with **Also watch for transits** on a real sunlit lunar stream: gap coverage, throughput, burst grace, and saved clips. |
| Moon, any phase | Feature-40 | Guided lunar run with rough polar alignment and real Dec backlash: verify drift compensation, backlash take-up, and no false fruitless stops. |
| Moon / planets | Feature-50 | Live telescope check of **Stabilize detection against drift/shake** on earthshine, sunlit Moon, and planetary targets (with and without guiding Feature Lock), plus Release build and desktop GUI E2E check once live observing finishes. |
