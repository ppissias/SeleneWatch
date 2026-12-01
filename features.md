# SeleneWatch features

Open proposals, ideas not yet proposed, and what remains to check in the field. What is already in the program, with its full design and review history, is in [implemented features.md](implemented%20features.md). When moving completed features to `implemented features.md`, append them in full detail without removing or condensing specifications, review notes, or design decisions.

On 21 November 2026 every feature whose software was complete moved there: Features 5, 8, 9, 10, 12, 13, 14, 16, 17, 18, 22 to 26 and 28 to 31, and Feature-32 once it was built the same day. Feature-33 to Feature-44 followed on 22 November 2026, Feature-45 to Feature-49 on 23 November 2026, Feature-50 on 24 November 2026, and Feature-51 on 25 November 2026. Their remaining checks at the telescope or on hardware are listed under [Field validation](#field-validation) at the end of this file.

## Contents

| Feature | Focus | Status |
| --- | --- | --- |
| [Feature-27 — Detector tuning, capture status and nightly review](#feature-27--detector-tuning-capture-status-and-nightly-review) | Explain detector feedback, show what is being saved, review a night's coverage and candidates, and validate tuning on earthshine | Item 3 (nightly review) implemented; items 1 and 2 proposed |
| [Feature-57 — Lunar Atlas tracking and settling](#feature-57--lunar-atlas-tracking-and-settling) | Keep crater labels aligned through seeing, distinguish a slew from a wobble, and wait for a steady view before solving again | Review complete. Behavior proposed for discussion. |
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

## Feature-57 — Lunar Atlas tracking and settling

*Review recorded on 1 December 2026. Follow-up to Feature-56. The behavior below is proposed for discussion.* [Live Lunar Atlas workspace](implemented%20features.md#feature-56--live-lunar-atlas-workspace)

After pressing **Identify Moon**, the observer saw crater labels sometimes fall out of alignment, the panel repeatedly show **Settling…** and **Buffering steady frames**, and the overlay briefly fade and then brighten again. The review replayed the first 30 seconds of the observer's 1280 × 960 lunar AVI at its recorded 15 fps, forward and backward in a continuous ping-pong loop. The app's tracker was sampled at about 7.5 Hz. Three runs simulated a successful solve at different points in the recording. The replay measured local tracking and kept the footage offline.

### Findings

1. **One small jump can interrupt the lock.** The tracker declares movement from a single sample above 25 native pixels per second or with a very weak match to the previous sample. At the replay cadence, the speed cutoff amounts to about 3.3 pixels between samples. **Moving** fades the overlay to 28% opacity. On a subsequent **Settling** sample the overlay returns to full brightness while its position can still be frozen at the last lock. In one run this next-sample transition happened 25 times. The loop reversal showed no motion spike. The settling timer currently requires 1.2 seconds at or below 8 px/s, but the buffer also accepts frames between 8 and 25 px/s while the timer resets. That lets **Buffering steady frames** show a full buffer during ongoing movement. [Motion and settling logic](src/display/lunar_atlas.cpp) · [Overlay state](src/ui/mainwindow_atlas.cpp) · [Overlay painting](src/display/lunar_atlas_painter.h)
2. **The tracker changes the image it reuses as its reference.** After a solve, the tracker compares live frames with a small grayscale copy of the solve reference. The correlation window gives less weight to the image edges. At the 384 × 288 tracking size used in this replay, OpenCV can work at the original transform dimensions and applies the window directly to the images passed to it. Each comparison therefore applies the window again to the saved copy. For a pixel with a window weight of one half, its contribution drops from 100 to 50, then 25, then 12.5. The same call can also change the images reused for the comparison with the previous frame. This is a confirmed tracking bug confined to derived image buffers. In all three runs the tracker lost lock while a fresh reference still matched strongly. In one run the frozen overlay shift eventually differed from the fresh-reference estimate by about 41 native pixels. The existing limit for distance from the solve reference is 22% of the shorter frame dimension while locked, and 16% when reacquiring it. [Reference comparisons](src/display/lunar_atlas.cpp)
3. **An initial alignment error remains open.** If the labels are already displaced when **Identify Moon** first returns, review the solved geometry against the original reference and inspect the submitted stack. The stacker also uses windowed phase correlation with a reused reference. The offline tracker replay establishes what can go wrong after a solve and leaves the accuracy of the online solve on this footage open. [Solve stack](src/display/lunar_atlas.cpp) · [Applying the solve](src/ui/mainwindow_atlas.cpp)
4. **Stabilized view works as a preview control.** With **Stabilize detection against drift/shake** enabled in **Flashes**, the toggle was available in **Lunar Atlas**. In an eight-second check on the looping AVI, turning it on applied a display shift of up to 33 native pixels. Turning it off immediately returned that shift to zero. The image and Atlas overlay share the display transform. The detector's lock steadies the picture and the Atlas lock determines crater placement. The existing preview and UI stabilization tests passed. [Display shift](src/ui/mainwindow.cpp) · [Preview rendering](src/ui/preview_widget.cpp) · [Preview test](tests/preview_tests.cpp)

### Proposed behavior

1. Keep the saved reference and any other reused tracking images unchanged across comparisons. Replay the same loop with this correction before choosing motion thresholds, so threshold changes address the motion seen with a stable reference. Audit the shared solve stacker for the same reference handling.
2. Keep tracking through small seeing jumps while the terrain still matches. Try the observer's proposed limit of **30% of frame width or height** as sustained displacement from the solved view, measured on the corresponding axis. Use several credible measurements to decide the field has moved. Sustained loss of a reliable match should also hide the overlay, since a slew can carry the old terrain out of view before its displacement can be measured. Keep the old reference through brief interruptions so the overlay can return as soon as the same terrain is reliably tracked again.
3. After a confirmed slew, hide the old overlay and require **five seconds of steady tracking** before enabling **Identify Moon** or submitting an automatic solve for the new field. Measure steadiness over several samples so an isolated seeing wobble does not reset the countdown. Show the observer the steady time toward five seconds. Draw labels when the solve can be matched to the current view.

### Validation and acceptance

- Compare the same two images repeatedly at a tracking size that needs no transform padding. The reference stays unchanged and the match remains consistent.
- Replay the first 30 seconds of the lunar AVI at real-time speed in continuous ping-pong. With an accepted solve, check that labels follow the same terrain through brief seeing jumps and both playback reversals without flicker or extra solve requests. Measure lock losses, recovery, and overlay displacement.
- Exercise a short disturbance followed by a return to the same field, a sustained pan to a different field, and a sustained loss of match. Verify that brief interruptions can recover the original lock, stale labels are hidden when the match is unreliable, and the five-second wait gates both manual and automatic solving after a confirmed slew.
- Check the initial solve against recognizable terrain on its reference frame and compare it with the first live overlay. Repeat with **Stabilized view** on and off, including a cursor or feature selection over the displayed terrain. Verify that recordings retain their source pixels and that moving through different fields skips the Atlas sidecar export.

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
