# SeleneWatch features

Open proposals, ideas not yet proposed, and what remains to check in the field. What is already in the program, with its full design and review history, is in [implemented features.md](implemented%20features.md). When moving completed features to `implemented features.md`, append them in full detail without removing or condensing specifications, review notes, or design decisions.

On 21 November 2026 every feature whose software was complete moved there: Features 5, 8, 9, 10, 12, 13, 14, 16, 17, 18, 22 to 26 and 28 to 31, and Feature-32 once it was built the same day. Feature-33 to Feature-44 followed on 22 November 2026, Feature-45 to Feature-49 on 23 November 2026, Feature-50 on 24 November 2026, and Feature-51 on 25 November 2026. Their remaining checks at the telescope or on hardware are listed under [Field validation](#field-validation) at the end of this file.

## Contents

| Feature | Focus | Status |
| --- | --- | --- |
| [Feature-27 — Detector tuning, capture status and nightly review](#feature-27--detector-tuning-capture-status-and-nightly-review) | Explain detector feedback, show what is being saved, review a night's coverage and candidates, and validate tuning on earthshine | Item 3 (nightly review) implemented; items 1 and 2 proposed |
| [Feature-57 — Follow-up on Lunar Atlas tracking fixes](#feature-57--follow-up-on-lunar-atlas-tracking-fixes) | Verify settling, slow drift and playback completion across source changes | Review complete. Source-boundary finding open. |
| [Feature-58 — Follow-up on local solver fixes](#feature-58--follow-up-on-local-solver-fixes) | Verify flash registration, coordinate provenance, the background worker and packaged maps | Review complete. Follow-up findings open. |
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

## Feature-57 — Follow-up on Lunar Atlas tracking fixes

*Reviewed on 1 December 2026 at `01dd753`.* [Original findings and fixes](implemented%20features.md#feature-57--lunar-atlas-tracking-and-settling)

- The original 28 px jump at 5.000 s now leaves the tracker **Settling** with no automatic solve request. The next 28 px step enters **Moving**. A 192 × 160 solve reference paired with a 256 × 160 live frame now returns no match and leaves the tracker **Settling**. The window now compares live drift with the last shift sent to the overlay, so subpixel steps accumulate toward a redraw. [Steady-sample gate](src/display/lunar_atlas.cpp#L1267) · [Solve-reference geometry](src/display/lunar_atlas.cpp#L1004) · [Overlay update](src/ui/mainwindow_atlas.cpp#L221)
- On the original 30-second lunar ping-pong replay, the tracker stayed locked for all 353 samples after the middle simulated solve point. This included both playback reversals. [Locked tracking](src/display/lunar_atlas.cpp#L1152)
- A Windows Qt window replay verified the EOF fix with a steady 6.25 s recording. **Identify Moon** was pressed during playback and the successful local solve was retained when playback ended. [Natural end handler](src/ui/mainwindow.cpp#L4266) · [Solve completion](src/ui/mainwindow_atlas.cpp#L376)

### Open finding

- **P2 — A new same-size recording can inherit the previous recording's lock and five-second wait.** The window preserves Atlas state at natural EOF and resets the preview on the next Start, but leaves the tracker, buffered frames and pending solve generation in place. In the same window, opening a second 0.75 s recording with mirrored terrain left **Identify Moon** enabled after 250 ms and at its EOF. The panel still reported **Locked** with the previous solve. Keep the EOF result for inspection, and clear the Atlas state and invalidate outstanding results when a new stream starts. Add an end-to-end regression that opens two recordings in the same window. The existing short-clip test starts with a fresh window and only covers that case. [Source start](src/ui/mainwindow.cpp#L3764) · [Choosing a recording](src/ui/mainwindow.cpp#L3905) · [Identify gate](src/ui/mainwindow_atlas.cpp#L129) · [Short-clip test](tests/lunar_atlas_tests.cpp#L1263)

## Feature-58 — Follow-up on local solver fixes

*Reviewed on 1 December 2026 at `01dd753`.* [Original findings and fixes](implemented%20features.md#feature-58--local-offline-lunar-plate-solver-lunar-atlas--flash-reports)

### Verified fixes

- Repeated the original 32 px translation test and evaluated the JavaScript from both generated flash worksheets. The two measurements of the same terrain now differ by **1.6 km** (about **0.22 px** in this fixture), down from **237 km**. The 290 px near-full disk that previously failed also solved, with a radius of 144.98 px for the 145 px reference and a correlation of 0.855. [Trigger registration](src/recording/flash_photometry.cpp#L289) · [Projection mapping](src/recording/flash_review.html#L449) · [Albedo search](src/display/local_lunar_solver.cpp#L934)
- Undated local results carry an estimate flag and omit Sun altitude. Cached matches now use the orientation of the image that was actually matched. The Atlas fallback, Atlas display and worksheet embedding call the same acceptance function. The solve worker is owned by the window, and local solve and map-load errors are caught. [Local result metadata](src/display/local_lunar_solver.cpp#L998) · [Cached geometry](src/display/local_lunar_solver.cpp#L890) · [Acceptance](src/display/lunar_atlas.cpp#L252) · [Solve worker](src/ui/mainwindow_atlas.cpp#L338)
- The Release build and all 27 CTest suites passed. The trial ZIP passed the new packaged map check, which loads the maps beside the executable and solves a test image. An EventWriter probe also verified that the background worker can add the solution after the raw clip and worksheets are available. [Package check](packaging/check_package.ps1#L77) · [Background solve](src/recording/event_writer.cpp#L526)

### Open findings

- **P2 — A missing trigger frame can still receive definite lunar coordinates.** When a trigger frame is absent from the clip, the worksheet code substitutes the first frame and tries to register it. The original trigger's pixel coordinates are then projected as though they came from that substitute frame. A controlled clip with a third trigger whose index was absent produced `trigger_stack_registered: true` and a numeric lunar position. A fallback frame can supply an illustrative image. Only the actual trigger frame can establish the trigger transform, so omit its crosshair and coordinates when that frame is missing. [Trigger lookup](src/recording/flash_photometry.cpp#L244) · [Registration flag](src/recording/flash_photometry.cpp#L289)
- **P2 — Closing after evidence is saved can silently cancel its offline solve.** The background queue evicts the oldest job when four are pending, and shutdown clears the queue and cancels work in progress. Neither path records why a worksheet has no local result. In an EventWriter probe where the evidence queue had finished before shutdown, the raw clip and all three worksheets survived but none received a solve. A second copy left running eventually received all three. Keep evidence completion independent of solving, and make the worksheet distinguish pending, skipped, cancelled and no-match outcomes. Let queued solves finish on normal close or provide a way to resume them. [Queue admission](src/recording/event_writer.cpp#L505) · [Shutdown](src/recording/event_writer.cpp#L725) · [Worksheet without a local result](src/recording/flash_review.html#L670)
- **P2 — The online re-solve labels the exported coordinates as dated ephemeris.** The worksheet sends only the image in the SkySolver request and sets `undated_estimate: false` unconditionally in the browser. The candidate CSV then reports `dated (ephemeris libration)`. A mocked response reproduced those exact CSV fields. Preserve the online service name and leave timing provenance unknown unless the service supplies it. Use the dated and estimated labels for local results that establish those states. [Online request](src/recording/flash_review.html#L558) · [CSV fields](src/recording/flash_review.html#L212)
- **P3 — Replacing a cancelled solve can still block the preview.** The next Identify request joins the previous worker on the GUI thread. The worker can be inside stack generation or waiting for the same solver mutex held by a flash job, where the generation check cannot interrupt the wait. The same wait can affect shutdown. Make worker completion asynchronous during Preview and check cancellation at the stack and lock boundaries. Verify responsiveness when restarting during a cold solve or a background flash solve. [UI join](src/ui/mainwindow_atlas.cpp#L338) · [Shared solver lock](src/display/local_lunar_solver.cpp#L715) · [Window destruction](src/ui/mainwindow.cpp#L996)

The shared solver and quantized slopes reduce resident map memory to about 55.6 MiB, plus render buffers, caches and queued JPEGs. Those allocations remain outside the shared image budget. The earlier recommendation to exercise back-to-back flash clips under a constrained memory budget remains open. [Map storage](src/display/local_lunar_solver.cpp#L343) · [Flash job payload](src/recording/flash_photometry.h#L12)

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
