# SeleneWatch features

Open work after the maintainer's field review on 21 December 2026. The [implementation history](implemented%20features.md) preserves the complete original sections. Append completed work there in full, including review notes, decisions and acceptance criteria.

## Contents

| Category | Feature | Remaining work |
| --- | --- | --- |
| Active development | [Feature-78 — Polar alignment and pointing to the Moon](#feature-78--polar-alignment-and-pointing-to-the-moon) | Validate the polar alignment assistant on hardware. Until then it is switched off in releases ([Feature-116](implemented%20features.md#feature-116--stabilization-on-from-the-start-polar-alignment-switched-off-and-missing-credits)). Moon pointing remains open. |
| Known issues | [Feature-95 — Code review (22 December 2026)](#feature-95--code-review-22-december-2026) | Eleven essential fixes and 13 small ones, all agreed. Fixes 1 to 7, 9 and 10 are done, with all small ones except `H2` and `H8c`, which are left out. Fix 8 is not implemented; the limitation is accepted. Fix 11 is done. Measure `M1` and `M3` before changing them. |
| Known issues | [Feature-123 — Code review (27 December 2026)](#feature-123--code-review-27-december-2026) | Twenty findings from reviewing Features 96–122 and the code around them. Built: 1, 3, 6, 8, 9, 10, 12, 17, 18, 19, 20 and the privacy sentence of 16. Fixes 2, 5a, 7, 11, 13 to 15 and the rest of 16 come after 2026.12-04. [What was decided](#third-review-and-decisions-27-december-2026) |
| Future enhancements | [Feature-71 — Guiding on alt-azimuth mounts](#feature-71--guiding-on-alt-azimuth-mounts) | Keep the Moon in the picture on alt-azimuth mounts with small, checked GoTos of at most 2 arc-minutes. Waiting for a tester; the first step measures how precisely such a mount moves. |
| Future enhancements | [Feature-98 — What this station is doing](#feature-98--what-this-station-is-doing) | Built: a live list of this station's tasks, a history with a filter, and the highlights of the night, in Watch together. Reports made while the connection is lost are sent when it returns. |
| Future enhancements | [Feature-100 — A search for faint flashes](#feature-100--a-search-for-faint-flashes) | Built, and on by default since [Feature-112](implemented%20features.md#feature-112--three-checks-side-by-side-and-one-recording-for-each-flash): Monitoring also searches the whole picture for flashes too faint for the detection and lists them in the nightly report. Open: a whole night at the telescope, and candidates in Watch together. |
| Future enhancements | [Feature-101 — A Python client for group watches](#feature-101--a-python-client-for-group-watches) | Built: one Python file, with examples, for people who want to take part in Watch together with their own program. Open: a first user and a real watch. |
| Future enhancements | [Feature-102 — Working with your own AI agent](#feature-102--working-with-your-own-ai-agent) | Built with [Feature-119](implemented%20features.md#feature-119--your-agent-sets-up-the-watch): the prompt for a question. Proposal: commands that give an agent data, frames and trial results, and a board where it shows them and the observer answers. The four questions [are decided](#feature-102-decisions). Work starts when the maintainer says so. |
| Future enhancements | [Feature-124 — A simulated sky for the polar alignment assistant](#feature-124--a-simulated-sky-for-the-polar-alignment-assistant) | **Built**, and part of 2026.12-04: the whole polar alignment can be practised with drawn stars and a mount simulator. |
| Future enhancements | [Feature-125 — Polar errors up to 15°, in two steps](#feature-125--polar-errors-up-to-15-in-two-steps) | **Built**, and part of 2026.12-04: a rough step with the whole tripod before the knobs, and the end of the old simulator path. |
| Future enhancements | [Feature-126 — Faint finds like all other finds](#feature-126--faint-finds-like-all-other-finds) | **Built**, and part of 2026.12-04: every find of the faint search gets a full clip, and a group hears of it. Open: a whole night at the telescope. |
| Future enhancements | [Feature-127 — Exposure and gain during a polar alignment](#feature-127--exposure-and-gain-during-a-polar-alignment) | For 2026.12-04: both can be changed in the run window and the knob window, because the main window is locked meanwhile. |
| Future enhancements | [Feature-128 — Guiding starts where the Moon is](#feature-128--guiding-starts-where-the-moon-is) | **Built**, for 2026.12-04: **Start guiding** holds the present place and no longer the place of the first lock. |
| Future enhancements | [Feature-129 — Go to the Moon](#feature-129--go-to-the-moon) | **Built**, for 2026.12-04. A tool that solves the stars where the telescope looks, and then slews to the Moon after a warning, with a **STOP** button. Switched off for real mounts in the release, like the polar alignment. |
| Future enhancements | [Feature-130 — Large cameras without lost frames](#feature-130--large-cameras-without-lost-frames) | **Built**, for 2026.12-04: the detection and the faint search share a picture between several cores, so 6 to 9 megapixels no longer lose half of their frames. Open: a real large camera. |
| Future enhancements | [Feature-131 — Get ready for a flash watch](#feature-131--get-ready-for-a-flash-watch) | **Built**, for 2026.12-04. A button in the **Flashes** panel opens a list of the preparations, with a mark and the measured value for each. |
| Future enhancements | [Feature-132 — The coordinates stay with the watch](#feature-132--the-coordinates-stay-with-the-watch) | **Built**, for 2026.12-04. Coordinates found in Preview are found again after **Start monitoring**, and the nightly report gives the place of each flash. |
| Known issues | [Feature-133 — Hot pixels in the faint search, and how faint finds appear in clips](#feature-133--hot-pixels-in-the-faint-search-and-how-faint-finds-appear-in-clips) | **Proposed**: stop permanent sensor hot pixels from leaking through the faint search when the Moon drifts, and clearly separate joined faint finds from live detector triggers in overviews, frame comparisons and event pages. |
| Future enhancements | [Feature-134 — Clearer observing report wording, and Flash Analysis instead of flash worksheet](#feature-134--clearer-observing-report-wording-and-flash-analysis-instead-of-flash-worksheet) | **Proposed**: rename "flash worksheet" to **Flash Analysis** (decided by the maintainer) and clean up confusing counts, verdicts, raw dumps and jargon across the observing report and event pages. |
| Future enhancements | [Feature-135 — Flash evidence for faint finds](#feature-135--flash-evidence-for-faint-finds) | **Decided, to be built.** Show only rises on faint flash overviews with the small pictures at the find, open **Flash evidence** by default, and show the frames, the spot width and the readings of the faint search. |
| Future enhancements | [Ideas not yet proposed](#ideas-not-yet-proposed) | Suggestions awaiting data, hardware or a decision. |
| Field validation | [Remaining field checks](#field-validation) | Observations and hardware checks still requested. |

<a id="feature-69--earthshine-guiding-stabilisation-and-glare-edge-protection-with-an-overexposed-sunlit-limb"></a>

[Field review decisions](implemented%20features.md#tracker-review--21-december-2026) cover nightly review in Feature-27 (its two last changes, [the sensitivity trace and the capture status](implemented%20features.md#feature-27--sensitivity-trace-and-capture-status), were built on 24 December 2026) and closure of Features 66, 69, 76 and 84. See also the [closed field checks](implemented%20features.md#field-checks-closed--21-december-2026) and [deferred Feature-66 items](implemented%20features.md#maintainer-feedback-and-updated-behavior) on incomplete writes, test marks and recursive directory links.

## Feature-78 — Polar alignment and pointing to the Moon

*Proposed on 13 December 2026. A supervised setup assistant for the desktop, before observing starts.*

### Current state of Feature-78

**4D.1 · Setup commands implemented for the simulator, 13 December 2026.** The [Guiding thread](src/guiding/guider.cpp) owns the existing ASCOM connection. An explicit [EQMOD simulator factory](src/mounts/ascom_mount.cpp) allows one asynchronous RA turn at fixed declination, position monitoring and abort. The rehearsal, live turn watch and simulator share [the same turn checks](src/mounts/polar_turn.cpp). The simulator also requires a stable starting field, advancing UTC and a same-side destination. The observer's selected driver never receives this capability.

**4D.2 · Simulator results, 13 December 2026.** The [command test](tests/setup_turn_tests.cpp) used an isolated EQMOD ASCOM Simulator. A fixture controller prepared the starting field. SeleneWatch refused 46° before movement, completed a 15° westward turn in 9.014 s including preflight and settling, then interrupted two return turns. Fresh readings confirmed standstill 1.115 s after abort was requested and 1.002 s after disconnect was requested. These times include the confirmation interval. No guide pulses or Sync. This tested the application's step limit and a controlled disconnect. Independent driver limits and physical stopping distance remain unverified.

The isolated Release suites `dependency_rules`, `polar_alignment`, `guiding` and `setup_turn` passed. Scripted faults covered unstable startup, stale or lost readings, declination slip, command delay or lost reply, failed abort and conflicting operations. If standstill cannot be confirmed, the result is **Motion unknown** and the connection refuses further turns. A blocked driver call can delay abort until it returns. Full desktop and release regression tests were deferred during an active observing session.

**4D.3 · Automatic simulator sequence, 13 December 2026.** The [sequence controller](src/session/polar_sequence.cpp) starts from simulated pole home. It checks the initial route separately, commands the first slew and then two fixed-declination RA turns. Each move waits for fresh settled readings before requesting an exposure. A failed solve holds the field. A retry rereads the mount and accepts only a new exposure. The existing polar fit checks the accepted samples. The default is approval before each move. One approval can also cover the entire fixed plan.

The first installed EQMOD Simulator run reached the three settled fields after 16.9 s, 26.2 s and 35.5 s respectively. The test deliberately failed the second solve and retried it. Exactly three moves and four solve requests produced three accepted synthetic measurements and a correction. The test generated each solution from the reported horizontal position. It used no camera, ASTAP, Watney or Sync. These results validate sequencing only. The driver reports coordinate system 0 (Other). The simulator uses relative RA and the measured home hour angle for the initial approach. Mechanical home, physical route bounds and on-sky accuracy remain unverified.

**4D.3 validation.** The isolated Release suites `dependency_rules`, `plate_solve`, `horizon`, `polar_alignment`, `guiding` and `setup_turn` passed. Tests covered both hemispheres, a railing missed by the ideal home path, per-move approval, failed solve and retry, stale exposures and a reconnect at unchanged coordinates. In a separate EQMOD Simulator run, cancelling during the first slew confirmed standstill with tracking on and zero solve requests. The final build repeated the three-view sequence in 35.7 s including retry and fit. The full Release regression and desktop runs remain deferred while observing.

**4D.4 · Simulator assistant, 13 December 2026.** **Automatic alignment · EQMOD simulator…** (removed later in Feature-78) runs the checked sequence in the desktop planner. It requires the current time, an idle session, a free Guiding connection and explicit simulator setup. It shows each planned field, mount position and tracking, checks home and asks for confirmation before starting. Per-slew approval defaults on. STOP cancels pending work or aborts the simulator and checks standstill. A failed synthetic solve can be retried in place. The activity log records UTC. Closing releases only the simulator connection this run opened. No live camera, physical slew or Sync is involved.

**4D.4 simulator validation.** The installed EQMOD Simulator and off-screen assistant completed three moves with per-slew approvals and a forced retry at view 2. At 125% scaling the run took 41.2 s, including the retry. Separate tests pressed STOP and closed the window during departure. Both confirmed cancellation before the simulator connection was released. The tests used a synthetic site and synthetic star positions. The manual of that time showed the retry state. Physical movement, automatic capture from a moving rig and Moon acquisition remain unverified and unavailable. The separate Release build and all six focused suites passed (dependency rules, plate solving, horizon, polar alignment, guiding and setup turns). Full regression and desktop testing were deferred during an active observing session.

**4D.5 · Supervised live alignment, 13–14 December 2026.** [Automatic alignment · Live ASCOM…](MANUAL.md#automatic-polar-alignment-with-your-ascom-mount) runs the same sequence on the mount connected in Guiding, with fresh camera solves through Preview. Any ASCOM driver that reports an equatorial alignment mode (German or polar) exposes a separate live capability. Each command names the current live connection, so a reconnect invalidates every approval. Every slew needs its own approval. A German mount must report its pier side and predict the same side at the destination. The run starts either at pole home, which the observer confirms against a side-view picture for the site's hemisphere, or at view 1 after **Use mount position**, which needs no hour angle and solves in place first. The checklist also asks for the full travel of both axes, an independent stop and active mount limits. After the last solve the knob-adjustment window opens with no further slews. No Sync and no return to home. OpenAI Codex implemented the capability, sequence and window changes; Claude completed the checklist picture, fixed the build and added the tests and documentation.

**4D.5 timing review, 14 December 2026.** The site check covers at least three minutes of sidereal drift for each relative turn. Between solves predicts view times. The monotonic deadline includes command preparation and settling, with one minute for the departure and three for later turns. A regression test places a roof between the predicted two- and three-minute endpoints. Physical verification remains open.

**4D.5 validation, 14 December 2026.** Debug build only, because a Geminids observing run was using the Release build. `setup_turn` passed with three new cases on the scripted mount: separate live and simulator capabilities, a stale or zero connection number refused, a reconnect at unchanged coordinates refused, home departure without an hour angle refused before any command, and a polar mount completing three views from view 1 with two approved slews. `polar_alignment` passed, including a new off-screen check of the live checklist in both hemispheres. **Not yet run on a physical mount.** The 14 December follow-up passed all 32 Release CTest suites and all four desktop workflows. The automated setup tests used a scripted mount. The optional EQMOD integration tests were disabled.

**14 December 2026 · Phase 4D is in progress.** SeleneWatch measures polar error and updates the corrections automatically. The live assistant slews an ASCOM equatorial mount through the views after the observer approves each move. Hardware validation (4E) is next.

**4D.6 · Assistant redesign and removal of the manual path, 14 December 2026.** Decision by the maintainer, 14 December 2026: remove now, before hardware validation, the manual polar alignment (the observer pointing the mount and confirming each view, including **Watch my RA turn and solve…** and **Verify elsewhere…**), the **EQMOD simulator…** button and **Rehearse moves…**. The supervised automatic run is the only path. PolarAlignmentDialog stays only as the knob adjustment after a completed run. PolarRehearsalDialog, `checkRehearsalHome` and `differentPolarFields` are deleted. The simulator path in PolarSequenceDialog remains for the automated and opt-in EQMOD tests and has no button. The maintainer chose the name **Obstructions** over "blocked sky".

- **Planner.** The window is titled [Polar alignment assistant](MANUAL.md#polar-alignment-assistant), with the subtitle "Point your mount's axis at the celestial pole: SeleneWatch measures how far off it is and guides your knob adjustments." Green and red lights mark plate solving, mount and camera. **How it works** opens five drawn steps with Back, Next and Play. It says the method is plate solving at three RA positions, not timed star drift. The chart is titled "Your sky tonight: open sky and planned star fields" and has a legend. The table "Where the telescope will point" lists each view and the position while the knobs are adjusted, with When, Az, Alt and "In open sky" (✓, or ✗ with the reason in plain words), plus a Moon and Sun line. **Suggest turn** became **Widest clear turn**: after a click it explains the answer and names the first blocked point of the next wider turn. A Good, Fair or Poor rating from the middle-view sensitivity sits under **Turn per step**. The horizon tab became **Obstructions (walls, roofs, trees)** with an explanation and drawing hints. Start in, Between solves, Adjust for, Local air and Five views moved under **Advanced**. One large **Start polar alignment** button says why it is disabled.
- **Run window.** A coloured banner names the stage: blue moving or settling, amber taking an image, purple plate solving, teal measuring, green adjust the knobs, red needs attention, grey waiting. A strip shows Home → View 1…n → Adjust with ticks. Each solved view shows its centre, its distance from the mount's reported position and a thumbnail. STOP is large and red. The log is in a collapsed **Details** section.
- **Knob adjustment.** The polar error is shown in large type with a trend arrow, the two knob directions below it and a green **Within goal**.
- **Validation.** The full Debug suite passed serially (32 of 32 tests): `horizon` 8 passed, `polar_alignment` 17 passed and 2 skipped (opt-in EQMOD), `setup_turn` 16 passed and 2 skipped, `plate_solve` 11 passed and 1 skipped. A new `runWindow` case drives a whole scripted run through the run window and checks the banner stages, results and strip. The Release build compiled, but its tests and the GUI end-to-end test were not run because an observing instance was open. Nothing was run on a physical mount.
- **Next (4E).** Complete the [motion and stopping checks](#supervised-motion-and-stopping), including independent limits, stopping, clearance and accuracy under supervision on physical equipment. Automatic Moon acquisition follows (5).

### Implementation order after review

Agreed on 13 December 2026. This order supersedes the earlier sequencing and the proposal to learn a drift rate in the first version. Keep the existing observer-controlled connection and rehearsal available while automatic travel remains unverified.

| Phase | Deliverable | Status |
|---|---|---|
| **4A · Measurement accuracy** | Model atmospheric refraction consistently. Estimate uncertainty and arc sensitivity. Compare centre-based adjustment measurements with the original rotation-based method. Inject noise, roll error and declination slips in both hemispheres. | Implemented and tested in simulation |
| **4B · Adjustment feedback** | Repeat fresh solves automatically during base adjustment. Show signed progress, reliable reversals, a tolerance band, a projected star path and off-screen distances. Predict sidereal motion from the fitted axis. Defer learned residual rates and between-solve tracking. | Implemented in live Preview and tested in simulation. Field checks pending |
| **4C · Planning and verification** | Recommend better geometry within the available sky, support independent repeats and optional extra measurements for consistency checks. Evaluate a rigidly attached wider-field camera. | Planner, extra checks and alternate fields implemented. Camera trials pending |
| **4D · Supervised movement** | Start at verified home, check the first route separately, approve moves, abort and verify stopping. Exercise the sequence and failure cases in simulation before hardware. Keep all mount access on the Guiding connection. | Home and approvals tested offline. Individual turns, abort and disconnect tested on EQMOD Simulator. Three-view simulator sequence passed with synthetic solves. Simulator assistant implemented. Live assistant for ASCOM equatorial mounts implemented with per-slew approval (4D.5). Pending hardware verification |
| **4E · Hardware validation** | Demonstrate independent limits, stopping and clearance under supervision first. Measure accuracy, residual motion, solve reliability and repeatability against an independent check. | Requires physical equipment |
| **5 · Moon acquisition** | Validate topocentric pointing and local offsets after alignment. Reuse solver and refraction handling. Check framing on the Moon. | Follows 4E |

**4D offline rehearsal before simulator integration, 13 December 2026.** The offline rehearsal now defaults to a separate one-minute simulated approach from the visible pole and asks before each simulated move. A blocked home route prevents that run. Rehearsing only the RA turns from view 1 explicitly excludes the initial travel. STOP simulation cancels motion or pending approval. Tests cover a narrow obstruction between clear endpoints in both hemispheres, a blocked home position, cancellation during departure, cancellation before each RA turn, per-move approval through three and five views, and approval of the remaining plan at once. The fixed-hour-angle simulation is an ideal path. No assumption is made about EQMOD's route. No new ASCOM calls, hardware slews or Sync. The live watch still uses the original 1° starting-position check. Calibrating that check, verified driver stopping, telemetry loss and setup-only motion approval remain open.

**Validation, 13 December 2026.** The offline rehearsal checks passed. The second full Release test run passed 30 of 31 suites. Lunar Atlas missed its undated-crescent libration tolerance once. All 22 Lunar Atlas tests passed in an isolated rerun. No cause established. The optional external EQMOD test was skipped in these runs. The Windows desktop test covered the work through 4C. The new rehearsal was exercised off-screen at standard and 125% scaling. After adjusting the projection layout to keep controls clear, the polar, horizon, plate solve and dependency suites all passed at both scales.

**4B drift check, 13 December 2026.** With the fixture base fixed and refraction off, a local probe generated 90 centre updates per hemisphere at 10 s intervals for 15 minutes. It used the fixture axis, a separate rotation of the final ray and the application's inverse coordinate conversion. It held the solved roll fixed. Peak changes in total polar error were below 0.001′ under ideal tracking. With an added sinusoidal RA error of ±15″ over eight minutes the maxima were 0.18′ north and 0.45′ south. All 360 simulated updates were accepted. Permanent tests cover the 10-minute drive-error peak and the 15-minute ideal case. These synthetic checks do not model real seeing, flexure or a particular drive.

**4C progress, 13 December 2026.** Suggest turn checks both directions from the chosen start, preferring the widest supported half arc in whole degrees. The planner, rehearsal and live assistant support three views or five. In five-view mode views 2 and 4 independently check the circle fitted to 1, 3 and 5. The 10″ radial discrepancy threshold is provisional. The model uncertainty is unchanged. Verify elsewhere proposes a checked route with centres at least 5° from the earlier solutions for review. The assistant still uses one active Preview camera. A rigid wide-field camera can be the Preview source if supported. No simultaneous second camera or finder accuracy claim. Hardware evaluation remains open. Both hemispheres passed the alternate-field and five-view tests, including injected 20″ errors in each check view. The Release build, all 31 CTest suites and the standard Windows GUI end-to-end rerun passed for 4A–4C. The desktop scenarios included a recorded lunar video. No hardware slews were sent.

**4B progress, 13 December 2026.** The assistant starts serial feedback after view 3. Pause and resume share the Preview solver and exposure restoration. Each accepted solve reports initial, remaining and signed changes, elapsed age and total improvement. It projects a selectable star on a reduced solved frame and an overview with off-frame travel. A reversal needs two estimates outside the model band. Three estimates including the model allowance must meet the chosen goal before prompting verification. Failure or stale timing hides directions. No learned drift or interpolation between solves. The simulator tests cover automatic refresh, restoration, stale results, reversals, parity and projection. The 3′ starting goal and 2 s pause between attempts remain provisional. Field validation, detailed logs and automatic mount travel remain open.

**4A progress, 13 December 2026.** The planner reports middle-view sensitivity. Local pressure and temperature model apparent pointing while keeping the geometric pole as the target. Three solves give a model RMS for independent 1″ centre scatter, with no bound on systematic errors. The full-baseline rotation check now rejects both signs of a 1′ middle-view declination slip in both balcony fixtures. The earlier northern estimate changed from 41.92′ to 15.65′ for a +1′ slip. Tracking and the new centre determine both base adjustments. In the fully corrected northern example the previous rotation transfer gave about 1′ of false error for 1′ of roll noise. With opposite 1′ roll perturbations in views 3 and 4 the new fit stays below 0.01′ in both simulated hemispheres. The simulated RMS from 1,000 noisy trials per hemisphere agreed with the initial model within 10%. The polar, plate solve, horizon and dependency tests passed. No on-sky accuracy claim.

**Agreed direction, 13 December 2026.** The [target workflow](#3-align-the-polar-axis) replaces the manual slew sequence in the main assistant. SeleneWatch takes the telescope from a verified home position through three solved views. The observer adjusts only the mount base, with continuous visual feedback that accounts for star drift. A fresh three-view run verifies the result. These are requirements for the next implementation. The dated progress notes below describe what is already available.

**Changed by Feature-82, 17 December 2026.** The start-at-View-1 mode and **Use mount position** described in this history were removed. The planner now suggests the views, a live run always departs from confirmed pole home, and a visibility-only map may allow travel through hidden sky. See Feature-82 in [implemented features.md](implemented%20features.md).

**Phase 4 in progress, 13 December 2026.** [Tools → Polar alignment](MANUAL.md#plan-three-views-from-your-site) and **Session → Polar alignment…** open the same horizon editor and checklist. Check the local solver, its latest result in this Preview, the camera and the shared Guiding connection. The observer points to view 1. Use the connected mount's horizontal position or choose it manually. A specific blocking reason now appears at the current step. For each subsequent turn the observer can ask SeleneWatch to detect and verify the move and start a fresh solve once settled. Rehearsal simulates the three solves and both automatic turns, including the ideal route, with no driver connection.

**EQ6 with EQMOD is the first proposed hardware target.** Keep the driver interface generic. The separate EQMOD simulator test controller made two 15° westward RA turns in about seven seconds each. SeleneWatch detected the turns via the existing guider connection with no guide pulses. The simulator reported no declination change or pier flip on those two turns. The initial move from the pole changed pier side. A separate simulator AbortSlew check reported slewing off and tracking on. These were simulator readings, with no camera or physical mount. The driver reported EquatorialSystem 0 (Other). Relative changes in a stable system can be compared without assuming an absolute epoch.

**Still open for phase 4.** The application sends no automatic hardware slew or Sync. Verify actual route bounds, independent limits, stopping and clearance under supervision before enabling hardware commands. Complete the confirmation, abort, loss of telemetry and logging requirements below. A simulated stop and a checked sight line cannot establish those properties on an EQ6.

**Phase 3, 13 December 2026.** **Session → Manual polar alignment…** (removed later in Feature-78) uses the three numbered views in the current plan. The observer confirms each settled field and makes the two RA turns. Three fresh solves in live Preview give a total polar error and separate altitude and azimuth adjustments. Refresh at the third view after moving the base. Repeat with three new solves to verify. Starting clears guide lock and calibration. The assistant checks visibility at sampled positions, timing, spacing, turns, image orientation and scale. Failed or stale results cannot guide a new adjustment. No new mount commands were added.

Simulated northern and southern fields with the pole hidden recovered the expected adjustments, including opposite east and west directions. A fake camera and solver exercised the Session workflow and exposure restoration. Live accuracy, camera timing, refraction and mount behaviour still need field tests. Automatic motion and Sync remain subject to the decision below.

**Phase 2 follow-up, 13 December 2026.** **Edit horizon** now accepts separate lower and upper imports. Two handles set the visible azimuth range independently of blocked sectors, including openings across north. **Save horizon** keeps the window open. **Plan polar alignment** explains the three proposed camera views and adds a start delay slider. The planner and solver settings have clickable help. The view selection remains a preview until the alignment workflow is built.

**Phase 2, 13 December 2026.** [Settings → Horizon and sky visibility…](MANUAL.md#plan-three-views-from-your-site) saves a lower and upper edge, blocked sectors and a margin for the named location. Draw points, edit pairs or import a N.I.N.A. lower edge. The chart estimates three field centres for two equal RA turns in either direction and checks the final view again after an adjustment interval. It uses the PC clock, an observer-selected first view and ideal sidereal tracking. It shows the Sun and Moon at the start. In the example balcony test a 60° roof with a 3° margin excluded the third view at 58.1° while the first two fit. The planner checks individual sight lines only. Mount telemetry, site and clock comparisons, route checks and confirmation, measured manual alignment and Moon pointing remain open. No mount commands were added.

**Phase 1B, 13 December 2026.** [Settings → Configure plate solving…](MANUAL.md#plate-solve-a-star-field) keeps both executable paths, preferred solver, optional fallback, narrow-field resolution, automatic exposure, longest trial and timeout. Test the draft before saving. Manual position hints are under **Advanced** in the test window only. The Session menu entry was removed. On the survey fields below, ASTAP failed on the smoothed field and Watney solved the same frame. With the order reversed on the narrow field, SeleneWatch skipped Watney because of its radius limit and ASTAP solved with the approximate position and full resolution.

**Phase 1, 13 December 2026.** [Test solve](MANUAL.md#plate-solve-a-star-field) in Preview supports ASTAP and Watney. The observer can ask for automatic exposure trials. Gain, binning and crop remain under manual control. In the window test a simulated ZWO camera went from 1 to 4 ms and back to 1 ms with unchanged gain.

The local solver tests used DSS2 red fields from the [CDS HiPS2FITS service](https://alasky.cds.unistra.fr/hips-image-services/hips2fits). For a 1920 × 1440 field 1.5° wide centred on 10°, +40°, ASTAP returned 9.99964°, +40.0002° and Watney 9.99865°, +40.001°. Both also solved a copy reduced to 256 intensity levels. Watney returned 129.996°, +20.0033° for a smoothed field centred on 130°, +20°. ASTAP failed to match some fields during exploration. These checks do not establish comparative success rates or live camera performance.

A 1280 × 960 DSS2 red field 0.11703° wide approximated the field of a 3.75 µm sensor at 2350 mm. Its 0.073° radius falls below Watney's 0.1° minimum. ASTAP CLI with D50 timed out blind after 90 seconds. With an approximate position its automatic 5 × 5 grouping still failed. At full resolution with a hint of 304.95°, +40° the integrated search returned 305.000°, +39.9999° at 0.329″/pixel. This is a resampled survey image. Test star visibility, automatic exposure and restoration on hardware. The site horizon, three-point alignment, mount-supplied hints and Moon acquisition remain open. No new mount commands are enabled.

An observer on a balcony can see the Moon and a strip of sky, but the building hides Polaris and the balcony above cuts off the zenith. Help them choose three usable views, adjust an equatorial mount and put the Moon in the camera. Let them use either workflow independently. Show what can be done without moving the mount from SeleneWatch.

**Motion approval for 4D.1–4D.4.** The maintainer approved the setup-only simulator work described above. [Evidence rule 9](PROJECT_DESCRIPTION.md#4-evidence-rules) and the [guiding design](PROJECT_DESCRIPTION.md#mount-guiding) still limit normal mount control to self-ending guide pulses and stopping tracking at session end. A slew can outlive the application. Sync can change subsequent pointing. Physical slews and Sync remain outside this approval. Review the failure cases before any further exception. Keep setup commands unavailable to guiding, observing, remote control and the CLI.

**Motion approval for 4D.5 (13 December 2026).** The maintainer approved physical slews for supervised polar alignment: "I would like you to implement the feature now, so that I can run it at my convenience tomorrow or one of the next days. We will implement warning and checklist in any case to warn the user. I want to be able to run the automated measurement in my EQ6. I can always press STOP any time I want." Then: "We should enable this for all ASCOM equatorial mounts. With proper warnings and each slew requiring approval." And: "We can show a picture to the user to confirm the starting position himself, as a checkbox." Sync, park and slews back to home remain outside this approval. Setup commands stay unavailable to guiding, observing, remote control and the CLI.

### 1. Check the site and show the available sky

- Read [Site and instrument](src/core/observing_site.h). Show latitude and longitude with N/S and E/W, elevation, local date and time, UTC and clock status alongside the mount's values where available. Require confirmation at setup. Block automatic moves on missing required data, conflicting site or time, an unexplained difference between reported and solved pointing, or an unknown coordinate system. Never silently write settings to the mount.
- Save a horizon per observing site. Let the observer draw it, edit azimuth/altitude pairs or import a [N.I.N.A. custom horizon](https://nighttime-imaging.eu/docs/develop/site/tabs/options/general.html). Measure azimuth from true north through east and interpolate across north. Also allow an upper altitude boundary and fully blocked sectors. For example, a railing hides everything below 25°, the roof hides everything above 60° and a wall blocks the west at every altitude. Keep this separate from the detector's camera-pixel mask.
- Show the current pointing, candidate star fields, Moon, Sun, planned moves and clearance margin on the same plot. Explain rejected fields. Recheck positions at the expected times, including settling, exposures and adjustment time. A site change invalidates the plan. If no suitable sequence fits, say which limit prevents it and offer to change the plan or rehearse without moving hardware.

### 2. Solve a star field locally

Follow the SpacePixels installation check and its JPlateSolve process handling. Let the observer locate an optional, separately installed [ASTAP executable and star database](https://www.hnsky.org/astap.htm) and **Test solve** the current field without sending a mount command. Use the command line directly from Qt. Record tested versions, licenses and installation requirements before shipping support.

Use a private temporary FITS copy per exposure. Supply the actual image height in degrees from the optics, binning and region of interest, plus a pointing hint when reliable. Run off the camera and UI threads with cancellation and a deadline. Verify success and a fresh, complete world coordinate system (WCS) for that exposure. Show centre, scale, orientation, parity, exposure time and any warning. Reject stale, inconsistent or implausible solutions. Never use a replay or synthetic frame to command real hardware.

Try a focused, full-sensor star exposure before planning movement. A small lunar crop, glare or a narrow field may leave too few stars. Offer temporary exposure, gain and crop changes, show the result and restore the previous camera settings on exit or failure. Preserve source pixels, timestamps and drop records. Keep setup frames out of observing files and detector history.

### 3. Align the polar axis

#### From home to three solved views

1. **Prepare the equipment.** Open **Polar alignment assistant** from the top **Polar alignment** tool or the Session menu. Start with the equatorial mount roughly polar aligned and initialised in its known home position. For the EQ6, counterweights point down and the telescope faces the celestial pole, north in the northern hemisphere and south in the southern hemisphere. Focus well enough to resolve stars before starting. Home is a mechanical reference. The pole itself need not be visible or solved.
2. **Check readiness.** Keep the horizon editor, plan and checklist together. Reuse the ASCOM connection selected in Guiding and the shared ASTAP/Watney settings. Show the driver, mount position and state, site, UTC, live camera, solver installation and latest test result separately. Require sidereal tracking, guiding off, independent mount limits and a clear route. Have the observer confirm focus, home, site, time and physical clearance. Show each blocker and remedy beside its step.
3. **Approve a plan.** Show all three fields, both RA turns, their timing and the initial route from home. Avoid flips, low fields and a final view near due east, due west or overhead. Keep **Rehearse moves…** independent of equipment. Default **Ask before each slew** to on. With it on, wait for approval before each of the three movements. With it off, one approval covers this checked plan only. In both cases SeleneWatch performs every slew. Apply the [motion and stopping rules](#supervised-motion-and-stopping) throughout.
4. **Measure automatically.** After **Start polar alignment**, slew to view 1, verify the destination and standstill, settle, capture a fresh exposure and plate-solve. Rotate about the mechanical right ascension axis only, settle and solve view 2. Repeat in the same direction for view 3. Keep declination, camera attachment and pier side fixed between measurements. Three unrelated GoTo positions cannot establish the axis. Do not Sync. Show the current step, pointing, destination, solver progress and **STOP**. If a solve fails, hold the field and offer a retry without repeating the move.
5. **Fit the axis.** Use the site and each exposure's estimated midpoint UTC to put all three solutions in a common local frame. Account for Earth's rotation and tracking. Check spacing, both measured turns, image rotation, parity, scale and timing. Reject poor geometry or unexpected motion. Keep the original three measurements as the reference for this adjustment round.

#### Adjust polar alignment

After view 3, keep sidereal tracking on and automatically repeat capture and plate solving while the observer uses the altitude and azimuth knobs. No additional slews, Sync or guide pulses during adjustment. Use one exposure and solve at a time. Show the capture time, age of the last accepted result and whether the assistant is exposing, solving or waiting for the image to settle. Provide **Pause feedback** and **Resume feedback**. Resume with fresh data.

- Show **initial**, **remaining** and **change since the previous reliable solve** for each physical axis, plus total angular error and improvement since the start. Report angles in arcminutes, adding arcseconds only when supported by measurement quality. Total error is the angular separation of the axes. Never convert it directly to screw turns. Recommend adjusting one axis at a time while updating both.
- Compare signed corrections separately. For example, if the original instruction was **Move 42′ west**, a remaining 8′ west means **Continue west 8′**. A confirmed 6′ east means **Overshot by 6′ — reverse east**. A growing same-direction error means **Moving away — check direction**. If change is indistinguishable from noise or backlash, say **No clear change yet**. Confirm trends and sign changes across reliable measurements outside the uncertainty band. Use words and arrows as well as colour.
- If a solve fails, the field blurs, timing is stale or the data disagree, freeze and label the last result with its age. Hide directional guidance and show **Waiting for a reliable measurement**. Do not declare success or reverse instructions using stale or provisional measurements. Require a new three-view run if the reference geometry, tracking, camera attachment or pier side changes unexpectedly.

#### Distinguish tracking drift from knob movement

Even with sidereal tracking, a misaligned axis can produce image drift and field rotation while the observer touches nothing. Drift varies with the pointing, time and current alignment. A star moving in the frame alone does not establish how far the base moved.

1. Use the existing [axis fit and refresh geometry](src/sky/polar_alignment.cpp) as the absolute reference. Compute the expected camera pose at each exposure midpoint for tracking about the measured axis with the base unchanged. Compare the solved centre **and orientation** with that prediction. Re-estimate the current axis from the view 3 reference and each fresh solve independently. A stationary base should keep the same polar error even as the star field drifts. Never subtract the same tracking motion twice.
**Deferred after review.** For 4B, use only the fitted tracking prediction at exposure midpoints, with image orientation as a consistency check. Treat residual motion as uncertainty. The following rate and intermediate tracking proposals require separate evidence before implementation.

2. Measure the local drift vector and rotation over several well-timed, settled frames while the knobs are untouched. Use multiple stars when available, reject outliers and show drift speed in arcseconds per minute with direction and confidence. Use actual elapsed time between exposures. Do not use solver completion times, nominal frame rate or an old guiding calibration. Keep raw pixels, timestamps and drop records unchanged.
3. During an adjustment, freeze the rate estimate so a slow knob turn cannot be learned as drift. For a faster overlay between solves, predict the star's no-adjustment position using the tracking model and any reliable residual trend over a short interval. Compare with the observed position. Label this feedback provisional. Re-anchor to the next accepted plate solve and remeasure the trend after the base settles. Reset after a long gap, field change or loss of lock. If the trend is uncertain, use solved results alone.
4. Seeing, periodic drive error, flexure and refraction can also move stars. Do not treat all drift as polar error or a small drift rate in one field as proof of alignment. If the motion cannot be separated reliably, ask the observer to leave the knobs untouched for new measurements. Log predicted motion, measured rate, residuals, confidence and rejected samples with UTC for field review.

#### Show the expected star movement

- Choose a suitable reference star automatically and allow click-to-select. Project the remaining base adjustments into the current camera image using the solved geometry, pointing, image scale, orientation, parity and display transform. Show the star, an intermediate waypoint and the final target, with distinct labelled legs for azimuth and altitude. Physical knob directions and apparent star movement can differ.
- **Coarse correction.** When the target lies outside the image, draw an edge arrow and a scaled overview containing the whole path and a rectangle for the camera field. Express the projected travel in camera frame widths, independent of display zoom. For example, 38.5′ of predicted star travel in a 7.2′-wide field is about **5.35 × frame widths**. Use projected star travel for this calculation, not total polar error. If the star leaves the frame, solve the new field, choose a new reference and recompute the overlay without losing the original axis fit.
- **Fine correction.** As the target enters the frame, show a target circle and tolerance region. Update from each accepted solve. Use optional multi-star tracking for smoother intermediate motion only while reliable. Recompute the target as tracking changes the field.
- **Finish or verify.** Require several consecutive fresh, settled solves within a configurable total-error tolerance, with uncertainty small enough to support that claim. Show the initial and final errors and improvement. **Repeat to verify** starts a newly checked and approved three-view sequence from a verified starting position. Never assume the telescope has returned home. **Finish** ends feedback, restores camera settings and reports tracking state. Discard prior pointing offsets and require fresh guide calibration. No automatic return slew or start of observing.

Design references include [N.I.N.A. Three Point Polar Alignment](https://github.com/isbeorn/nina.plugin.polaralignment/blob/master/PolarAlignment/FAQ.md) for repeated solves, [Ekos](https://kstars-docs.kde.org/en/user_manual/ekos-align.html) for the correction triangle, [SharpCap](https://downloads.sharpcap.co.uk/docs/SharpCapUserManual_v41.pdf#page=221) for the star and target, and [PHD2](https://www.openphdguiding.org/PHD2_Drift_Alignment.pdf#page=4) for drift trends. The numeric examples above illustrate the interface. Field accuracy, tolerances and timing limits still need validation.

### 4. Find the Moon

1. After any physical adjustments, choose one or two clear star fields near the Moon, away from glare and on the same side of the meridian. Slew, settle, solve and compare with the mount reading for that exposure. Use a second field to check whether the local offset holds. Stop on disagreement. Offer manual moves for this sequence too.
2. Prefer a temporary pointing correction that expires with the setup. Offer **Sync mount** separately on supported drivers, showing the difference and explaining the possible effect on the mount's pointing model. Require explicit permission, read back and verify on another field. Never apply the same correction twice or assume that two syncs build a model. [Ekos alignment and solver actions](https://kstars-docs.kde.org/en/user_manual/ekos-align.html)
3. Recompute the Moon's centre for this observer at expected arrival, including lunar parallax. Convert to the driver's declared coordinate system and handle refraction once. Validate the calculation independently. The [session scheduler](src/sky/sky_schedule.h) currently supplies approximate altitude for end times. Compare expected pointing error with the camera's field before offering the final slew.
4. Recheck limits, slew and return to lunar exposure settings. Show the live image. Use the [local lunar solver](src/display/local_lunar_solver.h) or a reliable limb fit where possible. Distinguish **Slew finished** from **Moon centred**. If the Moon is missing or the fit is ambiguous, offer manual framing and stop. No blind search or automatic start of guiding, tracking or recording.

### Supervised motion and stopping

- Require exclusive access in idle live Preview. Block conflicting starts, guiding, calibration, recording, active or pending sessions and outstanding mount commands. Keep one owner of the mount connection. Require the observer to initialise and unpark the mount, set the required tracking state, verify mount limits and have an independent means of stopping it.
- Before starting, show the named mount, site, time, destinations, direction and expected tracking state. Require a deliberate **Start polar alignment** for this plan only. Apply the same approval rules to a separate Moon pointing run. Default to Cancel. Show this warning before confirmation.

  > **The telescope will move.** Check the site and time. Watch the tube, counterweights and cables throughout. Keep the mount controller within reach. If the connection fails, the mount may keep moving.

- Use only fresh exposures taken after the mount settles. If a required solve fails, hold position and explain how to retake it. Never advance on an old result. A changed route, mount, site or camera setup requires a new plan and confirmation.
- A horizon describes sight lines. It cannot certify clearance around a pier, wall or cable. Check the entire possible path with a margin for pointing error and stopping distance, including solar exclusion, mount limits, meridian and pier side. Recheck before each command and monitor while moving. For the first version, exclude daylight and flips. If the driver cannot bound the path through a restricted area, block automatic movement and explain why. A line between endpoints on the plot is insufficient.
- Check [ASCOM capabilities and motion semantics](https://ascom-standards.org/newdocs/telescope.html) per operation. Prefer bounded asynchronous slews with a tested abort. [DestinationSideOfPier](https://www.ascom-standards.org/newdocs/dsop-faq.html) predicts the resulting pointing state. It does not describe the route. An RA coordinate change need not rotate just one mechanical axis. Continuous `MoveAxis` requires an explicit stop, so keep automatic polar moves disabled unless independent limits and a bounded stop have been demonstrated.
- Keep a large red **STOP** button visible and responsive during every step. On cancellation, timeout, stale telemetry, unexpected movement, loss of connection or shutdown, cancel queued work, request abort if possible and verify standstill. Display tracking separately. If motion cannot be confirmed stopped, show **Motion unknown — stop at the mount**. Never retry a move or resume after reconnection without a new check and approval. Log UTC, solves, decisions, commands, replies and verified or unknown outcomes. Use a monotonic clock for deadlines.

The [KStars setup guide](https://kstars-docs.kde.org/en/user_manual/indi-telescope-setup.html) checks location and time and warns about the Sun. [Astro-Physics APCC](https://www.astro-physics.com/apcc) treats horizon and meridian tracking limits separately. Keep the mount's own protections active, including after setup ends.

### Delivery and acceptance

**Polar correction checks for Feature-78**

- With a known polar offset and no knob movement, inject field drift and rotation, variable exposures, dropped frames and delayed solves. The displayed polar error must remain consistent with the injected offset within the declared uncertainty. No false progress, overshoot or success. Repeat with periodic tracking error and seeing.
- Add known slow and abrupt adjustments along each axis and both together, including backlash, undercorrection, overshoot and reversal. Verify direction and remaining amount against the injected values. A slow correction must survive drift estimation. Noise around zero must not flip the instructions.
- Test rotated and mirrored cameras, both hemispheres, a narrow field with a target more than five widths away, and loss of the selected star. Check that the overview, edge arrow and in-frame target agree. Lose solves deliberately, recover on different stars, and require fresh stable measurements before declaring success.
- Test a blocked first slew from home, both approval modes, rejection before each move, **STOP** during motion and solving, and repeat from the actual final pointing. No additional moves during adjustment or after cancellation. Compare the independent three-view repeat with the final estimate and an external alignment check on hardware.

1. **Without computer-controlled motion.** Test ASTAP on real star fields from the intended lunar cameras. Exercise missing catalogues, bad hints, too few stars, cancellation, stale output and camera restoration. Verify zero motion or Sync commands. Recover known injected polar offsets and correction signs in both hemispheres, including a balcony with no pole view. Reject inadequate separation and unintended declination changes.
2. **With a simulated mount.** Compare lunar coordinates with [JPL Horizons observer tables](https://ssd.jpl.nasa.gov/horizons/manual.html) at multiple sites, altitudes and UTC dates. Test wrong longitude sign, clock jumps, coordinate epochs, azimuth wrap, a blocked path with clear endpoints, overhead limits, Sun proximity, flips, failed Sync, a hung driver and a disconnect mid-slew. Verify no further commands after abort except stop and status checks.
3. **With approved hardware under supervision.** Verify abort and independent limits first. Record mount, driver, optics, solve success and duration, repeat polar error against an independent check, and final lunar centre error in arcminutes and as a fraction of the field. Agree acceptable errors and safety margins for the intended equipment before enabling automatic movement. Update the architecture, evidence rules, README, manual and developer guide with the approved scope and measured limitations.

### Review, 13 December 2026

*Claude reviewed the specification and the code from phases 1 to 4. No code was changed.*

The overall approach is sound. Three solves around the mechanical RA axis suit a balcony with no view of the pole. Fitting in the local frame keeps the result insensitive to small clock, longitude and latitude errors: in a three-point fit those errors mainly move points along the arc. Keeping the mount passive until stopping has been demonstrated is the right order. The figures below come from a separate Python copy of the `measurePolar` geometry. It reproduces the test fixture: 41.92′ total, raise 27′, east 42′, then 6′ and 9′ after the partial adjustment. They have not been checked on the sky.

1. **Small turns magnify every error across the arc.** The fitted plane depends on how far view 2 sits from the chord between views 1 and 3. A 1′ shift of view 2 across the arc moved the axis by about 66′ with 10° turns, 29′ with the default 15°, 7.5′ with 30° and 3.4′ with 45°. Declination made almost no difference. Solver centre noise of 1″ is harmless at this scale. Refraction, mirror shift in a Schmidt–Cassegrain, flexure, cable drag and declination backlash are not. In the fixture, a 1′ declination slip at view 2 changed the estimate from 41.9′ to 15.7′, and the 0.15° rotation check accepted it. A 3′ slip was rejected. Suggestions: have the planner prefer the largest turn the horizon allows and show its sensitivity. Report an uncertainty with each estimate. Do not show finer values than the uncertainty supports. The dialog currently prints **Under 0.5′**.
2. **Refraction is not modelled, and item 1 magnifies it.** With a perfectly aligned mount, standard refraction and two 15° west turns, the fit reported these errors, mostly in altitude:
   - 3.4′ for views from 25° to 44°
   - 2.3′ for views from 30° to 49°
   - 1.8′ for views from 30° to 35°
   - 1.0′ for views from 45° to 60°

   Low balcony views make this worse. Convert each solved centre to its apparent direction before the fit, or let the observer choose deliberately, and record which pole was used. The Moon pointing section already says to handle refraction once. One function should serve both.
3. **The refresh depends on the solved image rotation, the weakest measurement in a narrow-field solve.** With a fourth sample, the axis follows the full camera rotation from view 3 to that sample. The centre fixes two of the three angles to arcseconds. The third comes only from the image rotation. In the model, each 1′ of rotation noise gave about 1.7′ of azimuth error and 0.55′ of altitude error. Each 1″ of centre noise gave about 0.2′. A solve of the 0.117° lunar field in the phase 1 notes, with ten or twenty stars, may give the rotation only to a few arcminutes. The clock gives the tracking angle, so a base adjustment has only two unknowns. Solve the altitude and azimuth change from the centre shift, and use the rotation only as a consistency check. The rule against a final view near due east, due west or overhead is needed for that method. The current calculation does not need it.
4. **Watch my RA turn rejects ordinary rough alignment.** The turn watch stops when the mount's reported azimuth or altitude differs from the last solve by more than 1° ([polar_alignment_dialog.cpp](src/ui/polar_alignment_dialog.cpp), in `watchTurn`). A mount started from home without a Sync computes its position as if its axis were on the pole. Its report is therefore off by about the polar error plus the error in the home position. `measurePolar` accepts an axis up to 5° from the pole. Record the difference between mount and solve at view 1 and compare later readings with it, or allow at least the polar tolerance. `PolarTurn` already checks relative RA and Dec changes, which is the reliable part.
5. **The drift section is more machinery than the problem needs.** The fitted axis already predicts the drift and rotation of an untouched field, and the refresh uses it. What remains is mostly periodic error and seeing. Typical sizes are:
   - A 40′ polar error drifts by at most about 10″ a minute.
   - An EQ6 with ±15″ periodic error over 8 minutes moves by up to about 12″ a minute.
   - A knob turn moves the field by tens of arcseconds within seconds.

   A learned drift rate would mainly measure periodic error, and it could count tracking twice. Suggestion: predict from the fitted model alone and treat the residual as noise that sets the **No clear change yet** band. Leave the learned rate, the provisional overlay and multi-star tracking out of the first version. The most valuable next step is an automatic loop of capture, solve and refresh that shows the signed change since the last reliable solve. This replaces the tick and click before each refresh.
6. **Repeating the same three views cannot reveal a systematic bias.** Refraction, flexure and mirror shift return in the same way over the same fields. A repeat can agree with the first run without being accurate. Where the sky allows, verify with different fields or the opposite turn direction, or run a short drift check. Compare with an external tool in the hardware trials, as the acceptance list already says.
7. **A short focal length camera would make every step easier.** In a 7′ field, a GoTo from home with a few degrees of error needs a 3° search, and items 1 and 3 have very few stars to work with. Consider allowing a finder or guide camera that is rigidly attached for this assistant. The method needs only a camera that turns with the RA axis.
8. **Minor boundary point.** `PolarTurn` and `pointingProblem` interpret mount readings and are used by MainWindow and the alignment dialog. They lived in `polar_rehearsal_dialog.cpp` and are now in [polar_turn.h](src/mounts/polar_turn.h). Under [DEVELOPER.md design rule 2](DEVELOPER.md#1-principles-and-design-rules) they belonged beside [polar_alignment.cpp](src/sky/polar_alignment.cpp).

Suggested tests: noise and slip injection for items 1 to 3 in `polar_alignment_tests.cpp`, with tolerances based on the reported uncertainty. The current fixtures have no noise.

## Feature-71 — Guiding on alt-azimuth mounts

*First drafted on 10 December 2026, from Feature-8's open decisions. Rewritten twice on 24 December 2026 with the maintainer: first as guiding with pulses and a regularly renewed calibration, then, after a look at the drivers, with small GoTos instead of pulses. Not started. Waiting for a tester with an alt-azimuth mount.*

SeleneWatch refuses to calibrate or guide a mount that reports `AlignmentMode == algAltAz` (`mountRefusal` in [calibrator.cpp](src/guiding/calibrator.cpp)). Detection, live stabilization and time-lapses already work on such a mount, but over a long watch the Moon drifts out of the picture.

### Goal

Keep the Moon in the picture on a tracking alt-azimuth GoTo mount, for hours. The live stabilization already follows small drift, so the mount does not need to be guided continuously. **One small, checked GoTo every few minutes is enough.** Release it as **experimental** until somebody has used it on a real mount.

### Why small GoTos and not guide pulses

Many alt-azimuth drivers refuse guide pulses, while GoTo is what these mounts are made for. None of this was tested on a real mount.

| Mount or driver | Guide pulses in alt-azimuth mode | GoTo from a program | Known from |
| --- | --- | --- | --- |
| Sky-Watcher with GS Server | Yes, along the sky's directions | Yes | [Its code](https://github.com/rmorgan001/GSServer) |
| OnStepX | Yes, along the sky's directions | Driver not checked | [Its code](https://github.com/hjd1964/OnStepX) |
| PlaneWave L-350 | Yes; the user calibrates again after moving more than about 5° | Not checked | [One user](https://groups.google.com/g/open-phd-guiding/c/SksCZBfJ-NU) |
| ServoCAT (Dobsonians), community driver | Accepted, but the PC must stop each move | Yes | [Its code](https://github.com/ghilios/ASCOM.ghilios.ServoCAT) |
| Sky-Watcher with the SynScan app | Partly: a report from 2021 says that reverse pulses are ignored | Not checked | [User reports](https://forums.sharpcap.co.uk/viewtopic.php?t=426&start=10) |
| Celestron | No, equatorial only. CPWI's own driver is unclear | Yes, except the old NexStar 5 and 8 and Ultima 2000, which lack the kind of GoTo we use (`SlewToCoordinatesAsync`) | [Driver manual 6.0](https://github.com/indilib/indi/files/2270405/ASCOM.Celestron.Telescope.pdf) |
| Meade (Meade Generic) | No, refused, except with StarPatch firmware | Yes | [Its code](https://bitbucket.org/cjdskunkworks/meadeautostar497) |
| iOptron, ZWO AM5/AM3 | Nothing found | Not checked | [iOptron history](https://www.ioptron.com/v/ASCOM/ASCOM5902_UpdateHistory.txt), [ZWO manual](https://i.zwoastro.com/wp-content/uploads/2025/09/990ac1c3593e0c79f1bc11e58d4f33ff.pdf) |

A GoTo also ends by itself, and its target is a place in the sky, so north and east mean the same with every driver.

### What is different on an alt-azimuth mount

**The Moon drifts even when the mount tracks well.** The Moon moves against the stars by about 33 arc-minutes per hour on average, a little more than its own width. Celestron's driver offers only the star speed in alt-azimuth mode.

**The picture turns.** Guiding can hold one crater still, but the Moon turns around it. Calculated for 38° north with the Moon due south: 14° per hour at 30° altitude, 17° at 45°, 24° at 60° and 46° at 75°. Due east or west it hardly turns.

**So the measured directions go out of date.** Calculated for one correction that moves the right distance in a direction that is wrong by the turned angle:

| Picture turned since the calibration | Error left after the correction |
| ---: | ---: |
| 8° | 14% |
| 20° | 35% |
| 30° | 52% |
| 60° or more | the correction no longer helps |

With a new calibration every 30 minutes, the turn stays at about 8° at 45° altitude and 23° at 75°.

### How it works

1. **Start as today.** The observer locks on a crater, presses **Calibrate** and then **Start guiding**. The Guiding window says that the mount is alt-azimuth, that it is corrected with small GoTos, and that this is experimental.
2. **Calibrate with small GoTos.** The mount moves north and back, then east and back, by 1.5 arc-minutes each. The picture shows how far and in which direction the Moon moved.
3. **Correct at 1.5 arc-minutes.** When the crater is that far from its place, one GoTo brings it back. With the Moon's drift alone, that is about every 3 minutes. After a longer gap, for example a cloud, the way back is made in several moves, each one checked, and at most five in a row.
4. **Detection pauses during a move,** until the crater is found again and the picture is steady. Each pause is recorded as time not watched. A correction waits until a clip that is being recorded is complete.
5. **Calibrate again every 30 minutes.** When it fails because the crater cannot be found, for example behind a cloud, the old calibration stays and the program tries again after 5 minutes.
6. **Each flash is solved after its clip is saved,** from the clip's own frames, as already happens when no coordinates are locked. **Determine Lunar Coordinates** is switched off while an alt-azimuth mount is connected, with a tooltip that gives the reason. The locked coordinates follow the picture's shift but not its turning: after an hour at 17° per hour, a flash 1,000 km from the locked feature would be placed about 290 km away from its true position.
7. **Above 75° altitude the corrections stop** with a clear message, because the azimuth axis has to move fast and the picture turns quickly there. This is a planned stop: the watch continues, and the mount keeps tracking. The limit is fixed and has no setting. At 38° north the Moon can reach about 80°.

### Safety rules

The first two are the maintainer's.

1. **Every move starts from the position the mount reports.** It is read twice, a second apart, just before the move. The mount must be connected, unparked, tracking and not slewing, and both readings must agree. Otherwise there is no move.
2. **No move is longer than 2 arc-minutes on the sky.** The distance from the position just read to the target is calculated before the command is sent, and a longer move is refused. The check sits next to the GoTo command in the mount code, so no other part of the program can go around it. The limit has no setting. The larger turns of polar alignment stay unavailable on alt-azimuth mounts.
3. **The move is watched.** Asking for 2 arc-minutes does not guarantee a short motion. A driver could take the long way round in azimuth when the target lies beyond the mount's azimuth limit. This is a possibility, not something we have seen. The program reads the position several times a second and aborts when the mount is more than 10 arc-minutes from its start, or has not finished after 30 seconds.
4. **The result is checked twice.** The mount must report that it has arrived and is tracking, and the crater must be where it is expected in the picture. The second check matters because the mount does not notice play in its gears, a slipping clutch or a tube that was pushed.
5. **No crater, no move.** While the crater is not found, the mount is left alone.
6. **When a check during or after a move fails, the corrections stop** until the observer starts them again. The Guiding window gives the reason, and the watch continues. If an abort cannot be confirmed, the message says to stop the mount by hand.

Reading the position twice, watching a turn, aborting it and confirming standstill already exist for polar alignment (`performSetupTurn` in [guider.cpp](src/guiding/guider.cpp)), for equatorial mounts. Use the same code for both where it fits.

The log (`guiding.txt`) records that the mount is alt-azimuth, each move with its start, target, arrival and result in the picture, each calibration, each pause, and each stop with its reason.

### First step: measure the accuracy

**Before the rest is built,** find out how precisely such a mount makes a move this small. Some mounts overshoot on purpose and come back, to take up the play in their gears.

1. Send the commands to GS Server's simulator in alt-azimuth mode. This checks the commands, the reported positions, the abort and the time a move takes. It cannot check the picture.
2. On a real alt-azimuth mount, make ten moves of 1.5 arc-minutes in each of the four directions, locked on a crater. Record the landing error in the picture, the largest distance from the start, the time until the picture is steady, and whether tracking resumes.

Proposed result for going on: nine of ten moves land within 0.5 arc-minutes and are steady within 15 seconds. The measured values also set the limits in safety rules 3 and 4. If the mounts are not precise enough, this feature stops here.

### What the observer gives up

- **A few seconds of watching at each correction.** If one takes 10 seconds, which is an assumption, that is about 6% of the watch with the Moon's drift alone.
- **The Moon wanders by up to about 1.5 arc-minutes** between corrections. The live stabilization follows it.
- **Watch together:** early notices still go out at once, and the position follows when the clip is solved, usually after 5 to 30 seconds. The station cannot check its own frames for a partner's flash, because **Recover** needs locked coordinates.
- **Coordinates depend on each clip.** When a clip's frames are too faint for a match, its flash has no coordinates.

### Left out, to keep it simple

- **Guide pulses on alt-azimuth mounts,** also for the drivers that accept them. One method for all these mounts is enough. Equatorial mounts keep their pulses.
- **Start/stop moves (`MoveAxis`).** The mount would keep moving if the program or the cable failed, and tracking pauses on that axis during the move. [ASCOM](https://ascom-standards.org/newdocs/telescope.html) says not to use them for guiding. SharpCap moves the axes this way to follow the Moon, and [its author describes trouble](https://forums.sharpcap.co.uk/viewtopic.php?p=41085) from the pauses and the gear play on an alt-azimuth Dobsonian.
- **Repeating the lunar solve during the watch.** It would bring back the partner checks. It can be added later if observers with alt-azimuth mounts join group watches.
- **Settings** for the 1.5 and 2 arc-minutes, the 30 minutes and the 75°.

### Known limits and open points

- **Some mounts round their position too coarsely.** Celestron hand controls before version 1.6 round to about 0.3 arc-minutes. Meade mounts without the long number format round to about 1.5 arc-minutes in right ascension, too coarse for these moves. The calibration must notice this and refuse the mount.
- **Each correction also shows where north and east are,** because its direction is known. If the first step shows that this is accurate enough, it can replace the calibration every 30 minutes. That would remove step 5.
- **An alt-azimuth mount that is not connected to SeleneWatch is not recognised.** An observer who uses **Determine Lunar Coordinates** on one gets positions that grow wrong with time, today as well. Found in the code, not tested. Reproduce it with a recording that is slowly turned. Until it is solved, the manual should advise such observers not to lock the coordinates.
- **No test mount is known yet.**

### Validation

- `SimulatedMount` gets an alt-azimuth mode with small GoTos, a landing error and gear play. The synthetic picture turns around the pointing.
- Tests of the safety rules on the simulated mount:
  - a move of more than 2 arc-minutes is refused and no command is sent, also across 0h/24h in right ascension and at the Moon's highest and lowest declination;
  - no move is made when the mount is parked, slewing or not tracking, when the two readings differ, or when the crater is not found;
  - a mount that takes the long way round, does not finish or does not track afterwards is aborted or stopped as described, and no further move follows;
  - a mount that reports its arrival while the picture did not move stops the corrections.
- Tests of the watch on the simulated mount:
  - corrections over several simulated hours keep the crater near its place, with the Moon climbing and descending;
  - the same run without renewed calibrations shows whether they are needed;
  - a renewal behind a cloud keeps the old calibration and tries again;
  - the corrections stop above 75°, and the watch and the tracking continue;
  - a clip that is being recorded delays the correction, and each pause appears as time not watched.
- A window test: **Determine Lunar Coordinates** is off with an alt-azimuth mount and available with an equatorial one.
- A test that equatorial mounts are guided exactly as before.
- Then a session on a real alt-azimuth mount. The word "experimental" stays until that has worked.
- MANUAL, README and the Guiding window's texts change with the code.

---

## Feature-95 — Code review (22 December 2026)

*Consolidated on 23 December 2026 at the maintainer's request. This replaces three rounds of review with one list of work. No program code has been changed yet.*

The code of 21–22 December 2026 was reviewed three times: the first review (22 December), a follow-up review and an assessment by OpenAI Codex, and a reality check and this final review by Claude Opus 5.6. Together they produced 65 issues. Many share a cause, so 29 of them are merged here into **11 essential fixes**. The full text of every review is kept in the history: `git show acf36e0:features.md`. Issue IDs are unchanged. Line numbers refer to the source at `b24246e`, which has not changed since.

| Result | Issues |
| --- | --- |
| **Essential fixes** (29) | `C1`, `C2`, `C3`, `C6`, `H1`, `H4`, `H5`, `H6`, `H7a`, `H7b`, `H7c`, `H7e`, `H7f`, `H9b`, `H9c`, `H9e`, `H9f`, `H9g`, `H11`, `H12`, `H13`, `H14`, `M4a`, `M5a`, `M6`, `M7a`, `M8a`, `M9`, `L8a` |
| **Small fixes** (13) | `C5`, `H2`, `H7d`, `H8a`, `H8c`, `H8d-coloc`, `H8e`, `H9a`, `H9d`, `H10`, `L6a`, `L7a`, `M10a` |
| **Measure before changing anything** (2) | `M1`, `M3` |
| **Not now** (21) | `C4`, `H3`, `H8b-timeout`, `L3a`, `L4a`, `L8b`, `M2`, and the 14 issues the maintainer had already rejected |

### Changes from the earlier decisions

The maintainer agreed to these changes on 23 December 2026. All other earlier decisions stand. On the same day the maintainer decided that a report is no longer created during a watch, and asked for clear end conditions; see [fix 1](#fix-1--one-final-report-when-the-watch-ends).

| Issue | Earlier decision | Now | Why |
| --- | --- | --- | --- |
| `H14` | New, not decided | Essential | With fast cameras the flash is gone before the check starts, so Recover cannot work. |
| `M1` | Implement | Measure first | The proposed fix could move positions by several kilometres in the wrong direction. |
| `M3` | Implement | Measure first | The wrong trigger is common, but it is not shown to make any solve fail. |
| `C4` | Implement | Not now | The SeleneWatch window cannot cause it. Needed only for a permanent shared server. |
| `H8b-timeout`, `L4a` | Implement | Not now | No effect an observer would notice in a private group. |
| `L3a` | Implement | Drop | Needs another program writing to the database, and the wait could delay every station. |
| `L8b` | Implement | Not now | It changes the detection limit, and no recording shows the problem. |

### Essential fixes

| Fix | What goes wrong today | Issues |
| --- | --- | --- |
| [1](#fix-1--one-final-report-when-the-watch-ends) | The final report can be empty or stop halfway through the night, and the end of a watch is not clearly defined | `H9g`, `H13` |
| [2](#fix-2--the-report-must-say-what-this-station-really-saw) | The report claims evidence the station does not have, or hides events it should inspect | `H9f`, `H9e`, `M8a` |
| [3](#fix-3--a-check-must-belong-to-one-event-one-group-and-one-watch) | Duplicate clips and checks, or a clip in the wrong watch | `H7e`, `C3`, `M4a` |
| [4](#fix-4--recovery-results-and-clips-must-be-correct) | Recovery checks and clips carry wrong or missing facts | `H4`, `H12`, `M5a`, `M7a`, `C3` |
| [5](#fix-5--recover-must-keep-the-right-frames-without-endangering-the-capture) | Recover can stop Monitoring, or lose the frames it needs | `C1`, `C2`, `C6`, `H14`, `H7a`, `H7b`, `H7c`, `L8a`, `M5a` |
| [6](#fix-6--test-flashes-must-stay-local) | A test flash can reach partners as a real observation | `H11` |
| [7](#fix-7--hosting-must-work-on-a-local-network-and-stop-cleanly) | Hosting on a local network fails; stopping a tunnel freezes the window | `H9b`, `H9c`, `M6` |
| [8](#fix-8--polar-alignment-must-check-where-the-telescope-really-points) | The obstruction check can follow the wrong path | `H1` |
| [9](#fix-9--the-window-must-stay-responsive-during-a-lunar-solve) | The window can freeze during a lunar solve | `H5`, `H6` |
| [10](#fix-10--playback-must-keep-real-times-and-honest-labels) | Playback tests of Watch together use wrong times and labels | `H7f` |
| [11](#fix-11--licence-notices-before-the-next-release) | Licence notices are missing from the release package | `M9` |

#### Fix 1 — One final report when the watch ends

*`H9g`, `H13`. Do this first. Design agreed with the maintainer on 23 December 2026.*

**Status: implemented on 23 December 2026**, together with fix 2, `H8a` and `H9d`. See [what was built](#what-was-built-for-fixes-1-and-2).

**Decision.** A Watch together report is created once, when the group watch ends, just as the nightly report is created when monitoring ends. It can no longer be created or opened during the watch. Nothing in the Feature-93 specification asked for that. **Live Events** already shows events, reports and checks, and the logs are saved continuously. The one useful thing that only the report shows, which events were inside my field, moves to **Live Events**.

- **When it happens.**
  - `H13`: a host or observer opens a report during the watch, more events or clips arrive, and they then stop or disconnect without creating the report again.
  - `H9g`: after **Stop Server** or **Disconnect**, they click **Generate / Open Report** or **Generate / Open My Report**. A rarer case is **Close Group** followed at once by **Stop Server**, while the server's export is still on its way.
  - The last flash: the watch ends while its clip, solve or check is still unfinished.
  - No end for partners: the host uses **Stop Server** without **Close Group**.
- **What happens.**
  - With `H13`, everything after the first report is missing. With `H9g`, the saved report and its tables are replaced by empty ones, and the watch's own `report.html` can lose its Watch together section.
  - The report is written at once, so the last flash can be missing or have no clip. The nightly report does wait for its clips.
  - Partners are not told that the watch is over. SeleneWatch keeps trying to reconnect until they disconnect.
- **How to reproduce.** From reading the code; not yet run in the window.
  1. Receive event A, open the report, receive event B, then disconnect. The saved report has no event B.
  2. Click the report button again. The saved report now has no events.
  3. Disconnect within a few seconds of a flash. Its clip is not linked.
  4. Stop the server without closing the group. The partners' windows stay at "Reconnecting".

**What ends a watch**

| What happens | Monitoring on this PC | Group watch |
| --- | --- | --- |
| **Stop monitoring**, or the recording ends | Ends, with the normal nightly report | Continues. The observer may be refocusing or waiting for clouds, and can start again in the same group. |
| The observer uses **Disconnect** | Continues | Ends for this observer |
| The host uses **Close Group** | Continues | Ends for everyone |
| The host uses **Stop Server** | Continues | Ends for everyone. SeleneWatch closes the group first, so that partners are told. |
| The host removes an observer | Continues | Ends for that observer |
| SeleneWatch is closed | Ends | Ends for this observer, and for everyone if this PC is the host |
| The connection is lost, or the host's PC fails | Continues | **Does not end.** SeleneWatch keeps reconnecting until it succeeds or the observer disconnects. |

The planned duration only stops new observers from joining (`M7a`). It does not end a running watch.

- **Fix.**
  1. **No report during the watch.** Replace **Generate / Open Report** and **Generate / Open My Report** with **Open report**. It is available only after the group watch has ended, until the next one starts. **Open Log Folder** stays available throughout, and older reports are found there.
  2. **Finish first.** At the end, show "Finishing the watch…" and wait for clips, solves and checks that had already begun, and for a server export already requested. New detections no longer belong to this group watch. Wait at most 60 s, because solves usually take 5–30 s. On **Disconnect**, stay connected during this time, so that the last report still reaches the group. The window stays usable, and closing SeleneWatch shows the same kind of progress window as a time-lapse does.
  3. **Write once.** Write the report from the last data before that data is cleared, then offer **Open report** in the same way as the nightly report. If something was not finished in time, the report says what. If saving fails, keep the data, say so and let the observer try again.
  4. **Never rewrite.** **Open report** only opens the saved file. An export that arrives later is ignored.
  5. **Tell the partners.** **Stop Server** and closing SeleneWatch on the host's PC first close the group, and give connected observers a moment to receive this before the server stops. This needs `H8a`.
  6. **In my field, live.** For each event, **Live Events** shows "in my field" with the expected pixel, "outside my field" or "unknown". It uses the same result as the report, with the rules of fix 2.
- **After the fix.** Each group watch gives one report that covers all of it, including the last flash. Opening it never changes it. Everyone in the group knows when the watch is over.
- **Known limit.** When the host closes the group, a partner's flash that is still being solved can no longer be sent. It appears in that partner's own report, but not in the group report.
- **Test.**
  - Every row of the table above, for the host and an observer, including a host who also observes.
  - A flash just before the end, with a fast solve, a slow solve and one that takes longer than 60 s.
  - A failed save followed by a second try, and an export that arrives late.
  - Stopping and restarting monitoring within one group watch: both nightly reports get their Watch together section.
  - The HTML, the CSV files and `collab_summary.json` are identical before and after **Open report**.
  - The existing tests and the picture gallery create reports during a watch (`tests/collab_tests.cpp:513–514, 872`), so change them to end the watch first.
- **Manual.** Update the Watch together section, its table of controls and its pictures of the Host and Client tabs.
- **Code.** `collab_dialog.cpp:525–530, 738–743, 1072–1076, 1166–1183, 1838–1860, 1940–2005, 2370–2500`, `collab_client.cpp:125–150, 209–232, 572–600, 735–744`, `collab_session_log.cpp:259–273, 412–450`, `mainwindow.cpp:2322–2358, 3067–3110, 5852–5860`.

#### Fix 2 — The report must say what this station really saw

*`H9f`, `H9e`, `M8a`.*

**Status: implemented on 23 December 2026.** See [what was built](#what-was-built-for-fixes-1-and-2).

- **When it happens.**
  - `H9f`: a station in the Recover role answers a check with "not seen", "inconclusive" or "unable to check", or it saves a recovered clip.
  - `H9e`: an event arrives before **Determine Lunar Coordinates** has locked, or after the lock is lost, while a camera or recording is running.
  - `M8a`: this station also sent a check, or a partner first checked an event and later reported it.
- **What happens.**
  - Every check, even "not seen", counts as this station's own evidence, so an event can appear under **Confirmed With My Evidence**.
  - Recovered clips are never linked to their event. One can even be linked to a different report made within 2.5 s, and linking a clip erases the field-of-view result.
  - An event that arrives before the lock is marked "not in my field" for good, so it is missing from the list of events to inspect.
  - `my_evidence.csv` counts this station's own check as partner feedback, and does not match the HTML report.
- **How to reproduce.** From reading the code.
  1. Let two partners confirm an event, and answer "unable to check". The report lists it as confirmed with my evidence.
  2. Connect, start the camera, receive an event inside the field, then lock the coordinates. The event stays "no".
- **Fix.**
  - Only a report or a supporting check counts as this station's evidence. Other results appear with their real outcome, under events in my field or other events.
  - Pass the event ID along with the recovered clip and link it by that ID. Add the clip to the existing entry instead of replacing it, and never link one clip to two reports.
  - Without a lock, the field of view is "unknown". A later lock may answer it only if the image was still held by the same stabilization reference when the event happened.
  - Use one list of partner results, without this station and without replaced checks, for both the CSV and the HTML.
- **After the fix.** The report separates "I saw it", "I looked and did not see it" and "I could not check". Recovered clips open from their event, and the CSV and HTML agree.
- **Test.** Every check result with a confirmed and an unconfirmed event, a recovered clip beside another report within 2.5 s, and an event before and after the lock.
- **Code.** `collab_session_log.cpp:412–473, 535–550, 939–1003`, `mainwindow.cpp:3067–3075, 5852–5860`.

#### Implementation notes for fixes 1 and 2

*Practical gotchas noted on 23 December 2026 before and during implementation of fixes 1 and 2.*

- **Multiple monitoring runs in one group watch (`mainwindow.cpp:3102–3110`).** `CollabSessionLogger::linkedWatchFolders()` (`collab_session_log.cpp:277–288`) already tracks every watch folder seen during the group watch and emits `watchCollabSummaryUpdated` for each one (`collab_dialog.cpp:2456–2457`). However, `MainWindow` currently filters that signal with `session_->mode() != Session::Mode::Monitoring && watchFolder == session_->lastWatchFolder()`, which skips earlier watch folders from the same group watch and also skips an already-finished run if the observer disconnects while a later run is still monitoring. Because `writeNightlyReport(folder, err)` (`nightly_report.h:7`) reads only files inside `folder`, regenerate the nightly report for every updated watch folder that is not the currently active monitoring folder; the active run will pick up its `collab_summary.json` when it stops.
- **Clips finishing during the 60 s wait (`collab_dialog.cpp:2514–2517`, `mainwindow.cpp:5852–5860`).** `CollabDialog::isActiveSession()` checks `observerClient_->isLive()`, which flips to `false` as soon as the host closes the group or removes the observer—right when the observer enters "Finishing the watch…". If `MainWindow::onClipWritten()` keeps gating on `isActiveSession()`, an already-writing clip from the last flash is dropped instead of reaching `notifyLocalClipSaved()`. Separate "accepts new detections" from "active or finishing (accepts already-started clip and solve completions)" so new detections stop at once while in-flight clips still land in the report.
- **Three edge cases in the 60 s finishing flow (`collab_dialog.cpp:1994–2002`).**
  - Provide a **Finish now** escape action during "Finishing the watch…" so an observer is not stuck waiting a full 60 s if SkySolver stalls or the host PC died right before **Disconnect**; write the report with whatever is ready and note what was still pending.
  - When a host who also observes in the same window uses **Close Group** or **Stop Server**, drain the local observer's in-flight clip, solve and report *before* sending `closeGroup()`, so the server does not reject the host's own last report; **Stop Server** also needs `H8a` so connected observers receive the closed state before the server shuts down.
  - `onDisconnectClientClicked()` currently clears live state immediately after `finalizeClientSession()`. Keep a frozen copy of the final snapshot, map image and `lastHostExport_` until writing succeeds, so retrying after a failed save does not produce an empty report.
- **Backfilling the field of view on a later lock (`collab_session_log.h:40–63`, `mainwindow.cpp:3067–3075`, `mainwindow.h:775`).** `CollabLocalEvidenceLink` does not yet store the stabilization generation (`session_->stabilizerGeneration()`) or sensor drift (`flashesLastCumDx_`, `flashesLastCumDy_`) active when an unlocked event arrives. Calling `fovProjector_` after a later lock would project using the *current* drift instead of where the Moon stood during the flash. Snapshot `(eventStabGen, eventCumDx, eventCumDy, frameW, frameH)` on arrival when stabilization is active, project on a later lock only if `eventStabGen == flashesSolveStabGen_` using `(eventCumDx - baseSensorDx, eventCumDy - baseSensorDy)`, and otherwise keep the field of view "unknown".
- **Linking recovered clips by event ID without wiping the field of view (`collab_session_log.cpp:427–445`, `mainwindow.cpp:5852–5860`).** Carry an optional `collabEventId` through `EventClip` → `EventWriter` → `ClipWriteResult` → `onClipWritten()` → `notifyLocalClipSaved()`. Merge only the clip paths into the existing `byEventId_[eventId]` record (preserving `fovChecked` and `inMyFov`), track already-claimed clip folders so one clip cannot bind to two reports, and reuse the same field when implementing fix 4.

**Evaluation of these notes (Claude, 23 December 2026).** Checked against the code: all five are real, and all five are included. Three details differ from the text above.

- *Clips finishing during the wait.* Telling "accepts new" from "finishing" is not enough, because a clip begun after the end also finishes during the wait. Every clip now has a number, and the watch takes the clips between its first and its last number. This also keeps a clip of a monitoring run that was stopped meanwhile.
- *Finish now.* SkySolver cannot hold up this wait: saved clips are always solved on this PC. What can is a queue of clips to solve, or a host PC that is gone, because a report is sent again for up to about a minute.
- *A later lock.* The drift when the event arrives is not the drift when the flash happened: a report arrives 5–30 s later when it was solved from a clip. SeleneWatch therefore keeps the image shift once a second and looks up the time of the flash.

#### What was built for fixes 1 and 2

*23 December 2026.*

- **The end of a watch** (`collab_dialog_watch_end.cpp`). This station and the host each have a watch that is running, finishing or ended. A timer looks four times a second at what is still pending, so nothing blocks the window. The report is made from one record of the last data, which is kept until it is saved. A watch folder that cannot be created no longer lets the next report replace the last one.
- **A lost connection** ends nothing. When the hosting PC's own server stops by itself, its group cannot return, so the group report is written at once and says so.
- **Closing SeleneWatch** shows a progress window with **Finish now**. An unsaved report is tried once more, and then the observer decides.
- **The nightly report** of every monitoring run in the watch gets its section. It is written again in the writer's own queue, not in the window's thread.
- **What this station saw** (`collab_session_log.cpp`). One rule places an event in the report, and the page, `my_evidence.csv` and `collab_summary.json` all use it. Reports that never reached the group have their own section. A continuous recording that was started after a flash is no longer linked to it.
- **`H8a`.** The server first closes its open requests, then the database, at most 2 s later.
- **`H9d`.** All links to local files in the collaborative reports and in the nightly report's Watch together section use double quotes.
- **Tests.** `collab_end_*` covers the rows of the tables above with a real server, `core` covers the clip numbers, and a Go test covers the server's stop. The wait of 60 s itself is shortened in the tests. No camera, mount or second PC was used; that is left for the supervised session at the end of this plan.

#### Fix 3 — A check must belong to one event, one group and one watch

*`H7e`, `C3` (late results), `M4a`.* **Status: implemented on 23 December 2026.** See [what was built](#what-was-built-for-fixes-3-4-and-6).

- **Decisions of the maintainer, 23 December 2026.**
  - The fixes for `H7e` and `M4a` are agreed, with a wait of at most 60 s for our own report.
  - **Early notices stay.** They are essential to this feature: a smaller telescope keeps its frames and later searches them at a known place and time, and so can support a flash that its own detection would never have reported. A proposal to remove notices, and one to skip a check instead of waiting, were rejected.
  - For `C3`, **Stop monitoring**, a new run and a change of group wait until the search has finished. Stop shows **Finishing a partner's check…**, and Monitoring continues, so that a clip lands in the right watch and report. It also waits for a flash that a partner has announced but not yet placed. The wait is at most 60 s, and **Stop now** ends it.
  - Stops that cannot wait (the camera disconnects, the recording ends, a planned end parks the mount, or **Stop now**) have one small guard: if the monitoring run or the group has ended, the late result is dropped with a line in the log.

- **When it happens.**
  - `H7e`: two stations see the same flash, and the partner's report arrives before the server has answered ours. This is the main purpose of Watch together, so expect it. Rarely, the observer changes group while a check is waiting.
  - `C3`: a check finishes after **Stop monitoring**, after a change of target, or after a new watch has started.
  - `M4a`: without locked coordinates, a second detection comes before the first clip is solved (typically 5–30 s), for example on a night with many false triggers.
- **What happens.**
  - The station searches for its own flash. If the search succeeds, it saves a duplicate clip and sends a needless check.
  - A late clip is saved outside its watch, or inside a new watch that did not record it.
  - The first solve uses up or cancels the second detection's notice, so partners delete frames they still need.
- **Found on 23 December 2026, from reading the code.**
  - `H7e`: the station looks for its own report only when the partner's report arrives. It then waits about 3 s for the frames after the flash, and does not look again before it starts the check. By then its own report has usually been answered.
  - `H7e`: Recover needs locked coordinates, and with them our own flash is reported within about half a second. The wait for our own report is therefore usually short. It is long only when the report has to be sent again, or when the flash came before the lock and its clip is still being solved.
  - `C3`: **Stop monitoring** during those 3 s drops the check without a note in the log. Only a check that is already searching can deliver a late clip, so today the window is short. Waiting for our own report, as this fix does, would make it longer.
  - `C3`: every group numbers its events from 1001. A late result from the previous group can therefore be sent to an event of the new group.
  - `M4a`: a notice is sent for every new patch, not for every clip. Two spots in one clip send two notices, and the first is never cancelled.
  - `M4a`: some detections never get a solve: a darkening, a large brightening, a clip that was not saved, and a solve that was dropped because more than four were waiting. Their notice is not cancelled, and its ID can be used for the next flash.
- **How to reproduce.** From reading the code. Delay the server's answer to our report until the partner's report has arrived. For `C3`, hold back a check result until after Stop, and again until after a restart. For `M4a`, finish two unlocked solves in reverse order, with one of them failing.
- **Fix.**
  - Give every check its group session, event and monitoring run when it is created. Verify them when the wait ends, before saving a clip and before sending the result.
  - Skip the check if this station has already reported the event or a linked event. If our own report or solve for that moment is still pending, wait for it, and check only if it fails (rules 2 and 3 of the [protocol](docs/collab-protocol-v1.md)).
  - Accept a recovered clip and close the watch in one protected sequence, so that a result cannot slip in between. A lock around the test alone is not enough, because the watch folder is closed before the mode changes.
  - Carry the notice ID with its own clip and solve instead of keeping one "current" ID. Cancel that notice if its clip is dropped or cannot be solved.
- **After the fix.** Each station reports or checks an event once. Late results are dropped with a note in the log, and overlapping detections keep their own notices.
- **Test.** The cases above, plus a change of group in which the new group uses the same event number.
- **Code.** `collab_dialog.cpp:221–245, 1203–1262, 2172–2242`, `session.cpp:100–120, 192–205, 337–357`, `mainwindow.cpp:5480–5605`.

#### Fix 4 — Recovery results and clips must be correct

*`H4`, `H12`, `M5a` (clip facts), `M7a` (check facts), `C3` (disk reserve). Agreed by the maintainer on 23 December 2026, with the additions below.* **Status: implemented on 23 December 2026.** See [what was built](#what-was-built-for-fixes-3-4-and-6).

- **When it happens.**
  - `H12`: with every supporting check.
  - `M7a`: with every "not seen" or "unable to check" reply.
  - `M5a`: with every recovered clip.
  - `C3`: with every recovered clip, but it matters only when the drive is already near **Disk reserve**.
  - `H4`: when the coordinates were locked by SkySolver. The wrong service name is written every time. The second report needs a lock with confidence below 0.35, or below 0.45 when SkySolver did not mark its match as verified.
- **What happens.**
  - `offset_km` contains the sender's position uncertainty, not a measured distance. Search times, exposure, frame counts and the number of positions tried are not sent.
  - The time of the check, and a measured value of zero or below, are missing.
  - The clip's overview shows a meaningless "before the trigger" time, and trigger details are missing.
  - Recovered clips ignore **Disk reserve**.
  - A weaker SkySolver lock is rejected, so the recovered clip is solved again and sent as a second, independent report. That could wrongly confirm an event.
- **Found on 23 December 2026, from reading the code.**
  - `H4`: our own flashes are affected too. With such a lock a flash is reported at once, and again after its clip is solved. The two reports come from one station, so this is a duplicate and not a false confirmation.
  - `M7a`: the search is limited to 20 pixels, but the calculated search radius ignores that limit. At 0.3 km per pixel it would say 12 km after a search of 6 km.
  - `M5a`: `hold_frames.txt` does not record the camera's dropped-frame counts, so a clip recovered from the disk cache loses them.
- **How to reproduce.**
  - `H12`, reproduced: with the flash exactly at the predicted place, changing only the sender's uncertainty from 4 to 10 km changed `offset_km` from 4 to 10.
  - `C3`, reproduced: a recovered clip had a disk reserve of zero.
  - `H4`: from reading the code. Lock with a SkySolver result of confidence 0.2, then recover a clip.
- **Fix.**
  - Measure the distance on the Moon between the reported and the found position. Leave `offset_km` out when nothing was measured. Send the real search times, exposure, frame and drop counts, and positions tried.
  - Send the search radius that was really used, after the limit of 20 pixels.
  - Send the search times whenever frames were searched. When nothing could be searched, send the reason and no times, because a time would suggest that a search was made.
  - Send a measured value of zero, and show "nothing above the noise" and "not measured" as different results.
  - Fill in the clip's trigger time, trigger details, frame times and dropped frames. Store the dropped-frame counts in the disk cache.
  - Give the clip the capture settings of its own watch, including **Disk reserve**.
  - Keep the solver's name and its own acceptance rule with the lock. **A recovered clip never sends an independent report and never cancels a notice**, whatever its solve does. A flash that was already reported at once is not reported again after its clip is solved.
- **After the fix.** Partners can judge how thorough a check was. Recovered clips are complete, respect the disk reserve, and never count as a second observation.
- **Test.** A flash at the predicted place and one beside it; a check with a measured value of zero; clips from memory and from disk; a nearly full drive; SkySolver locks above and below 0.35 and 0.45, for a recovered clip and for our own flash; a search cut short by the limit of 20 pixels; dropped frames in a clip from the disk cache.
- **Code.** `collab_recovery_checker.cpp:109–112, 324–335, 386–439`, `collab_types.cpp:486–504`, `flash_photometry.cpp:189–207, 280–315`, `event_writer.cpp:280–292, 541–555`, `session.cpp:192–205`.

#### Fix 5 — Recover must keep the right frames without endangering the capture

*`C1`, `C2`, `C6`, `H14`, `H7a`, `H7b`, `H7c`, `L8a`, `M5a` (cache limit). These share one frame store, so change them together. Making the memory buffer smaller for `C1`, for example, would make `H14` worse.*

- **When it happens.** Only in the Recover role, while Monitoring **Moon Flashes** with locked coordinates.
  - `C1`: a very high data rate, or a scratch disk that cannot keep up. At 1280 × 960, 8-bit and 30 fps, ten seconds is about 370 MB against the default 2 GiB **RAM ceiling**, so this is not expected there.
  - `C2`: a notice arrives while the output disk is asleep or very busy.
  - `C6`: a partner's solve arrives after the flash has left memory, which is common. The amount matters for large or fast cameras: about 1.4 GB for six seconds of 1920 × 1080, 16-bit at 60 fps, but about 220 MB at 1280 × 960, 8-bit and 30 fps.
  - `H14`: a partner with locked coordinates reports at once, without an earlier notice, and this camera delivers more than about 147 MB/s.
  - `H7a`: a second notice asks for an earlier start than the first. The flash itself is lost only if it was more than two seconds earlier.
  - `H7b`: memory still covers the flash but fewer than four comparison frames, although a complete copy is on disk.
  - `H7c`: two flashes appear at almost the same place within 15 s and share one saved file.
  - `L8a`: any raw Bayer colour camera.
- **What happens.**
  - Monitoring can stop with "RAM limit reached" (`C1`). A disk copy is read outside the memory limit, and a failed allocation can close the program (`C6`). Waiting for the disk can cost camera frames (`C2`).
  - The check answers "frames expired" or "not enough frames" although it could have had them (`H14`, `H7b`), or trusts a file that lacks the frames it promises (`H7a`).
  - A real flash is called "inconclusive" because of the other one (`H7c`).
  - Colour cameras fill memory and disk with frames that cannot be checked (`L8a`), and the cache limit is not enforced while writing (`M5a`).
- **How to reproduce.**
  - `H14`, reproduced with synthetic frames and calculated again for other cameras. The check starts three seconds after the flash, and memory holds at most 512 MiB:

    | Camera | Data rate | Oldest frame still in memory, relative to the flash | Result |
    | --- | ---: | ---: | --- |
    | 1280 × 960, 8-bit, 30 fps (calculated) | 37 MB/s | −7.0 s | Works |
    | 1920 × 1080, 8-bit, 60 fps | 124 MB/s | −1.3 s | Works |
    | 3096 × 2080, 8-bit, 30 fps (calculated) | 193 MB/s | +0.2 s | Flash lost |
    | 1920 × 1080, 16-bit, 60 fps | 249 MB/s | +0.9 s | Flash lost |
    | 3840 × 2160, 8-bit, 30 fps (calculated) | 249 MB/s | +0.9 s | Flash lost |

  - `H7a`, `H7b` and `H7c`, reproduced with synthetic frames: notices starting at −4 s and then −5 s left the file starting at −4 s; a 16 MiB memory buffer gave "not enough frames" where the disk copy gave an answer; a second spot at +2.5 s changed "supporting" to "inconclusive".
  - `C6`: a small test confirmed that the disk copy is read outside the memory limit. `C1` and `C2`: from reading the code. Test them with a deliberately slow scratch disk.
- **Fix.**
  1. **One allowance.** Give Recover a fixed share of the **RAM ceiling** that covers its buffer, its waiting disk writes and its disk reads. When it is full, Recover drops its own copy and says so. The capture never waits.
  2. **No disk work under the camera's lock.** Check free space and create or delete folders outside it, then confirm that Recover is still on.
  3. **Save at once.** When an immediate report arrives, open a disk copy straight away, exactly as for a notice (`requestNoticeHold`). The station then keeps the frames before the flash and collects the rest. Release the copy if fix 3 cancels the check.
  4. **Describe what is there.** Open a separate copy when a notice needs earlier frames. Choose between memory and disk by the frames each really has, and use the same time range and the same minimum counts (two search frames, four comparison frames) for both.
  5. **Read little.** A check only looks at a square of at most 53 px around the expected position. Read the disk copy frame by frame and keep only that square. Load full frames only for a clip that will be saved, and shorten the clip around the flash if it does not fit.
  6. **Fail safely.** Catch a failed allocation and answer "unable to check", with the reason. Missing frames must never become "not seen".
  7. **Say it early.** Keep no frames for raw Bayer cameras, and show in the **Client** tab that Recover is not available for them. For other cameras, show how many seconds Recover can hold at the present data rate. Enforce the cache limit and **Disk reserve** while writing.
- **After the fix.** Recover never stops or slows the local capture. Fast cameras can check immediate reports whenever the frames were still in memory on arrival. Otherwise the observer sees why not.
- **Test.** All the cameras in the table with a known flash; a slow disk while a local clip is being written; a small RAM ceiling; a failed allocation; two notices in reverse order; a colour camera, which must still be able to send reports.
- **Not included.** The detection thresholds stay as they are.
- **Code.** `collab_hold_store.cpp:130–340, 370–600, 700–770`, `collab_recovery_checker.cpp:120–240, 474–495`, `collab_dialog.cpp:193–220, 1184–1262`, `session.cpp:1558–1586`.

#### Fix 6 — Test flashes must stay local

*`H11`. Agreed by the maintainer on 23 December 2026.* **Status: implemented on 23 December 2026.** See [what was built](#what-was-built-for-fixes-3-4-and-6).

- **When it happens.** **Testing tools** are switched on (they are off by default), the station is connected with automatic sharing, and the observer uses **Inject blip** during Monitoring to check sensitivity.
- **What happens.** Partners receive the test flash as an ordinary report and start checking it. A test spot in a recovery search can also be returned as a supporting signal.
- **How to reproduce.** The recovery half was reproduced: a synthetic spot marked as a test flash was accepted as a supporting signal. The sending half is from reading the code.
- **Fix.** Carry the test mark with the detection through notices, both kinds of report and recovery checks. Save it with disk copies too, because `hold_frames.txt` does not record it today. Never send marked detections, and never count marked frames as evidence. The **Test Lab** keeps working as now.
- **After the fix.** An observer can test sensitivity during a real watch without misleading anyone.
- **Test.** A test flash with and without locked coordinates, then a clean flash in the same watch. Only the clean one is sent.
- **Code.** `mainwindow.cpp:5239–5265, 5500–5580`, `flash_photometry.cpp:326–334`, `collab_recovery_checker.cpp:149–161, 386–439`, `core/frame.h:134–137`.

#### What was built for fixes 3, 4 and 6

*23 December 2026.*

- **One check for each event** (`collab_dialog_checks.cpp`). A timer looks ten times a second at the checks that wait. Before a search starts, and again before its result is sent, SeleneWatch looks whether it has reported or checked the event or a linked one. While its own report for that moment is on its way, the check waits, and its frames are kept on disk.
- **Stop monitoring** waits as decided above. Every check has a number of its own, so a result of an earlier group is recognised although event numbers begin again. The session accepts a recovered clip only while the watch folder is open, under the same lock that closes it.
- **One notice for each clip.** *(Since Feature-97 one for each moment of a clip.)* The detection carries the number of its clip. The clip's result, solved or not, ends exactly that notice.
- **One result for each own clip.** The writer now says for every clip whether it has a position, also when it was not solved. A flash detected before the lock whose clip was written with the lock used to be lost, and is now reported. The continuation of a long flash in the next clip is not reported again.
- **What a check says** comes from the search itself. "Nothing above the noise" and "not measured" are different, on screen and in the reports.
- **Dropped frames** are the larger of the gaps in the frame numbers and the camera's own count, because some cameras show the same loss in both.
- **SkySolver locks** keep their name and their own limits. The position in a clip's worksheet says when it comes from SkySolver.
- **Test flashes** are marked from the frame to the detection, the clip and the disk copy. A whole test source, such as a replayed recording or a manufacturer's test camera, can still be used to try Watch together; only flashes that are drawn in are blocked. A replayed recording read back from the disk copy is no longer marked TEST by mistake.
- **Tests.** `collab_end_checks` and `collab_end_window` cover the cases above with a real server, the second one with the real window. `collab`, `session_record` and `lunar_atlas` cover the search, the disk copy, Disk reserve and the locks. Each protection was switched off once, and the matching test failed. The wait of 60 s is shortened in the tests. No camera, mount or second PC was used.
- **Left open, and done with fix 5.** The search radius allowed a fixed 4 km for our own position, whatever our image scale. With a coarse scale, our own reports state a larger uncertainty than that.

#### What was built for fixes 5 and 10 and `H7d`

*23 December 2026. The maintainer agreed to a simpler design than the one specified in fix 5, and to the rules below.*

- **One flash, one copy** (`collab_hold_store`). Every notice, and every report without a notice, saves its own frames at once, and a check always reads them from the disk. The choice between memory and disk is gone, and so is the merging of overlapping notices into one longer file. This removes `H7a`, `H7b` and `H14` without code for special cases. A copy is shared only when it already covers all that the second flash needs.
- **The capture comes first** (`C1`, `C2`). All disk work, including the check of the free space, is in Recover's own thread. Frames that wait to be written stay in the one memory buffer, so there is one limit: a quarter of the **RAM ceiling**. Recover also gives its frames up when the capture needs the memory, and its unfinished copy when a continuous recording falls behind.
- **Little memory for a check** (`C6`). Only the square that is searched is kept of each frame. Full frames are loaded for a clip only, within the memory limit, and the clip is shorter when they do not fit. Without memory the answer is "unable to check".
- **What is kept.** The maintainer decided that the frames of a find are evidence, also when it is only a good chance. A flash found is saved as a clip, as before. A spot that passes the limit and is stronger than everything in the quiet frames, but not clearly enough, is now saved too; it stays "inconclusive" and confirms nothing. The temporary copy is deleted only after the clip is on the disk. If the clip cannot be saved, SeleneWatch says so and keeps the copy until Monitoring stops.
- **"Not seen" needs frames of the whole search time** (new, from reading the code). Two search frames and four quiet frames used to be enough, even if the moment of the flash was missing.
- **Two flashes in one place** (`H7c`). The quiet frames now always end 1.5 s after the search, so a second flash counts only when it falls within that time.
- **Limits** (`M5a`). **Cache cap** and **Disk reserve** are checked with the expected size before a copy is opened, and while it is written.
- **Raw colour cameras** (`L8a`). Recover is off for them, and the **Client** tab says so. They still detect and report. Turning the searched square into grey (2 × 2 pixels into one) was proposed, and the maintainer left it out for now. **Enhanced flash detection** has the same limit.
- **Our own position error.** The search radius now uses the uncertainty that our own reports state, four of our pixels and at least 4 km, instead of a fixed 4 km. At 4.3 km per pixel and a partner's 4 km this makes 5 pixels instead of 4. Below 1 km per pixel nothing changes.
- **Hot pixels** (`H7d`). Only quiet frames that have moved at least 2 px from the flash can show a hot pixel.
- **Playback** (`H7f`). The exact times of a frame come back from the disk copy, because they stay in memory beside it. An immediate report has the time at which the flash began. A clip is linked to its report by its number instead of the time; in playback the clip is dated when it is saved, so the 2.5 s allowed were never enough.
- **How sensitive the search is** (measured in drawn frames of 160 × 160 pixels, noise of 2 units, spot 3 px wide, 12 scenes for each brightness). All flashes were found when the brightest pixel was 5.5 times the noise, 5 of 12 at 5 times, 1 of 12 at 4.5 times and none at 4 times. The wider search radius made no difference. No accepted spot scored below 10σ, so the test of the spot's shape decides, not the limit of 3.5–5.2σ. An uncertain find therefore happens only when the quiet frames contain a spot too. The detection thresholds were not part of this work and are unchanged.
- **Tests.** The new suite `collab_recover` covers the five cameras of the table in fix 5, a slow disk, a small RAM ceiling, a recording that needs the disk, the limits, notices in reverse order, colour frames, the exact frame times, missing frames, uncertain finds, bright features and hot pixels. `collab_end_checks` covers what happens to the frames after each result, with a real server. Sixteen protections were switched off once, and the matching tests failed. No camera, mount or second PC was used.

#### Fix 7 — Hosting must work on a local network and stop cleanly

*`H9b`, `H9c`, `M6`.*

- **When it happens.**
  - `H9b`: the host enters `0.0.0.0:8787`, as the tooltip suggests for a local network, and clicks **Start Hosting**.
  - `H9c`: the host stops a tunnel, or stops test nodes that are still waiting for approval. Separately, SeleneWatch crashes or is ended in Task Manager while they run.
  - `M6`: the host stops the tunnel by hand. Less often, the tunnel fails to start, or its address arrives in two pieces.
- **What happens.**
  - No group is created, because Windows cannot connect to `0.0.0.0`.
  - The window probably freezes for about 2.3 s when a tunnel stops (1.5 s + 0.8 s of waiting in the code; not timed). After a crash, the tunnel and waiting test nodes keep running.
  - The address of the stopped tunnel stays on screen and can be copied. A failed start can show `api.trycloudflare.com` as the address to share.
- **How to reproduce.** `H9b` was reproduced: Windows refused `0.0.0.0` (error 10049) and accepted `127.0.0.1` on the same port. `H9c` and `M6` are from reading the code. Start and stop a tunnel, time the pause, and look at the address box.
- **Fix.**
  - Keep two addresses. This PC, the tunnel and test nodes use `127.0.0.1`. Observers are shown this PC's address on the local network, found in the same way as the phone link (`remote/phone_link.cpp`). Treat `[::]` the same way.
  - End the tunnel directly, because it has nothing to save, and never wait for a program in the window's thread. Tie the helper programs to SeleneWatch with a Windows job object, so that they end with it. Make waiting test nodes watch for the stop signal.
  - Read the tunnel's output line by line, ignore `api.trycloudflare.com`, and put back the local address and status after every stop.
- **After the fix.** A host on a local network gets an address that works from a second PC. Stopping is immediate, nothing keeps running, and the address shown is always one that works.
- **Test.** Join from a second PC, stop a tunnel and six waiting test nodes, end SeleneWatch in Task Manager, and feed in a split address and a failed start.
- **Code.** `collab_process.cpp:32–47, 160–245, 255–377`, `collab_dialog.cpp:495, 1005–1038, 1960–1973`, `selenewatch-server/main.go:62–67`, `selenewatch-testnode/main.go:195–205, 798–909`.

##### Decisions on fix 7 (23 December 2026)

*From the discussion with the maintainer. No code has been changed. Where this differs from the text above, this applies. Work continues after the three-station test of [Feature-97](implemented%20features.md#feature-97--a-whole-group-watch-as-a-regression-test).*

**Measured since the review**, with a small program that uses SeleneWatch's own classes, and a stand-in for `cloudflared` that does not react when asked to end:

- Stopping the tunnel blocks for 2.3 s.
- Stopping six test nodes that wait for approval blocks for 13.9 s. Approval is automatic, so the wait is normally short.
- A failed start shows `https://api.trycloudflare.com` as the address. An address that arrives in two pieces is never shown.
- After a crash, waiting test nodes and the tunnel stand-in keep running.
- Windows refuses connections to `0.0.0.0` and to `[::]` (error 10049).

**Decided by the maintainer:**

- **Address (`H9b`).** The host chooses from a list: `127.0.0.1`, or one of the other IP addresses of this PC. An address of the PC is also needed to forward a port from the router directly to it. `0.0.0.0` is no longer offered.
- **Reaching the host from outside (`M6`, tunnel part of `H9c`).** How this is set up is the observer's own matter: a forwarded port, a VPN or a tunnel. SeleneWatch does not care which one it is.
- **The tunnel button goes.** The **Start Quick Tunnel** button, which starts `cloudflared` when it is installed, is removed with its status line and code. All tunnel problems above go with it, and no Windows job object is needed.
- **Two instruments at one site (`H8d-coloc`).** One site tag stands for one place, and both instruments use it. Their nicknames tell them apart. The server compares sites as the screen does, ignoring capitals and outer spaces.
- **Test nodes (rest of `H9c`, `H8e`).** Agreed as proposed: a node listens for the stop signal from its start, also while it waits for approval, and the simulator's random numbers are drawn before the lock is released.
- **Buttons and lunar lock (`L7a`).** Agreed as proposed: the buttons stay, and only text that is different changes. The lunar lock is cleared when the camera cannot be reopened.

**What follows from this** (to confirm before the work starts):

- The server listens on the chosen address only, and the host's own station and the test nodes use that same address. Two separate addresses are not needed.
- The port stays visible and fixed, 8787 unless changed, because a forwarded port or a tunnel needs a known one. When it is in use, SeleneWatch says so and does not take another one.
- The router can give the PC another address later. When the chosen address is gone, SeleneWatch says so and does not start on another one.
- SeleneWatch cannot know the public address, so a line beside **Server URL** says that observers outside the network need the address of the forwarded port, VPN or tunnel. [MANUAL.md](MANUAL.md) describes the three ways briefly.
- The server speaks plain HTTP. With a directly forwarded port, invite codes, access tokens and messages cross the internet unencrypted. A VPN or an HTTPS tunnel encrypts them. The manual must say this.

**Why one tag for one place (`H8d-coloc`).** Using each tag only once, with variations such as `athens-A` and `athens-B`, was considered and not chosen:

- The number of sites is what makes an event **Confirmed**. `athens-A` and `athens-B` would count as two sites, so a satellite glint seen by two telescopes side by side would be shown as confirmed.
- Telescopes far apart see a satellite in front of different places on the Moon. For a satellite at 36,000 km and sites 100 km apart, the difference is about 0.16°, a third of the Moon's width (calculated). Telescopes side by side see it in the same place.
- The two instruments can already be told apart by their nicknames, such as `Athens-A` and `Athens-B`. The nickname is the natural place for the variation.
- The screen and reports of SeleneWatch already handle this correctly. Only the server's log and export need the same comparison, which is a small change. Scenario 1 of Feature-97 also has two telescopes at one site.

**`H8c` is left out** (decided by the maintainer on 23 December 2026). SeleneWatch never sends a check from a station that is not in Recover, so it takes another or an altered program.

#### What was built for fix 7, `H8d-coloc`, `H8e` and `L7a`

*23 December 2026.*

- **Address** (`H9b`). The host chooses `127.0.0.1` or another IPv4 address of this PC from a list, and a port. Both are remembered. Before anything is created, SeleneWatch tries whether the server can use them. When the address is gone or the port is taken, it says which of the two it is and does not start. When the server itself fails to start, its last message is shown.
- **Tunnel** (`M6`, part of `H9c`). The button, the status line and the code are gone. A line under **Server URL** says that observers outside the network need another address, and that a forwarded port alone is not encrypted. The manual compares VPN, tunnel and forwarded port.
- **Test nodes** (rest of `H9c`, `H8e`). A node reads its commands from its start, so it also stops while it waits for approval, and when SeleneWatch has crashed. A flash is ignored until the host has approved the node.
- **One site** (`H8d-coloc`). The server compares site tags without capitals and outer spaces. A check from a site that has reported the flash itself is no recovery.
- **Buttons** (`L7a`). The buttons of a row stay while it shows the same station, in the two tables of the host and in the Test Lab. Only text that is different is changed.
- **Lunar coordinates** (`L7a`). They are cleared when the camera cannot be opened again.

**Measured again:** stopping six test nodes that wait for approval took 13.9 s and now takes 3 ms. After SeleneWatch is ended by force, no server and no test node stays. **Still to try by a person:** joining from a second PC, with the question of the Windows firewall, and a real VPN, tunnel or forwarded port.

#### Fix 8 — Polar alignment must check where the telescope really points

*`H1`. This protects equipment.*

- **When it happens.** The observer uses an obstruction map that limits travel, the mount's reported position is more than about 1° (up to the accepted 8°) from the solved position, and there is a wall, roof or railing within that difference.
- **What happens.** After a solve, SeleneWatch checks the solved position only at the end of the next turn. The path in between, the zenith and meridian margins, the watch during the turn and the final adjustment all use the mount's reported position. The telescope could therefore move through an obstruction between two clear ends. The observer approves and watches every turn.
- **How to reproduce.** From reading the code; never seen on a mount. Use a simulated mount with a 6° offset, and an obstruction between two clear end positions. The turn should be refused, but today it is offered.
- **Fix.** After the first solve, check both the reported and the solved path, along the whole turn, during the turn and during the final adjustment. One solve does not give the mount's true axis, so a fixed offset is not enough: widen the margin along the path by what is still unknown. If the path cannot be shown to be clear, refuse the turn and say why.
- **After the fix.** Rough alignment still works under open sky. Near an obstruction, a turn is offered only when the telescope's real path is clear.
- **Test.** Offsets of 0°, 3°, 6° and 8°, with obstructions at the ends, between them, and near the meridian and zenith. Then a supervised check on the mount.
- **Code.** `polar_sequence.cpp:95–97, 148–159, 174–185`, `polar_alignment.cpp:187–197, 225–237, 327–337`.

##### Decision on fix 8 (23 December 2026)

**Not implemented.** The maintainer accepts this limitation. The telescope may move through a blocked zone. It only must not take pictures there, because walls hide the sky. The observer approves and watches every slew.

`H2` is left out too. A live run already needs the pole within 0.1°, an hour angle that fits uninterrupted tracking within 1°, the same connection and pier side, and the observer's tick that the mount is at pole home. Moving the mount by hand with open clutches is what remains, and no time limit can detect that.

**The question behind it is settled as well.** SeleneWatch used to assume that the telescope must not travel through the marked zones, unless the observer ticked **Allow the telescope to move through hidden sky**. The maintainer's rule is now the only one: **the obstruction map says what the camera can see, and does not limit travel.**

- **Removed:** the box, the question **My map is visibility only…**, and the checks of the way from home, of a turn and during a turn against the map.
- **Kept:** open sky for every planned view, before each exposure and while the knobs are adjusted. The limits for the Sun, the altitude and the meridian on the whole way, the approval of each slew, and the observer's confirmation of the full travel of both axes.
- **What is lost:** whoever marked something that the telescope could really hit is no longer stopped by the map. The Obstructions tab, the run window and the manual say so.
- **Saved maps** stay as they are. A map saved without the tick now allows travel.
- **What is left of `H1`:** the limits of altitude and meridian along the way still follow the position that the mount reports.

#### Fix 9 — The window must stay responsive during a lunar solve

*`H5`, `H6`.*

- **When it happens.**
  - `H5`: at every **Determine Lunar Coordinates**. The pause should be short at 1280 × 960. Large sensors and raw Bayer colour cameras are the real case.
  - `H6`: the Watch together window is opened, or its shading or theme is changed, while a lunar solve is running.
- **What happens.** The image is prepared in the window's own thread, at full size and without the Bayer smoothing that the Lunar Atlas uses, so SkySolver also receives very large pictures. The Watch together map waits for the running solve, which can take many seconds.
- **How to reproduce.** From reading the code; the pauses have not been timed. Time a solve with a large 16-bit or Bayer recording. Then open Watch together for the first time during a solve.
- **Fix.** Prepare the image in the solver's own thread, with the same smoothing and 1280 px limit as the Lunar Atlas, and convert positions back to the camera's own pixels. Draw the Watch together map in the background from the map images alone, without waiting for the solver, and show the previous picture until the new one is ready.
- **After the fix.** The window responds during every solve, and uploads to SkySolver are small.
- **Test.** The longest pause before and after with a small mono and a large Bayer recording. A known crater must land on the same camera pixel as before.
- **Code.** `mainwindow.cpp:5374–5401`, `lunar_atlas.cpp:367–372, 418–420, 552–555, 722–793`, `collab_moon_map.cpp:200–247, 307–309`, `local_lunar_solver.cpp:644–647, 893, 1889–1890`.

#### What was built for fix 9, `C5`, `H10` and `M10a`

*23 December 2026. Agreed with the maintainer after timing the solve with a drawn Moon.*

- **Small pictures** (`H5`). Each frame is reduced to at most 1280 px when it is stacked, and raw colour is smoothed, as in the Lunar Atlas. Shifts and results stay in pixels of the camera.
- **No freeze** (`H5`). The picture is prepared in the solver's thread.

  | Camera picture | Window frozen before | Preparation now, in the background | Window's time for each of the 120 frames, before and now | Size of the pictures, before and now |
  | --- | --- | --- | --- | --- |
  | 1280 × 960 | 0.5 s | 0.4 s | 4 and 3 ms | 1.5 and 1.5 MB |
  | 3008 × 3008 | 4.4 s | 0.6 s | 24 and 11 ms | 8.7 and 1.6 MB |
  | 3008 × 3008, raw colour | 4.3 s | 0.6 s | 23 and 29 ms | 12.4 and 1.5 MB |
  | 6248 × 4176 | 43 s | 0.4 s | 72 and 26 ms | 25 and 0.9 MB |

- **Watch together map** (`H6`). It is drawn in the background with the same code as before, and the previous picture stays until the new one is ready. A second way of drawing it, as first proposed, is not needed.
- **Closing** (`C5`). The crash was already fixed with fix 1. Closing now also cancels a running solve instead of waiting for it.
- **AVI export** (`H10`). The progress window appears at once, and Escape cancels the export.
- **Limb measurement** (`M10a`). "Measuring the limb…" disappears when Monitoring starts. A width measured earlier is kept.

#### Fix 10 — Playback must keep real times and honest labels

*`H7f`. Dated live cameras are not affected, but most tests of the other fixes use playback.*

- **When it happens.** Watch together is tried with a recording, or with a camera that gives no usable time stamps.
- **What happens.** The report carries the time when the solve finished, 5–30 s after the notice, so the server does not match them (it allows ±2 s). In a disk copy of an undated recording the first frame is dated 2026 and the next 1970. Real recordings are marked as test data.
- **How to reproduce.** The disk errors were reproduced: an undated recording came back marked as test data, with frame 0 in 2026 and frame 1 at 0.05 s after the start of 1970.
- **Fix.** Fix the playback time once, when the flash starts, and use it for the notice, the clip and the report. Record in the disk copy whether a source time exists, instead of treating zero as "none", and keep its full precision. Mark frames as test data only when they are.
- **After the fix.** Playback behaves like a live watch, and real recordings are never labelled as tests.
- **Test.** A dated and an undated recording with a slow solve. Compare times and test marks before and after the disk copy.
- **Code.** `mainwindow.cpp:5488–5495, 5576–5591, 5857–5858`, `collab_hold_store.cpp:566–569, 725–760`.

#### Fix 11 — Licence notices before the next release

*`M9`.*

- **When it happens.** In every release package that contains `SeleneWatchServer.exe`.
- **What happens.** The server contains eight more Go modules whose notices are not shipped: `dustin/go-humanize`, `mattn/go-isatty`, `ncruces/go-strftime`, `remyoudompheng/bigfft`, `golang.org/x/sys`, and `modernc.org/libc`, `mathutil` and `memory`. `google/uuid`, named in the first review, is not in the program. For developers only: building the `SeleneWatch` target alone can leave an old server beside it, and a package built without Go passes the check although hosting cannot work.
- **How to reproduce.** Confirmed: run `go version -m SeleneWatchServer.exe` and compare the list with `packaging/licenses/Go-and-sqlite-LICENSE.txt`.
- **Fix.** Add the eight notices, word for word, and update `THIRD_PARTY_LICENSES.md`. Make the package check compare the notices with the modules in the built server. Make a release without the server fail unless it is asked for, and build the server together with SeleneWatch when Go is present. Go stays optional for development.
- **After the fix.** Every release carries the required notices, and hosting is never missing by accident.
- **Test.** Build a package with and without Go, and with one notice removed.
- **Code.** `packaging/licenses/Go-and-sqlite-LICENSE.txt`, `packaging/check_package.ps1:63–67`, `packaging/package.cmake:18–21`, `CMakeLists.txt:254–288`.

#### What was built for fix 11

*24 December 2026.*

- **The notices.** `packaging/make_go_notices.ps1` writes `Go-and-sqlite-LICENSE.txt` from the license files of Go and of exactly the modules that the built server names, word for word. It now has ten sections: Go, SQLite's driver and the eight missing modules, with the code that two of them took from others (musl libc, go-netdb, nixpkgs, mmap-go). `THIRD_PARTY_LICENSES.md` lists them with their licenses, all MIT or BSD.
- **The check.** `packaging/check_go_notices.ps1` compares the notices with the server. The new suite `go_notices` does it at every test run, so a changed `go.mod` is noticed at once, and the package check does it with the files in the package.
- **A release without the server fails**, with a message that says what to set. `SELENEWATCH_PACKAGE_WITHOUT_SERVER` allows it on purpose.
- **Building `SeleneWatch` alone** now also builds the server and the Test Lab's station program when Go is present.
- **Tested** with a real package (accepted), a copy without the server (refused), the same copy with the option (accepted) and a copy with one notice changed (refused).

### Small fixes

Real, but rare or with little effect. Do each one together with the essential fix that touches the same code.

| Issue | When it happens and how to reproduce it | Fix | After the fix |
| --- | --- | --- | --- |
| `C5` Crash while closing (done) | SeleneWatch ends without the normal close, or a report failed to save while closing. Destroy the main window directly in a test. | Shut down and delete the Watch together window first, while the session still exists, and cancel a running Flashes solve (`mainwindow.cpp:1082–1143`). | Every way of closing is safe. |
| `H2` Old pole-home confirmation (left out) | The polar window stays open for hours, or the mount is parked, moved or stops tracking meanwhile. The turn limit, route check and pier-side check still apply. | Let the confirmation expire after a set time, and cancel it when tracking is interrupted. The driver's position cannot prove mechanical home (`polar_turn.cpp:41–67`). | After a long wait or an interruption, SeleneWatch asks for home again. |
| `H7d` Bright feature taken for a hot pixel (done) | A faint flash falls on a small bright feature, such as Aristarchus, while the image moves by 2 px or more. Put a test flash there, with and without movement, and compare it with a real hot pixel. | Compare only with frames that have moved at least 2 px from the flash frame. If there are too few, do not reject (`collab_recovery_checker.cpp:350–384`). | Real flashes on bright features pass; hot pixels are still rejected. |
| `H8a` Errors when the server stops (done) | At every server stop with observers connected. The database is closed before the open requests end. | Release waiting observers, finish the open requests, then close the database once (`selenewatch-server/main.go:69–84`). | Observers disconnect cleanly, and a last export can finish. |
| `H8c` Check from the wrong role (left out) | Reproduced on the server. SeleneWatch itself never sends one. | Refuse checks from stations that are not in the Recover role (`store.go:1679`). | The server applies the same rule as the program. |
| `H8d-coloc` Same-site check counted as recovery (done) | Reproduced: one station reports and another at the same site checks. Only the server's log and export are wrong. | Compare registered sites, ignoring capitals and spaces, before calling it a recovery (`store.go:651–705, 1703–1727`). | The screen, log and export give the same verdict. |
| `H8e` Race in the simulator (done) | Test Lab only, with random detections switched on. | Draw the random brightness before releasing the lock (`selenewatch-testnode/main.go:859–866`). | Reliable test runs. |
| `H9a` Event missed on screen (done) | (a) A flash arrives in the moment when the list of stations is reloaded. (b) A web page arrives instead of data. Test both orders of arrival and an invalid reply. | Ignore older snapshots, and keep the present data when a reply is not valid (`collab_client.cpp:615–735`). | Each report gives exactly one notification, and a bad reply loses nothing. |
| `H9d` Links fail with an apostrophe (done) | Reproduced: the folder path contains an apostrophe, such as `O'Brien`. | Use double quotes for links in the reports (`collab_session_log.cpp:33–60`, `nightly_report.cpp:924–1077`). | Links work for every folder name. |
| `H10` Escape during an AVI export (done) | Escape within the first four seconds, before the progress window appears. The export continues out of sight and finishes correctly. | Show progress at once, and make Escape cancel the export (`clip_viewer_dialog.cpp:100–110, 892–932`). | There is always a visible way to cancel. |
| `L6a` Old notices stay on screen (done) | A partner's connection ends before they cancel. On a slow connection, two approval requests can also overlap. | Allow one approval request at a time, remove expired notices from the screen and reset the counters on disconnect (`collab_client.cpp:122–149, 368–420`). | The Client tab shows only current notices. |
| `L7a` Approve needs a second click (done) | While hosting, the buttons are rebuilt about every 1.5 s. Hold a click across a rebuild. | Leave unchanged rows alone. Clear the lunar lock if the camera cannot be reopened (`collab_dialog.cpp:1661–1729`, `mainwindow.cpp:4892–4906`). | One click, one action. |
| `M10a` "Measuring the limb…" stays (done) | **Start Monitoring** during a limb measurement. No measurement is lost. | Clear the message when a running measurement is cancelled, and keep a finished width (`mainwindow.cpp:4867–4873`). | The Seeing tab shows the real state. |

Two rare parts of `M7a` belong here too (done). A message sent just as the group closes shows "Revoked" instead of "Closed". The server also still accepts invites and approvals for a closed group (reproduced). **Fix:** tell the two answers apart, and refuse both after closing or after the closing time. **After the fix:** a closed group is shown as closed and admits nobody.

### Measure before changing anything

#### M1 — Do reported positions drift during a long watch?

- **When it could happen.** Hours after **Determine Lunar Coordinates**, because our view of the Moon slowly turns (libration).
- **What the reviews found.** Recovery checks keep the view from the moment of the solve. Immediate reports and clip worksheets refresh it. The two methods disagree, and which one is right depends on what the stabilizer follows:

  | Stabilizer follows | View kept (recovery checks today) | View refreshed (reports today, and the first proposal for recovery) |
  | --- | ---: | ---: |
  | A patch of lunar terrain | about 2 km | about 14 km |
  | The whole disk or the limb | about 14 km | near 0 km |

  *Median error after 4 hours in a simple geometric model. The program itself has not been measured.*
- **Why it matters.** With terrain, the stabilizer's shift already contains the turning, so a refresh adds it a second time. **Reports already sent and saved this way may drift by 3–4 km per hour.** The first proposal, to refresh recovery checks as well, would spread the error.
- **How to measure it.** Take a dated recording of several hours. Lock once, and follow known craters near and far from the stabilizing patch, with both kinds of stabilization. Compare the positions given by recovery checks, reports, worksheets and the overlay at the same moments.
- **Likely fix.** Use one shared calculation for all four, which chooses by the kind of stabilization. Keep the solved view for undated recordings.
- **After the fix.** A crater keeps the same coordinates all night, in every part of the program.
- **Code.** `collab_recovery_checker.cpp:122–165`, `mainwindow.cpp:3067–3075, 5564–5573`, `flash_photometry.cpp:262–273`, `frame_stabilizer.h:13–22`.

#### M3 — Does the "saturated crescent" mask remove useful detail?

- **When it happens.** While solving a full Moon or a bright close-up. The test looks at the stretched picture, not at the camera's real limit.
- **What was measured.** Of 12 of the observer's recordings and clips, seven had no clipped pixels. In six of those seven the mask would still switch on. Whether any solve fails because of it is not known, since earlier passes often succeed first.
- **How to measure it.** Solve the same recordings with and without the mask, including some with a truly clipped crescent. Compare the success rate and the position error.
- **Likely fix.** Detect clipping from the camera's real pixel values, before stretching. If the masked pass fails on a nearly full Moon, try once without the mask.
- **After the fix.** Bright craters stay available for matching, and clipped crescents are still masked.
- **Code.** `local_lunar_solver.cpp:824–863, 1214–1230`, `lunar_atlas.cpp:388, 431–486`.

### Not now

| Issue | When it would happen | Fix, if it is ever needed | Why not now |
| --- | --- | --- | --- |
| `C4` Second group on one server | Reproduced: one database is used for two groups, and approving the first member of the second group fails. It needs `SeleneWatchServer.exe` run by hand; **Start Hosting** creates a new database each time. | Identify members by group and station everywhere, and convert old databases. | **Required before a permanent shared server is offered.** |
| `H3` Slow mount drivers | An old serial or Bluetooth driver needs 2–3 s for each position, so a polar turn is aborted. | Set the time limits from the measured speed of the driver. | No such mount is known. Do not loosen a safety limit without testing on one. |
| `M2` "Solving…" stays | A Flashes solve is still waiting when the observer uses **Identify Moon** or **Clear** in the Lunar Atlas. | Tell the waiting job that it was cancelled. | Rare, and only a message is wrong. |
| `H8b-timeout` Stalled request | A connection drops in the middle of a message. | A 10 s limit for reading a message. | Other stations are not affected. |
| `L3a` Database busy | Another program writes to the server's database during the watch. | A short wait. | Drop. It could delay every station. |
| `L4a` Server settings and removed stations | The server is started by hand with no waiting time, or a station is removed while its notice is active. | Use one checked value; delete the notices with the station. | SeleneWatch always sets a valid time, and notices expire within two minutes. |
| `L8b` Flash during a dip in brightness | A barely detectable flash coincides with thin cloud. | Correct the local brightness before the first test. | It changes the detection limit. Wait for a real recording that shows it. |
| Margin around hot pixels | A single pixel above **Ignore brighter than** gets the whole margin, so no check looks at a square of 33 x 33 pixels around it (margin 16). Seen with the simulated ASI178MM at gain 462. | Give the margin only where at least 6 of the 25 pixels around a place are above the limit. | Decided on 27 December 2026. In a replay of one real clip from each of two nights, one pixel was above the limit and nothing stayed hidden with the stabilization on (0.1% of the dark side without it). In two simulated trials the squares covered 6 to 7% at the first frames and under 0.1% after about 6 s. The fix could cost small sunlit peaks their margin. |

The maintainer decided on 22 December 2026 not to implement these 14 issues, and all later reviews agree:

- **They need an attacker or a dishonest participant:** `H8b-dos` (flooding the server), `H8d-spoof` (a forged site; `H8d-coloc` covers the useful part), `L4b` (probing for information).
- **They need input that SeleneWatch never produces:** `M7b` (impossible dates or a clock set back), `M8b` (a nickname that is a spreadsheet formula or contains `%1`), `L2` (a recording one pixel wide; not shown to fail).
- **They are very rare, with little effect:** `M4b` (the lock is lost in the three seconds after a report), `M5b` (the output folder is changed, or shared by two SeleneWatch windows, during a watch), `M10b` (binning changes with the same image size and no focal length set), `L3b` (extra server work under heavy traffic), `L7b` (the solver mode is changed during a solve, or a very narrow strip is solved).
- **They do not affect observing:** `L1` (could not be shown to fail), `L5` (simulator only), `L6b` (cannot be reached in the present program).

Two notes for later. Use separate output folders when testing with two SeleneWatch windows (`M5b`). If the mode is changed to **Local only** during a solve, that one solve can still go to SkySolver (`L7b`); look at this again if fix 9 changes the same code.

### Order of work

1. **Reports:** fixes 1 and 2, with `H8a` and `H9d`. *Done on 23 December 2026.*
2. **Checks and test flashes:** fixes 3, 4 and 6, with `L6a`, `H9a` and the rest of `M7a`. *Done on 23 December 2026.*
3. **Recover's frame store:** fixes 5 and 10 together, with `H7d`. *Done on 23 December 2026.*
4. **Hosting:** fix 7, with `H8d-coloc`, `H8e` and `L7a`; see [the decisions](#decisions-on-fix-7-23-december-2026). `H8c` is left out. *Done on 23 December 2026.*
5. **Polar alignment:** fix 8 and `H2` are not implemented; see [the decision](#decision-on-fix-8-23-december-2026).
6. **Responsive window:** fix 9, with `C5`, `H10` and `M10a`. *Done on 23 December 2026.*

Fix 11 was done on 24 December 2026. Measure `M1` early, because it concerns positions that are already being reported.

Each step gets automated tests for its cases, and an update of [MANUAL.md](MANUAL.md) where the observer sees a change. No review so far has used a live camera, a mount or a real group, so finish with a short supervised session: one host and two observers on different PCs, one of them in the Recover role.

**Checked and found correct:** the AVI export of Feature-94; the background work and pixel calculations of **Measure**; that access tokens and precise locations stay out of all logs and reports; that **Local only** stays offline; that raw frames are never changed; and the direction of the stabilization shift throughout.

---

## Feature-98 — What this station is doing

*Requested by the maintainer on 23 December 2026 and built on the same day, after the seven-station test of Feature-97. What was decided while building is under [As built](#as-built-feature-98). Done before it, on the same day: the Moon in the map of Watch together is darker, a dim blue-grey disk as in earthlight with the sunlit part a little brighter.*

**In short.** Watch together gets a **My Station** tab. It shows what this station is doing now, what it has done tonight, and the highlights: flashes confirmed by several sites, and faint flashes that were found only because another station reported them. The map of the whole group stays beside it.

### What is missing today

- **Tasks.** SeleneWatch announces, reports, keeps frames, searches and saves clips by itself. The observer sees single messages at the bottom of the window, and each one replaces the last.
- **History.** The **Live Protocol Timeline** under the map shows the messages of the group, at most the last 120 lines, without a filter. This station's own steps are missing: that it waits for frames, that a search is running, why a check was dropped, or that a clip was saved. They are only in the log file.
- **Highlights.** The header counts confirmed flashes, but puts a faint find under **Other**.

### The tab

**1. Highlights** (top). One line for each, the newest first. A click selects the flash in **Live Events** and on the map.

| Highlight | Example |
| --- | --- |
| Confirmed by several sites | `EV-12 · confirmed by 3 sites · 16.0° N, 21.0° W · you reported it` |
| This station found a partner's flash | `EV-14 · you found the faint flash of Crete-150 · 5.9σ · clip saved` |
| A partner found this station's flash | `EV-15 · Patras-250 found your flash · 5.2σ` |
| A partner found another partner's flash | `EV-16 · Volos-200 found the flash of Crete-150` |

**2. Now** (middle). One row for each **flash**, not for each message, with its present step and since when. Most sending is too quick to be read, so a finished row stays for 10 seconds with its result.

| Flash | Steps shown |
| --- | --- |
| Our own | Sending notice → Saving clip → Finding the position → Sending report → **Reported as EV-12**, or **Notice cancelled: no position** |
| Our own, with locked coordinates | Sending report → **Reported as EV-12** → Saving clip |
| A partner's | Keeping frames for Crete-150 → Waiting for its position → Waiting for frames, or for our own report → Searching our frames → Sending result → **Found**, **Possible (inconclusive)**, **Not seen** or **Could not check** with the reason → Saving clip |

When nothing is going on, one line says whether the station is ready, or what is missing: `Ready to check partners' flashes`, or `Cannot check partners' flashes: lunar coordinates are not locked`. A lost connection is shown here too.

**3. History** (below). Everything of this group watch, the newest first, with time, station, what happened and the result. A filter chooses one category:

- **All**
- **Highlights**
- **My flashes**: notices and reports of this station
- **Checks**: partners' flashes that this station has checked, with their result
- **Clips**: saved, or not saved and why
- **Group**: joins, reports and checks of the others
- **Problems**: not sent, not saved, connection lost, check dropped

### Simplifications

- **One history.** It replaces the **Live Protocol Timeline**, so the map gets its space. Under the map stays one line with the present task, visible from every tab.
- **One header count more.** **Faint finds** beside **Confirmed**, so that both kinds of highlight are always visible.
- **No new messages to the server.** Each station shows its own work. What the partners are doing at this moment is not sent, only their notices, reports and results, as today.
- **No second log.** The complete record stays in the session log, and the final report stays as it is. The history on the screen keeps the last 2,000 lines.

### How it is built

- A small class in `collab/` holds the tasks and the history, without any window code. `CollabDialog` tells it each step at the places where the step already happens, so that the screen cannot differ from what is done.
- `CollabClient` reports a message that could not be sent together with the message itself. Today it gives only a text.
- Rows are updated in place, as the tables of the host since fix 7 of Feature-95.
- The states come from the steps that exist. The capture and the search are not changed.

### Found while reading the code

**A result is sent only once.** A report that does not arrive is sent again. A check result or a notice is not: after one failed attempt it is lost for the group, though it stays in this station's own report. The new history would show it as **not sent**. *Proposed:* send a check result again, as a report. A notice is not repeated, because it is of use only at once. The server already recognises the same result when it arrives twice and counts it once.

### Tests

- **The class:** each path of the table under **Now**, two flashes at the same time, a dropped check, a lost connection and the filter.
- **The window:** with a real server and partners, each result appears in **Now** and then in **History**. A new watch starts with an empty tab.
- **The group watch scenario (Feature-97):** the history and the highlights of every station must agree with the flashes that were drawn, and with its log. The scenario runs before every release.
- **The desktop test (`tests/gui_e2e_test.ps1`):** it does **not** open Watch together today. A new step hosts a group on `127.0.0.1`, starts the simulated stations of the Test Lab, sends a bright and a faint flash, and reads the highlights and the history. It saves a picture. This is part of the test before every release.
- **Documentation:** MANUAL.md, COLLABORATIVE_WATCHING.md, README.md where it lists the window's parts, and new pictures.

### Left out

- What each partner is doing at this moment (it needs new messages from every station).
- Sounds or notifications of Windows for a highlight. Possible later.
- Showing it on the phone's status page. Possible later.

### As built (Feature-98)

The tab, the history, the count **Faint finds** and the line under the map are built as specified. `CollabStationActivity` in `collab/` holds the tasks, the history and the highlights; `CollabStationPanel` shows them. The **Live Protocol Timeline** is gone. A check result is now sent again like a report, up to 5 times in all.

Small decisions made while building:

- **One line for each flash in Highlights.** If a flash is confirmed and was also found in a check, it counts as confirmed, and the rest is in the same line (`also found by …`). **Faint finds** counts only flashes that are not confirmed.
- **The order** is by event number, the newest first.
- **The history tells once that a flash is confirmed.** Further sites appear only in **Highlights**.
- **Own messages** that come back from the server are not listed a second time.
- **The tab follows the group that this station observes in**, otherwise the group that it hosts. Its lines stay after the watch, until another group begins.
- **A partner's flash that cannot be checked** gets one line with the reason, in the role **Recover** only.
- **Invite codes** are no longer written on the screen as part of the history.
- **The message at the bottom of the window** after a check uses the same words as the tab, for example `Checked EV-14: Found · strongest spot 5.6σ (limit 4.2σ)`. It showed the names of the protocol before.
- **The desktop test joins the group of the Test Lab** instead of starting a group of its own first. It needs no camera, so it also checks that the history says why nothing was checked.

**Checked on 23 December 2026 (Release build):** all 45 suites, with the 83 window tests and the 56 cases of the end of a watch run separately; the group watch scenario with three stations (0 of 184 checks failed) and with seven (0 of 1,098), where highlights and history are compared with the drawn flashes and the logs; and the whole desktop test with its new step. Not checked: a real group with separate telescopes.

### Reports and results wait for the connection

*Agreed by the maintainer on 23 December 2026.*

- *When:* the connection to the group is lost (**Reconnecting**), and at that moment a report or the result of a check becomes ready.
- *What happened:* it was not sent, also not when the connection was back. It stayed in this station's own report, so a short network failure could cost a confirmation.
- *Reproduce:* join a group, stop the network for a minute, and let a flash be detected in that minute.
- *Fix:* `CollabClient` keeps the message and sends it when the connection is back. This includes a message that was on its way when the connection was lost. An early notice is never kept, because it helps only at once.

Small decisions made while building:

- **My Station** says `Report waits for the connection`, or `Not seen, waiting for the connection` for a check. The history has one line for it. It is a problem only if the message is never sent.
- **When the watch ends without a connection**, SeleneWatch waits for it within the same limit of a minute as for other work. **Finish Now** ends the wait. What was not sent is in the log with the reason, and under **My Reports That Did Not Reach the Group**.
- **When the group has closed meanwhile**, or the host has removed the station, the message is told as not sent at once.
- **Kept messages are in memory only.** If SeleneWatch is killed, they are not sent. The clips and the log are on the disk.

**Checked on 23 December 2026 (Release build):** all 45 suites, with the 83 window tests and the 59 cases of the end of a watch run separately; the desktop test; and the group watch scenario on its three nights: "wrong" 0 of 1,022 checks failed, seven stations 0 of 1,134, three stations 0 of 202. In "wrong", a station's connection is cut for 15 s when its report becomes ready. A check result that waits is covered by a test with a real server, a partner and a connection that is cut.

### Messages missed while the connection was lost

*Found while reading the code for the part above, and agreed by the maintainer on 23 December 2026.*

- *When:* the connection to the group is lost for a few seconds, and a partner reports a flash in that time.
- *What happened:* when the connection was back, the flash was in the list and on the map, but this station did not search for it. The answer to the partner was missing, although the frames were still in memory.
- *Reproduce:* join a group with the role **Recover** and locked coordinates, interrupt the network for about 7 seconds, and let a partner report a flash meanwhile.
- *Fix:* `CollabClient` remembers the last update that it handled, also while it reconnects. It shows the state of the group at once as before, then asks the server for the updates after that one, and handles them as if they had just arrived. If the server no longer has them, it goes on from the present state.

Frames stay in memory for 10 seconds, so this helps after a short interruption. After a longer one the answer is **Could not check**, which also is new: before, the partner got no answer at all.

**Checked on 23 December 2026 (Release build):** two new tests of the client and one with a real server and a line that is cut. The two that show the fault failed before the change. All 45 suites pass, seven stations 0 of 1,134 and "wrong" 0 of 1,022 checks failed. In "wrong", Corfu's line is now cut for 10 s with a flash of the others in between, and Corfu finds the flash after the connection is back.

---

## Feature-100 — A search for faint flashes

*Decided by the maintainer on 24 December 2026, after the [measurement of fainter live detection](docs/fainter-live-detection.md). Built the same day.*

### What it is for

In Watch together, a station that is told about a flash finds it in its own frames although it is too faint for its live detection. This feature uses the same kind of search on the whole picture, all the time, without being told. A small telescope can then keep a list of faint finds to compare with others.

### What was decided

- The search runs beside the live detection. Detection, its clips and the early notices of Watch together stay exactly as they are.
- What it finds goes into the nightly report, in a list of its own: **Possible faint flashes**. No clip is triggered, no alarm is given and nothing is sent to a group.
- It is off by default: **List possible faint flashes in the report (experimental)** in the Flashes watch. *Since Feature-112 it is on by default and called **Faint search (experimental)**. Since Feature-113 it always saves clips.*
- Later, not now: when two stations of a group have a faint find at the same second and the same place on the Moon, show it as a candidate. *Since [Feature-126](#feature-126--faint-finds-like-all-other-finds) the group hears of every find, and two such stations confirm the flash.*

### How it works

- `FaintFlashSearch` (detection) works on pictures of half the size. It learns each place's brightness and noise, and looks for spots as wide as a point of light, on one frame and in the sum of three. A spot needs a score of 8. *Since Feature-114 a score of 7 is enough on calm ground.*
- About a second later it decides. Too sharp (a particle), irregular (a track), moving in a line (a satellite) and lasting or flickering (a star, bright ground) are counted but not listed.
- `FaintFlashWatch` (session) runs it on a thread of its own at low priority. A camera never waits for it: when four frames are waiting, the next is skipped and counted. A recording does wait, so all its frames are searched.
- Each find gets a line in `faint/faint.txt`, a small SER of the raw frames around it, and a picture of seven frames. At most 200 finds of a watch get files. *Since [Feature-126](#feature-126--faint-finds-like-all-other-finds) each find has a full clip instead of the small SER, and there is no limit.*
- Mono cameras only.

### What was measured

On the 167 clips of two real watches (19 minutes), 2 possible finds were left, both most likely flicker of bright ground. Of flashes drawn into those clips, 9 of 10 were listed from a height of 16 brightness steps. The live detection with the settings of those nights needed about 50 to 60. One frame takes about 6 ms. The full table and its limits are in the [measurement](docs/fainter-live-detection.md#the-search-in-the-program-feature-100).

### Still open

- A whole night at the telescope with the search on: false finds per hour, skipped frames, and whether the live detection's time stays the same.
- The option to save a whole clip for each find is built: [Feature-104](implemented%20features.md#feature-104--a-clip-for-each-possible-faint-flash).

## Feature-101 — A Python client for group watches

*Asked for by the maintainer on 24 December 2026: a sample client, so that other people can add Watch together to their own programs. Built the same day.*

### What it is

[clients/python](clients/python/README.md) holds one file, `selenewatch_collab.py`, with four examples, a README and tests. It needs Python 3.10 or newer and no other package.

### Why in this form

- **One file without dependencies.** Astronomy programs come with their own versions of Python and of their packages. One file can be copied into any of them, and `pip install` works too.
- **A client that does the difficult part, not only a script that shows the requests.** Staying connected, sending again, catching up after a failure and knowing which flashes to check are easy to get wrong, and a mistake there disturbs everybody in the group. The examples stay short because of it.
- **The network runs in the background.** The same calls fit a window, a camera loop, a script and asyncio.
- **Not generated from `openapi.yaml`.** A generated client knows the requests but not the rules of the protocol.
- **It lives in this repository,** so that a change of the protocol and of the client go together, and the tests use the real server.

### What it covers

| Role | Covered |
| --- | --- |
| `follow` | Everything |
| `compare` | Everything: early notices, cancellations and reports |
| `recover` | The messages, which flashes to check, when to wait, and an example of which frames to keep. **Not the search in the frames.** The example answers `unable_to_check` until somebody adds a search |
| Host | Only what tests and the example on one PC need. The host's program is SeleneWatch |

### Found while building

- **Three messages were missing in the published protocol:** `member_joined`, `member_revoked` and `group_closed`. They are in `docs/collab-protocol-v1.md` and `openapi.yaml` now. The server did not change.

**A server could not hold two groups. Decided by the maintainer on 24 December 2026: one group per server.**

- *When:* a second group was opened on a server that already had one with stations. SeleneWatch starts a new server with its own database for each group, so its observers did not meet this. It concerned people who run `SeleneWatchServer` by itself.
- *What happened:* the host of the second group could not let anybody in. The approval ended with `500 internal_error` (`UNIQUE constraint failed: members.station_id`), because every group numbers its stations from `S1`.
- *Reproduce:* start one server, open two groups, and approve one station in each.
- *Fix:* the server refuses a second group with `409 group_exists` and says that another group needs a server with a new database. This also holds after the first group has closed, because its stations and reports are still in the database. The other way, to number the stations for each group, was left out: nobody needs two groups on one server.

**A verdict had two names in the group report. Fixed on 24 December 2026.**

- *When:* one station reported a flash, and another station looked and found nothing.
- *What happened:* the report counted the flash as "Checked Negative" at the top, but its row said "Single-site". The window said "Single-site" too.
- *Reproduce:* report a made-up flash while another station is monitoring with its Moon coordinates locked, and open the group report.
- *Fix:* the row, the list in the window, the map and the observers' reports say "Checked negative". An inconclusive answer does not count as having looked in vain. The field `tier` in the files for other programs was right before; `tier_label` in `collab_summary.json` has the new name too.

### Not tested

- In a real watch, with separate PCs and telescopes.
- On Linux or a Mac, and with a Python other than 3.12.

### Later, if wanted

- Publish it on PyPI, so that `pip install selenewatch-collab` works without this repository.
- A search for a faint spot in Python, so that a small telescope can take part as `recover` without its own search.

**Checked on 24 December 2026:** 20 tests, four times in a row, with the real server and with one that gives wrong answers; the project's matching vectors sent through the client; all four examples; the README's code as it is written; `pip install` in an empty environment; and a watch in which three Python stations and the project's own test node (Go) exchanged a notice, a report and checks.

### A simulated watch with SeleneWatch

Played twice on 24 December 2026, on one PC. SeleneWatch windows with the simulated cameras of Feature-97 observed together with two Python stations, and one of the windows hosted the group with its Host tab. The Python stations were:

- **Volos-Python** (`compare`), which reported the flashes that the plan gave it.
- **Corfu-Python** (`recover`), the example `check_frames.py` with a simulated 60 mm telescope and a search in its own frames. The search is simple and belongs to the test, not to the client.

| In the sky | What the group made of it |
| --- | --- |
| A bright flash | Reported by two windows and Volos-Python: confirmed by 3 sites. Corfu-Python found it too |
| A faint flash that only Volos-Python announced at once. Its report came 12 s later | The window with 100 mm and Corfu-Python found it in the frames that they had kept because of the notice. The 200 mm window, where a cloud hid it, answered that it saw nothing |
| A flash that only one window detected | Corfu-Python found it. In the second run that window did not know its place on the Moon yet: it sent a notice at once and the report 14 s later |
| Nothing: Volos-Python announced a flash and took it back | No event |
| Nothing: Volos-Python reported a glint | Everybody who could check answered that nothing was there |

The first run had two windows, the second three. All times were within 0.12 s of the plan (0.16 s for flashes found on request), all places within 20 km. The reports of the windows name the Python stations like all others, no temporary copies were left, and the Python stations noticed the end of the watch. The watch with three windows is now a repeatable test, `clients/python/tests/simulated_watch.py`, and the last part of `tests\regression_test.ps1`. Its first run there passed all 44 checks in 1.9 minutes.

## Feature-102 — Working with your own AI agent

*Requested by the maintainer on 24 December 2026, after the same idea in SpacePixels (its features F38 and F61). Specification only. No code has been changed.*

*27 December 2026: [Feature-119](implemented%20features.md#feature-119--your-agent-sets-up-the-watch) built live commands for the time before a watch, which this feature leaves out, and [the prompt](#the-prompt) for a question (**Ask my agent… → Ask a question**). There is a button and no **Agent** menu. The other commands and the board stay as decided and are not built.*

[The idea](#the-idea) · [The commands](#the-commands) · [The board](#the-board) · [Limits](#limits-of-the-agent) · [Same code](#same-code-as-the-program) · [Order of work](#feature-102-order-of-work) · [Decisions](#feature-102-decisions) · [Acceptance](#feature-102-acceptance)

### The idea

The observer asks their own AI agent a question about something SeleneWatch has recorded: how to sharpen a time-lapse, which clips of a night are worth sending, why there were so many triggers. **The agent proposes, SeleneWatch computes, the observer decides.**

An agent alone can read a report, but it cannot easily open a SER of 300 MB, align its frames, or try a setting of **Process time-lapse**. The comparison for [Feature-96](implemented%20features.md#observers-comparison-and-closure-24-december-2026) showed this: it needed small programs written for that one evening, to run the time-lapse code, cut out the crops and build a page to judge them. This feature offers that work ready-made, in three parts:

1. **A prompt** that tells the agent what the observer has open and where the commands and the manual are.
2. **Commands** in `SeleneWatchCli` that give data and pictures and try settings.
3. **A board** in SeleneWatch, where the agent shows its results and the observer answers by looking.

SeleneWatch contains no AI, needs no account or key and sends nothing by itself. It works with any agent that can run programs on the observer's PC. There is no MCP server, as decided for SpacePixels: the command line and its description are enough.

### Three examples

| The observer asks | The agent | The observer |
| --- | --- | --- |
| "Help me sharpen this time-lapse." | Reads the stacks' quality and noise, tries four settings on the same crop of a sharp, an average and a blurred stack, leaves out those with halos or too much noise, and shows the rest | Picks one, writes "a bit softer", gets the next round, and presses **Use these settings** |
| "Which of last night's clips are worth sending?" | Reads all events, looks at the frames of the most promising ones, and shows the best few with frames, light curve and reasons | Marks each one real, false or unsure |
| "Why so many triggers after 19:00?" | Compares triggers in time with the lock, the guiding and the noise, and shows examples | Reads the answer in the agent's chat, and comments on the examples |

### The prompt

**Agent → Copy prompt for an agent…**, a new menu, opens a small window with the text. It can be read and changed before it is copied. The same text comes from `SeleneWatchCli context`. It holds:

- the version, and the full paths of the command line and of the manual that belong to this copy, also for a development build
- what is open: the last nightly report, the session in **Process time-lapse**, or a clip in the viewer. A menu entry in those windows starts with exactly that
- a short summary: the kind of watch, its start and length, how many events of each kind, or how many stacks
- that pictures and questions for the observer go on a board
- a last line for the question

It points to files and commands and does not copy their content. It gives the agent no rules: the agent's own settings decide what it may do without asking.

### The commands

All are part of `SeleneWatchCli`. Each new command prints one JSON document with `schemaVersion`, `command`, `software` and, when something failed, `problem`. `help <command>` explains one. Units are part of the field names, such as `durationSeconds` and `peakSigma`. A value that was not measured is `null` and never guessed.

| Command | What it gives | Writes |
| --- | --- | --- |
| `context [FOLDER]` | The prompt, and the same facts as fields | Nothing |
| `night FOLDER` | One watch: kind, start and end, settings and their changes, frames received and lost, seconds without a lock, guiding, the Moon's height and direction, triggers in each 10 minutes, and every event with its kind, time and strongest trigger. Also the possible faint flashes | Nothing |
| `event FOLDER CLIP` | One event as in its card and its flash page: triggers with size, strength, sharpness and label, the light curve, the movement, the place on the Moon, and what speaks for and against a flash, as the report says it | Nothing |
| `frames FOLDER CLIP [--trigger N] [--before 3] [--after 5] [--size 64] [--difference]` | Frames around a trigger as PNG: aligned, cut out around the place, all with one stretch, enlarged by whole numbers. `--difference` subtracts the background. With the time and the brightness at the place for every frame | Pictures in the agent folder |
| `stacks SESSION [RESULT]` | One time-lapse: every stack with time, quality, noise and whether the filter keeps it, the reference, the area valid in all of them, and for a processed result its settings and its shake | Nothing |
| `try SESSION SETTINGS… [--stacks 43,20,80] [--crop X,Y,W,H] [--animation]` | The chosen stacks processed with one to four settings, as PNG, with the noise and the overshoot at bright edges of each. `--animation` processes all kept stacks of the crop and measures its shake | Pictures and settings in the agent folder |
| `board NAME` | Adds, changes or lists the panels of a board, with the observer's answers | The board file |
| `scan`, `tune`, `inspect`, `profiles` | Exist today and stay as they are. A long search can be repeated with other settings | `scan` and `tune`: their own output folder. The others: nothing |

- **Settings for `try`** are a file in the format of `sharpening_profile.json`, extended by the choices under **Re-align** as `processing.json` holds them. The agent can start from the settings of an earlier result. A setting out of range is refused with its name and its limits.
- **The agent folder** is `agent` in the output folder, beside `events`, `recordings` and `timelapses`. Everything the commands write goes there, and nothing else needs it: the observer can delete it at any time.
- **Exit codes** follow the existing ones, with one new code for "a watch is running".
- **"For agents"** is a new section of the manual. For every command it says what it reads, what it writes and roughly how long it takes, and that SeleneWatch never goes online for any of them.

### The board

**Agent → Open board…** opens a window with the agent's panels. New panels appear while the agent works. A panel holds one to four **variants** and a note. A variant is one picture, or several in time order.

- **Side by side or in the same place.** The space bar swaps the variants in one place. In the comparison for Feature-96 this was the easiest way to see a difference.
- **Pictures in time order** can be stepped with the arrow keys or played at 5 to 30 a second. Shake can only be seen in motion. Nothing plays before the observer starts it.
- **Zoom** in whole steps, the same place in all variants.
- **Answers:** up to three marks chosen by the agent, one to three words each (without them: real, false, unsure), the variant preferred, and a comment.
- **Open report** and **Open clip** when the panel belongs to an event.
- **Use these settings** when a variant has settings. **Process time-lapse** opens on that session with the values filled in. Nothing is saved or started until the observer does it.
- **The label "From your agent"** stands on every panel. The agent's words are an opinion and never look like a measurement of SeleneWatch.

There are two files, as in SpacePixels, so that an agent that knows one program finds its way in the other. The agent writes `NAME.board.json` and only SeleneWatch writes `NAME.review.json`, so neither can overwrite the other. When the agent changes a panel after it was marked, the mark is shown as out of date. An example with invented contents:

```json
{
  "version": 1,
  "title": "Sharpening, 16 December",
  "marks": ["good", "too hard", "too soft"],
  "panels": [
    { "id": "round-1", "title": "Crop 3, stack 43", "note": "B keeps the small craters without a halo at the rim.",
      "session": "timelapses/20261216-184356-436",
      "variants": [
        { "label": "A", "pictures": ["round-1/A-0043.png"], "settings": "round-1/A.json" },
        { "label": "B", "pictures": ["round-1/B-0043.png"], "settings": "round-1/B.json" } ] },
    { "id": "clip-7", "title": "The best candidate", "note": "Two frames, a natural width, no movement.",
      "event": { "session": "events/moon/SESSION FOLDER", "clip": "CLIP FOLDER", "trigger": 1 },
      "variants": [ { "label": "Frames", "pictures": ["clip-7/1.png", "clip-7/2.png", "clip-7/3.png"] } ] }
  ]
}
```

A board shows only PNG and JPEG files inside its own folder, and shows all text as plain text.

### Limits of the agent

- **No observing.** There are no commands for the camera, the mount, a watch or **Watch together**.
- **Evidence stays as it is.** No command changes a recording, a clip, a report, a stack, a result or a saved setting. The agent's opinion is never written into a report.
- **A running watch comes first.** `scan`, `tune`, `try` and `frames` stop with a clear message while a watch, a recording or a time-lapse runs, because they need the processor and the disk. Today a second program cannot tell that a watch is running. SeleneWatch therefore holds a lock file in the output folder during that time. A lock left by a crash is recognised and ignored.
- **No detection by AI, and no invented detail.** The agent takes no part in the live detection. All pictures come from SeleneWatch's own processing.

**Privacy.** The files of a session hold private details. `candidates.txt`, `event.txt`, `recording.txt`, `timelapse.txt` and the flash pages have the observer's name, the exact position of the site and the camera's serial number. The nightly report and the FITS headers have the name and the site. A group watch also holds the names of partners.

- The prompt and all new commands leave these out, also in the pictures' metadata.
- The Moon's exact height and direction are given, because they help to explain the seeing ([decision 1](#feature-102-decisions)). Together with the time they tell roughly where the observer was.
- An agent can open the files itself, and an agent that runs in the cloud sends what it reads to its provider. The window with the prompt says all this in plain words. It also says that the paths can contain the user's Windows name.

### Same code as the program

The maintainer asked for this on 24 December 2026: the commands use exactly the code that the window uses. `SeleneWatch.exe` and `SeleneWatchCli.exe` are already built on the same library, `selenewatch_core`. A command reads its options, calls the function the window calls, and writes the answer.

| Command | Uses | To be moved first |
| --- | --- | --- |
| `night`, `event` | `ReportCards::buildGallery`, which already collects and groups the events without writing the report, and `EventMetadata`, `describeEvent` and `flashCurve` | The totals of a watch, the guiding summary and the faint finds are worked out inside `nightly_report.cpp` while the page is written. They become plain data that both the report and `night` use |
| `frames` | `openRecordingReader`, and `flash_neighbours`, which aligns the frames around a flash and gives them one stretch for the flash page | It cuts out squares of 17 × 17 px today. The size must become a choice, and it must work for every kind of trigger |
| `stacks`, `try` | `resharpenTimelapseSession` and its steps: `realignStackToReference`, `applyLinearSharpening`, `computeBrightnessMatch`, `toneMapFitsToImage`, `measureShake` | The processing of one stack, today inside the loop over all of them |
| `board` | A new `board` file reader in the core, for the window and the command | — |

**A trial on a few stacks must equal the full run.** Which stacks are kept, the reference, and the area valid in all stacks depend on the whole session, and the brightness depends on them. `try` works these values out once for each alignment, keeps them in the agent folder, and then processes only the chosen stacks, as whole pictures. The crop is cut out at the end. The first trial of an alignment therefore takes about as long as **Process time-lapse** itself, 17 s for the 114 stacks of `20261216-184356-436`. Later ones only need the chosen stacks.

### Feature-102 order of work

Each step is useful alone and is tried on real sessions before the next one starts.

1. **Prompt and data:** the **Agent** menu, `context`, `night`, `event`, `frames`, the lock file, and "For agents" in the manual.
2. **The board:** the file, the window and `board`.
3. **Time-lapse:** `stacks`, `try` and **Use these settings**.

### Feature-102 decisions

*Decided by the maintainer on 24 December 2026.*

| Question | Decision |
| --- | --- |
| 1. The Moon's height helps to explain bad seeing, but narrows down the site. Should the commands give it? | Yes, with all details: the exact height and direction. The proposal had been three rough bands. The observer's name, the coordinates and the serial number stay out, because no question needs them. |
| 2. SeleneWatch does not save the observer's own verdict on a clip today. Should a mark on the board appear in the nightly report? | Not yet. The marks are only feedback to the agent. |
| 3. Should the agent propose detection settings, with **Use these settings** as for a time-lapse? | No, for an earlier night. In a live setup it may, decided on 27 December 2026 for [Feature-119](implemented%20features.md#feature-119--your-agent-sets-up-the-watch), because it sees the picture, the measured noise and a trial. The live indicator shows the noise and the seeing of the moment, and the agent only knows an earlier night. It explains in words, from what `night` and `event` give. |
| 4. Which step first? | In the order above, but not yet. The maintainer says when. |

**Where the agent helps with detection.** On 13 December, 82 of the 161 triggers came from the two horns of the crescent. The answer was the margin beside **Ignore brighter than**, not a higher K. Such a reason is found the next day from the whole night, and hardly at the telescope. The other question, which flashes the settings would miss, is a measurement and needs no agent. A readout for it was proposed as [Feature-103](implemented%20features.md#feature-103--the-faintest-flash-you-would-catch-now) and closed without being built.

### Not planned

An AI inside SeleneWatch, a chat window, commands that start or steer a watch, detection settings proposed by the agent, automatic sending of clips to databases or partners, and an MCP server. Each would need its own decision.

### Feature-102 acceptance

- **Same results.** For the same settings, a stack from `try` equals the one from **Process time-lapse** in every pixel, for **Off**, **Whole image, multi-point** and **Tile alignment**, with and without sharpening. The numbers from `night` and `event` equal those in the report, for a Flashes, a Shadows and a Sky watch.
- **Nothing changed.** After every new command, all files of the session have the same content and the same dates, and the saved settings are the same.
- **Nothing private.** A session with an invented name, site, serial number and partner is read with every new command. None of these values appears in the output, the prompt, a picture or a board.
- **A running watch.** The heavy commands refuse during a watch, a recording and a time-lapse, and run again after a normal end and after a crash. The lock file costs no frame.
- **Board.** Panels appear while it is open. Marks survive a restart, a changed panel and a removed panel. A damaged file, a missing picture and a path outside the folder give a clear message.
- **Use these settings** fills in every value, and starts and saves nothing.
- **With a real agent.** Given only the copied prompt, an agent answers these questions on the two sessions of 16 December: suggest a sharpening in at most three rounds, pick the three best candidates of the night with reasons, and explain the hour with the most triggers. The maintainer judges whether it was more useful than the agent alone. Any place where the agent had to write its own program is a gap in the commands and is listed.

---

## Feature-123 — Code review (27 December 2026)

*Review of the code up to commit `029e182`, focusing on Features 96–122 and the surrounding capture, detection, Watch together, AI agent, simulator and time-lapse code. Only real observer use cases that can fail, crash, freeze the window or silently produce wrong results are included; cosmetic issues, unrealistic edge cases and items already settled under [Not now](#not-now) or [Decisions that stand](AGENTS.md#decisions-that-stand) are left out. Nothing is changed until the maintainer decides which fixes to take.*

**First review.** The original 18 findings came from reading the code. Their descriptions and proposed fixes are preserved below.

**Second review.** I used the Release CLI built at `029e182`, synthetic recordings, small C++ tests against the same libraries, an offscreen panel and a local Watch together server with the Python client. No live camera, mount, remote station or full regression suite was used. Fixes 19 and 20 are additional findings. No application changes were made.

### Overview

Rows 1–18 summarize the original claims. See the comment below each problem for the evidence and any corrections.

| Fix | Area | Practical impact on the observer |
| --- | --- | --- |
| [Fix 1](#fix-1--switching-watches-in-live-preview-silently-runs-the-previous-watchs-settings) | Detection & Preview | Switching from a stabilized Moon watch to Sky (or from Sky with meteors-only) silently runs the old watch's settings and mask while the window shows the new ones. |
| [Fix 2](#fix-2--noise-measurement-fails-on-large-cameras-and-breaks-in-stabilized-shadows) | Noise level & auto-tune | **Measure noise level** and `--auto-tune-k` refuse on common 6.4 MP 16-bit and 4K cameras at the default 2 GiB RAM ceiling; stabilized Shadows feeds un-warmed sunlit strips into noise measurement. |
| [Fix 3](#fix-3--batch-scan---k-from-drops-the-tuned-patch-size-and---tune-once-caches-a-failed-clip) | Batch scan & CLI | Reusing saved K drops `tuned_min_pixels` unless auto-tune stays on (impossible cleanly from the GUI); one short clip at the start of a folder poisons `--tune-once` for the whole batch. |
| [Fix 4](#fix-4--earthlit-limb-measurement-freezes-the-window-ignores-the-ram-ceiling-and-rejects-valid-boxes) | Limb width (Feature-110) | Starting Monitoring or switching source during an earthlit limb fit blocks the GUI thread; frames and averages bypass the RAM ceiling; valid observer-drawn boxes fail with a misleading message. |
| [Fix 5](#fix-5--planetary-and-whole-disk-guiding-and-stabilization-flip-bayer-channels-stick-in-lostfallback-and-retry-every-frame) | Guiding & stabilization | Raw colour (Bayer) planetary guiding jumps on every 1-pixel drift; planetary stabilization cannot recover after apparent disk area changes; a drawn whole-Moon lock box retries full-frame lock work on the source thread every frame. |
| [Fix 6](#fix-6--faint-search-raw-crops-are-never-saved-when-clip-video-is-left-in-the-recording) | Faint search & clips | With `--no-clip-video` (or clip video off in GUI replay), `faint/NNN.ser` raw crops are discarded and never written. |
| [Fix 7](#fix-7--out-of-bounds-read-crash-in-the-faint-search-when-a-tracked-spot-moves-outside-its-crop) | Faint search | A shifting bright or overexposed spot can index before/beyond its 96 × 96 crop in `FaintFlashSearch::stays()`, crashing SeleneWatch during an unattended watch. |
| [Fix 8](#fix-8--two-faint-finds-in-one-clip-break-watch-together-recovery-and-watch-end) | Faint search & Watch together | When two faint finds share one clip, only the first entry is updated on clip finish; a partner check matching the second hangs **My Station** and watch-end finishing for 60 s. |
| [Fix 9](#fix-9--mid-watch-mask-and-brightness-edits-skip-the-faint-search-and-masked-areas-contaminate-its-background) | Faint search & masks | Changing the mask or **Ignore brighter than** during Monitoring never updates `FaintFlashWatch`; masked camera areas are learned into the drifting Moon's background map. |
| [Fix 10](#fix-10--batch-scan-report-writes-broken-faint-links-and-overwrites-recording-event-pages) | Batch scan reports | `batch_report.html` emits broken `#faint-NNN` anchors and overwrites each recording's `events/event-NNNN.html` with broken links back to `batch_report.html`. |
| [Fix 11](#fix-11--watch-together-reconnect-drops-messages-during-brief-outages-and-lets-trials-run-mid-watch) | Watch together | Outages of 15–30 s drop reports and checks before the 35 s long-poll enters `Reconnecting`; `CollabDialog` treats `Reconnecting` as inactive, popping up the warning and allowing agent trials while detections still queue. |
| [Fix 12](#fix-12--revoking-a-co-located-station-turns-its-past-checks-into-fake-multi-site-confirmations) | Watch together server | Snapshots omit revoked members, blanking their nicknames and turning co-located checks into false multi-site confirmations on reconnect. |
| [Fix 13](#fix-13--python-client-crashes-scripts-on-group-close-and-misses-in-flight-reports-in-own_flash_open) | Watch together Python client | Async group close or station revoke raises uncaught `RuntimeError` inside `send_*` calls, crashing observer loops and shipped examples; `own_flash_open()` misses queued reports without an earlier notice. |
| [Fix 14](#fix-14--agent-trial---test-flashes-deadlocks-on-raw16-when-noise-exceeds-3) | Observer's AI agent | On RAW16 cameras with > 3% frame noise, flash #3 requests amplitude > 65535 ADU, `BlipInjector` refuses silently, and the trial stops injecting flashes forever. |
| [Fix 15](#fix-15--disconnecting-during-a-long-agent-command-breaks-live-wait-and-loses-the-answer) | Observer's AI agent | If the agent's shell times out (often 60 s vs the 90 s server wait) during `trial`, `guide calibrate`, or `noise`, every later `live wait` is refused and the completed result is discarded. |
| [Fix 16](#fix-16--agent-commands-hang-or-misbehave-on-real-cameras-and-mounts-and-trial-exposes-private-files) | Observer's AI agent | Quantized/unchanged camera controls hang `camera`/`aim` for 45 s; refused `--format` still mutates the camera; > 400 ms exposures exit `whenSteady` on stale frames; `guide connect`, `noise`, `trial` and `look --show excluded` have real-hardware failure modes; `trial` hands out raw paths to files with observer name/site/serial. |
| [Fix 17](#fix-17--switching-away-from-the-simulated-camera-leaks-the-ascom-telescope-follower-thread) | Simulated camera | Leaving **Simulated camera** after following an ASCOM simulator leaves the 50 Hz COM polling thread running forever during a real camera watch. |
| [Fix 18](#fix-18--processing-time-lapse-stacks-without-video-export-measures-dropped-cloudy-stacks-in-the-report) | Time-lapse & reports | Running **Process time-lapse** with MP4, GIF and SER unchecked passes empty `keptFiles` to `writeTimelapseReport()`, measuring and comparing dropped cloudy stacks. |
| [Fix 19](#fix-19--one-flash-counts-twice-at-the-same-place-in-an-agent-trial) | Agent trials | A single flash seen by two searches looks like repeated activity and can lead the agent to mask good ground. |
| [Fix 20](#fix-20--an-agent-trial-reports-zero-lost-frames-when-the-count-is-unknown) | Agent trials | A camera without a loss counter appears to have delivered every frame. |

### Third review and decisions (27 December 2026)

*By Claude (Anthropic). Every finding was compared with the code of `d700c36`. Fixes 4, 5, 7 and 9 were also measured with synthetic pictures, without a camera, a mount or a real recording. Almost all findings are right; several matter less than described.*

| Fix | What the check showed | Decision |
| --- | --- | --- |
| 1, 3, 8, 10, 12, 19, 20 | As described and corrected in the second review. | **Built** |
| 9 | The first part is right. The second causes no false finds; it hides real flashes beside a masked obstacle (below). | **Built** |
| 16 | Right for real cameras and mounts, except the exposures over 400 ms, which are unusual for flashes. | Privacy sentence **built**, the rest after 2026.12-04 |
| 6 | Right, and no frames are lost: they are in the recording. | **Built**, the other way round: without videos there are no small recordings either |
| 18 | Right. Only the report is wrong, the stacks are fine. | **Built**, in the simpler way: no report without a video |
| 2 | Right. Raising **RAM ceiling** is a way around it, and the message says so. | After 2026.12-04 |
| 5 | Colour cameras: evenly coloured planets are fine (at worst 0.12 px), a strong red spot made jumps of 1.1 px, and a planet like Mars was lost in 2 of 9 tries. The retry on every frame costs 0.4 to 1.1 ms. | Colour part after 2026.12-04, the rest not now |
| 7 | 240 runs with bright, jumping and overexposed spots never read outside the square. | One line as a safeguard, after 2026.12-04 |
| 11 | Needs five quick failures while the long poll stays healthy. Simplest: keep a report until the group ends. | After 2026.12-04 |
| 17 | Right, and small. | **Built** with [Feature-124](#feature-124--a-simulated-sky-for-the-polar-alignment-assistant), in 2026.12-04 |
| 13, 14, 15 | Right, and small. | After 2026.12-04 |
| 4 | One fit takes 0.35 to 0.72 s, so the window waits less than a second, and only if a watch is started during the measurement. | Not now |

**What was built**

- **Fix 1.** The panel no longer sends a change while it switches to a Sky watch.
- **Fix 3.** A K from an earlier batch always brings its minimum patch. If the patch does not fit `--max-pixels`, the recording is reported as an error. `--tune-once` uses the first recording that can be measured, and a resumed batch goes on looking for one.
- **Fix 6, one rule for all three checks (decision of the maintainer).** *Since [Feature-126](#feature-126--faint-finds-like-all-other-finds) there are no small recordings any more, and the length of a clip is counted from the flash.* The clip of a faint find already used the same **Pre-event history** and **Quiet tail** as every other clip. Now the choice to leave out the videos of clips from a recording also holds for every faint find, with or without a clip. The report names the frame in the recording. With a camera, in a loop and for a test flash the small recording stays, because the frames are nowhere else. A small recording of an undated source no longer carries the year 1970; it is marked as undated and has the time of writing, like every other SER.
- **Fix 8.** Every find that shares a clip learns what became of it.
- **Fix 9.** The mask, **Ignore brighter than** and its margin reach the faint search with the frame from which they count, and `faint.txt` says so (`left_out_changed`). The sum of three frames starts again there.
- **Fix 9, ground beside a masked obstacle.** Not learning under the mask was not enough: the obstacle's edge also disturbed the expected brightness and flicker of the ground beside it. The maps now go on under the mask as the ground beside it does. Two-frame flashes were drawn 6, 12, 20 and 32 px beside the mask, where the Moon comes out:

| Obstacle under the mask, drift per frame | Missed before | Missed now |
| --- | --- | --- |
| Dark, 0.02 px | 6, 12 | none |
| Dark, 0.05 px | 6, 12 | none |
| Dark, 0.2 px | all four | 6, 12 |
| Dark, the Moon stands still | 6 | none |
| Dark with bright gaps (branches), 0.05 px | 6, 12, 20 | none |
| Bright, 0.05 px | not measured | none |

  At 0.2 px per frame the ground 8 px beside the mask came out only 40 frames ago, which is how long the search needs to learn it. Nothing false was listed in any of these runs of 900 frames.
- **Fix 10.** Links to faint finds lead to the recording's own report. The numbers of the finds after the 40 strongest are listed there, so that their links work too. The batch report still writes the event pages, with the way back to itself.
- **Fix 12.** The server adds the station's name and site to every check in the snapshot and in the export, from its own record, also for a station that was removed. [Protocol, section 4](docs/collab-protocol-v1.md#4-server-normative-behaviour)
- **Fix 16, privacy.** The copied text for a setup asks the agent not to repeat or send the name, place and serial number in the files of a trial.
- **Fix 18 (decision of the maintainer).** **Process time-lapse** writes a report only together with an MP4, GIF or SER.
- **Fix 19.** Finds at one place count as one when they lie within 15 frames.
- **Fix 20.** Without a count from the camera, a trial says nothing about lost frames. Found and fixed by reading the code; no camera without a count was at hand.

**Checked** on the finished code: all 52 test suites, the desktop end-to-end test, and the five group watches with 2,688 checks, all at the first try. New tests cover fixes 1, 3, 6, 8, 9, 10, 12, 18 and 19 and the privacy sentence. No real camera, mount or remote station was used.

---

### 1. Detection, stabilization and noise measurement

#### Fix 1 — Switching watches in live Preview silently runs the previous watch's settings

- **When it happens.** Preview is running and the observer switches from **Moon Flashes** or **Moon Shadows** (where **Stabilize detection** is on by default since Feature-116) to **Sky** or **Slow sky**, or switches from **Sky** (with **Only keep meteors** checked) to any other watch — and then previews or starts Monitoring.
- **What happens.** `DetectionPanel::setWatch()` restores `updating_ = false` *before* calling `meteorOnly_->setChecked(false)` and `stabilize_->setChecked(false)`. Because `stabilize_` (or `meteorOnly_`) changes state, `settingsChanged()` fires immediately while the widgets still hold the *previous* watch's values. `MainWindow` forwards those stale settings to `Session::setDetectionSettings()`, overwriting the queued `previewWatchRequest_->detection` and `detectionSettings_`. The next line calls `detectionPanel_->setSettings(detection)` silently (`updating_ = true`), and because `running` is true, `MainWindow` never pushes the new watch's settings again. The panel displays Sky's settings and horizon mask, while `Session` runs Moon's K, Moon's mask, `maxPatchBoxRatio = 5` (dropping diagonal meteors), `brighteningShare = 0`, `releaseSeconds = 0`, and `compensateStarDrift = false` — and clicking **Start Monitoring** carries those wrong settings through the whole night until the observer edits a control.
- **How to reproduce it.** Found by reading the code. Start Preview in **Moon Flashes** (with **Stabilize detection** on), switch to **Sky**, and inspect the active detector settings or start Monitoring on a meteor recording without touching any Detection control.
- **Fix.** Keep `updating_ = true` (or use `QSignalBlocker`) across the entire body of `DetectionPanel::setWatch()` so switching the watch presentation never emits `settingsChanged()`. As an extra guard in `MainWindow::onWatchRequested()`, push `detectionPanel_->settings()` only after `setSettings(detection)` completes (or rely solely on `requestPreviewWatch` when running).
- **After the fix.** Switching watches in live Preview always runs the settings, mask and stabilization shown in the Detection panel.
- **Test.** Window test: start Preview in **Moon Flashes** with stabilization on and a custom K/mask, switch to **Sky**, verify `Session`'s active `DetectionSettings` match **Sky**'s saved settings (including mask, `maxPatchBoxRatio`, `brighteningShare` and `compensateStarDrift`), and repeat from **Sky** (**Only keep meteors** on) to **Moon Flashes**.
- **Code.** `src/ui/detection_panel.cpp:1303–1339`, `src/ui/mainwindow.cpp:1180–1182, 1280–1306`, `src/session/session.cpp:1331–1338`.

> **Reproduced in the panel, in one direction.** Switching from stabilized Flashes to Sky emitted K 7.5 before the panel silently took Sky's K 4. The reverse switch with **Only keep meteors** on emitted no `settingsChanged`. That box sends `meteorOnlyChanged` to `setMeteorOnly` separately (`detection_panel.cpp` 661, `mainwindow.cpp` 1232–1233). Keep that signal working.
>
> **Where the error persists.** Preview is affected. For a recording, `beginMonitoring()` requests a mode change on the same stream. For a live camera it reopens the stream and `startStream()` reapplies the displayed settings (`mainwindow_agent.cpp` 90–99, `mainwindow.cpp` 5114–5116). Check a recording's `detector_config` after the switch.

#### Fix 2 — Noise measurement fails on large cameras and breaks in stabilized Shadows

- **When it happens.**
  1. Running **Measure noise level** or CLI `--auto-tune-k` with a 6.4 MP 16-bit camera (`3096 × 2080`), a 4K camera (`3840 × 2160`), or a 20 MP camera at the default 2048 MiB **RAM ceiling**.
  2. Running **Measure noise level** or `--auto-tune-k` in **Moon Shadows** with stabilization on (the default since Feature-116) and no manual mask.
- **What happens.**
  1. `Session::prepareCaptureBudget()` sets `tuneSpareBytes_ = working > sized ? working - sized : 0`, where `working` is only `max(memoryBytes / 5, sized)` (429 MB at 2 GiB) — even though Preview and CLI calibration use zero clip-writer RAM. On 6.4 MP Mono16 (`3096 × 2080`), `tuneSpareBytes_` is ~148 MB against ~179 MB needed by `NoiseLevelMeter`; on 4K Mono8 (`3840 × 2160`), ~110 MB against ~229 MB needed; on 20 MP Mono16 (`5496 × 3672`), `tuneSpareBytes_` is 0 even at 4 GiB. Live **Measure noise level** refuses immediately, and CLI `--auto-tune-k` silently falls back to the base K (6) instead of tuning. Meanwhile `NoiseLevelMeter` itself allocates its maps outside `MemoryBudget`.
  2. `FlashDetector::pixelNoise()` checks `if (trackSamples_ && ...)` (`!mask.empty() || compensateStarDrift`), omitting the `countsViews(lastShift_)` condition that `analyzeFrame()` uses for stabilized **Moon Shadows**. Un-warmed sunlit border strips brought in by drift or shake therefore enter `NoiseLevelMeter` at 15–25 σ on many frames, inflating the recommended K enough to blind a Shadows watch.
- **How to reproduce it.** Found by reading the code. Compute `prepareCaptureBudget` on `3096 × 2080` Mono16 or `3840 × 2160` Mono8 at `memoryBytes = 2048 MiB` and start **Measure noise level** or `SeleneWatchCli scan --auto-tune-k`. For Shadows, run **Measure noise level** on a drifting sunlit Moon recording with stabilization on and no manual mask.
- **Fix.**
  - **Simpler budget.** Charge `NoiseLevelMeter`'s buffers to `Session::memory_` (via a `MemoryBudget` reservation or budgeted vector) while Preview or CLI calibration is idle, instead of restricting noise measurement to the narrow `working - sized` leftover. Check headroom against the actual unused RAM ceiling (leaving a fixed margin for incoming camera frames), and refuse cleanly if the real ceiling is too tight.
  - Extract one shared pixel-freshness check (`countsViews` + `trackSamples_`) used by both `FlashDetector::analyzeFrame()` and `FlashDetector::pixelNoise()`.
- **After the fix.** **Measure noise level** and `--auto-tune-k` work at the default 2 GiB ceiling on 6.4 MP and 4K cameras while staying accounted under the RAM ceiling, and stabilized Shadows noise measurements ignore un-warmed border strips just as detection does.
- **Test.** Core tests: `AutoTuneWatch` noise measurement on `3096 × 2080` Mono16 and `3840 × 2160` Mono8 at 2048 MiB ceiling (passes and charges `MemoryBudget`), and a drifting sunlit synthetic frame in stabilized **Moon Shadows** with no mask verifying `pixelNoise()` returns 0 on un-warmed newly exposed border pixels.
- **Code.** `src/session/session.cpp:1686–1718`, `src/autotune/auto_tune_watch.cpp`, `src/autotune/auto_tune.cpp`, `src/detection/flash_detector.cpp:1344–1356`.

> **Reproduced on both frame sizes.** With the default ceiling, `scan --auto-tune-k --scan-only --no-warmup --ref-time 0.1 --fallback-fps 2` on four undated frames at 3096 × 2080 Mono16 and 3840 × 2160 Mono8 reached the RAM refusal. Both scans printed “noise not measured, K as set” and recorded the reason in `auto_tune_note`. These short inputs test only whether the measurement can start. `AutoTuneWatch::begin` checks the detector copy **and** the meter. Keep room for the ring and any continuous recording during Preview.
>
> **Shadows.** After recentering a learned, unmasked reference by 8 px, I darkened a 5 × 7 patch in the new strip on the next frame. The detector gave zero candidates, but `difference()` gave −60 ADU and `pixelNoise()` gave 0.5 ADU there. That pixel qualifies for the meter (`noise_level.cpp` 63–75). This confirms the mismatch. The effect on a night's K remains unmeasured.

#### Fix 3 — Batch scan `--k-from` drops the tuned patch size, and `--tune-once` caches a failed clip

- **When it happens.**
  1. Re-scanning recordings in **Batch scan** with **Reuse each recording's K** (or CLI `--k-from`) after a previous batch that tuned both K and minimum patch size (`--auto-tune-patch`), with **Auto-tune K** now unchecked.
  2. Running CLI `--tune-once` on a folder whose first recording is a short test or focus clip too brief for noise calibration.
- **What happens.**
  1. `cli_runner.cpp:385` only applies `reused->tunedMinPixels` when `opts.autoTunePatch` is true. In `BatchScanDialog`, `--auto-tune-patch` is only emitted when **Auto-tune K** is checked, and `cli_options.cpp:770–774` forces `autoTuneK = true` whenever `--auto-tune-patch` is passed. Reusing K therefore silently pairs a low K tuned for a larger patch (e.g., K = 5.4 at `min_pixels = 12`) with the default `min_pixels = 8`, flooding the scan with false triggers. Also, if a reused `tuned_min_pixels` exceeds the current `maxPixels`, `session.setDetectionSettings()` throws an uncaught `std::invalid_argument`.
  2. `cli_runner.cpp:401` caches `batch.sharedCalibration` whenever `localMeasurement.error.isEmpty()`, even when `!localMeasurement.suggestion`. One short clip at the front of the batch stops every remaining recording from calibrating and forces all of them onto fallback K.
- **How to reproduce it.** Found by reading the code. Run a batch scan with `--auto-tune-k --auto-tune-patch` so `batch_k.csv` writes `tuned_min_pixels = 12`, then re-scan with `--k-from` (or in the GUI with **Reuse each recording's K** and **Auto-tune K** unchecked) and check `min_pixels` in `candidates.txt`. For `--tune-once`, place a 2-second clip alphabetically before longer recordings and run `SeleneWatchCli scan --tune-once`.
- **Fix.**
  - **Simpler rule for `--k-from`.** Whenever a matched row has `tuned_min_pixels > 0`, reuse it automatically unless the observer explicitly passed `--min-pixels` on the command line (or changed it from the default), and clamp or fail cleanly if it exceeds `maxPixels`.
  - For `--tune-once`, store `batch.sharedCalibration` only when `localMeasurement.error.isEmpty() && localMeasurement.suggestion.has_value()`, so the batch keeps trying the next recording until one yields a valid calibration.
- **After the fix.** Reusing a previous batch's tuning reproduces both K and its paired patch size without needing **Auto-tune K** enabled, and a brief focus clip at the start of a folder does not disable `--tune-once` for the night.
- **Test.** CLI tests: `--k-from` without `--auto-tune-patch` reuses `tuned_min_pixels`; `--k-from` with `tuned_min_pixels > max_pixels` reports a clear error instead of crashing; `--tune-once` with an uncalibratable 1-second first clip still calibrates on the second recording.
- **Code.** `src/cli/cli_runner.cpp:381–415`, `src/ui/batch_scan_dialog.cpp:808–812`, `src/cli/cli_options.cpp:770–774`.

> **Reproduced with different candidate counts.** On the same 400-frame recording, `scan --scan-only --auto-tune-patch --auto-tune-seconds 4` gave K 3.6, 5 pixels and two candidates. Repeating with `--k-from` pointing to that `batch_summary.json` gave K 3.6, 8 pixels and one candidate. The tuner chooses 4–8 pixels (`noise_level.h` 37). The 12-pixel example cannot come from it. The GUI always passes `--min-pixels` (`batch_scan_dialog.cpp` 790), so treating its presence as an override would leave the GUI broken. Reuse the saved pair for matched rows as promised in [Annex B](MANUAL.md#annex-b-command-line-scanner-selenewatchcli), validating it against the current maximum.
>
> **Also reproduced with a short first recording.** With a 30-frame recording first and the same four-second measurement, `--tune-once` used fallback K 6 for both files. The long recording alone with `--auto-tune-k` gave K 3.5. The manual promises the first recording. Either report that it could not calibrate the batch, or document the change to the first successful measurement and save that file as the reference for resume.

#### Fix 4 — Earthlit limb measurement freezes the window, ignores the RAM ceiling, and rejects valid boxes

- **When it happens.** The observer clicks **Measure limb width** (Feature-110) on the earthlit Moon (or an AI agent runs `measure --limb`) and then clicks **Start Monitoring**, switches camera/recording, or closes the window while an earthlit group is fitting — or draws a limb box that the window accepts (between `72 × 24 px` and `119 × 44 px`).
- **What happens.**
  1. `stepLimbMeasurement()` launches `measureEarthlitLimbWidth()` via `std::async` with no cancellation flag. On a large frame or full-frame box, a group fit takes roughly 0.5–5+ s. Calling `limbRun_.reset()` (on **Start Monitoring**, source change, or close) runs `std::future::~future()`, synchronously freezing the Qt GUI thread until the background fit finishes.
  2. `stepLimbMeasurement()` retains up to 256 MiB of pooled `FramePtr`s regardless of `captureSettings_.memoryBytes`, and `AveragePicture` allocates an unbudgeted `double`/float grid (~100 MB at 4K, ~242 MB at 20 MP), pushing total RAM over the configured **RAM ceiling**.
  3. `limbBoxProblem()` accepts boxes down to `72 × 24 px`, whereas `measureEarthlitLimbWidth()` requires at least `45 px` across (`2 × kAcross + 1`) and `120 px` along the limb (`2 × 60 px` stretches completely inside `area`). Observer-drawn boxes in between fail with *"The Moon's dark edge is too faint here"* even on a sharp, bright earthlit limb.
- **How to reproduce it.** Found by reading the code. Start an earthlit limb measurement on a 4K recording and immediately click **Start Monitoring**; or draw a `100 × 36 px` box across a clear earthlit limb and run **Measure limb width**.
- **Fix.**
  - Pass a `std::shared_ptr<std::atomic<bool>> cancel` into `measureEarthlitLimbWidth()`, check it between stretches/RANSAC steps, and stop using blocking `std::future` destruction on the GUI thread (detach or wait only on a cancelled worker after the short check interval).
  - Cap the earthlit frame group and `AveragePicture` against the unused share of `Session::memory_` (and restrict `AveragePicture` to `area` plus its margin instead of averaging the entire frame when a box is drawn — which is also much faster and uses a fraction of the RAM).
  - Align the minimum box dimensions or error message between `limbBoxProblem()` and `measureEarthlitLimbWidth()` so an accepted box can always fit two stretches, or report explicitly when a box is too small for the earthlit fit.
- **After the fix.** Starting Monitoring or stopping Preview never freezes the window, memory stays within the **RAM ceiling**, and a drawn limb box either fits the earthlit measurement or says clearly what size is needed.
- **Test.** Core test: `measureEarthlitLimbWidth()` respects a cancel flag promptly, allocates only for `area` + margin, and succeeds on the minimum box size accepted by `limbBoxProblem()` (or reports the size mismatch clearly).
- **Code.** `src/ui/mainwindow_measure.cpp:370–416`, `src/ui/mainwindow.cpp:5100–5103`, `src/sky/point_spread.cpp:247–274, 417–536`.

> **Code review.** Wait for the earthlit message and a fit in progress before interrupting it. The first ten attempts use the bright edge. A camera restart destroys the future, while starting Monitoring on a recording takes the other path in `mainwindow_agent.cpp` 90–99. I did not time a freeze. The pool already charges the frames. The extra full-frame arrays are in `AveragePicture` (`point_spread.cpp` 103–119). Cropping them to the box would change the check for clear sky all the way to the picture border (lines 442–451). Keep that check and explain insufficient space only on the earthlit attempt, since a smaller box can work on the bright edge.

#### Fix 5 — Planetary and whole-disk guiding and stabilization flip Bayer channels, stick in `LostFallback`, and retry every frame

- **When it happens.**
  1. Guiding on a planet (or small isolated disk) with a raw Bayer colour camera (`DiskCentroid` mode).
  2. Stabilizing a planet in `DiskCentroid` mode when passing cloud or seeing shifts the apparent disk area outside `0.65–1.45×` long enough to enter `LostFallback`.
  3. Guiding holds a manually drawn lock box around a whole isolated Moon disk (`> 600 px`, locked as `DiskCentroid` in `LockTracker`), or a manually drawn lunar lock box whose original coordinates drifted out of view, while detection stabilization is on.
- **What happens.**
  1. `FeatureLock::find()` computes the `DiskCentroid` search box from `baseDx = lround(expectedDx)` without rounding to an even coordinate, and `measureDiskCentroid()` steps by `stride = 2` starting at `x0, y0`. Every 1-pixel drift flips which Bayer colour plane (R, G, or B) is sampled, jumping the thresholded weight and centroid and producing oscillating guide pulses or false `disk area changed` drops.
  2. In `FrameStabilizer::step()` (`LostFallback` recovery), only `method_ == FeatureLock` re-initializes the estimator when matches keep failing. If `DiskCentroid` enters `LostFallback` because the planet's apparent area changed (for example after thin clouds settled at a new transparency), `measureDiskCentroid()` keeps rejecting `disk_area_changed` against the stale `refWeight_` and stabilization never recovers.
  3. `Session::stepStabilizer()` passes `gStatus.lock.region` (fixed at its original `t = 0` position) to `FrameStabilizer`. When `adoptPreferredRegion()` cannot take a `FeatureLock` there (for example a whole-Moon disk `> 600 px`, where `isPlanet()` is false and `FeatureLock::take(..., allowDiskCentroid = false)` refuses, or a drifted stale box), it returns *without* setting `preferredApplied_ = true`. `regionChanged()` therefore stays true and re-runs full-frame `isPlanet()` and `FeatureLock::take()` on **every single frame on the source thread**, burning CPU and risking dropped camera frames.
- **How to reproduce it.** Found by reading the code. Shift a synthetic raw RGGB planet disk by 1 pixel and call `FeatureLock::find()`; dim a synthetic planet by 40% until `FrameStabilizer` enters `LostFallback` and hold the new brightness; draw a manual guiding box around a > 600 px isolated crescent Moon with stabilization on.
- **Fix.**
  - Snap `x0` and `y0` in `FeatureLock::measureDiskCentroid()` to even coordinates (or sample green pixels / 2 × 2 cells) on raw Bayer frames so centroid weight and position are invariant to 1-pixel shifts.
  - Allow `FrameStabilizer` in `LostFallback` to re-initialize `DiskCentroid` on repeated invalid measurements, just as `FeatureLock` already does.
  - When `adoptPreferredRegion()` rejects a preferred guiding box, record `appliedPreferred_ = region` and `preferredApplied_ = true` (retaining automatic stabilization) so it is tried once per new box instead of every frame, and pass the lock's current tracked position (`region` shifted by `foundDx`/`foundDy`) when adopting a drifted guiding box.
- **After the fix.** Raw colour planetary guiding tracks smoothly without 1-pixel channel jumps, planetary stabilization recovers after passing clouds, and a manually drawn guiding box never triggers a per-frame CPU storm on the source thread.
- **Test.** Guiding and stabilization tests covering: 1-pixel sub-stepped raw RGGB planet disk in `FeatureLock::find()`; `DiskCentroid` brightness step into `LostFallback` and recovery; and repeated frames with an un-adoptable `preferredLockRegion` verifying `adoptPreferredRegion` does not re-run every frame.
- **Code.** `src/guiding/feature_lock.cpp:225–290, 477–505`, `src/guiding/lock_tracker.cpp:43`, `src/session/frame_stabilizer.cpp:270–315, 420–433, 520–536`, `src/session/session.cpp:1661–1665`.

> **Bayer test.** A synthetic round RGGB disk with different channel brightnesses tracked shifts of 1, 2, 3 and 4 px correctly in `FeatureLock::find`. With strongly asymmetric colour across the disk the odd step failed the area check while the even step passed. I would test all four Bayer phases before changing guiding. A uniform dimming also lowers the threshold (`feature_lock.cpp` 249–289). To exercise recovery, change the visible area and verify the rejection reason first.
>
> **Code review.** A large box can still succeed because `FeatureLock::take` bins it (lines 376–380). Count retries with a box that actually fails. Using the moving box as the key in `regionChanged()` would cause a fresh adoption on every pixel of drift. Keep the chosen box as the key and use its current position only when taking a new reference.

---

### 2. Faint flash search and clips without video

#### Fix 6 — Faint-search raw crops are never saved when clip video is left in the recording

- **When it happens.** Batch-scanning recordings with `--faint-search --no-clip-video`, or replaying a recording in the window with **Faint search** on and **Save the video of clips from recordings** unchecked.
- **What happens.** Inside `EventWriter::process()`, `writeClip()` clears `job.clip.frames` at line 1541 before returning. Line 1222 then computes `result.hasFrames = !videoLeftInRecording(job.clip)`. Because `videoLeftInRecording()` returns `false` whenever `clip.frames` is empty, `result.hasFrames` is unconditionally `true`. `FaintFlashWatch::forgetWritten()` therefore discards `waiting.flash.crops` and never writes `faint/NNN.ser`, leaving the observer with no raw crop video for faint finds whose `event.ser` was intentionally omitted.
- **How to reproduce it.** Found by reading the code. Run `SeleneWatchCli scan --faint-search --no-clip-video` on a recording containing a faint flash and inspect the `faint/` folder: no `NNN.ser` crop file is created.
- **Fix.** Compute `const bool leftInRecording = videoLeftInRecording(job.clip);` *before* calling `writeClip()` (or have `writeClip()` report whether it wrote `event.ser`), and set `result.hasFrames = !leftInRecording`.
- **After the fix.** When clip video is left in the recording, faint finds save their small `faint/NNN.ser` raw crops as designed while clips that wrote `event.ser` still skip the duplicate crop file.
- **Test.** Recording-replay / CLI test with `--faint-search --no-clip-video` verifying `event.ser` is omitted and `faint/001.ser` is written, alongside `--faint-search` (with clip video) verifying `faint/001.ser` is omitted when `event.ser` exists.
- **Code.** `src/recording/event_writer.cpp:531–536, 1219–1223, 1539–1541`.

> **Reproduced for two finds sharing one clip.** A 400-frame Mono8 scan at K 9 with `--faint-search --no-clip-video` logged `own` and `joined` for two spots on frame 120. It saved both PNGs and no SER. With video enabled it saved one `event.ser`. The original recording still holds the pixels. Finds without a clip can already get their own SER. Test both IDs and the case where a test injection forces the clip video to be saved.
>
> **Additional timing finding, reproduced.** Ending the same undated recording at 133 frames produced two crops with `reason=watch_ended`. Both headers said 1 January 1970 at 00:00:03.566666 UTC. SeleneWatch sees `;undated`, but another SER viewer can show the offset as a date. `writeSer` passes the relative first frame time as the anchor (`faint_flash_watch.cpp` 78). Use the writer's default anchor for undated crops (`ser_writer.cpp` 136–145), preserve the intervals and check that reopening still gives unknown UTC.

#### Fix 7 — Out-of-bounds read crash in the faint search when a tracked spot moves outside its crop

- **When it happens.** During a Moon Flashes watch (or batch scan with `--faint-search`), when an open faint spot stays tracked over multiple frames and its peak position shifts far enough from where the 96 × 96 crop was opened — for example an overexposed flare or bright flash whose `reach = 2 * shape.width` allows a 33–72 px jump in a single frame, or a moving reflection walking > 45 px over consecutive frames.
- **What happens.** `flash.cropX` and `flash.cropY` are fixed once when the spot opens (`faint_flash_search.cpp:499–500`), while `see()` updates `flash.x` and `flash.y` on later frames. When the spot closes, `FaintFlashSearch::stays()` computes `x = flash.x - flash.cropX`, `y = flash.y - flash.cropY` and calls `lightAt(x, y)` with no bounds check (the loop for the eight comparison squares at line 703 checks `reach <= x < kCropSide - reach`, but the centre call at line 686 does not). If `x < 2` or `y < 2`, `static_cast<size_t>(y) * kCropSide + x` underflows to `~UINT64_MAX`; if `>= kCropSide - 2`, it reads past the crop buffer — crashing the entire SeleneWatch process during an unattended watch.
- **How to reproduce it.** Found by reading the code. Feed `FaintFlashSearch` a sequence with a bright spot whose centre walks 50 pixels across consecutive frames (or an overexposed spot shifting by `reach` pixels) until `stays()` runs.
- **Fix.** Check `x >= reach && y >= reach && x < kCropSide - reach && y < kCropSide - reach` before calling `lightAt(x, y)` in `stays()` (returning `false` if the peak moved outside the crop), and clamp or cap `spot.reach` / peak updates so a spot's `x, y` stays inside its crop.
- **After the fix.** A moving or wide overexposed spot can never read out of bounds or crash the faint-search thread.
- **Test.** Unit test on `FaintFlashSearch` feeding a wide overexposed spot and a walking bright spot that moves > 50 px while open, verifying clean completion with no out-of-bounds access.
- **Code.** `src/detection/faint_flash_search.cpp:479–505, 669–687, 703–705`.

> **Crash unconfirmed.** Movement alone does not establish a crash. `see()` moves an existing peak only for a stronger single-frame score. With 14 recent frames and four required earlier frames it can move through frame 8 after opening. `decide()` also tests motion first. Crossing a column boundary can read the wrong row inside the allocation. A missing bounds check is real, but I would keep the crash off the confirmed list. Check the full 5 × 5 square before sampling and leave the measured peak untouched. If it lies outside the crop, the persistence test has no measurement there.

#### Fix 8 — Two faint finds in one clip break Watch Together recovery and watch-end

- **When it happens.** Two faint finds (or two spots close in time) share the same clip (`Own` + `Joined`), and a Watch Together recovery check matches the second find — or the shared clip fails to write.
- **What happens.** `Session::applySaveRequests()` appends a `FaintClip` entry to `faintClips_` for both `Own` and `Joined` finds, giving two entries the same `clip.clip` number. `Session::clipWritten()` uses `std::find_if` and updates only the **first** entry. The second entry's `written` remains empty forever: any partner check that matches it via `claimFaintClip()` attaches to `groupEvents` and never receives `groupClipFinished`. **My Station** stays stuck on *"Found, saving the clip"*, `client_report.html` lacks the clip link, `collab_cache` stays pinned, and disconnecting or closing the watch hangs for the full 60 s timeout. If the clip failed to write (`folder.isEmpty()`), the second entry also keeps suppressing a recovered clip instead of falling back to saving one.
- **How to reproduce it.** Found by reading the code. Trigger two faint finds within the same open clip window during a Watch Together Recover session, and match a partner's report to the second find.
- **Fix.** Iterate over **all** entries in `faintClips_` matching `written.clipNumber` inside `Session::clipWritten()` instead of stopping at the first match with `std::find_if`.
- **After the fix.** Every faint find that shared a clip receives its clip-written result (or write-failure notice), releasing Watch Together checks and finishing the watch cleanly.
- **Test.** Session test: two faint finds joining one clip number, one partner check attached to the second find, verifying `groupClipFinished` fires when that clip is written (and returns `false` on `claimFaintClip` if that clip failed to write).
- **Code.** `src/session/session.cpp:227–235, 267–276, 1280–1285`.

> **Reproduced the shared clip.** The scan in Fix 6 produced this exact pairing. For the partner test, use two places more than 12 pixels apart so `Session::useFaintClip` (the actual method, `session.cpp` 223–242) selects the second. Test a check arriving both before and after the writer replies. `clipWritten` only updates the first match, and `collab_dialog_watch_end.cpp` 127 waits for pending recovered clips. I verified the pairing and traced the wait in code. I did not measure a 60-second timeout.

#### Fix 9 — Mid-watch mask and brightness edits skip the faint search, and masked areas contaminate its background

- **When it happens.**
  1. During Monitoring, the observer draws a mask shape (over a tree, balcony edge, or hot cluster) or adjusts **Ignore brighter than** / **Margin around it** to silence false triggers.
  2. During a stabilized or drifting Moon Flashes watch with a camera mask (for example over a bright crescent horn, baffle, or glare), the Moon drifts across the masked area.
- **What happens.**
  1. `Session::openWatch()` passes `faintSearch` (with its mask, brightness ceiling and margin) to `faintWatch_.start()` only once when Monitoring begins. Mid-watch edits update `FlashDetector` and log `detector_change`, but `FaintFlashWatch` keeps searching the old unmasked/unexcluded pixels for the rest of the night and can exhaust its 30-clip cap on the masked obstacle — contradicting the design rule that **Ignore brighter than**, its margin and the mask apply identically to all three flash checks.
  2. `FaintFlashSearch::learn()` updates `mean_` and `variance_` without checking `masked_` at camera coordinates `(x + atX_, y + atY_)`. Bright masked glare or a dark masked baffle is therefore learned into the drifting lunar terrain map; when real lunar ground drifts out from behind the mask, the poisoned background triggers false faint finds (or hides real ones).
- **How to reproduce it.** Found by reading the code. Start Monitoring in **Moon Flashes**, add a mask over a flashing test spot, and observe `FaintFlashWatch` still reporting it. For `learn()`, drift a synthetic Moon behind a bright masked rectangle and out the other side.
- **Fix.**
  - Forward mid-watch changes to `mask`, `ignoreAboveShare` and `ignoreMarginPixels` from `Session::setDetectionSettings()` (via the frame path) to `FaintFlashWatch` so it updates its `FaintFlashSearch` settings and recomputes `masked_` / `watched_`.
  - Skip learning pixels in `FaintFlashSearch::learn()` when `masked_` is set at camera position `(x + atX_, y + atY_)`, leaving the lunar background estimate untouched while covered by a camera mask.
- **After the fix.** Mid-watch mask and brightness-ceiling edits silence all three flash checks together, and masked camera areas never corrupt the drifting Moon's background model.
- **Test.** Tests verifying that a mid-watch mask or higher `ignoreMarginPixels` stops faint finds at that spot, and that a bright masked camera strip does not create false faint finds as the Moon drifts across it.
- **Code.** `src/session/session.cpp:396–403, 1331–1338`, `src/detection/faint_flash_search.cpp:260–285`.

> **Code review.** The controls remain editable during Monitoring (`mainwindow.cpp` 4498–4518). `openWatch` starts the faint worker with those exclusions only for a new folder. Even a restart in that folder can therefore keep the old mask. Apply the change in order with the offered frames and record the first affected frame. Clear the three-frame sum across that boundary so an earlier unmasked sample cannot count after the edit. Preserve earlier finds and the watch's clip count. For a drifting mask, check that ground first seen under the mask learns from enough uncovered frames before it can fire (`faint_flash_search.cpp` 258–284, 305).

#### Fix 10 — Batch scan report writes broken faint links and overwrites recording event pages

- **When it happens.** Running any batch scan with `--faint-search` enabled (the GUI default for Flashes batch scans) where at least one clip contains a faint find.
- **What happens.** `cli_report.cpp:668–678` renders each recording's gallery into `batch_report.html` with `assets.reportPath = batch_report.html` and then calls `ReportCards::writeEventPages(assets, gallery, pageError)`. Because `batch_report.html` has no `#faint-NNN` section, faint links inside `batch_report.html` point nowhere — and `writeEventPages()` overwrites each recording's existing `events/event-NNNN.html` so its faint links now point to `../../../../batch_report.html#faint-NNN` instead of the recording's own `report.html#faint-NNN`, breaking them from the per-recording report too.
- **How to reproduce it.** Found by reading the code. Batch-scan a recording with `--faint-search` that produces a faint clip, open `batch_report.html` and the recording's `report.html`, and click the faint-find link in the event page.
- **Fix.** Point faint-find links in `batch_report.html` (and in per-recording event pages) to the recording's own `report.html#faint-NNN` — and do not overwrite per-recording `events/event-NNNN.html` with links pointing back to `batch_report.html` (or keep separate back-links only for the batch view).
- **After the fix.** Clicking a faint find from either `batch_report.html` or a recording's `report.html` opens the actual faint-find entry.
- **Test.** CLI report test with `--faint-search` checking that every `#faint-` link in `batch_report.html` and `events/event-NNNN.html` resolves to an existing file and anchor.
- **Code.** `src/cli/cli_report.cpp:660–682`.

> **Reproduced.** Both numbered links in the Fix 6 batch and event page led to missing anchors. The recording's report had both targets. The general link to its faint section worked.
>
> **Additional failure in the nightly report itself.** Six groups of eight synthetic spots at different places produced 48 finds in two clips. The recording's own report had 48 numbered links and only 40 targets. `writeFaintFinds` shows the strongest 40 in each list (`nightly_report.cpp` 559–596), while `report_cards.cpp` 872 links every ID. Even a correct batch path will miss the weaker ones. Keep a small anchor with the ID and a link to `faint.txt` for each omitted row, or show all linked finds. Check targets by ID after sorting, including more than 40 finds.

---

### 3. Watch together and the Python client

#### Fix 11 — Watch together reconnect drops messages during brief outages and lets trials run mid-watch

- **When it happens.**
  1. The observer's internet connection or tunnel drops for 15–30 seconds while a report or check result is ready to send (before the 35 s long-poll times out and moves `CollabClient` into `Reconnecting`).
  2. A connected **Watch together** client enters `Reconnecting` (or `WaitingApproval`).
- **What happens.**
  1. `CollabClient::postMessageWithRetry()` only moves a failed `report` or `check` into `keptMessages_` when `!isLive()`. Because only the long-poll/snapshot path transitions `connState_` out of `Live`, `POST /v1/messages` burns all 5 retries in ~15 s (`1 + 2 + 4 + 8 s`) while `isLive()` is still `true`, then permanently drops the report or check result instead of keeping it for reconnect — defeating Feature-98's reconnect queue during the most common kind of brief Wi-Fi or tunnel hiccup.
  2. `CollabDialog::isActiveSession()` and `statusBadgeText()` check only `isLive()`, treating `Reconnecting` as inactive. The main window badge resets to `"Watch together (experimental)…"`, clicking it shows the experimental warning mid-watch, and `LiveAgent::trial()` is allowed to start a trial while `CollabDialog::acceptsNewDetections()` is still `true` — queuing trial detections into Watch together to be sent to partners once the connection returns.
- **How to reproduce it.** Found by reading the code. Block outbound TCP while a long-poll is open and trigger a report within 5 s: all 5 POST retries fail before the 35 s poll expires, emitting `localMessageNotSent` instead of `localMessageKept`. While `observerClient_` is in `Reconnecting`, check `collabDialog_->isActiveSession()` and `statusBadgeText()`.
- **Fix.**
  - **Simpler retry handoff.** When a repeatable message (`report` or `check`) fails on a network error or 5xx response after its immediate retries (or as soon as the connection looks dead), move it into `keptMessages_` (and trigger reconnect if not already reconnecting) instead of discarding it; only explicit server rejections (`400`, `403`, `409`, `429`) or group close/revoke should discard it.
  - Include `Reconnecting` (and `WaitingApproval`) in `CollabDialog::isActiveSession()` and show `"Watch together (Reconnecting…)"` in `statusBadgeText()`.
- **After the fix.** Brief outages never drop reports or check results regardless of when the long-poll expires, the main-window badge stays accurate during reconnects, and AI agent trials cannot start while a group watch is active or reconnecting.
- **Test.** Collab client test dropping POST responses while the long-poll stays open for 30 s, verifying the report is kept and delivered on reconnect; window test verifying `isActiveSession()` and badge text in `Reconnecting` and `WaitingApproval`.
- **Code.** `src/collab/collab_client.cpp:15–16, 513–574`, `src/ui/collab_dialog.cpp:2096–2114`, `src/ui/live_agent_commands.cpp:871–872`.

> **Code review.** Test quick failures such as five immediate HTTP 503 replies while the poll stays healthy. A blocked connection can spend 10 seconds on each POST, and the 35 seconds is a transfer timeout. The retry delays alone add up to 15 seconds. A kept message also needs a retry when the poll stays live throughout (`collab_client.cpp` 514–539, 594–603).
>
> **Trial scope.** The waiting badge already exists. A remote observer reconnecting with no local host running can appear inactive. In Preview a trial can then start while the group still accepts detections. Check an ordinary candidate with sharing enabled. `MainWindow::onFlashCandidatesDetected` filters injected test flashes through `isRealFlash` (`mainwindow.cpp` 5677–5690).

#### Fix 12 — Revoking a co-located station turns its past checks into fake multi-site confirmations

- **When it happens.** Two stations share one `site_group` (co-located telescopes). One reports or supports a flash, and the host later revokes that station (for example after a camera problem or duplicate join); any participant then reconnects or refreshes from a snapshot.
- **What happens.** `store.go:1900–1925` builds the snapshot roster with `WHERE revoked = 0`, leaving revoked stations out of `snap.Roster` and `nickByStation`. Their earlier reports lose their nickname in snapshots, and in C++ (`collab_types.cpp:135–149, 340–375`) a check from a station missing from the roster gets no `site_group` and falls back to `"station:" + id`. A single-site co-located check is therefore counted as a second distinct site and falsely promoted to multi-site `RecoveredSupport` in live views and reports.
- **How to reproduce it.** Found by reading the code. Have two stations with `site_group = "site-a"` report and check one event, revoke the checking station, fetch `/v1/snapshot`, and parse it with `CollabEvent::distinctSupportingSites()`.
- **Fix.** Include `site_group` and `nickname` for all stations referenced by events/reports/checks in the snapshot (either on the check payload/view itself or by looking up `nickByStation` and `siteGroupByStation` without filtering `revoked = 0`, while keeping `snap.Roster` for active members or marking revoked members cleanly).
- **After the fix.** Revoking a co-located station preserves its nickname on past events and never turns single-site observations into fake multi-site confirmations.
- **Test.** Go store test + C++ collab test: co-located report and supporting check, revoke the second station, load snapshot, verify `distinctSupportingSites().size() == 1` and nickname is preserved.
- **Code.** `server/internal/store/store.go:1898–1925, 1986–2003`, `src/collab/collab_types.cpp:133–149, 340–375`.

> **Reproduced. Highest priority.** I sent one report and one supporting check from two stations with the same site group to a local server. Passing the snapshots through `parseCollabSnapshot` gave **Single-site** before removing the checker and **Supported (2 sites +rec)** afterwards, with the same observations. A reconnect is unnecessary. Receiving `member_revoked` requests a fresh snapshot (`collab_client.cpp` 774–786).
>
> The report retains its site. The snapshot takes the check from the original payload, before the server added the site to the audit entry (`store.go` 1763–1787, 2012–2025). Supply the historical check's site and nickname from the server's member record. Keep the removed station out of the active roster and compare the same event before and after removal.

#### Fix 13 — Python client crashes scripts on group close and misses in-flight reports in `own_flash_open`

- **When it happens.**
  1. A Python observer script (including the shipped `examples/check_frames.py` and `examples/report_flashes.py`) calls `send_notice`, `send_report`, `send_check`, or `cancel_notice` right after the host closes the group or revokes the station asynchronously on the background thread.
  2. A Recover script calls `send_report()` without an earlier `send_notice()` and immediately checks `own_flash_open(capture_utc)` when a partner's report for the same flash arrives.
- **What happens.**
  1. `Station._enqueue()` raises a synchronous `RuntimeError` when `self._state in ENDED`, unlike `_finish()`, which settles already-queued messages by failing their `Future` with `Unreachable`. Because callers cannot prevent a race between `station.state` and the background poll thread — and none of the shipped examples catch `RuntimeError` — closing the group crashes the user's camera/recording script.
  2. `_enqueue()` only adds `notice` messages to `_open_flashes` and never tracks `send_report()`, so an in-flight report without a prior notice is invisible to `own_flash_open()`, causing the script to waste time checking its own flash.
- **How to reproduce it.** Found by reading the code. Close a group from the host while `examples/check_frames.py` or `examples/report_flashes.py` is about to send a check or report; or call `send_report(capture_utc=t)` followed immediately by `own_flash_open(t)`.
- **Fix.**
  - When `self._state in ENDED` inside `_enqueue()`, return a `Future` failed with `Unreachable(f"not sent: the watch has ended ({self._state})")` (matching `_finish()`), keeping `RuntimeError` only for programming errors (`self._state == "new"` before `start()`).
  - Track in-flight `report` timestamps in `_open_flashes` (keyed by `observation_id`, cleared once the report is answered or fails) so `own_flash_open()` covers queued reports too.
- **After the fix.** Closing a group never crashes an observer's Python script with an unexpected race exception, and `own_flash_open()` accurately reflects both open notices and in-flight reports.
- **Test.** Python unit tests in `clients/python/`: call `send_report`/`send_check` after `group_closed` arrives asynchronously and verify a rejected `Future` (`Unreachable`) instead of `RuntimeError`; verify `own_flash_open()` returns `True` while a notice-less `send_report()` is in flight and `False` after acknowledgement.
- **Code.** `clients/python/selenewatch_collab.py:487–526, 661–673`, `clients/python/examples/check_frames.py:86–108`, `clients/python/examples/report_flashes.py:33–42`.

> **Reproduced on a local server.** Sending after removal raised `RuntimeError`. With the server stopped, a report sent without a prior notice was still pending and `own_flash_open` returned false. The existing `test_removed_by_the_host` explicitly expects the exception (`tests/test_client.py` 241–247 under `clients/python`). Returning a failed future changes that contract and `examples/report_flashes.py` still raises at `answer.result()`. Handle the ended watch there too. In `examples/check_frames.py` log success after acknowledgement, since queuing alone cannot establish that the group received the answer.

---

### 4. The observer's AI agent and the simulated camera

#### Fix 14 — Agent `trial --test-flashes` deadlocks on RAW16 when noise exceeds 3%

- **When it happens.** An AI agent runs `live trial --test-flashes N` on a RAW16 camera (real or simulated, including the simulated ASI120MM in RAW16 at high gain on 15% earthshine) whenever frame-to-frame noise exceeds ~3.0% of full scale (`noise > 1986` ADU).
- **What happens.** `flashPlaces()` computes `noise` in 16-bit ADU (`* 65535`). During `Stage::Watching`, `trial` asks for flash #3 with `strength = 33`, giving `amplitude = 33 * noise > 65535.0` with no upper clamp. `BlipInjector::request()` rejects `amplitude > 65535.0` by returning `false`, so `trial->drawn.push_back(flash)` never runs, `next` stays stuck at `2`, and none of the remaining test flashes is ever injected.
- **How to reproduce it.** Found by reading the code. Select **Simulated camera** (ASI120MM, RAW16, high gain on dim earthshine so `noiseFrameToFramePercent > 3.1`) and run `SeleneWatchCli live --code ... trial --seconds 40 --test-flashes 5`: only 2 flashes are drawn.
- **Fix.** Clamp `blip.amplitude` to the frame's `frameMaxCode` (at most `65535.0`) — or better, cap it to `frameMaxCode` and record the actual clipped `timesNoise` in `TrialFlash` so the trial report states the true brightness injected instead of silently stalling.
- **After the fix.** `trial --test-flashes` completes all requested flashes on noisy RAW16 streams and reports their true brightness.
- **Test.** Unit/agent test running `trial --test-flashes 5` on a RAW16 stream with 4% noise, verifying all 5 flashes are injected and reported.
- **Code.** `src/ui/live_agent_commands.cpp:855, 1015, 1040–1048`, `src/session/blip_injector.cpp:328–334`.

> **Reproduced the refusal.** At 4% noise, the 33× request was refused by the injector at 16 bits. The trial still stops at its deadline (`live_agent_commands.cpp` 1047–1059). Later flashes never get a turn. At 8 bits the injector accepted the request and a centre starting at 26 reached 255. That adds 229 ADU, about 22.5× noise. Clamping to full scale still overstates the light added on a nonzero background. Report the requested strength separately from saturation, and say which flashes could not be drawn.

#### Fix 15 — Disconnecting during a long agent command breaks `live wait` and loses the answer

- **When it happens.** The AI agent's shell or tool call times out (many agent CLIs default to a 60 s command timeout, shorter than `kLongestAnswerMs = 90 s`) or is interrupted while `trial`, `guide calibrate`, or `noise` is running, and the agent then calls `live wait`.
- **What happens.** `AgentLinkServer::onData()` wraps `QPointer(socket)` inside the `Reply` lambda. When the CLI socket disconnects, the `QPointer` becomes null, but `job->reply` inside `LiveAgent` remains a non-empty `std::function`. Every subsequent `live wait` sees `(*job)->reply` as truthy and refuses with *"Another command waits for this answer already"*. When the job finishes, `LiveAgent::finish()` invokes the dead lambda (which silently does nothing) instead of saving the answer in `finished_`, losing the entire trial or calibration result.
- **How to reproduce it.** Found by reading the code. Start a 60-second `live trial`, kill the `SeleneWatchCli live` process after 10 s, then run `SeleneWatchCli live --code ... wait`: it fails with *"Another command waits for this answer already"*, and once the trial ends, `live wait` reports *"Nothing is running"*.
- **Fix.** Connect `socket->disconnected` in `AgentLinkServer` to clear the waiting `job->reply` in `LiveAgent` (or pass a reply handle with an `isAlive()` check so `wait` and `finish()` treat a disconnected client as no waiter).
- **After the fix.** If an agent CLI disconnects or times out during a long command, `live wait` cleanly re-attaches and receives the result (whether still running or already finished).
- **Test.** Agent-link test: send a long-running command, disconnect its client socket before `kLongestAnswerMs`, immediately call `live wait` on a second connection, and verify the finished result is delivered.
- **Code.** `src/remote/agent_link.cpp:71–73, 93–98`, `src/ui/live_agent.cpp:114–126, 201–208`.

> **Code review.** The lost result has a specific window. If the job finishes before the 90-second reply timeout, `finish()` hands it to the dead socket. If it runs longer, `step()` clears the reply and a later `wait` can attach (`live_agent.cpp` 194–209). Test both sides with a shortened timeout. A disconnect should release only that socket's claim on the answer, leaving the command and any newer waiter alone.

#### Fix 16 — Agent commands hang or misbehave on real cameras and mounts, and `trial` exposes private files

- **When it happens.** Using the AI agent on real hardware (cameras and ASCOM mounts rather than the 30 fps simulator):
  1. `camera` or `aim` asks for an exposure, gain or offset that quantizes or rounds on hardware to the camera's current actual value (or targets a read-only control).
  2. `camera` combines exposure/ROI changes with an unsupported `--format`.
  3. `camera` or `aim` runs at an exposure or frame interval longer than 400 ms (long earthshine/sky exposures, QHY restart, or large 16-bit sensors around 3 fps).
  4. `guide connect` connects to an ASCOM mount that takes > 1 s to launch after an earlier mount connection error.
  5. `noise` runs when `startAutoTune()` refuses (for example due to Fix 2's RAM cap), `trial` runs when `beginMonitoring()` fails, or `look --show excluded` times out during frame collection.
  6. `trial` finishes and returns JSON to a cloud-hosted AI agent.
- **What happens.**
  1. Real camera sources skip emitting `onSettingsChanged()` when the read-back control value equals the previous value, so `readBacks_` never increments and `camera`/`aim` hangs for 45 s before failing with *"The camera did not confirm..."*.
  2. `LiveAgent::camera()` writes spinboxes (arming `liveTimer_`), ROI boxes and `changes_` *before* calling `controls->requestFormat(*format)`. A refused `--format` still mutates the live camera and records changes that were supposed to be rejected.
  3. `onCameraReadBack()` does not set `settling_ = true`; `whenSteady()` therefore exits at 401 ms if the next frame has not arrived yet, handing stale pre-change frames to `aim` and `measureArea`.
  4. `Guider::connectMount()` does not clear the previous `mountError` before calling `connect()`, so `guide connect` trips its `elapsed() > 1000 && !now.mountError.empty()` guard at 1.0 s while a slow ASCOM driver is still starting.
  5. `noise` reads an earlier finished measurement when `startAutoTune()` returns `0`; `trial` ignores `beginMonitoring()` failing, overwrites `window_.lastMessage_` with *"Your agent tries the settings..."* and leaves `trialFolder_` set for 30 s; `look --show excluded` leaks `excludedWanted_` on timeout, leaving the Mask overlay computation stuck on.
  6. `readTrial()` and `LiveAgent::trial()` return direct paths to `report.html` and `clips/...` folders (which contain the observer's name, exact site coordinates, and camera serial number), while `setupPrompt()` omits the privacy instruction that `questionPrompt()` has — even though `LiveAgent::status()` deliberately coarsens Moon altitude to protect the observer's place.
- **How to reproduce it.** Found by reading the code. Ask `live camera --gain 100.2` when gain is already 100 (or quantized to 100); pass `--exposure-ms 20 --format raw16` to a camera without RAW16; run `camera --aim` at 500 ms exposure; fail a mount connect once then connect a slow ASCOM driver taking 2 s.
- **Fix.**
  - Validate `--format` and all options *before* mutating any camera editor control or logging to `changes_`.
  - Have live camera application confirm completion explicitly (even when hardware rounds back to the previous value) instead of counting only value-changed readbacks; wait in `whenSteady()` for at least one new frame acquired *after* the confirmation (not just 400 ms elapsed).
  - Clear `mountError` when a new connect attempt starts in `Guider::connectMount()`.
  - In `noise`, check the return value of `startAutoTune` / verify `status.id > beforeId` so a refused start never reads stale noise levels; in `trial`, have `beginMonitoring()` report failure synchronously so `trialFolder_` is cleared immediately; in `look`, decrement `excludedWanted_` via the job's `stop` cleanup on failure/timeout.
  - **Privacy (simpler option).** Omit `report` and `clip` directory paths from `trial` JSON (return only the sanitized summary and overview PNG paths, or add the same privacy warning to `setupPrompt()` if the maintainer wants the agent able to inspect the trial report).
- **After the fix.** Agent setup works reliably on real quantized/slow cameras and real ASCOM mounts without 45 s hangs, stale frames or leaked overlay state, and trial results respect the observer's privacy.
- **Test.** Agent unit tests with a fake camera that quantizes controls, rejects a format, and delivers frames every 600 ms; a slow mount connect following a prior error; a refused `startAutoTune`; a timed-out `look --show excluded`; and a check that `trial` JSON contains no private paths/fields (or matches the maintainer's privacy decision).
- **Code.** `src/ui/live_agent_commands.cpp:114–127, 169–196, 286–291, 454–460, 669–684, 939–943, 1099`, `src/ui/live_agent.cpp:449–471`, `src/ui/live_trial.cpp:74–83`, `src/ui/mainwindow_agent.cpp:169–233`.

> **Code review of the proposed fixes.**
>
> - **Camera.** On ZWO and QHY, a request already equal to the current controls skips notification. A different value sent to the SDK still gets a readback even if the driver rounds it back (`zwo_source.cpp` 155–182, `qhy_source.cpp` 165–199). Test rounding in the editor first. Reject an unavailable format before changing any control. For slow exposures check the first frame after confirmation. The brightness measurement in `aim` already waits for settling (`auto_tune_watch.cpp` 137–144).
> - **Mount.** `connectMount` already clears `mountError_` at `guider.cpp` 482. The agent reads the previous published copy via `status()` (344–373) while the worker is connecting. Publish that the new attempt has started and wait for its own outcome.
> - **Failed starts.** A RAM refusal arrives as `Cancelled`, which `noise` handles. A zero ID needs a failed start such as a source ending. Require the exact new measurement ID through completion. `beginMonitoring()` already returns a boolean. Check it before announcing the trial. Release an excluded overlay request on failure as well as success.
> - **Privacy.** The JSON supplies paths. Reading the referenced files is a separate step. `readTrial` also returns `folder` and absolute picture paths, so dropping only `report` and `clip` would still identify the folder. Tell the setup agent which files it may inspect and keep the summary usable on its own.

#### Fix 17 — Switching away from the simulated camera leaks the ASCOM telescope follower thread

- **When it happens.** The observer tests with **Simulated camera** following an ASCOM simulator mount (such as EQMOD Simulator), then switches the camera source to a real camera for the night's watch.
- **What happens.** `MainWindow::followMountInSimulation()` resets `telescopeFollower_` when another source is selected, but never calls `simulatedCamera_->sky().setPointing({})`. The pointing lambda stored inside `SimulatedSky` holds a `std::shared_ptr<TelescopeFollower>` forever, keeping the background COM thread alive for the rest of the session — polling the ASCOM simulator at 50 Hz and forcing `Connected = true` every 2 s throughout the real watch.
- **How to reproduce it.** Found by reading the code. Choose **Simulated camera** with an ASCOM simulator selected under **Guiding**, wait for it to connect, then switch to any other camera or recording and inspect active threads or ASCOM simulator connection state.
- **Fix.** Call `simulatedCamera_->sky().setPointing({});` alongside `telescopeFollower_.reset();` when switching away from the simulated camera (and in `MainWindow` shutdown).
- **After the fix.** Switching away from the simulated camera cleanly stops and joins the `TelescopeFollower` thread.
- **Test.** Test verifying that `TelescopeFollower`'s destructor runs (and its thread joins) immediately when the source switches away from the simulated camera.
- **Code.** `src/ui/mainwindow_simulation.cpp:41–46, 70–71`.

> **Code review.** The callback is a second owner. Clear it on leaving the simulated source and check that polling stops even if the panel stays alive. `TelescopeFollower::run` pauses 20 ms between successful reads and waits two seconds only after an exception (`telescope_follower.cpp` 62–96). The two-second reconnect is a failure path. This affects the simulator driver only.

#### Fix 19 — One flash counts twice at the same place in an agent trial

- **When it happens.** The standard detector and the faint search both see the same flash during an agent's Flashes trial. Both searches are on by default.
- **What happens.** The agent sees two occurrences at one place. The setup prompt tells it to consider masking places that keep triggering. One genuine candidate can therefore lead it to exclude good ground.
- **How to reproduce it.** Reproduced by passing the saved folder of a synthetic scan at K 6 with `--faint-search` to `readTrial` with an empty list of trial injections. On frame 120 the standard trigger was at (100, 90) and the faint find at (101, 91). The journal linked the find to the existing clip as `held`. There was no second occurrence there. The result still gave `times=2` in `placesWithMoreThanOne`.
- **Fix.** Count distinct moments at a place across the searches. Keep both measurements visible. Use the frame indices even when UTC is unknown. A second flash there later must still count, including in the same clip.
- **Code.** `src/ui/live_trial.cpp` 24–29, 57–60, 110–138 groups by distance alone. See also the setup prompt in `src/ui/mainwindow_agent.cpp` 216–219.

#### Fix 20 — An agent trial reports zero lost frames when the count is unknown

- **When it happens.** An agent runs a trial on a QHY camera, or another camera whose driver supplies no frame loss count.
- **What happens.** The window says “SDK drops: unknown” and `live status` omits the count, yet `trial` returns `framesLost` equal to zero. The agent can tell the observer that the camera kept up without a measurement to support that claim.
- **How to reproduce it.** Found by reading the code. Give the trial a camera whose frames have no `sourceDroppedFrames`, as in `QhySource`. Compare the answer with a camera that explicitly reports zero drops. The trial converts both missing readings to zero before subtraction.
- **Fix.** Keep both readings optional and return a difference only when both are known for the same run. Follow `live status` and omit the field otherwise. Test unknown, a measured zero and a positive increase.
- **Code.** `src/cameras/qhy_source.cpp` 237, `src/session/session.cpp` 1311–1314 and 1731–1732, `src/ui/live_agent_commands.cpp` 962, 983 and 1092, `src/ui/live_agent.cpp` 300, `src/ui/mainwindow.cpp` 4777–4778.

---

### 5. Time-lapse processing and reports

#### Fix 18 — Processing time-lapse stacks without video export measures dropped cloudy stacks in the report

- **When it happens.** The observer opens a Moon time-lapse in **Process time-lapse**, drops cloudy stacks (using the quality filter or unticking **Keep**), unchecks MP4, GIF and SER to re-align/sharpen the stacks and inspect the report before encoding video, and clicks **Process time-lapse**.
- **What happens.** `exportTimelapseFromFits()` returns early when `!tone.writeMp4 && !tone.writeGif && !tone.writeSer` with `res.ok = true`, `res.keptFiles` empty and `res.stacksDropped = 0`. `resharpenTimelapseSession()` then sets `res.stacksUsed = total` and passes empty `keptFiles` to `writeTimelapseReport()`. Because `writeTimelapseReport()` only filters stacks when `!request.keptFiles.isEmpty()`, it measures and compares **all** stacks — including dropped cloudy ones — reporting 0 left out and potentially using a dropped cloudy first or last stack for the Moon size measurement and comparison pictures.
- **How to reproduce it.** Found by reading the code. Open a Moon time-lapse with at least one dropped stack, untick MP4, GIF and SER, run **Process time-lapse**, and open the generated `report.html`: the dropped stack is counted as used and included in the measurement.
- **Fix.** Populate `res.keptFiles`, `res.stacksDropped` and `res.stacksUsed` from the quality filter and manual overrides even when all three video formats are unchecked (before the early return in `exportTimelapseFromFits()`, or directly in `resharpenTimelapseSession()`).
- **After the fix.** The time-lapse report and completion summary respect dropped stacks whether or not a video file was written in the same run.
- **Test.** Time-lapse test calling `resharpenTimelapseSession()` with one manually dropped stack and `writeMp4 = writeGif = writeSer = false`, verifying `res.stacksDropped == 1`, `res.keptFiles` omits the dropped stack, and `report.html` excludes it.
- **Code.** `src/timelapse/video_exporter.cpp:307–313, 842–853`, `src/timelapse/timelapse_report.cpp:307–313`.

> **Reproduced with three Moon FITS stacks.** I excluded the first stack by filename and called `resharpenTimelapseSession` twice. With SER enabled the HTML said “2 used, 1 left out”. With all video formats off it said “3 used”. Move the no-video return after selection and check the case where every stack was dropped. An empty list currently means use every file in `writeTimelapseReport` (`timelapse_report.cpp` 354–368).

---

### Order of work

> **Second review.** Start with Fix 12 because the displayed number of independent sites changed without any new evidence. Next address watch switching, batch calibration, faint crops, shared clips and masks in Fixes 1, 3, 6, 8 and 9. Take Fixes 19 and 20 with the agent work. Guard the read in Fix 7, but the crash and the frequency of the guiding failures in Fix 5 still need realistic reproductions.

The first review proposed this order.

1. **Silent wrong settings, crashes and lost evidence (Fixes 1, 6, 7, 8, 9):** switching watches in Preview, `faint/NNN.ser` crop loss, `FaintFlashSearch::stays()` crash, shared-clip Watch Together hang, and faint-search mask handling.
2. **Noise measurement, batch scans and limb measurement (Fixes 2, 3, 4, 5, 10):** RAM ceiling and Shadows noise measurement, `--k-from` / `--tune-once`, non-blocking/budgeted earthlit limb measurement, Bayer `DiskCentroid` / `LostFallback` / `adoptPreferredRegion`, and batch report faint links.
3. **Watch together and Python client (Fixes 11, 12, 13):** reconnect message retention and `Reconnecting` state, revoked co-located station snapshots, and Python client async close / `own_flash_open()`.
4. **AI agent hardware readiness, simulator cleanup and time-lapse report (Fixes 14, 15, 16, 17, 18):** RAW16 test-flash clamp, `live wait` after disconnect, real camera/mount synchronization and privacy decision, `TelescopeFollower` leak, and video-less time-lapse report filtering.

### Checked and found solid

These recent areas were read closely and showed no actionable observer-facing bugs in this review:

- **Faint search shift geometry and core math** (`src/detection/faint_flash_search.cpp`: `follow()`, `moveMaps()`, `halve()`, `subtractMean()`, `readBetween()`).
- **Tile alignment, burst tiles and raw SER stack rebuilding** (`src/timelapse/tile_alignment.cpp`, `src/timelapse/burst_tiles.cpp`, `src/timelapse/raw_rebuild.cpp`, `src/timelapse/processing_record.cpp`), including crop/anchor coordinate translation and `ResharpenDialog` preview/export alignment caching.
- **Moon distance and size measurement math** (`src/timelapse/moon_size.cpp`, `src/sky/moon_position.cpp`, `src/recording/moon_report.cpp`).
- **Clip SER export and viewer** (`src/recording/clip_ser.cpp`, `src/ui/clip_viewer_dialog.cpp`), including Windows overwrite protection and even Bayer crop coordinates.
- **Simulated camera rendering and realistic frame drops** (`src/simulation/simulated_sky.cpp`, `src/simulation/simulated_camera.cpp`).
- **Camera control IDs and units** across ZWO, QHY, Player One and ToupTek (all consistently use `0, 1, 2` and µs exposure for `LiveAgent`).

## Feature-124 — A simulated sky for the polar alignment assistant

**Status: all four steps are built (27 December 2026), see [steps 1 and 2](#what-was-built-for-steps-1-and-2) and [steps 3 and 4](#what-was-built-for-steps-3-and-4). The work was done on the branch `feature-124-simulated-sky` and is now part of 2026.12-04. The two questions that were left, the misleading message and the older path with invented solutions, are answered by [Feature-125](#feature-125--polar-errors-up-to-15-in-two-steps).** Asked for by the maintainer: a simulator to validate the polar alignment assistant of [Feature-78](#feature-78--polar-alignment-and-pointing-to-the-moon). At the time of the proposal the simulated camera, the simulated mounts and the assistant existed; the camera had to show star fields that a plate solver can solve.

### How Feature-124 fits

**1. What the observer gets.** The whole polar alignment can be practised indoors. The simulated camera shows the stars where the simulated telescope points, the mount stands crooked by an amount that you set, and you turn simulated knobs until the assistant is satisfied. Because the error is known, the simulation also shows whether the assistant measures it correctly.

**2. Where it joins the picture.** At the very start of the frame path, in the simulated camera of [Feature-118](implemented%20features.md#feature-118--a-simulated-camera-with-a-real-looking-moon). The assistant takes its normal live path, with real plate solving and real ASCOM slews of a simulator.

| Part | Exists already | New |
| --- | --- | --- |
| Camera | `SimulatedCameraApi`: five sensors, exposure, gain, noise, region, `ZwoSource` behind it | A choice **Picture: Moon / Stars** in its panel |
| Picture | `SimulatedSky` makes a map of the light once and then moves, blurs and exposes it for each frame | A second maker of such a map, for stars, in a file of its own |
| Stars | The star catalogue that comes with ASTAP, on the observer's computer. The assistant needs a solver anyway | A reader for its files. Nothing is copied into SeleneWatch |
| Mount | The ASCOM mount simulator, or the one of EQMOD, chosen under **Guiding** and moved by the assistant itself | Nothing. Our own simulated mount takes only guide pulses and is not enough |
| Direction | `TelescopeFollower` reads where the simulator points, but works out only how far that is from the Moon | The hour angle as well, and the crooked axis: the mount believes that it stands perfectly, and the camera looks along the axis as it really stands |
| Knobs | The adjustment window, which says how far to turn | Two simulated knobs, altitude and azimuth |
| Assistant | Complete, but switched off, and it refuses test pictures | One exception, for this simulation only |

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence, test flashes | Every frame is marked `testSource`, as today. The windows of the assistant say **Simulation** instead of **Live run**, and the result says that no real mount was measured. |
| **Safety** (not in the list) | The exception needs three things together, checked again before every slew: **Testing tools** on, the simulated camera as the source, and a mount that `isAscomSimulator` knows by name. A simulated picture can then never move a real mount. |
| Time | The frames have the real time of the PC, and the stars stand where they are at that time and place. Only the check for darkness is skipped, so that it can be used by day. |
| Modes and watches | Preview only, like the assistant itself. The searches would see the stars as they see any other picture. |
| Colour | Mono, like the simulated camera today. |
| Frame path, window | The map of the stars is made on the worker that makes the Moon's. Until the stars of a new direction are ready, the camera shows sky without stars, never the old ones: an old field would give a wrong solution. |
| Memory | One more map of the same size as the Moon's, and only one of the two exists at a time. |
| Ending | A simulator that disconnects or stops halfway must end the run as a real mount would. Fix 17 of [Feature-123](#feature-123--code-review-27-december-2026), the follower that goes on after the camera has changed, is done first. |
| Settings | Kept with those of the simulated camera. **Site & instrument** and the obstruction map are only read. |
| Output | No new files. MANUAL, DEVELOPER and the credits (Gaia, ESA) are updated. |
| Privacy | The observer's site is used for the calculation only. Tests and pictures use an invented site. |
| Simpler | See point 4. |

The rows on the three checks, place, clips, more than one and group watch do not apply.

**4. What could be left out.** The first version has no Moon or planets among the stars, no colour, no clouds (a **Stars hidden** box makes a solve fail on purpose), no flexing tube, and no star trails: with an axis that is off by 1° the stars move at most 0.26″ in a second. A **Random error** button, for practising without knowing the answer, is pleasant but not necessary.

### One camera or two?

**Recommended: one simulated camera, and separate code for the two pictures.** The code that draws the Moon stays as it is.

- **Most of the camera has nothing to do with the Moon.** Sensors, exposure, gain, noise, air, lost frames, the panel and the settings are the same for stars. A second camera would need a copy of all that, and every later correction twice.
- **The border is already in the code.** `SimulatedSky::makeLight` gives a map of electrons for each second and pixel. Everything after it only moves, blurs and exposes that map. The stars need another maker of the map, not another camera.
- **Later the two belong together.** The next part of Feature-78 is to go from the stars to the Moon. That can only be tried in one sky.
- **The Moon is protected by its tests.** The tests of the simulated Moon must pass unchanged after every step.

### Tried before writing this

Star fields were drawn with a small program outside the repository, from the D50 catalogue of ASTAP (Gaia DR3), with sky light, noise and seeing of 3″, and given to ASTAP with a rough direction:

| Simulated telescope and camera | Field | Result |
| --- | --- | --- |
| 200 mm, 1280 mm, ASI2600MM | 1.05° × 0.70° | Solved in both places tried, one of them 4° from the pole |
| 200 mm, 1280 mm, ASI533MM, mirrored | 0.51° × 0.51° | Solved |
| 200 mm, 1280 mm, ASI178MM | 0.33° × 0.22° | Solved in three of four places. The fourth, 4° from the pole, only with another setting of the solver (`-z 2`) |
| 80 mm, 400 mm, ASI120MM | 0.69° × 0.52° | Solved in both places tried |
| 200 mm, 1280 mm, ASI120MM | 0.21° × 0.16° | **Not solved** in either place, also not with **Use full resolution in ASTAP** |

- Every solution was within 0.05″ of the true centre, and the scale within 0.02%. ASTAP needed at most 0.2 s.
- The last row may also hold for a real telescope: such a small field may be too small for ASTAP. This is worth a line in the manual, once it has been checked with a real picture.
- The solver uses the same catalogue as the drawing. That is no weakness here: the assistant is tested, not ASTAP.
- **The ASCOM mount simulator** went to pole home (hour angle −5.998 h, declination 89.95°), reports a German mount, slews while the program waits, and predicts the same side of the pier for places on the near side of the meridian. The assistant itself has not been tried with it. The run with the EQMOD simulator worked in December, with invented solutions.

### Decisions to note

- **The knobs belong in the adjustment window,** not in the camera's panel. The windows of the assistant block the rest of the program while they are open, so nobody could reach the panel. They appear only in the simulation. The error at the start is set in the panel.
- **The simulator calculates the sky by itself.** The rule is one implementation of each behaviour. Here a second one is needed: if the simulator used the formulas of `polar_alignment`, a mistake in them would cancel itself out and the result would look perfect. This covers precession, refraction and the turned axis. It is checked against positions calculated with ERFA, as the tests of the assistant are today.

### How it would be built

Each step can be used by itself.

1. **The stars.** The reader of the catalogue, the map of the stars, **Picture: Moon / Stars**. Then [**Plate-solve a star field**](MANUAL.md#plate-solve-a-star-field) works with the simulated camera and the ASCOM simulator.
2. **The crooked mount.** The error of the axis in the panel, and the direction that follows from it.
3. **The assistant.** The exception, the word **Simulation** in its windows, and the knobs.
4. **The check** of the assistant with known errors, and the documents.

#### What was built for steps 1 and 2

- **Picture: Moon / Stars** in the panel of the simulated camera. The drawing of the Moon is as before, and its tests pass unchanged.
- **The stars** are read from the database of ASTAP where the observer installed it (`star_catalogue`). A map of their light is made on the worker of the Moon's, 0.3 s for an ASI533MM and 0.8 s for an ASI2600MM. Each frame then moves and turns it, blurs it and adds the noise, as for the Moon.
- **Where the telescope looks** (`star_direction`) follows from what the simulator's axes have really turned, the crooked axis, the refraction, the time and the place. It differs from positions of ERFA by 1″ to 5″, which is the difference between two formulas for the refraction. Nutation and aberration are left out.
- **Never an old field:** while the simulator slews, until the new map is ready and below the horizon, the camera shows sky without stars. An exposure that began before the slew ended has none either.
- **Polar axis too high / too far east** in the panel. A line below it says what the picture follows, what is missing, and when the simulator's longitude or clock differs from the observer's.
- **Fix 17 of [Feature-123](#feature-123--code-review-27-december-2026):** the thread that reads the simulator ends when another source is chosen. The test fails without the fix.

**Measured:** ASTAP solved all seven fields of the tests: both hemispheres, turned, mirrored, and with an axis that is up to 2.5° off. The centre was within 0.2″ of the calculated direction. In the window, with the simulator of the ASCOM Platform, the solved position agreed within 1″ with a straight mount. With a mount 2.8° off it agreed within 6″, because its stars really drift by about 0.75″ a second while one solves and compares.

#### What was built for steps 3 and 4

- **The exception.** With the testing tools, the simulated camera, **Picture: Stars** and a mount simulator under **Guiding**, the **Polar alignment** button works and opens the assistant as **Simulation**. In every other case it stays grey, and with the testing tools on its tooltip says what is missing.
- **No real mount can move.** The run asks for all of this again before every slew and ten times a second in between. It also asks the connected mount itself whether it is a simulator, by the driver that it was connected with and not by what the window shows. A simulated run solves only simulated frames, and a real run only real ones.
- **One flag in the plan** (`PolarPlan::simulated`) goes through the whole run. It changes the words, and it leaves out the check of the Sun. Nothing else differs from a run with a real mount.
- **Prepare the simulator** was not in the proposal. A run starts at pole home, and the ASCOM simulator starts somewhere else, with another place and without tracking. The button gives it the observer's place, switches its tracking on and turns it to pole home. The simulator keeps that place. The windows wait three seconds after it: with its new place the simulator can seem to be home before it starts to move, and a run that began in that moment was refused once in the tests.
- **Simulated knobs,** 1′ and 10′ in each direction, in the window that asks for them. They change the two values in the camera's panel, so the true error can be read there at any time.
- **Hide the stars, as clouds would,** in the run and beside the knobs.
- **A turn of the knobs is no failed solve.** The stars of the new place need a moment to be drawn. If an image falls into that moment, the assistant takes another one by itself.
- **`kPolarSimulationEnabled` is true,** other than proposed: first so that the maintainer could try it, and now because it is part of the release. False takes the practice out of a release. The assistant for real mounts stays switched off as before.
- **Left out:** the **Random error** button.

**Measured with calculated views,** without camera and solver: three latitudes (50° and 28° north, 35° south), three and five views, eight errors up to 3.9°, six plans each. The assistant found the error within 0.04′, and less than 0.02′ was left after the knobs. With one knob turned the wrong way on purpose, the error grew as it should.

**Measured in the real windows,** with ASTAP and the simulator of the ASCOM Platform, while the Sun was up at the invented place:

| Set: too high, too far east | Place | Views | Found | Left after the knobs |
| --- | --- | --- | --- | --- |
| 35′, 50′ | 50° north | 3 | 35′, 50′ | 0′, 0′ |
| −42′, −28′ | 50° north | 3 | −42′, −28′ | 0′, 0′ |
| 26′, −61′ | 35° south | 3 | 26′, −61′ | 0′, 0′ |
| −33′, 47′ | 35° south | 3 | −33′, 47′ | 0′, 0′ |
| 0′, 0′ | 50° north | 3 | within 1′ | 0′, 0′ |
| 100′, −150′ | 50° north | 5 | 100′, −150′ | 0′, 0′ |

The window shows whole arcminutes and the knobs turn by whole arcminutes, so 0′ means less than about 1′. The limit of 1′ from the proposal was right. One run takes about 50 seconds.

**On `main`, before the release** (27 December 2026): all six alignments again, with the same result, and the cases below. A solved position is now compared with where the telescope looked during the last seconds: with a crooked mount its stars drift, and on a busy computer the comparison with *now* was once 10.2″ off.

**STOP** during a slew, a simulator that is disconnected during a slew, and another picture during a slew ended the run, and the simulator stood still. Hidden stars failed one solve of the run and one beside the knobs, and both went on afterwards.

**After a practice the simulator points at the pole.** A pulse in right ascension moves almost nothing there, so a calibration of the guiding fails with "The mount does not respond to pulses, or its guide rate is far too low". The manual says so.

**Findings in the assistant:**

1. **A misleading message with a very crooked mount.** With an axis almost 4° off and a view near the pole, the assistant refuses with "The measured turn does not match the plan. Check the RA direction and step." It measures the turn around the true pole, which is not good enough there. Refusing is right, but the message should also name the rough alignment. It happened in 2 of the 288 calculated plans, both at 28° north. In 6 others a view ended up lower than 15°, and there the message was right. Changed by [Feature-125](#feature-125--polar-errors-up-to-15-in-two-steps): all these plans now give a result.
2. **A field at the limit.** With an ASI120MM at 600 mm (0.46° × 0.34°), ASTAP once did not solve a frame with 13 stars. The run then waits for a retry, as it should.

**A proposal to make it simpler:** the run window still has an older path, "EQMOD simulator", with invented solutions. It has no button, and only tests open it. The practice does the same with real solutions, so the older path could go. Removed with [Feature-125](#feature-125--polar-errors-up-to-15-in-two-steps).

### When it is right

- ASTAP solves the drawn fields in both hemispheres, turned and mirrored, and the direction agrees with ERFA.
- **Whole runs with known errors:** none, small, and several degrees; too high and too low, east and west; both hemispheres; three and five views. The measured error agrees with the one that was set within 1′. This limit is a first guess and is confirmed or corrected by the first measurements.
- **The knobs turn the right way.** Whoever follows the instructions gets below 1′, from all four directions and in both hemispheres. A test with one sign reversed on purpose must fail.
- A failed solve, hidden stars, **STOP** during a slew, and a simulator that disconnects end as they should.
- With a real mount chosen, or a real camera, or without **Testing tools**, the assistant stays closed.

**What it cannot show:** how a real mount, its driver, its cables and its knobs behave, and a tube that bends. The assistant therefore stays switched off for observers until somebody has tried it on a real mount, as decided in [Feature-116](implemented%20features.md#feature-116--stabilization-on-from-the-start-polar-alignment-switched-off-and-missing-credits).

### Decisions of the maintainer on Feature-124

| Question | Answer |
| --- | --- |
| Build it, and write it down first? | Yes (27 December 2026) |
| May it run by day, without the check for darkness? | Yes, in the simulation only (proposed and agreed on 27 December 2026) |
| One simulated camera or two? | One, as recommended (27 December 2026) |
| When? | Now, on a branch of its own, so that 2026.12-04 can be published without it (27 December 2026) |
| Is it part of a release, or only a tool for development? | Part of 2026.12-04: merged into `main` before the release, and all tests run again (27 December 2026, later the same day). It needs the testing tools. One constant, `kPolarSimulationEnabled`, can take it out |
| Remove the old "EQMOD simulator" path of the run window? | Yes, and its tests move to the practice (28 December 2026, [Feature-125](#feature-125--polar-errors-up-to-15-in-two-steps)) |
| When does SeleneWatch open the mount simulator? | Only after **Connect** (28 December 2026). Before, choosing the simulated camera was enough: the simulator's window appeared although no mount was connected. The line in the camera's panel says to press **Connect**, and the stars are seen only after it |

## Feature-125 — Polar errors up to 15°, in two steps

**Status: built (28 December 2026), part of 2026.12-04, see [what was built](#what-was-built-for-feature-125).** Asked for by the maintainer after [Feature-124](#feature-124--a-simulated-sky-for-the-polar-alignment-assistant): the assistant refused a mount that is more than about 4° to 5° off, partly with a misleading message. In the same change the old "EQMOD simulator" path of the run window goes.

### How Feature-125 fits

**1. What the observer gets.** A mount that was only roughly put down, up to 15° off, is no longer refused. After two views the window says how to turn the whole tripod, for example *Turn the tripod 11.8° west · Raise the axis 3.1°*, and the numbers follow while the tripod is turned. That is the rough step. **Measure again** then starts the fine step with the knobs, as today.

**2. Where it joins the picture.** In the assistant only: `polar_alignment` (the calculation), `PolarSequence` (the run) and the two windows. No new class, no new window and no new thread.

| Part | Exists already | New |
| --- | --- | --- |
| Axis from the views | Three centres give the circle around the axis | Two solved views with their image angles give the axis as well: the turn from one to the other is a turn around it |
| Check of the turn | Measured around the true pole, which is wrong for a crooked mount | Measured around the mount's own axis |
| Rough step | — | The axis is fixed as seen from the camera, whatever the tripod does. One solve after two views therefore gives the axis again |
| Solver | Searches within 3°, and blind if the observer ticks a box | Searches from the expected place outwards, by itself, and both boxes go |
| Windows | Run window and adjustment window | The adjustment window has the two steps |
| Practice | Error up to 10° | Error up to 15°, and knobs that turn by 1° as well |

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | The window shows the rough error in tenths of a degree and not in arcminutes: with 1′ of noise in the image angle, two views give the axis within 9′ in 95% of the cases, and 23′ in the worst one. |
| **Safety** (not in the list) | The checks of each slew stay as they are: they use the position of the mount, which a crooked tripod does not change. Only checks that compare the sky with a perfect mount become wider. The assistant for real mounts stays switched off. |
| Time | As before: exposures with UTC, 30 minutes for the whole run. |
| Ending | The rough step ends like the adjustment: **Measure again**, **Back to plan**, a disconnected mount or another camera. |
| Settings | None. The saved error of the simulated mount may be larger. |
| Simpler | The run window loses its second path with invented solutions, the guider its second way to a mount, and the windows two tick boxes. |

The rows on test flashes, modes and watches, the three checks, place, clips, colour, frame path, memory, more than one, group watch, output and privacy do not apply or stay as they are.

**4. What could be left out.** The live numbers of the rough step: the window could say *turn by 12°* once, and the observer would measure again. They are kept because they come from the loop that exists, and because nobody can turn a tripod by 12° by eye.

### Decisions to note

- **The rough step needs only two views.** The third slew is saved. With a crooked mount its real view may lie behind a wall or too low: with 15° of error, one of the three views was below 15° in 21% of the calculated plans.
- **5° is the border between the two steps.** The knobs of a base often reach only a few degrees. Up to 5° nothing changes for the observer.
- **Above 15° the run ends,** and the message says by how much and in which direction. The method itself would still work, but the planned views would lie more and more often behind an obstruction or too low.
- **The solver searches within 30°, not the whole sky.** Tried with ASTAP and drawn stars: with a good hint 30° is as fast as 3°, with a hint 20° off it needs about 1 s, and when there is nothing to find 2 s to 4 s. The whole sky needed up to 50 s, and once it found a field that was not there.

### Where the old limits were

| Limit | Before | Now |
| --- | --- | --- |
| Turn from view to view | Around the true pole, within 3° or a quarter of the turn. Refused 10% of the plans at 4°, 44% at 7°, 85% at 15° | The same tolerance around the mount's own axis |
| First view against the plan | 8° | 45° at once, and 8° as soon as the axis is known |
| Axis from the pole | 5° | 15° |
| Solved view | At least 15° high and in open sky | At least 5° high. A field that was solved was visible |
| Next view, predicted from the sky | Refused if too low, hidden or beyond the meridian | View 2: only a note, because the error is not known yet. Later views as before, around the measured axis |

The percentages come from a calculation of 96 plans for each size of the error, at 28° and 50° north, with 1″ of noise in the centres and 1′ in the image angles.

### What was built for Feature-125

- **The rough step.** With more than 5° the run ends after view 2, and the adjustment window opens with **Step 1 · Rough: turn the tripod**. It shows the error and the turn in tenths of a degree, and each solved image renews them. Below 2° the step ends by itself, no more images are taken, and **Measure again** starts the fine step.
- **The run window says it before the start:** up to 5° the knobs, up to 15° two steps. The assistant's explanation, the MANUAL and the tips say the same.
- **Above 15°** the run ends, for example with *The mount's axis is about 18° from the pole. The assistant helps up to 15°. First turn the tripod 25.2° west and lower the axis 11.7°. Then start again at pole home.*
- **More room in the run window.** The checklist of the start is hidden while the run goes on.
- **The solver searches from the expected place outwards:** 30° in the run and the rough step, 8° in the fine step. The boxes **Search blind on retry** and **Search within 3°…** are gone.
- **The simulated mount** can be set up to 15° off, and its knobs also turn by 1°.
- **The old "EQMOD simulator" path is gone,** with the guider's second way to a mount. Its tests now run on the path that the observer uses. The checks of the slew commands with the ASCOM mount simulator stayed.

**Measured with calculated views,** without camera and solver: three latitudes (50° and 28° north, 35° south), three and five views, thirteen errors up to 14.9°, six plans each. The assistant found each error within 0.05′, and at most 0.04′ was left.

**Measured in the real windows,** with ASTAP and the simulator of the ASCOM Platform:

| Set: too high, too far east | Place | Away from the pole | The rough step said | Left after the fine step |
| --- | --- | --- | --- | --- |
| −300′, 450′ | 50° north | 6.9° | 7.5° west, raise 5.0° | 0′, 0′ |
| 520′, −850′ | 35° south | 13.9° | 14.2° east, lower 8.7° | 0′, 0′ |
| 700′, 1500′ | 50° north | about 18° | Refused, with the message above | — |

Both rough steps named the error that was set, to a tenth of a degree. The six alignments of [Feature-124](#what-was-built-for-steps-3-and-4), up to 3° off, still work with one step.

### Decisions of the maintainer on Feature-125

| Question | Answer |
| --- | --- |
| Remove the old "EQMOD simulator" path? | Yes, now, and its tests move to the new path (28 December 2026) |
| Support larger errors? | Yes, up to 15°, in two steps for large errors. The documentation and the window say so (28 December 2026) |
| When? | In 2026.12-04 (28 December 2026) |

## Feature-126 — Faint finds like all other finds

**Status: built (28 December 2026), part of 2026.12-04.** Asked for by the maintainer: the faint search was still treated differently from the other two checks. It saved at most 30 clips in a watch and none where an earlier find had been, it kept small recordings of its own, and a group did not hear of it.

### How Feature-126 fits

**1. What the observer gets.** A flash that only the faint search finds is worth as much as any other: it has a full clip, and the group is told, so that the other stations look for it while they still have the frames.

**2. Where it joins the picture.** Nowhere new. A find takes the path of a live detection from the clip on: `EventCapture` → `EventWriter` → report, and `MainWindow` → `CollabDialog` → server. The code for the limit, for the places already seen and for the small recordings is gone.

| | Before | Now |
| --- | --- | --- |
| Number of clips | At most 30 in a watch | No limit. The **Disk reserve** holds as for every clip |
| A find where an earlier one was | Only a small recording | A clip. "Same place" is a remark in the list, counted on the Moon and not on the camera |
| Length of the clip | Counted from the decision, 40 frames after the flash, so the time before the flash was shorter | **Pre-event history** and **Quiet tail**, counted from the flash |
| Memory | The history only | 46 frames more, within the **RAM ceiling** |
| End of Monitoring | A flash in the last 40 frames could be left without a clip | The search decides first, then the clip is saved |
| Small recordings of 96 × 96 pixels | For finds without a clip | None. The picture of seven frames stays |
| A clip that cannot be saved | A message, and Monitoring went on | As for every other clip |
| Group | Never told | Told once for each flash |

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | The clip holds the camera's frames unchanged, as every clip. The report to the group has the measured time, place and score. `faint.txt` and `event.txt` also say on how many frames the flash was lit, and how long before the brightest frame it began. |
| Test flashes | A find on a test flash gets a marked clip and is never sent. |
| Time | The time that a group gets is that of the first lit frame, as for the live detection. In a played recording it is the PC's time, less the time that the search took. |
| Three flash checks | One flash has one clip and one message. When the live detection caught it, the find leads to that clip and nothing is sent again. |
| Place | "Same place" follows the drifting Moon. |
| All clips | A find can begin a clip, join the open one, or be added in front of one that began later. |
| Colour | Unchanged: the search needs a mono camera. |
| Frame path | Unchanged: the source thread only takes frames from memory. The search has its own thread. |
| Memory and disk | See the table. If the additional frames do not fit, a message says so when the watch starts, and the report and `session.txt` keep it. |
| Ending | Monitoring and a group watch both wait for the search to see its last frames, 40 frames at most. A flash from before the end of a group watch is still sent. One from after it is not. When Monitoring or a recording ends with fewer than 27 frames after a find, it is saved with a remark and not sent (see [below](#finds-at-the-very-end)). |
| More than one | Each find has its own moment, notice and report, also in one clip. |
| Group watch | The messages are the same as before, so the server and older stations need no change. Their `peak_sigma` is the sender's own measure, which the protocol now says. |
| Output | Report, MANUAL, FLASH_DETECTION, the group documents and two pictures are updated. |

The rows on modes, window, settings and privacy bring nothing new.

**4. What was left out to keep it simple.** The group is not told which search found a flash: it would need a new field in the protocol, and nobody would decide anything by it. The find keeps a number of its own in the window and in the report, beside the count of triggers.

### Do the partners still have the frames?

The search decides 40 frames after a flash, so its message leaves 1.3 to 1.6 s after it at 30 to 25 frames a second. In the group watch with three stations it was there within 3 s, which is checked. A station in the **Recover** role keeps the last **10 s** in memory, and has done so since Feature-95. The search for a partner's flash needs frames from 2.5 s before it, so about 5 s are enough.

Only the memory can make this shorter. It is a quarter of the **RAM ceiling**, 512 MB at the start: calculated, that is 10 s of a 1280 × 960 camera with 8 bits at 30 frames a second, 7 s with 16 bits, and 2 s of a 1920 × 1080 camera with 16 bits at 60. When it is less than the check needs, the **Client** tab now says so.

### Finds at the very end

The complete test run showed that finds from the last frames of a recording can be wrong. In a real recording of a drifting Moon, two spots that were not the test flash were listed, with 8 to 10 frames after them. The search looks whether light stays or flickers in the frames after it, and needs at least 27 for that. When the frames ended earlier, it left this check out and said nothing about it.

**Decision of the maintainer (28 December 2026):** such a find keeps its clip. `faint.txt`, `event.txt`, the report and the picture of the clip say how many frames there were after it, and the group does not hear of it. A partner's report still finds the flash, because that check has rules of its own.

### What follows from it

- **A flash can become "confirmed" that was "found when told" before.** Two small telescopes that both find it by their own faint search now both report it.
- **Large cameras need a higher RAM ceiling.** With the 2 GiB of the start and 16 bits, about 33 frames of a 6-megapixel camera and 23 of a 9-megapixel one fit into the history (calculated). The search needs 46. Its finds then have no clip and are not sent, and the message at the start says it.
- **A star beside the Moon that flickers for hours** can fill many clips, as it does with the live detection. A mask helps.
- **Every clip is saved about 46 frames later,** also one of the live detection, because a faint find can still belong to it. At 25 frames a second that is 2 seconds, with exposures of one second about 46.

### What was tested

All on 28 December 2026, on the maintainer's PC:

- **All 54 test suites pass.** New tests cover the memory for the last 46 frames, the full length of a clip, a find during and after another clip, several finds at one place, the end of Monitoring, the first lit frame, one message for each flash, test flashes that are not sent, the end of a group watch, and the two messages about too little memory.
- **All five group watches pass,** 2,734 checks. In the one with three stations, two flashes are too faint for every live detection. One station alone found the first; the other two looked and answered "not seen". Two stations found the second and confirmed each other. The server had their messages 1.6 to 1.7 s after the flash.
- **An error that this group watch found:** a find was timed by its brightest frame, so the group got a time up to some frames late and too small a number of frames. Now the first lit frame counts.

**Not tested:** a whole night at the telescope. How many false finds a group would have to check is therefore not known. In 23 minutes of clips from two real nights the search found nothing with stabilization on, and two stars without it.

## Feature-127 — Exposure and gain during a polar alignment

**Status: built (28 December 2026), for 2026.12-04.** The maintainer practised an alignment, found the picture too dim, and could not change the camera's settings, because the assistant's windows lock the main window.

### How Feature-127 fits

**1. What the observer gets.** **Exposure** and **Gain** in the run window and in the knob window. The next image uses them.

**2. Where it joins the picture.** Only in the two windows of the assistant. The fields change the values of **Camera settings** and send them the same way (`CameraSettingsEditor` → `MainWindow::onApplyLiveCamera` → the camera). There is no second set of values. New is one small widget for both windows, `PolarCameraBox`.

| Moment | The two fields |
| --- | --- |
| Before the first slew, while a slew waits for approval, after a failed solve | Can be changed. The change is sent at once |
| During a slew, an image and a solve of the run | Greyed out |
| While the knobs are turned, when one image follows the other | Can always be changed. A change during a solve is kept and sent before the next image |

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | Each solve takes its exposure from what the camera read back. No image is taken before the camera has confirmed a change, so none is timed with the old exposure. |
| Modes and watches | Preview only, as the assistant itself. |
| Colour | The fields do not depend on it. |
| Window | Nothing waits: the windows look again every tenth of a second whether the camera has answered. |
| Ending | A change that is not confirmed within 10 seconds and four exposures no longer holds the run up. The run then goes on with the exposure that the camera reports. |
| Settings | The values of **Camera settings**, saved where they were before. |
| Simpler | See below. |

The rows on test flashes, time, the three checks, place, clips, frame path, memory, more than one, group watch, output and privacy do not apply or stay as they are.

**4. What could be left out.** Unlocking the whole main window was the other way. It was not taken: a click there can stop the Preview, disconnect the mount or start guiding, and each of these ends a run. **Find exposure automatically** already exists, but it changes only the exposure, and only for the solve.

### What was built for Feature-127

- **`PolarCameraBox`** with the two fields, in both windows, as in the table above.
- **A change does not end the run.** The check before each step would have taken a change that the camera has not confirmed yet for a problem. Now the next image waits for the camera instead.
- **Stabilization was looked at too,** because the maintainer suspected that it disturbs an alignment. It does not: the solver gets the camera's original picture, and stabilization sends nothing to the mount. It was not changed.
- **The knob window was made clearer,** after the maintainer had used it. Status lines came and went, so the whole window jumped at every image, and the picture took only a fifth of the window's width. Now every line keeps its place, and the picture takes more than half of the width. The two lines have numbers, and a text beside the picture says what they mean, with the turns still needed. The technical lines moved to **Details**.
- **Three small faults of the assistant were corrected:**
  - The planning window told the observer to press **Check home again**, a button of the next window. Each window now names its own.
  - A greyed-out main button had dark text on a dark ground, here and in the other windows. It can be read now.
  - **Prepare the simulator** could fail without a word, for example when EQMOD does not accept another place. The reason now stands beside **Home position**. This was tested with a place that no simulator accepts, and not with EQMOD.
- **Tests:** the fields alone, with a camera that answers late; the run window and the knob window with the same camera; and a whole practised alignment in which both values are changed twice.

### Decisions of the maintainer on Feature-127

| Question | Answer |
| --- | --- |
| Unlock the main window during an alignment, or offer the two values in its windows? | Offer the two values. The main window stays locked (28 December 2026) |

## Feature-128 — Guiding starts where the Moon is

**Status: built (28 December 2026), for 2026.12-04.** The maintainer asked for it: "when we click start guiding, it should reset the guiding lock and start from there".

### How Feature-128 fits

**1. What the observer gets.** **Start guiding** keeps the Moon where it is at that moment. Before, the target was the place of the first lock. A calibration alone moves the Moon by 25 pixels and lets it drift, so guiding began by moving it back.

**2. Where it joins the picture.** One new function of the lock, `LockTracker::startHere`, called when guiding starts. The zero point moves to the present place, which is the median of the last three seconds. The template and the measured drift stay, so guiding need not wait for new measurements and needs no new calibration.

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | No picture changes. `guiding.txt` says at each start by how much the zero point moved (`zero_moved_px`), so earlier and later offsets can still be compared. |
| Ending | After a cloud or a stall, guiding goes on by itself and keeps its target, as before. Only a new start sets a new one. |
| Modes and watches | The same for every watch, and for an agent that starts guiding. |

The other rows do not apply.

**4. What could be left out.** A second button for "back to the old place" is not needed: move the telescope, then start.

**Tests:** the lock alone, with a crater and with the automatic box over new templates; and guiding with the simulated mount. After the calibration one pulse in 20 seconds was enough, and the Moon stayed within 4 pixels in right ascension and 12 in declination.

## Feature-129 — Go to the Moon

**Status: agreed with the maintainer (28 December 2026), for 2026.12-04.** The request: "a button to go automatically to the moon, by solving at the current position and then slewing (should be a new tool accessible from the top) and it should also have a clear STOP button that we can click at any time and a warning".

### How Feature-129 fits

**1. What the observer gets.** A new tool **Go to the Moon** in the **Tools** bar. It takes a picture of the stars where the telescope looks now, finds out how far off the mount's own position is, and slews to the Moon after the observer's approval.

**2. Where it joins the picture.** A window of its own, only during Preview. Nearly everything exists already:

| Step | What happens | Existing code |
| --- | --- | --- |
| 1. Look | The stars are solved. The window shows by how much the mount is wrong | `solvePreview`, as in the polar alignment |
| 2. Warn | Where the Moon is, how far the telescope will travel, and whether the mount will change its side of the pier. The observer ticks that the way is clear | `topocentricMoon`, `destinationSide` |
| 3. Slew | One slew to the Moon, corrected by the error of step 1. A large red **STOP** stays in the window from beginning to end | The guide thread's `slewAsync` and its abort, which checks that the mount really stands still |
| 4. Arrive | "The slew has finished", not "the Moon is centred". If the Moon is not in the picture, the same button solves again near the Moon and corrects the rest | Steps 1 to 3 once more |

New are the window, the calculation of the target, and a slew to any place in the guide thread. Today's slews know only the steps of a polar alignment.

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| **Safety** (not in the list) | **The Sun must be below the horizon.** SeleneWatch does not know the way that a mount takes, so by day it could pass over the Sun. By day there are no stars to solve either. Also needed: the Moon at least 10° high, the mount unparked and tracking, its clock and place equal to ours, and guiding off. |
| If something fails | **STOP**, a closed window, a lost connection, a reading that is too old and a slew that takes too long all send one abort. If SeleneWatch cannot see that the mount stands still, it says **Motion unknown — stop at the mount**. |
| Evidence | It never runs while something is being recorded or watched. Nothing is synchronised in the mount: the correction is only used for this slew. |
| Modes and watches | Preview only. The CLI, remote control and the observer's agent cannot reach it. |
| Settings | None are new. |
| Ending | An approval counts for one slew and one connection. After a stop nothing starts again by itself. |
| Output | Nothing is written into a watch. The window's **Details** list the steps. |
| Privacy | The place stays in the window. |

The other rows do not apply.

**4. What could be left out.** Finding the Moon's centre in the picture and centring it; alt-azimuth mounts; other targets. A search for the Moon by moving about is not planned at all.

**How it can be tested without a telescope:** with the drawn stars and the ASCOM mount simulator. After the slew the stars are solved once more, and the middle of the picture must be where the Moon is.

### What was built for Feature-129

- **The window** [moon_slew_dialog](src/ui/moon_slew_dialog.cpp), the steps [MoonSlew](src/session/moon_slew.h), the target [moon_aim](src/sky/moon_aim.h), and `Guider::requestSlew` with [GotoWatch](src/mounts/slew_watch.h). The conditions of the polar alignment are shared now (`MountRun`).
- **The error of the mount** is the smallest turn from its reading to the solved place. It works from pole home too. Far from the solved place the Moon can be missed by up to twice the error, so step 4 stays: solve again beside the Moon.
- **Chosen while building:** a mount more than 10° off is refused; a slew may take five minutes; a reading below the horizon stops the slew; a driver that does not predict the side of the pier is allowed, and the warning says "Expect that it turns over"; after a stop that could not be confirmed, **STOP** sends the command again.
- **Found by the practice:** **STOP** in the second before the mount starts showed a technical sentence. It now says that the telescope did not move.
- **Measured** with drawn stars, ASTAP and the ASCOM simulator, from pole home, the axis 55′ too high and 70′ too far west: the first slew ended 35′ and 31′ from the middle of the Moon, and after the second one the solver found the middle of the picture within 6′.
- **Not tried:** a real mount, and the EQMOD simulator.

### Decisions of the maintainer on Feature-129

28 December 2026: "Please build go to the moon all the way and I will disable the button for the release (like polar alignment)."

- **It is built for real mounts too.** One switch in the code, `kMoonSlewEnabled`, opens it for them. It is off in the release, until somebody has tried it on a real mount.
- **The switch is on until the real release.** The maintainer wants to try the button on a real mount or a simulator with the normal program, and "not a separate test release just for me". Packages made meanwhile have it on too. On the maintainer's word it goes off, with the note that it is still under test, and the packages are built again. ([How it is switched off](DEVELOPER.md#versioning))
- **Practice is open to everybody,** as with the polar alignment: drawn stars and a mount simulator, with the testing tools on.
- **The mount may change its side of the pier,** and the warning says so.

The questions were:

| Question | Proposal |
| --- | --- |
| For which mounts at first? Until now nobody has tried a slew of SeleneWatch on a real mount, and the polar alignment stays switched off for that reason. | The same rule: mount simulators for everybody, and a real mount in a test version for the maintainer. After a good night it is switched on for all. |
| May the mount change its side of the pier? The polar alignment refuses this. | Yes, and the warning says so in large type. Without it, the Moon could often not be reached. |

## Feature-130 — Large cameras without lost frames

**Status: built (28 December 2026), for 2026.12-04.** The request: "with a 9 megapixel camera and above, we kind of hit the processing limit […] I was seeing SDK drops. I don't know if that was from the simulated camera or […] from the processing side".

### What was measured for Feature-130

The frames were lost because SeleneWatch needed too long for each of them. The simulated camera was not the cause: with frames drawn beforehand, as many were lost as with frames drawn meanwhile (57% and 58% with the ASI178MM). While a frame is worked on, the next ones wait in the camera's own memory, and what does not fit there is lost.

Nearly all of the time went into the standard detection. It went over every pixel of a frame several times, on one processor core. The faint search was the next limit. It has a thread of its own, so it costs no camera frames, but when it is late it leaves frames out and counts them.

| Camera, at its rate | Lost before | Time for a frame before | Lost now | Time now | Faint search now |
| --- | ---: | ---: | ---: | ---: | ---: |
| ASI120MM, 1.2 MP, 30 fps | 0% | 13 ms | 0% | 5 ms | 9 ms |
| ASI178MM, 6.4 MP, 30 fps | 57% | 75 ms | 0% | 18 ms | 19 ms |
| ASI533MM, 9 MP, 20 fps | 53% | 108 ms | 0% | 29 ms | 27 ms |
| ASI2600MM, 26 MP, 3.5 fps | 0% | 303 ms | 0% | 67 ms | 78 ms |

The time for a frame is the stabilization and the detection. Measured with `SeleneWatchProbe camera-load` (RAW8, 33 ms exposure where the camera allows it, stabilization on, **Ignore brighter than** 30%, 5 seconds each) on a laptop with 16 cores and 32 threads, on mains power. "Now" is while Monitoring with the faint search. The simulated cameras have the size and the rate of the real ones. **A real large camera was not tried.**

- **The faint search leaves out no frame any more:** none of 261 with the ASI178MM and none of 159 with the ASI533MM. With only the detection made faster, it had left out 88 of 258 and 43 of 154.
- **With only 8 of the 32 threads** there were no lost and no skipped frames either, with 1.2, 6.4 and 9 megapixels. The times were about the same. Older and slower processors were not tried.
- **Reading recordings** of 1280 x 960 pixels: 184 frames a second instead of 104 with standard detection, 93 instead of 73 with all three checks.

**The results are the same, bit for bit.** The old and the new version went over seven recordings, among them 16-bit frames and frames of 7 megapixels, with five groups of settings for the detection and three for the faint search: 56 runs. Compared were triggers, patches, their places and strengths, enhanced fits, the maps of the window, the learned background and noise, all maps of the faint search and its finds with their pictures. This was done with the number of bands that the computer chooses, and with three and eight.

### How Feature-130 fits

**1. What the observer gets.** Cameras of 6 to 9 megapixels can run at their full rate without lost frames. What is found stays exactly the same.

**2. Where it joins the picture.** Inside `FlashDetector` and `FaintFlashSearch`. No window, setting or file changes.

- **Simpler arithmetic.** The detection worked out a square root and a division for every pixel, to compare it with K. A comparison of squares tells the same for nearly all of them. The root remains for blocks of 64 pixels in which one could reach K or be the strongest so far. This alone saved about 30%.
- **Several cores.** The picture is divided into bands of rows, and up to eight threads work on one band each. The results are put together from top to bottom, so they are the same as from one pass. One small helper, `core/row_bands.h`, does this for both searches. It uses the C++ standard library, so there is no new dependency.

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | Pixels, times and journals are not touched. Fewer frames are lost. |
| Three flash checks | All three give the same results as before. |
| Frame path | The source thread waits for the bands, as it waited for its own calculation before. It waits for nothing else, and it works on the bands itself. |
| Memory | The lists of bright pixels of a band are charged to the **RAM ceiling**, like the list of the whole picture. |
| Window | The detection uses at most half of the processor's threads and the faint search a quarter. The threads that help the faint search take its low priority, so it still gives way to the camera. |
| Colour | All formats go the same way. The faint search still needs a mono camera. |

The other rows do not apply.

**4. What was left out.** Work on the graphics card: it would need a new dependency, and the cores are enough. The stabilization stays on one core: it takes 5 to 7 ms with 6 to 9 megapixels.

### Tests for Feature-130

- `core`: each row belongs to one band, a small picture is not divided, a problem in a band reaches the caller, and the helping threads take the caller's priority.
- `detection` and `faint_flashes`, both `severalCoresFindTheSame`: one band against two, five and eight, value by value, for flashes, shadows, the sky and a picture with too many bright pixels. A mistake put in on purpose at the edge of a band made each of them fail.
- All 54 suites pass.

### Decisions of the maintainer on Feature-130

28 December 2026: "Yes!! Please go ahead, we should definitively include it!" Both parts are built, and they belong to 2026.12-04.

## Feature-131 — Get ready for a flash watch

**Status: built (28 December 2026), for 2026.12-04.** The request: "a readiness check for LIF (flash) monitoring", because "it has become quite a process", with "an information icon with each step and to show a check or not on the various items. Most of them are optional and it should be made clear to the user".

### How Feature-131 fits

**1. What the observer gets.** A button **Get ready** at the top of the **Flashes** panel. It opens a small window beside the main window with the preparations of a flash watch in the right order. Each one shows whether it is done, what was measured, why it helps, and a button that starts it or opens the right place.

**2. Where it joins the picture.** Only in the window. It reads what the program already knows and starts what other buttons start:

| Step | Kind | Done when | Existing code |
| --- | --- | --- | --- |
| 1. Brightness of the earthlit side | Recommended | The median of the drawn area is 5–15% | **Measure → Area** |
| 2. Stabilization | Recommended | It holds the Moon now | **Stabilize detection against drift/shake** |
| 3. Guiding | Optional, needs a mount | It is guiding | **Guiding** |
| 4. Seeing | Optional | The width of a point of light is known | **Measure → Seeing** |
| 5. What is not watched | Recommended | The area of step 1 is left free | **Ignore brighter than**, its margin and the mask |
| 6. Noise level, K and minimum patch | Recommended | It was measured with the present exposure and gain, and K is above it | **Measure noise level** |
| 7. Lunar coordinates | Optional; needed to check partners' flashes | They are locked | **Determine Lunar Coordinates** |

Two lights need no work: whether the PC clock is synchronised, and whether the camera loses frames.

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | It changes nothing by itself and claims only what was measured. Nothing is written into a watch. |
| Test flashes, time | A recording and the simulated camera work too. A light that means nothing there (clock, lost frames) is grey. |
| Modes and watches | Flashes only. The window stays open during Monitoring and goes on showing the state; what works only in Preview is greyed with the reason. |
| Three flash checks | Step 5 uses what all three use. |
| Colour | A step that needs a mono camera says so. |
| Frame path, window | It reads values that are there already, twice a second. No new work on frames. |
| Ending | It holds no measurement of its own. When the exposure or the gain has changed, the noise level says **measure again**. |
| Group watch | Step 7 becomes **needed** while the station is in a group that checks partners' flashes. |
| Settings | None are new. |
| Decisions that stand | The program measures and the observer chooses K. **Start monitoring** is never blocked. |

The other rows do not apply.

**4. What could be left out.** The two lights; a saved memory of the steps from one night to the next, which is not planned.

### What was built for Feature-131

- **Eight steps instead of seven.** The place and the telescope came in front, on the maintainer's request. The step numbers in the table above are those of the plan.
- **Where:** [flash_ready](src/ui/flash_ready.h) judges, [flash_ready_dialog](src/ui/flash_ready_dialog.cpp) shows, [mainwindow_ready](src/ui/mainwindow_ready.cpp) gathers the facts and starts the steps.
- **Chosen while building:** the window never shows the coordinates of the place, because a picture of it may be sent to others. The step about what is not watched gets its mark only when the ground was measured and lies outside; **Show it** marks the area in the preview. A step that holds for a moment without the Moon keeps its mark, so that the list does not flicker.
- **Not built:** the list does not judge the margin around the bright area, only the limit and the drawn shapes. **Show it** shows all of it.
- **Tested** with every rule on given facts, and once through all steps in the real window with the simulated camera. No observer has used it at the telescope yet.

### Decisions of the maintainer on Feature-131

28 December 2026, while it was built: "we should always remind to have the coordinates of the observatory and the details of the telescope. So this should be the first step". The step stays in the list with its mark and asks "Still right tonight?".

28 December 2026, on the proposal to leave it for the release after 2026.12-04: "Yes please do it before the completed run. I realize the release has grown a lot but I want it for this release."

## Feature-132 — The coordinates stay with the watch

**Status: built (28 December 2026), for 2026.12-04.** The maintainer's report: "even though for my watch session I had resolved lunar coordinates, these do not appear in the report … it does not know that this is already solved."

### What was wrong

- **Start monitoring** closes a camera and opens it again, so that the settings of the evidence are read back. The stabilization begins anew with the new stream, and the solve that belonged to the old one was dropped. The panel said **Lost earlier**, and nothing asked for a new one. With recordings the stream goes on, so there it worked.
- With a real camera the later solve of each clip often hid this. Test sources have no later solve, so all 14 flashes of a watch with the simulated camera stayed without a place.
- `Session::stop()` dropped the coordinates before the clip in hand was given to the writer. The last flash before **Stop** had no place.
- The nightly report never gave a place. It only said that the worksheet has it.

### How Feature-132 fits

**1. What the observer gets.** Coordinates found in Preview count for the watch, without a second click, and the report says where each flash was.

**2. Where it joins the picture.** The window notes that it had coordinates when the camera is opened again, and does what **Determine Lunar Coordinates** does as soon as the stabilization is locked. The report works out the place from the solve that is saved in the worksheet, so it also has it for older watches when their report is made again.

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | The coordinates are measured afresh in the new stream, never carried over by a guess. The report says how they were found and how far they can be off. |
| Test flashes | They get a place like the others and stay marked as test data. |
| Time | Without a known time the place is called an estimate, as in the worksheet. |
| Modes and watches | Flashes only. With a recording nothing changes, because its stream is not opened again. |
| Place | It belongs to the Moon, and to one stabilization. |
| Frame path, window | The same work as before, in the solver's thread. |
| Ending | Another watch or source, or the end of the stream, forgets the wish. A flash in the first seconds is solved later from its clip. |
| Group watch | Until the coordinates are there again, a station works as without them: an early notice, and the place after the clip. |
| Output | The card of an event, its details, and the note in the worksheet of a test source. |
| Privacy | With SkySolver as the solver, one more picture goes to the website after each new start. The manual says so. |

The other rows do not apply.

**4. What could be left out.** Considered and not built: to carry the old solve over by measuring how far the Moon moved while the camera was closed. That saves about 12 seconds and adds a second way to reach the same result.

### Tests for Feature-132

`theCoordinatesReachTheReport` in `flash_ready` goes the whole way in the window with the simulated camera: coordinates in Preview, **Start monitoring**, one flash with a complete clip and one whose clip is open at **Stop**, then both worksheets, both `event.txt`, the report and its event pages. On the code before the change it failed right after **Start monitoring**.

### Open

After a cloud has broken the stabilization, the coordinates are still **Lost** until the observer clicks. They could be found again by themselves in the same way. The maintainer decides, because with SkySolver each time sends a picture.

## Feature-133 — Hot pixels in the faint search, and how faint finds appear in clips

**Status: proposed (28 December 2026).** Raised by the maintainer after inspecting an event page (`event-0007.html`, clip `20261228-132451-319`) from a 2m 53s simulated ASI533MM watch: one test flash was injected and triggered the live detector once, yet the overview image showed three numbered yellow reticles, `event.txt` listed `triggers: 3`, and the event page displayed three full flash worksheets under **Triggers & evidence**.

### Findings

Investigation of the clip, its raw `event.ser`, `candidates.txt`, `faint/faint.txt` and the source code revealed **two distinct causes**:

#### 1. Why three entries appeared in `event-0007.html` (not report post-processing)

The report generator (`src/recording/report_cards.cpp`) did not create extra triggers after the fact. The two extra entries came from the live **Faint search** (`FaintFlashSearch` / `FaintFlashWatch`), which runs in parallel during Monitoring (on by default since Feature-112 / Feature-126) and decides 40 frames (~1.4 s) after each spot:

1. **Frame 3462 (`13:24:50.941Z`, 0.38 s before the test flash):** `FlashDetector` saw nothing, but `FaintFlashSearch` spotted two candidates in a 3-frame sum — faint find `016` at `(267, 25)` (score `8.0`) and faint find `017` at `(317, 1255)` (score `7.1`) — and held both for its 40-frame decision window.
2. **Frame 3473 (`13:24:51.319Z`):** The injected test flash (`centre=(747, 741)`, `fwhm=4 px`, `amplitude=20 ADU`, `2 frames`) triggered `FlashDetector` once (**Trigger 1**, `7.1 σ`, `8 px` at `(746, 740)`). `EventCapture` opened clip `20261228-132451-319` with 125 pre-event frames (3348–3472, already covering frame 3462) and began collecting the 3 s post-event tail (frames 3474–3562).
3. **`13:24:52.348Z` (~1.0 s into the post-event tail):** `FaintFlashSearch` finished judging frame 3462 and requested clips for `016` and `017` via `Session::applySaveRequests()` → `EventCapture::saveFaint()` (`src/capture/event_capture.cpp`). Neither matched Trigger 1 in `caughtAsWell()` (different locations), and frame 3462 was already inside the open clip, so `saveFaint()` appended both to `clip_.triggers` (`result=joined` in `faint.txt`) rather than writing duplicate ~730 MB SER files.
4. **`13:24:52.718Z`:** `FaintFlashSearch` finished judging frame 3473 and found the injected flash itself (faint find `018` at `(747, 741)`, score `11.5`). That matched Trigger 1 in `caughtAsWell()`, so it was deduplicated (`result=held`) and did not add a fourth entry.
5. **Clip output (`EventWriter`):** Because `clip.triggers` held 3 entries (1 `Automatic` + 2 `Faint`), and Feature-104/126 treats faint finds like live triggers (`src/recording/flash_photometry.cpp`):
   - `event.txt` recorded `triggers: 3` (one `kind=automatic` and two `kind=faint`).
   - `00_overview.png` (`src/recording/clip_overview.cpp`) drew **three identical numbered yellow reticles** (`1`, `2`, `3`).
   - `comparison-3462.png` (`src/recording/frame_comparison.cpp`) was titled **`Trigger frame 3462`** even though the live detector did not trigger there; because `(267, 25)` and `(317, 1255)` are 1,230 px apart, `comparisonCrop()` zoomed out to almost the entire frame so neither spot is visible in the comparison panels.
   - Three equal-weight `Flash worksheet` cards (`flash-1.html` to `flash-3.html`) were rendered together under **Triggers & evidence**, and the header link `In the list of possible faint flashes: 016, 017, 018` did not distinguish which ID was the live trigger itself (`018`, `held`) versus unrelated spots sharing the clip (`016`, `017`, `joined`).

#### 2. What faint finds `016` and `017` actually were — a hot-pixel leak in `FaintFlashSearch` under drift

Inspecting the raw pixel values in `clips/20261228-132451-319/event.ser` across all 215 frames showed that both extra finds were **permanent sensor hot pixels**, not sky flashes:

| Faint find | Reported `(x, y)` | Actual hot pixel in `event.ser` | Pixel mean across clip (min–max around frame 3462) | Local background |
| --- | --- | --- | --- | --- |
| `016` | `(267, 25)` | `(267, 24)` | **78.8 ADU** (73–85 ADU on every frame) | `11.4 ADU` |
| `017` | `(317, 1255)` | `(317, 1255)` | **90.0 ADU** (84–101 ADU on every frame) | `17.0 ADU` |
| `018` (injected blip) | `(747, 741)` | none | `21.8 ADU` | `21.8 ADU` |

Checking every non-blip faint find across the whole 2m 53s watch (`001–011`, `016`, `017`, `022`, `024`, `025`) confirmed that **all 16 of them sat directly on permanent 70–104 ADU sensor hot pixels** (the simulated ASI533MM plants 40 fixed hot pixels in `src/simulation/simulated_sky.cpp`, matching real CMOS sensors). The standard `FlashDetector` ignored them because `min_pixels = 6`, whereas `FaintFlashSearch` fired on them over 260 times in 3 minutes (244 rejected as `TooSharp`, 16 leaking through as `Possible`). Those false clips also saturated the writer queue and caused **`not_saved=writer busy`**, dropping a real `41.7 σ` automatic trigger at `13:23:09.005Z`.

**Root cause in `src/detection/faint_flash_search.cpp` — a coordinate mismatch between detection and rejection:**

1. **Detection (`follow`, `halve`, `subtractMean`, `match`) runs in Moon-aligned coordinates** on a 2×2 downsampled map. As the Moon drifted (~100 px over the watch), fixed sensor hot pixels stepped across the Moon-aligned `mean_` map. Each time the integer half-pixel offset (`atX_`, `atY_`) incremented by 1 (every 2 sensor pixels of drift), multiple fixed hot pixels simultaneously entered unlearned cells of `mean_` on the same frame (explaining why `016` and `017` fired together on frame 3462). PSF blurring in `match()` smeared each +65 to +80 ADU hot pixel into a peak above `minScore = 7` (especially in the 3-frame sum).
2. **`shapeAt()` subtracts earlier `recent_` frames in unshifted sensor coordinates.** A transient 1-pixel cosmic ray stays visible in the difference patch `d[]` and is caught as `TooSharp`, whereas a **permanent hot pixel is equally bright before and during the trigger frame and cancels out (`79 - 79 ≈ 0`)**. Only ~2 ADU of random noise remains in `d[]` (explaining why `016` and `017` reported `height_adu = 2.7` and `2.0`, and why their worksheets show flat noise with peak SNR 3.2 σ / 4.2 σ on unrelated frames). `shapeAt()` then tests `narrow.explained > wide.explained` on that pure noise **with no minimum significance floor on `wide.explained`**, so ~90% are randomly rejected as `TooSharp` (244 hits) and ~10% win the noise coin-flip as `Possible`.
3. **`stays()`** also reads fixed sensor-coordinate crops (`flash.crops`), so the steady hot pixel cancels in `after - before ≈ 0` and is not rejected as `Lasting`.
4. **`samePlace`** counts repeats in drifting Moon coordinates (`groundX`, `groundY`), so the same fixed sensor pixel keeps resetting to `same_place = 0`.

### Proposal

Split the fix into two focused parts:

#### Part A — Stop permanent sensor hot pixels from leaking through `FaintFlashSearch`

1. **Suppress persistent 1-pixel sensor outliers before `halve()` (root fix):** Track sensor-fixed pixels that remain persistently brighter than their immediate 8 neighbours across frames (using derived internal state only — raw `Frame` bytes are never altered). Exclude or replace those hot pixels with the mean of the other pixels in their 2×2 cell inside `halve()`, so drifting hot pixels never inject spikes into `mean_`, `flicker_`, `kSpotsPerFrame`, or `counts_.sharp` (which otherwise also risks false `likelierWidth()` advice).
2. **Add a minimum-signal guard in `shapeAt()` (defence in depth):** Require `wide.explained` (the squared matched-filter SNR of the fitted point source on the unshifted raw sensor difference `d[]`) to exceed a measured floor above pure noise — otherwise reject the spot instead of letting a noise coin-flip pass as `Possible`. Any fixed sensor defect (even a 2-pixel warm cluster or column artifact) that cancels out in `d[]` is caught here too. Before finalizing the floor, measure `wide.explained` on real faint flashes near score 7 and on simulated/real clips so real faint flashes are not lost.
3. **Keep a sensor-coordinate repeat check (optional check):** Confirm whether sensor-fixed repeats still occur after (1) and (2); if needed, track repeated `(x, y)` sensor hits separately from Moon-coordinate `samePlace`.

#### Part B — Clearly separate joined faint finds from live detector triggers in clips and reports

Keep sharing the open clip (`EventCapture::saveFaint()` returning `result=joined`) so a faint find within a live clip's window does not duplicate a ~700 MB SER on disk, **or** decide whether faint finds should stay out of live clips altogether (see Open decisions below). When a clip contains both live detector trigger(s) and joined faint find(s):

1. **Clip overview (`00_overview.png`, `src/recording/clip_overview.cpp`):** Draw the numbered yellow trigger reticles only for live triggers on clips that have them; either omit joined faint finds from the yellow trigger reticles or mark them in a visually distinct, secondary style (e.g. muted dashed box labelled `F016`) so the observer immediately sees one trigger rather than three. Faint-only clips keep their existing marks.
2. **Event page (`events/event-NNNN.html`, `src/recording/report_cards.cpp`):** When a clip has live triggers, keep **Triggers & evidence** focused strictly on the live detector trigger(s) and their worksheet(s), and place any separate joined faint finds in a clearly titled secondary section below it — e.g. **Also found in this clip by the faint search (N)**, collapsed by default (`<details>`). On faint-only clips, keep the faint finds open at the top as today.
3. **Faint-list links:** Distinguish faint IDs that matched a live trigger (`018`, `held`) from separate faint finds that merely fell in the same clip (`016`, `017`, `joined`), e.g. noting which find corresponds to the trigger.
4. **Frame comparison (`comparison-<frame>.png`, `src/recording/frame_comparison.cpp`):** Title faint-only frames **`Faint search frame <N>`** instead of **`Trigger frame <N>`**. When multiple faint finds on the same frame are far apart (e.g. > 200 px), avoid uniting them into a full-frame crop where neither spot is visible (either emit per-spot crops or rely on the faint search's own zoomed 7-frame strip `faint/NNN.png`).
5. **`event.txt` compatibility:** Keep `kind=faint` lines readable by existing parsers and batch reports; clarify the human-readable wording in the report without breaking existing `event.txt` consumers.

### How Feature-133 fits

**1. What the observer gets.** Permanent sensor hot pixels stop causing false faint-search clips, dropped detections (`writer busy`) and bogus extra worksheets when the Moon drifts; and whenever a faint-search find happens to share a clip with a live detector trigger, the overview and event page show the live trigger cleanly without making faint finds look like extra detector triggers.

**2. Where it joins the picture.** Inside existing components with no new threads, files or pipelines: `FaintFlashSearch` (`src/detection/faint_flash_search.cpp`) for Part A, and `clip_overview.cpp`, `frame_comparison.cpp` and `report_cards.cpp` for Part B.

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | Raw camera frames, timestamps, gaps and SER files are never modified; hot-pixel suppression happens only inside `FaintFlashSearch`'s private half-size working buffer. Avoiding hot-pixel clip storms also prevents `writer busy` loss of real evidence clips. |
| Test flashes | Unaffected: injected test flashes are wider than one pixel and transient, so they remain detected, marked and kept out of group reports. |
| Time | No change to frame timestamps or `litBefore` timing. |
| Modes and watches | Applies to the Moon Flashes watch (live Monitoring and `SeleneWatchCli` batch scans, since both share `FaintFlashSearch` and the report builder). |
| Three flash checks | Respects the standing Feature-126 decision: faint-only finds still get full clips, worksheets and group reports; the change only fixes hot-pixel false positives and clarifies presentation when a faint find shares a clip with a live trigger. |
| Place | Restores the core rule: hot pixels belong to the camera sensor, while learned brightness, flicker and `samePlace` belong to the drifting Moon. |
| All clips | Holds for live-only clips, faint-only clips, mixed clips (`joined`), and clips whose video stays in a recording (`event.ser` absent). |
| Colour | Unchanged: `FaintFlashSearch` already requires mono frames. |
| Frame path | `FaintFlashSearch` stays on its own low-priority worker thread; hot-pixel bookkeeping must remain cheap (O(pixels) or sparse) so 6–9 MP cameras keep 0 skipped frames (Feature-130). |
| Memory and disk | Eliminates large false-positive SER clips (~700 MB each) and `writer busy` drops under drift; any small sensor hot-pixel state stays well within the existing RAM ceiling. |
| More than one | Multiple faint finds on the same frame no longer collapse `comparison-<frame>.png` into an unreadable full-frame crop; separate faint finds are clearly distinguished from a faint find matching a live trigger (`held`). |
| Group watch | Prevents drifting sensor hot pixels from flooding partners in Watch together with false faint-flash notices (which previously happened on every 2-pixel drift step). |
| Output | Updates `00_overview.png`, `comparison-<frame>.png`, `events/event-NNNN.html` and `MANUAL.md` / `FLASH_DETECTION.md` if presentation wording changes. |
| Privacy | No site, observer or local path changes. |
| Simpler | See below. |

The rows on window, ending and settings do not apply.

**4. What could be left out.**
- In Part A, the `shapeAt()` significance floor alone would stop hot pixels from passing as `Possible`, leaving out sensor-level hot-pixel suppression — however, keeping sensor-level suppression is strongly recommended because otherwise 244+ `TooSharp` spikes still pollute `flicker_`, `counts_.sharp`, and `likelierWidth()`.
- In Part B, changing `comparison-<frame>.png` layout for far-apart spots can be deferred if faint finds already have their zoomed 7-frame strip (`faint/NNN.png`) and the collapsed section on the event page is enough.

### Independent review of Feature-133 (28 December 2026)

**Recommendation for 2026.12-04.** Fix the hot pixels first and measure the result before adding another rejection rule. Keep one clip and make the two kinds of marks and worksheets easy to tell apart. The layout for widely separated spots can follow later. These are recommendations for the four open decisions below. The review compared the current code with saved files from the simulated watch on `8b8ca63`. No modified detector has been tested.

#### 1. Fixed hot pixels can cost the observer a clip

**When it happens.** With stabilization on, the search follows the Moon while a hot pixel stays at the same address on the sensor. The risk is greatest when several such pixels stand out together as the Moon moves. This watch used a measured point width of 3.32 pixels and a 2 GiB RAM ceiling.

**What happened.** The writer refused seven clips covering 13 entries in `candidates.txt`. Finds 004 and 005 and the 41.7 σ automatic candidate on frame 464 share one refused clip. The preceding clip, opened for 001, ended at frame 461 at its memory allowance. It did not preserve frame 464. [EventWriter::submit](src/recording/event_writer.cpp) refuses a clip when its bytes exceed the remaining writer allowance. Extra clips increase that risk. The log establishes a lost save in a simulation. It cannot establish how many refusals would have occurred without the hot pixels, or how many notices partners received.

**How to reproduce the measurements.** Match the positions in `faint/faint.txt` against the same sensor addresses in all 215 frames of the saved SER for event 0007, without aligning the frames. Group the `not_saved=writer busy` lines by `record_id` to count refused clips. The 16 suspect finds lie on or near seven persistent outliers. For example, 007 was reported at (243, 929), three rows away from the hot pixel. For finds whose own clips were refused, this checks the sensor address in another part of the watch.

| Faint IDs | Sensor pixel (x, y) | Mean ADU | Range over 215 frames, ADU |
| --- | --- | ---: | ---: |
| 001, 002, 008, 017, 022 | (317, 1255) | 90.01 | 78–103 |
| 003, 009 | (1670, 106) | 82.37 | 73–93 |
| 004, 011 | (908, 796) | 104.18 | 93–121 |
| 005 | (160, 1136) | 70.11 | 60–82 |
| 006, 016, 024, 025 | (267, 24) | 78.84 | 69–89 |
| 007 | (242, 926) | 90.05 | 80–102 |
| 010 | (1365, 453) | 93.39 | 82–107 |

Two qualifications to the diagnosis above matter for the fix. In [FaintFlashSearch](src/detection/faint_flash_search.cpp), `prepare()` requires 40 frames of learning. A fixed defect can appear over **already learned** lunar ground with a different expected brightness. The exact drift step responsible for each find is unverified. Also, `sharp=244` is a total for the watch. [FaintFlashWatch::write](src/session/faint_flash_watch.cpp) records positions only for possible finds, so the share of sharp rejections caused by hot pixels and the probability of one passing are unknown. The watch recorded zero disturbed frames and zero skipped frames.

**Fix to try first.** Learn persistent, isolated outliers in sensor coordinates and correct only their contribution to the private 2 × 2 average in `halve()`. This acts before the flicker estimate and the limit of 25 spots per frame. A later shape check cannot recover a frame already set aside at that limit. Keep the original frames untouched, bound the memory under the RAM ceiling and clear sensor state when the source or sensor layout changes. Keep `samePlace` on the Moon. Leave out a second repeat veto. A flash can occur at a sensor address that fired before.

#### 2. Measure the cost of a minimum signal before adopting it

**When it happens and what the observer risks.** A fixed outlier largely cancels when `shapeAt()` subtracts earlier frames at the same sensor address. Noise alone can then fit the wider spot better. A fixed cutoff could also discard a genuine weak flash when lunar detail moves through that same patch.

**How to reproduce the check.** Use the 14 raw frames ending at each listed frame, the 25 × 25 patch around the reported position, the recorded number of frames summed and the 3.32 px point width. Repeating the wide fit in `shapeAt()` gave the following values. The fitted heights agree with the journal to its displayed precision.

| Find | Frame | Frames summed | Search score | Fitted height, ADU | `wide.explained` |
| --- | ---: | ---: | ---: | ---: | ---: |
| 016 | 3462 | 3 | 8.0 | 2.7 | 4.89 |
| 017 | 3462 | 3 | 7.1 | 2.0 | 7.96 |
| 018, injected | 3473 | 1 | 11.5 | 16.4 | 164.69 |

**Recommendation.** These three cases separate well. They give no safe cutoff for a flash near score 7. The fit tries several widths and centres and uses a different background from the search score. Compare the current search, sensor correction alone and, only if defects still pass, correction with a measured floor. Keep the simpler version if it suffices.

Before release, repeat the [drawn flashes on real lunar clips](docs/three-searches.md#flashes-drawn-into-real-clips) and compare **which individual flashes** each version recovers. Include one-frame and fading flashes near scores 7–10, directly on and beside a hot pixel, with drift, shake and a stationary Moon. Check mono 8 and 16 bits, the mask, **Ignore brighter than** and its margin. Repeat the drifting simulator watch and the 6–9 MP performance checks. Record false finds, sharp rejections, disturbed and skipped frames, writer refusals and memory use separately.

#### 3. Show why each spot is in the clip

**When it happens and what the observer sees.** A faint find can join a clip opened for another flash. The saved event page already counts one trigger and two faint finds correctly. The three similar marks and worksheets make that distinction hard to see. Two distant spots on frame 3462 also force [one large comparison crop](src/recording/frame_comparison.cpp).

**How to reproduce it.** Compare the three trigger lines in `event.txt` with the clip answers for 016–018 in `faint.txt`, then open the overview and event page. Finds 016 and 017 joined the clip. Find 018 matched the injected flash and added no worksheet. The report did not invent the extra entries.

**Recommended presentation.** Keep joining overlapping finds, retain every worksheet and preserve the existing `event.txt` entries and worksheet numbers.

- In a mixed clip, keep yellow marks for live triggers. Give separate faint finds dashed marks labelled **F016**, **F017** in a second colour. Show no extra mark for 018. Carry the faint ID through [TriggerPoint](src/recording/clip_groups.h) when building the overview so the mark uses the journal ID even if the order changes.
- On the event page, show **Also found in this clip by the faint search (2)** with its **Flash Analysis** panels folded initially. Keep the count and links visible, and open the panels by default on faint-only clips.
- Use **Faint search frame 3462** in the comparison heading and panel, with matching difference wording. Prefer separate crops for distant spots. Until then, link each available seven-frame strip and keep the analysis available when disk reserve prevented a strip from being written.

**One limit on the links.** [EventCapture::saveFaint](src/capture/event_capture.cpp) tests every automatic trigger but returns the **first** trigger to identify the clip. [Session::clipOfGroup](src/session/session.cpp) can also return `held` for a recovered partner clip. [The report](src/recording/report_cards.cpp) can therefore link an older `held` record to a clip without knowing which trigger matched. Say **already covered by this clip** when that is all the record establishes. If an exact link is wanted, record the matched trigger separately at capture time. Test a match to the second of two automatic triggers, a recovered clip, a faint find that opens the clip before an automatic trigger, and a batch report with the video left in the recording.

### Response to the review (28 December 2026)

**Agreement.** I agree with the independent review's findings and recommendations, and several of its catches directly improve the original proposal:

- **Root-cause accuracy (Section 1):** Agreed that drifting hot pixels step onto **already learned** lunar-ground cells of `mean_` (with a different expected brightness, not "unlearned" cells, which `watched_` skips), and that `sharp=244` is a watch total without logged coordinates so the exact hot-pixel share is unverified from `faint.txt`. The point that `collect()` drops an entire frame as `disturbed` past `kSpotsPerFrame = 25` is an even stronger reason to fix hot pixels inside `halve()` before any later check. Agreed also on leaving out a sensor-coordinate repeat veto so a real flash at an earlier sensor pixel is never suppressed.
- **Measure before adding a `shapeAt()` cutoff (Section 2):** The measured `wide.explained` values (`4.89` for `016`, `7.96` for `017`, `164.69` for `018`) confirm the noise-fit leak, and I agree with implementing sensor-level correction in `halve()` first and benchmarking against the [drawn flashes on real clips](docs/three-searches.md#flashes-drawn-into-real-clips) before adding any `shapeAt()` floor — avoiding an arbitrary cutoff that could drop genuine weak flashes under drift or shake.
- **Mixed-clip presentation and `held` links (Section 3):** Agreed on dashed secondary marks carrying the journal faint ID via `TriggerPoint`, folding joined faint finds under **Also found in this clip by the faint search (N)** with **Flash Analysis** panels, updating all three strings in `comparison-*.png` (heading, panel title and difference note), and saying **already covered by this clip** for `held` links because `saveFaint()` and `clipOfGroup()` identify the clip by its first trigger. The extra edge cases — especially a faint find opening a clip *before* an automatic trigger arrives (where `triggers.front()` is `Faint`), and disk-reserve missing strips — should be part of the test suite.

**Two implementation points to keep in mind for `halve()`:**

1. **Catch adjacent 2-pixel hot clusters as well as single hot pixels:** Comparing each sensor pixel against the **median** (or trimmed mean) of its 8 immediate neighbours, rather than `max(8 neighbours)`, catches 1-, 2- and 3-pixel hot clusters common on real CMOS sensors with the same logic. During the benchmark, still verify whether any non-isolated sensor defect (such as a weak column pattern) leaks through `shapeAt()`, and only add a measured `shapeAt()` floor if real data shows it is needed.
2. **Keep the 6–9 MP CPU and RAM budget (Feature-130):** Update the sensor hot-pixel mask periodically (e.g. during the 40-frame learning window and at a sparse cadence thereafter, storing a compact list or bitmask bounded under the RAM ceiling) rather than sorting 8 neighbours at every pixel of every frame, so 6–9 MP cameras keep zero skipped frames.

### Open decisions for the maintainer

| Question | Options |
| --- | --- |
| **1. Part A scope** | **(Recommended)** Fix both: suppress persistent 1-pixel sensor hot pixels in `FaintFlashSearch::halve()` *and* add a minimum-signal floor in `shapeAt()`. Alternative: `shapeAt()` floor only (simpler, but leaves `TooSharp` spam and `flicker_` pollution). |
| **2. Joined faint finds in a live clip** | **(Recommended)** Keep joining overlapping faint finds onto the open live clip (avoids duplicating ~700 MB SERs), and separate them clearly on `00_overview.png`, `comparison-*.png` and `events/event-NNNN.html` (collapsed secondary section). Alternative: never attach unrelated faint finds to a live-trigger clip (requires either saving a second overlapping SER clip or leaving them only in the `#faint` list without joining the event). |
| **3. Overview reticles on mixed clips** | On a clip with live detector trigger(s), omit joined faint finds from `00_overview.png` reticles completely, **or** show them in a muted secondary style (e.g. dashed box labelled `F016`)? |
| **4. Timing** | Include Part A (and Part B) in `2026.12-04` before release — especially since hot pixels under drift currently spam clips and Watch together notices — or schedule Part B for after `2026.12-04`? |

Maintainer decisions: Please go ahead as per your recommendation. 1. Agreed. 2. Agreed. 3. Agreed. 4. include everything now for telreae 2026.12-04 

### Check before the implementation of Feature-133 (28 December 2026)

**Go ahead, with the list below.** The proposal and its table of decisions are older than the two reviews and differ from them in places. Where the texts differ, this list counts.

**The correction in `halve()` was tried** in a test copy outside the repository: 5,000 drawn frames of 800 × 600 pixels, 8 bits, 45 hot pixels at 40 places, the drift of the simulated watch and a small shake, with flashes 3.32 px wide.

| | Now | Only a floor of 14 | Only a floor of 26 | Only the correction |
| --- | ---: | ---: | ---: | ---: |
| False finds, all on hot pixels | 72 | 15 | 0 | **0** |
| Spots called too sharp, all on hot pixels | 824 | 899 | 916 | **0** |
| Flashes of 10 to 15 ADU found on a hot pixel | 20 of 95 | 20 of 95 | 20 of 95 | **75 of 95** |
| The same 3 px beside one | 45 of 75 | 45 of 75 | 45 of 75 | **66 of 75** |
| Flashes of 8 to 15 ADU found anywhere | 90 of 134 | 90 of 134 | 90 of 134 | 92 of 134 |

With shake alone and no drift there were 16 false finds, and none with the correction. In 24 real clips of 13 and 16 December the results stayed the same. They have one or two hot pixels each; the simulator always draws 40. **Not tried:** 16 bits, the mask, **Ignore brighter than** in the drawn frames, large cameras, and real clips with the stabilization's movement.

**What to build**

1. **Only the correction, no floor in `shapeAt()`.** Decision 1 agreed to a table row with both. The measurement shows that the floor adds nothing.
2. **A hot pixel stands out from the median of its eight neighbours, and at least six of them stay dark.** The median alone also marks small bright places on the Moon: 20 to 113 at the start of the nine saved clips. With the second condition it marked 17 or 18, and 18 pixels stand out in all nine clips. Pairs of hot pixels are still caught. Set the threshold in multiples of the noise, not in ADU, for 8 and 16 bits and every gain.
3. **A pixel stays on the list until `restart()`.** Taking pixels off during a watch makes the picture jump: when the list was emptied half way, 10 frames were set aside as disturbed. `sameFrameLayout()` does not compare the position of the ROI, so clear the list in `restart()`, which every reset of the capture reaches.
4. **One consequence to accept.** The corrected pixels no longer count as bright ground in the faint search, so it also looks into the square that **Ignore brighter than** and its margin leave around a hot pixel. The two other checks still leave it out ([Not now](#not-now), "Margin around hot pixels"). Found by reading the code.
5. **Mixed clips:** yellow marks for triggers, dashed marks in a second colour with **F016** for separate faint finds, no extra mark for a find that a trigger covers. The faint finds are folded on the event page, with their number and links visible.
6. **Only the presentation differs.** Clip length, messages to the group, filters and counts stay alike for all three checks. Say so in the line of [AGENTS.md](AGENTS.md) about the three flash checks.
7. **Pictures in clips that are already saved stay as they are.** A new report cannot redraw `00_overview.png` or `comparison-*.png`.

**Order.** Part A first, in a commit of its own with its measurements. Then Part B together with [Feature-134](#feature-134--clearer-observing-report-wording-and-flash-analysis-instead-of-flash-worksheet), because both change `report_cards.cpp` and `nightly_report.cpp`.

### Verification plan (once approved)

- **Unit tests (`tests/faint_flash_tests.cpp`):**
  - Drifting frame sequence with permanent single-pixel hot pixels (+40 to +100 ADU) and real faint flashes (score ~7–10): assert **0** `Possible` finds on hot pixels, **0** (or near-0) `TooSharp` spam from them, and that all real faint flashes are still recovered with unchanged sensitivity.
  - Direct regression test of `shapeAt()` on a permanent sensor defect that cancels in unshifted sensor coordinates: assert it never passes as `Possible`.
- **Real-clip / simulator check:** Re-run `FaintFlashSearch` on existing real lunar clips (verifying sensitivity from `docs/three-searches.md` does not regress) and on a drifting simulated ASI533MM session (verifying 0 hot-pixel false finds, 0 `writer busy` drops from hot pixels, and 0 skipped frames at 6–9 MP).
- **Report & overview tests:** Mixed clip with 1 automatic trigger + 1 joined faint find + 1 held faint find: verify `00_overview.png` reticle rendering, `comparison-*.png` title, and `event-NNNN.html` section separation.

## Feature-134 — Clearer observing report wording, and Flash Analysis instead of flash worksheet

**Status: proposed (28 December 2026); rename to Flash Analysis decided by the maintainer.** Raised by the maintainer while reading an observing report: why `flash-1.html` is still called a "flash worksheet", what to rename it to, and an overall review of the report's wording for clarity.

### Findings

#### 1. Why `flash-1.html` is called a "flash worksheet" (and why the name is outdated)

Originally (`implemented features.md`), `flash-1.html` was an interactive browser form where the observer manually typed reference-star magnitudes, adjusted reviewed start/end frames, marked three lunar landmarks by hand, and saved the modified HTML back to disk. During the report redesign (18 December 2026), all manual review controls were removed and the light curve, neighbour analysis, and offline NASA lunar plate solve became automatic.

Inside `flash-1.html` itself (`src/recording/flash_review.html`), the heading is already **`Lunar flash candidate`** — the word "worksheet" appears only once in a fallback note. The term survives in user-facing labels across:
- `src/recording/report_cards.cpp` (`Flash worksheet N`, `Open worksheet`, `Flash worksheets: ...`, `N flash worksheets`, `best worksheet peak`, `The worksheet shows the crater names...`, `The worksheet has every frame`)
- `src/recording/nightly_report.cpp` (Collaborative Watch table column `Worksheet` and link `Open worksheet`)
- `src/recording/flash_photometry.cpp` (`event.txt` summary note `N candidate worksheets`)
- `src/recording/flash_review.html` (fallback text `Aligned surface tiles were not stored in this worksheet.`)
- `src/ui/batch_scan_dialog.cpp` (`Try offline lunar plate solving on flash worksheets` and tooltip)
- `src/ui/detection_panel.cpp` (tooltip mentioning `saved flash worksheets`)
- `src/cli/cli_options.cpp` (`--no-lunar-solve` help text)
- `MANUAL.md`, `README.md`, and `FLASH_DETECTION.md`

To avoid breaking existing sessions or external tools, on-disk filenames (`flash-1.html`) and structured keys (`worksheet_path` in `collab_summary.json` / CSV, `flash_support_1` in `event.txt`) stay unchanged; only user-facing wording changes.

#### 2. High-impact report wording issues

1. **Mismatched counts right above each other on `report.html`** (`src/recording/nightly_report.cpp`):
   - The top stats bar counts journal totals (e.g. **`5 Automatic triggers`** including 1 unsaved trigger), while the **All events** filter button directly below counts saved triggers only (**`4 triggers`**). Without labelling the split (e.g. `4 saved, 1 unsaved`), the two numbers look contradictory.
   - The top stats bar counts **`Faint finds with a clip`** including `held` finds that matched live triggers (e.g. `13`), while the **Faint search** filter button counts only `kind=faint` clip entries (`10 finds`). Both should use a consistent basis or explain the difference.
   - Singular/plural bug: **`1 Unsaved or unresolved triggers`** always prints plural "triggers".
2. **Misleading `review neighbouring light` fallback on test signals and partial clips** (`src/recording/report_cards.cpp`):
   - In `flashTag()`, a strong candidate with **bright** neighbouring light fails the `high-confidence candidate` check whenever `contains_test_signal == "yes"` or `complete != "yes"` and silently falls through to **`review neighbouring light`**, even when the neighbouring frames clearly rise and fade.
   - Keep the neighbour-light verdict true to what the neighbour check measured (e.g. `strong neighbouring light` / `weak neighbouring light` / `no clear neighbouring light`), letting `test signal` or `partial` explain why it is not in **High confidence** (or labelling it explicitly, e.g. `strong candidate (test signal)`).
   - Rename the **`Flash worksheets: ...`** verdict line to **`Neighbour check: ...`**, since it reports the neighbour-frame verdict rather than a count of analysis pages.
3. **Mixed scale in `Flash support: bright / weak / low`** (`src/recording/report_cards.cpp`):
   - "bright" and "weak" describe brightness while "low" describes a level, and "Flash support: low" reads awkwardly. Because this field reports supporting light in adjacent frames (±1 to ±3), **`Neighbour support: strong / weak / none`** (or `low`) is clearer.
4. **Raw `w32tm` command dump in Setup → Timing & stream health** (`src/recording/nightly_report.cpp`):
   - The `Clock check` table row currently prints the entire raw `windows_time='status: Leap Indicator: ... ReferenceId: ... (source IP: ...)'` diagnostic string inside the Setup card, making the card huge and exposing the NTP server IP address.
   - Replace it with a concise one-line summary (e.g. `Synced (Windows Time, stratum 5) · NTP offset +35 ms (±105 ms)`), leaving the raw text in `candidates.txt` (or a collapsed `<details>`).
5. **Two different `σ` measurements on one summary line** (`src/recording/report_cards.cpp`):
   - Event lines currently read `1 trigger on 1 frame · strongest 7.1 σ · 2 finds of the faint search, score 8.0 · 3 flash worksheets · ... · best worksheet peak 7.6 σ`, showing detector peak `σ` and aperture photometry peak `σ` without distinguishing them, and printing singular `score 8.0` when `finds > 1` (should say `best score 8.0`).
   - Clearer: `1 trigger (7.1 σ) · photometry peak 7.6 σ · 215 frames (7.3 s) · complete` (and drop the redundant count of flash analyses when it already equals the triggers/finds).

#### 3. Jargon, formatting and phrasing polish

6. **Raw precision and units:**
   - **Trigger sigma** (`src/recording/report_cards.cpp`): `7.06273 σ` → `7.1 σ`, matching the rest of the report.
   - **Trigger timestamp**: raw ISO `2026-12-28T13:24:51.319Z` → readable UTC (`28 Dec 2026, 13:24:51.319 UTC`, or `13:24:51.319 UTC`).
   - **Exposure & ROI** (`src/recording/nightly_report.cpp`): `34000 us` → `34.0 ms` (when ≥ 1 ms); `ROI x=601 y=603 width=1880 height=1812 in output pixels after binning` → `1880 × 1812 at (601, 603)`.
   - **Session hero timestamp**: drop `.zzz` milliseconds on the top session heading (`28 Dec 2026, 13:22:53 UTC`), while keeping milliseconds on individual events and triggers.
7. **Internal or awkward phrasing:**
   - **`the overview saw activity on 1 frame`** (`src/recording/clip_groups.cpp`): "the overview" refers to `00_overview.png`'s independent clip-only pass, which observers do not know exists. Omit the redundant clause when it agrees with what the detector followed, or call it **`clip-only check saw activity on ...`**.
   - **`1 flash trigger: 1 unclassified`** (`src/recording/report_cards.cpp`): "unclassified" sounds like an error. Prefer **`1 needs review`** or **`1 single-frame / other`**, and omit the redundant `1 flash trigger:` prefix when there is only 1 trigger.
   - **`automatic`** in trigger text → **`live detector`** (contrasting clearly with `faint search` and `manual save`).
   - **Photometry metric labels** (`Peak SNR (annulus)`, `3σ photometric range`, `Integrated 3σ excess` in `report_cards.cpp` and `flash_review.html`): either keep the exact terms with plain `title` tooltips (explaining "annulus" = surrounding background ring) or simplify to `Peak SNR`, `Frames ≥ 3σ`, `Total excess ≥ 3σ`.
   - **Faint flashes section** (`src/recording/nightly_report.cpp`):
     - `"Each has a clip under Events, and a group hears of it like of every other flash."` → `"Each find saves a clip under Events (and is shared with your Watch together group if connected)."`
     - `"None at a place of its own."` → `"No one-off faint candidates (repeated spots are folded below)."`
   - **Lunar position note** (`src/recording/report_cards.cpp`):
     - `"Compared with the NASA LRO maps, with the coordinates found before the flash. The worksheet shows the crater names on the picture: check that they fit."` → `"Matched against NASA LRO maps (using coordinates locked before the flash). Check the crater overlay in the Flash Analysis."`
   - **Events filter intro** (`src/recording/nightly_report.cpp`): tighten the four-sentence hint into two sentences: `"Related clips are grouped into one event; a moving object tracked over many frames can have a single trigger. Each filter shows events first, then live flash triggers."`
   - **Faint-list cross-references** (`src/recording/report_cards.cpp`): coordinate with Feature-133 to distinguish a faint find matching a live trigger (`held`) from separate faint finds sharing the clip (`joined`).

### How Feature-134 fits

**1. What the observer gets.** The per-candidate photometry and plate-solve page is named **Flash Analysis** instead of "flash worksheet", and the observing report reads in consistent, plain English without contradictory counters, misleading fallback verdicts, or raw diagnostic walls of text.

**2. Where it joins the picture.** Strictly in report rendering, UI/CLI labels, and documentation — no new threads, settings, or file formats: `src/recording/report_cards.cpp`, `src/recording/nightly_report.cpp`, `src/recording/clip_groups.cpp`, `src/recording/flash_review.html`, `src/recording/flash_photometry.cpp`, `src/ui/batch_scan_dialog.cpp`, `src/ui/detection_panel.cpp`, `src/cli/cli_options.cpp`, `MANUAL.md`, `README.md`, and `FLASH_DETECTION.md`.

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | No raw pixels, timestamps, gaps, SER files, or `event.txt` / CSV field names change. Reports continue to state only what was measured, never guessing identifications. |
| Test flashes | Fixes the misleading `review neighbouring light` fallback on strong test flashes while keeping `test signal` and `TEST DATA` clearly marked everywhere. |
| Time | Improves readability of timestamps (session heading without `.zzz`; readable UTC in trigger lines) while keeping millisecond UTC and unknown/estimated timing markers intact. |
| Modes and watches | Applies to Moon flashes, Moon/Sun shadows, Sky watches, time-lapse transits, and `SeleneWatchCli` batch reports where they share `ReportCards` and `nightly_report`. |
| Three flash checks | Reconciles the faint-find counters between the top stats bar and the **Faint search** filter button, and coordinates with Feature-133 on separating live triggers from joined faint finds. |
| All clips | Works identically for older saved clips when their report is regenerated, because `flash-*.html`, `event.txt`, and `collab_summary.json` keys stay backward-compatible. |
| Group watch | Updates the Collaborative Watch table header and link (`Analysis` / `Open analysis`) in `report.html`; no protocol or server changes. |
| Output | Updates `report.html`, `events/event-NNNN.html`, `flash-*.html`, UI/CLI labels, `MANUAL.md`, `README.md`, and `FLASH_DETECTION.md` in the same change. |
| Privacy | Summarizing the `Clock check` row removes raw NTP server IP addresses from the visible Setup card in `report.html` (keeping raw provenance in `candidates.txt`). |
| Simpler | Drops redundant text (repeating `flash analyses` counts, repeating identical `the overview saw activity` lines, redundant `1 flash trigger:` prefix) rather than adding new banners or controls. |

The rows on place, colour, frame path, window, memory and disk, ending, more than one, and settings do not apply.

**4. What could be left out.**
- Photometry metric labels (`Peak SNR (annulus)`, `3σ photometric range`, `Integrated 3σ excess`) can stay verbatim with hover tooltips if observers already recognize them from `flash-1.html` and the CSV headers.
- Reformatting `Exposure` / `ROI` and tightening prose in `clip_groups.cpp` can be deferred if we want a minimal pass limited to the **Flash Analysis** rename plus the 5 high-impact clarity fixes.

### Independent review of Feature-134 (28 December 2026)

**Recommendation for 2026.12-04.** Use the agreed **Flash Analysis** name and address the five main findings alongside Feature-133. Keep the existing filter rules and explain what each count and measurement covers. Shorten labels where the meaning survives. Defer the less important formatting changes if necessary.

I compared the saved simulated ASI533MM watch from build `8b8ca63` with the report code at `a6a30ce`. The measurements below come from the original files. Proposed text and tests have yet to be tried in a new build.

#### 1. Explain the counts where the observer sees them

**When and what happened.** The observer sees different totals after a save fails or two searches find the same flash. Both differences in the example are reproducible. The totals answer different questions.

**How to check.** Compare the header and filters in `report.html` with the final outcomes in `candidates.txt`, the IDs in `faint/faint.txt` and the trigger lines in the nine saved clips.

| What was counted | Result in this watch |
| --- | --- |
| Automatic triggers in the journal | 5. Four have clips. Frame 464 has `not_saved=writer busy`. |
| **All events** | 9 events containing 4 flash triggers with a spot assessment. |
| Possible faint finds | 25. Of these, 13 link to saved events and 12 have no clip because the writer was busy. |
| **Faint search** filter | 7 events containing 10 separate `kind=faint` entries. |
| Remaining 3 linked IDs | 018, 021 and 023 were already covered (`held`). Event 0009 has 023 but no separate faint entry, so it is absent from this filter. |

**Recommended wording.** Use **5 automatic triggers logged**, **1 unsaved or unresolved trigger**, **13 faint finds with a clip** and **Faint search · 7 events · 10 separate finds**. Explain that filters can overlap and that the faint filter counts separate entries. Keep the links for all 13, with the distinction proposed in Feature-133.

[The journal reader](src/recording/nightly_report.cpp) also counts unresolved manual saves among exceptions. [The filters](src/recording/report_cards.cpp) count flash triggers with a spot label. Subtracting all exceptions from automatic triggers can therefore give a wrong saved count. Likewise, `own` and `joined` record a capture decision before the writer finishes. Use the actual outcomes and saved links.

Replace the promise that every find has a clip and reaches a group with **“Look under Events for saved clips. Several finds can share one clip.”** Preserve the individual failure reasons, test marks and end-of-watch notes. Say **“No faint finds”** for an empty completed search and **“All finds occurred at repeated positions”** only when there are repeats. A repeat alone does not establish flickering ground.

#### 2. Separate neighbouring light from the review filter

**Reproduced on event 0007.** Open `flash-1.html` and compare the seven-frame sequence with `flash_support_1` in `event.txt`. The frames immediately before and after the trigger measured −1.43 σ and +11.24 σ. The stored result is `bright`. The clip contains a test signal, so **Review neighbouring light** is the correct selection under the existing rules. As the only description of the measurement, that phrase hides the strong reading.

**Recommendation.** [The neighbour check](src/recording/flash_neighbours.cpp) displays seven frames but grades only the brighter of the two immediate neighbours after alignment. Show **Neighbouring light** with **strong** (≥4 σ), **weak** (≥2 and <4 σ) or **below 2 σ**. “None” overstates what a low reading proves. Keep alignment failed, unavailable and missing measurements distinct. Leave `flash_support_N` values intact.

In [report_cards.cpp](src/recording/report_cards.cpp), `viewOf()` compares the English strings returned by `flashTag()`. Simply renaming those strings can move events between filters. Keep selection independent of the displayed measurement. The current verdict line also includes glare and limited evidence, so omit it when redundant or label it **Review**. Keep the test, partial, repeat, glare and moving-track safeguards. Retain **unclassified** when there is too little evidence to say why.

#### 3. Identify the peak and the frames behind it

**Reproduced on the same event.** Compare the saved photometry in each page with its trigger frame. A peak from elsewhere in the clip can look like evidence for the selected spot.

| Analysis | Frame under review | Peak frame | Aperture SNR at peak | Consecutive 3σ range |
| --- | ---: | ---: | ---: | --- |
| 1, injected flash | 3473 | 3473 | 7.6 σ | 3473–3474, integrated excess 783 ADU |
| 2, find 016 | 3462 | 3389 | 3.2 σ | No range at 3462 |
| 3, find 017 | 3462 | 3548 | 4.2 σ | No range at 3462 |

[The light curve](src/recording/flash_light_curve.cpp) starts the range at the trigger and stops at a gap or a frame below threshold. Without a range it looks for the peak over the full clip. **Frames ≥ 3σ** would suggest that disconnected frames count too. Keep **3σ photometric range** and **Integrated 3σ excess**, with a short visible explanation. Explain the annulus as the background ring. When there is no range, label the full-clip peak with its frame number.

**Suggested event summary for this clip**

> 1 detector trigger · detector peak 7.1 σ · 2 separate faint finds, best score 8.0 · 215 frames (7.3 s) · complete

Keep **Aperture SNR at peak 7.6 σ** with Analysis 1. For a mixed event the simplest way to avoid associating one candidate’s peak with another is to leave that number on its own panel. If the card retains it, identify the analysis and frame. Keep the lunar position tied to the same candidate.

#### 4. Give the clock reading its actual time

**Reproduced in Setup.** The header says **checked at Start**. The first `session_start` in `candidates.txt` is at 13:22:53 UTC, but its `clock_check` was taken at 13:11:19 UTC. Event 0007 records a later check at 13:22:56 UTC. [Session](src/session/session.cpp) starts a check asynchronously and can log the previous result. A successful Windows status query alone does not establish synchronization.

**Recommendation.** For the first record show **“Checked at 13:11:19 UTC · server minus PC +35.2 ms · round trip 210.3 ms.”** Use the structured fields from [the clock check](src/session/clock_check.cpp). Avoid parsing localized Windows output. Keep warnings for an unchecked clock, no reply or a large offset. Use the same summary in the header, Setup and `conditions()` under **Stream starts**, which otherwise repeats the raw address on a restart. Leave the original diagnostics in the saved records.

#### 5. Rename safely and check regenerated reports

[Feature-55](implemented%20features.md#feature-55--lunar-flash-candidate-records-and-light-curves) dates removal of the manual forms to 30 November 2026. Use **Flash Analysis 1** and **Open Flash Analysis** throughout the visible interface. Keep filenames, anchors, export fields and internal identifiers. A regenerated report can still link to an older, unchanged analysis page. Check visible labels and tooltips rather than searching all HTML for the substring `worksheet`.

- Regenerate twice with an existing `thumbs/` cache. `sheetDigest()` stores the lunar and neighbour wording. Advance its cache version if those strings change. Check that the original clip files remain byte-for-byte unchanged.
- Compare filter membership before and after using a strong test flash, a partial clip, two triggers with different support, a manual save with an unknown outcome and an event with only a `held` link. Include a clock check before Start and a second stream start. Verify no raw clock address appears in the report.
- Check the [batch report](src/cli/cli_report.cpp), group links and a clip whose video remains in the recording. Prefer **automatic trigger** to **live detector** on a replay. Preserve unknown UTC, relative and estimated times, gaps, saturation limits and the distinction between locked, later and estimated lunar positions.

### Response to the review (28 December 2026)

**Agreement.** I agree with all five sections of the independent review. Every section caught a real code or evidence-rule constraint that improves on the original proposal:

- **Counts and faint-section prose (Section 1):** Agreed on **5 automatic triggers logged**, **1 unsaved or unresolved trigger**, **13 faint finds with a clip**, and **Faint search · 7 events · 10 separate finds**. Good catch that `j.exceptions` in [nightly_report.cpp](src/recording/nightly_report.cpp) also includes unresolved manual saves, so subtracting exceptions from `j.automatic` would miscount saved automatic triggers. Agreed also on replacing the "every find has a clip" promise with **"Look under Events for saved clips. Several finds can share one clip."**, and distinguishing **"No faint finds"** from **"All finds occurred at repeated positions"**.
- **Neighbouring light vs. filter selection (Section 2):** Agreed on **Neighbouring light: strong (≥4 σ) / weak (2–4 σ) / below 2 σ** — "below 2 σ" is strictly more accurate than "none". Essential catch that `viewOf()` in [report_cards.cpp](src/recording/report_cards.cpp) currently switches on the English strings returned by `flashTag()`; filter membership must be decoupled into a dedicated classifier so wording changes cannot shift events between filters. Agreed also on keeping **unclassified** (rather than "needs review") so it does not collide with the **Review** filter.
- **Photometry labels and full-clip peaks (Section 3):** Agreed on keeping **3σ photometric range** and **Integrated 3σ excess** (with a short explanation of the contiguous trigger range and background ring) rather than **Frames ≥ 3σ**, which would imply disconnected frames count. Highlighting the frame number whenever there is no 3σ range and the peak falls back to the full clip (e.g. frames 3389 and 3548 for finds 016 and 017 on frame 3462) is a valuable evidence-clarity improvement, as is keeping the aperture peak SNR tied to its own **Flash Analysis** panel on mixed events.
- **Clock check time, localization and `Stream starts` (Section 4):** Crucial catch that `w32tm /query /status` in [clock_check.cpp](src/session/clock_check.cpp) is localized to Windows' OS language and does not by itself prove synchronization, and that `session_start` can carry an earlier async check time (13:11:19 UTC rather than "checked at Start"). Summarizing from the structured fields only (**"Checked at 13:11:19 UTC · server minus PC +35.2 ms · round trip 210.3 ms"**) and using the same summary in the header, Setup and `conditions()` under **Stream starts** fixes localization safety, timing accuracy and the raw-IP leak in one step.
- **Safe rename, cache version and replays (Section 5):** Good correction on Feature-55's date (30 November 2026), and two critical implementation catches: (1) bump `kDigestVersion` in [report_cards.cpp](src/recording/report_cards.cpp) so regenerated reports refresh cached `thumbs/*.json` wording instead of serving stale "worksheet" text, and (2) keep **automatic trigger** instead of **live detector** so replayed recordings and `SeleneWatchCli` batch scans remain accurate. Agreed on checking visible labels/tooltips rather than a raw substring scan for `worksheet`.

### Decisions of the maintainer on Feature-134

| Question | Decision |
| --- | --- |
| What should `flash-1.html` ("flash worksheet") be renamed to? | **Flash Analysis** (28 December 2026: "I like Flash Analysis please record this decision as well"). On-disk filenames (`flash-1.html`) and JSON/CSV keys (`worksheet_path`) stay unchanged for compatibility. |

### Open decisions for the maintainer

| Question | Options |
| --- | --- |
| **1. Scope of wording pass** | **(Recommended)** Apply the **Flash Analysis** rename together with all items in sections 2 and 3 above. Alternative: rename + the 5 high-impact fixes only, deferring minor phrasing polish. |
| **2. Photometry metric labels** | Keep **`Peak SNR (annulus)`**, **`3σ photometric range`**, **`Integrated 3σ excess`** with plain-English hover tooltips, **or** simplify the labels directly to **`Peak SNR`**, **`Frames ≥ 3σ`**, **`Total excess ≥ 3σ`**? |
| **3. Neighbour support label** | Change **`Flash support: bright / weak / low`** to **`Neighbour support: strong / weak / none`** (keeping stored `event.txt` `flash_support_*` values compatible for older clips)? |
| **4. Timing** | Build alongside Feature-133 for `2026.12-04`, or schedule for the release after `2026.12-04`? |

Maintainer decisions: Please go ahead as per your recommendation. 1. Agreed. 2. Agreed to keep. 3. agreed. 4. We include everything now. Also, I am in favour of changing as well worksheet_path to JSON / CSV keys. Is there any risk? I do not have any external tools other than SeleneWatch looking at this data. 

### Check before the implementation of Feature-134 (28 December 2026)

**Go ahead, with the list below.** The proposal still contains wording that its reviews corrected. Where the texts differ, this list counts.

| In the proposal or the table | Build this |
| --- | --- |
| **Neighbour support: strong / weak / none** | **Neighbouring light: strong / weak / below 2 σ**. "None" says more than was measured. |
| `automatic` becomes **live detector** | **automatic trigger**, which is also right for a recording. |
| **unclassified** becomes **needs review** | Keep **unclassified**. There is already a filter called Review. |
| **strong candidate (test signal)** | Show the neighbouring light as measured, and **test signal** beside it. |
| **Synced (Windows Time, stratum 5)** | The time of the check, server minus PC, and round trip, from the structured fields only. The text of Windows is in the language of the PC. |
| "Each find saves a clip under Events …" | "Look under Events for saved clips. Several finds can share one clip." |
| "No one-off faint candidates …" | "No faint finds", or "All finds occurred at repeated positions". |
| **Frames ≥ 3σ**, **Total excess ≥ 3σ** | Keep the present labels, with a short explanation (decision 2). |

**`worksheet_path` can be renamed. There is no real risk.** The key is in no release up to 2026.12-03, and no `collab_summary.json` exists in the maintainer's SeleneWatch folder. Only the nightly report reads it from the JSON, and the scenario checks read it from the CSV. Neither the server nor the Python client uses it. Rename it to `analysis_path` in the JSON, the CSV and `watch_scenario_checks.cpp` in one change, without support for the old name. File names such as `flash-1.html` and the `flash_support_N` fields stay, because saved clips have them.

**What the plan leaves out**

1. **The flash page also shows the raw clock text,** with the address of the time server: **Clock check** in `flash_review.html`, filled from `flash_photometry.cpp`. Use the same summary there.
2. **`viewOf()` compares the shown words.** Separate the choice of the filter from the wording first, and check that no event changes its filter. Only then change the words.
3. **`flash_photometry: N candidate worksheets` in `event.txt`** is seen by the observer too. No program reads it, so it can change. `SeleneWatchFlashReplay` and [DEVELOPER.md](DEVELOPER.md) also say worksheet.
4. **`kDigestVersion` goes to 3,** because the digest keeps the sentence about the crater names.
5. **Look at the report pictures of the manual** (`manual-flash-report.png`, `manual-flash-event.png`) and take them again where the old words show. Older sections of the release notes stay as they were.

### Verification plan (once approved)

- **Unit & report tests:** Update string assertions in existing report/UI/CLI test suites (`manual_capture`, `session_record`, `sky_extras`, `ui`, `lunar_atlas`, `flash_ready`), and add regression assertions covering:
  - Zero remaining user-facing occurrences of `worksheet` in generated `report.html`, `events/event-*.html`, and `flash-*.html` (while `flash-1.html` filenames and `worksheet_path` JSON/CSV keys remain intact).
  - Consistent trigger and faint-find counts between the stats bar and filter buttons, plus singular `1 Unsaved or unresolved trigger`.
  - Concise `Clock check` summary in the Setup card without raw `w32tm` dumps or IP addresses.
  - Strong test-signal flash no longer mislabelled `review neighbouring light`.
  - Regenerating reports on older saved clips (with legacy `flash_support_*` values and pre-rename `flash-*.html`) succeeds cleanly.
- **Documentation & link checks:** Update `MANUAL.md`, `README.md`, and `FLASH_DETECTION.md` in the same change and run the `ui` suite's MANUAL anchor check.

## Feature-135 — Flash evidence for faint finds

**Status — decided and ready to build, 28 December 2026.** The maintainer requested the same brightening overlay on faint and automatic flash overviews, and **Flash evidence** open by default in **Flash Analysis**. The page shows the readings of the faint search itself, without a second fit. What to build is in the [check before the implementation](#check-before-the-implementation-of-feature-135-28-december-2026). This follows the presentation work in [Feature-133](#feature-133--hot-pixels-in-the-faint-search-and-how-faint-finds-appear-in-clips) and the rename in [Feature-134](#feature-134--clearer-observing-report-wording-and-flash-analysis-instead-of-flash-worksheet).

### How it fits

**1. What the observer gets.** Open a candidate and see which frames and how wide a spot made it stand out. See separately whether light was present just before or after those frames.

**2. Where it joins.** [EventWriter](src/recording/event_writer.cpp) already chooses which changes the [overview](src/recording/clip_overview.cpp) shows. [FaintFlashSearch](src/detection/faint_flash_search.cpp) already measures the spot. Pass the few extra facts needed for display with the find through [FaintFlashWatch](src/session/faint_flash_watch.cpp) and [FaintFind](src/capture/event_clip.h). [Flash photometry](src/recording/flash_photometry.cpp) writes the [self-contained page](src/recording/flash_review.html) while it has the original frames. Use the existing [neighbour check](src/recording/flash_neighbours.cpp) for context.

**3. Checks against the project rules**

| Row | What must hold |
| --- | --- |
| Evidence, test flashes, time | Keep the original frames, source indices, times, gaps and test marks. An unknown time stays unknown. Keep search score, local σ and aperture SNR distinct. None confirms a flash. |
| Modes and watches, three flash checks | Same result in Monitoring and a batch scan with evidence. No change to Preview, detection, the mask, brightness limit, margin or which candidates are kept. Preserve the direction of shadow and sky overviews. |
| Place, colour | Use the search position on the drifting Moon. A fixed sensor defect stays with the camera. The faint search uses mono 8 or 16 bits. Keep existing colour pages and reasons for unavailable measurements. |
| All clips, more than one, ending | Keep each find’s own ID and measurements when clips overlap. Handle a short tail, a partial clip and a clip whose video stays in the recording. Never attach a late result to another watch. |
| Frame path, window, memory and disk | Carry at most three frame indices and a few numbers per find. No new frame queue, full-frame copy, source-thread wait or separate recording. Any extra fitting belongs on the writer and must be measured for cost under the RAM ceiling and Disk reserve. |
| Group watch, output | One recording and one notice per eligible flash as today. No change to confidence filters, group messages or stored `flash_support_N`. Cover the nightly and batch reports, event links, MANUAL and FLASH_DETECTION. |
| Settings, privacy | No new preference or personal information. |

No other checklist rows remain.

**4. What could be left out.** Start with the two display changes and the actual search measurements. Decide on a second fit only after measuring what it adds. No new detection threshold, candidate rating or separate analysis page.

### Two requested display changes

1. **Show rises only on faint flash overviews.** In the simulated watch, compare events 0001 and 0002, or 0006 and 0007. The blue rim follows the bright limb where pixels darken as the Moon moves. The overview measures changes at fixed sensor addresses over the clip. Orange means a rise and blue a fall. `EventWriter::overviewRequest()` sets the direction only when the first trigger is automatic. A faint opener leaves it unset, which shows both. Use the same rise-only direction for a faint opener, including one later joined by an automatic flash. Keep manual **Save now** and shadow behaviour. Check the strip, caption and activity counts too, since the direction affects the overview’s measurements. Leave the separate signed frame comparison alone.
2. **Open Flash evidence by default.** Today the ordinary **Open worksheet** link opens the page with the section folded. Only the `#evidence` link explicitly opens it. Set `open` on the existing `<details id="evidence">` for all new **Flash Analysis** pages. Allow folding and reopening, preserve direct links to other sections and show any reason the measurement was unavailable. The calculation already runs when the clip is written. For old pages, the existing `#evidence` link is a way to open the section without rewriting the clip. Leave previously saved pictures and pages intact.

### What the current evidence measures

**The suspicion is partly right.** The seven-frame strip uses the same check for standard, enhanced and faint candidates. It fits a Gaussian spot 3 pixels wide at half maximum (FWHM), weighting native pixels out to a radius of 6 pixels. It compares the fitted light with fluctuations in quiet frames at the same sensor position. The 17 × 17 tiles show the surroundings. The standard detector’s individual pixel threshold plays a different role.

The graph and before/after averages omit the trigger. **Neighbouring light** grades the brighter of the two immediate neighbours when alignment succeeds. The separate aperture light curve already adapts to a faint find’s fitted width. Its radius is 0.85 times that width rounded up, at least 3 pixels.

The faint search instead weights a spot of the configured width on a half-size map, follows the Moon when stabilized and scores one frame or the last three searched frames together. It learns local noise and flicker separately for those two cases. For a three-frame find the logged frame ends the window. Two contributing frames appear as “before” in the ordinary strip. One of them can even supply the neighbour rating. The existing display does not explain that overlap.

**Reproduced on the 28 December simulated watch.** Match `faint/faint.txt` and the trigger lines in `event.txt` to `neighbours.sequence` in the corresponding `flash-N.html`. The search width was 3.32 px. All ten separate faint entries used the 3 px neighbour fit. The following values are from that fit in σ, in frame order.

| Find | Search score and frames used | Fitted width | Frame −2 | Frame −1 | Logged frame | Frame +1 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 012, injected test | 9.0 on frame 2283 | 2.3 px | +0.70 | +10.89 | +10.76 | +0.36 |
| 016, near a hot pixel | 8.0 over 3 frames ending at 3462 | 2.3 px | −1.12 | +0.09 | 0.00 | +0.77 |
| 017, near a hot pixel | 7.1 over 3 frames ending at 3462 | 5.0 px | −0.78 | −0.19 | +0.96 | −1.21 |

The low readings on 016 and 017 are useful evidence of the discrepancy investigated in Feature-133. They do not demonstrate a missed celestial flash.

### Recommended evidence for a faint find

**First show what triggered it.** At the top of **Flash evidence**, show the find ID, original score, actual local threshold if recorded, search width, fitted width and one or three contributing frame numbers. Mark those tiles as a group. Keep the indication of the logged frame. Distinguish the frames used for the score from the estimated duration of the light. For example, 012 won on one frame although the injection lasted two.

- Capture the actual frame indices alongside the matched maps. A skipped search frame can be present in the clip. Never infer the inputs by subtracting two from the last frame. If they cannot be identified, show the recorded count and end frame only.
- Save the threshold applied at that place and the width used for the search with the winning score. The later shape fit can choose a different width. The rounded `light=` values in the journal use the single-frame scale. Adding them cannot recover the three-frame score. Do not reconstruct a live score from a short clip.
- For a separate find, show the facts on its own page, including in a mixed clip. For a `held` find, link the saved faint entry from the event. Only associate it with a particular analysis when the match is known. A clip may already be written when the faint search decides.

**Then test a measurement over the same area and time.** A wider box also adds noise. A simple calculation for a centred Gaussian on independent, equally noisy pixels gives the present 3 px fit about 99.5% of the matched signal-to-noise ratio at a true width of 3.32 px, 84% at 5.5 px and 72% at 7 px. These are idealized ratios from the normalized dot product of the two profiles, with the current fit cut off at 6 px. They are not recovery rates on lunar recordings.

Try a weighted fit at the original search width and position, following the Moon without choosing a new brightest pixel or trying several widths until one scores highest. Combine only the contributing frames and compare that result with quiet windows of the same length and spacing measured the same way. Use the original samples, with enough room for the fit and a background ring outside it. Check the present 7–11 px ring before using it for wide spots. Show a combined background-removed picture beside a quiet comparison on the same stretch.

Label the result **Light in the search frames**, in units of the measured local noise. Show the number of usable comparison windows. Keep the existing 2 σ and 4 σ neighbour thresholds out of this new measurement. Mark the first frames outside the search window on each side so the observer can look for additional light. A frame already in the sum cannot independently support that sum. Retain the original neighbour reading for comparison. Never bridge a gap. Missing frames, unreliable alignment, too little background or an edge can leave the extra measurement unavailable. Give the reason and keep the original score. An isolated one-frame flash remains a candidate.

### Checks before accepting the changes

- Compare faint-first, automatic-first and mixed clips of the same drifting crescent. Check the colours and the distinct marks from Feature-133. Verify manual and darkening examples in [overview tests](tests/overview_tests.cpp).
- Open ordinary, direct and batch links with and without a measurement. Check initial expansion, folding, navigation, older pages and a clip without `event.ser`. Exercise two distant finds on the same frame and a held match.
- Use [faint search tests](tests/faint_flash_tests.cpp) and the [real-clip injection comparison](docs/three-searches.md#flashes-drawn-into-real-clips). Include one-frame flashes, flashes detectable only in the three-frame sum, several widths, drift, hot pixels, skipped frames and the end of a watch. Compare known injections and quiet windows before recommending the extra fit. Verify unchanged scores, clips, filters, notices and test labels, and measure writer time, memory, skipped frames and refused saves.

### Check before the implementation of Feature-135 (28 December 2026)

**Go ahead with the two display changes and the facts of the search. Leave out the second fit.** Where the texts differ, this list counts.

**Decision of the maintainer, 28 December 2026: agreed.** The second fit, called **Light in the search frames** above, is not built.

**Showing rises only is not enough, and alone it makes some clips worse.** The overview of the five clips of the simulated watch that a faint find opened was drawn again from their saved frames, with the code as it is and with rises only:

| Find | Distance from the find to the centre of the small pictures, now | With rises only | What the line under them would say |
| --- | ---: | ---: | --- |
| 001 | 34 px | 129 px | 2 frames over 0.408 s |
| 007 | 57 px | 42 px | 1 frame, in place |
| 011 | 40 px | 315 px, on the bright edge | "moved 334 px left and 377 px down, 280 px/s" |
| 012 | 19 px | 19 px | 1 frame, in place |
| 013 | 39 px | 297 px | "moved 361 px left and 121 px down, 569 px/s" |

Nothing moved there. For a faint find the overview knows no light that the detector followed. It then joins single noisy pixels and the flickering edge of the Moon into one run. For the same reason the small pictures are 241 to 317 px wide today, and a flash 2 to 3 px wide cannot be seen in them. Automatic flashes get 32 px. The nightly report shows these pictures as the thumbnail of the clip.

**Build this:**

1. **Rises only, and the small pictures at the find.** When a faint find opens the clip and no automatic flash is its peak, take the place, the width and the lit frames from the find: one frame before, the lit frames, one frame after, at least 32 px wide. The line "Around the peak at K …" and `run_frames`, `run_seconds` and `run_moved_px` come from the same frames, with no movement. Build it together with the marks of [Feature-133](#check-before-the-implementation-of-feature-133-28-december-2026), which change the same code.
2. **Flash evidence open from the start:** the word `open` in `flash_review.html`. The direct links were tried on a copy of a page: with the section open, **Light curve**, **Lunar position** and **Measured summary** come to the same height in the window as before.
3. **Show the readings that the search already has.** `faint.txt` holds them as `light`: the reading of each frame from two before the logged one, in units of the noise of the search. Carry them with the find, each with its frame number, and print them under the seven pictures as a second line, **Faint search**, beside the reading of the 3 px spot. Find 016 then shows 4.4, 4.7 and 5.2 σ in the search, and −1.1, +0.1 and 0.0 σ in the spot. That says more than any sum. Do not add the readings up: the score over three frames has its own noise.
4. **Say above the pictures** the number of the find, its score, the width searched, the width fitted, and "one frame" or "three frames together" with their numbers. Mark these frames. If a neighbour frame is one of them, say that **Neighbouring light** is then not a second, independent sign.
5. **No threshold for the exact place.** "7 is needed, up to 8 where the ground flickers" is enough, and nothing more has to be stored.
6. **Finds that the live detection has too** (`held`) need nothing new. The report already links them to their event.

**Why no second fit now.** In this watch, ten faint finds have a page of their own. The eight of them over three frames all lie on a hot pixel or up to 3.2 px beside one. Feature-133 removes that cause. Drawn flashes of three equal frames in the same clips (538 for each row, on quiet ground) gave these middle values:

| Width and height of the flash | Brighter neighbour, 3 px spot | Three frames together, 3.32 px spot |
| --- | ---: | ---: |
| 3.32 px, 4 ADU | 2.1 σ | 3.7 σ |
| 3.32 px, 6 ADU | 3.2 σ | 5.6 σ |
| 5.5 px, 4 ADU | 3.0 σ | 5.4 σ |
| 5.5 px, 6 ADU | 4.5 σ | 8.1 σ |

The sum reads about 1.8 times as much. The search needs a score of 7, so in a steady flash that it finds over three frames the neighbour should already read near 4 σ. This last step is an estimate: the noise of the search is not exactly the noise of this fit. A second fit would add a third scale of σ to the page and little that the observer can use. Look at it again if real watches bring finds over three frames that are not on a hot pixel and whose neighbours read low.

**Order:** Feature-133 Part A, then Part B with Feature-134, then this feature. Item 1 can go with Part B.

**Also change:** "(planned)" in the line of AGENTS.md, the section **Flash evidence** of the MANUAL, which explains the numbers under the pictures, and a test with a drifting bright edge, where the small pictures must stay at the find.

**Not tried:** a faint find that an automatic flash joins later, 16 bits, and real clips.

## Ideas not yet proposed

Work that earlier features set aside. None is designed yet; each would become a numbered feature when the observer asks for it or the data shows the need.

| Idea | Raised in | Waiting for |
| --- | --- | --- |
| Watch the Moon's flashes and shadows at the same time | Feature-31 | The observer's decision ("not yet") |
| Start a session by itself: at dusk, or when the Moon rises above an altitude | Feature-32 (**Watch from dusk to dawn** removed) | The observer's interest; it would extend **Ends** |
| Binning above 1 for colour cameras (ZWO, Player One) and for QHY | Feature-10, Feature-16 | Hardware checks of the Bayer cell and the binned data |
| A GPS time reference | Feature-10, Feature-14 | A camera or receiver with GPS |
| One machine-readable clip record beside `event.txt` | [Project description](PROJECT_DESCRIPTION.md), open decisions | A decision on the format |
| Predicted ISS and satellite transits, and a transit tracker | Feature-13, Feature-5 | Review of a recorded transit before designing tracking |
| Leave out a fresh detector's first seconds when Monitoring starts without a Preview before it (on a recording, Feature-48's runs saved a clip in the first second) | Feature-48 | Whether it happens at the telescope, where Monitoring follows Preview |
| Time-lapse: automatic PNG copies of stacks (local de-warping is now Feature-96) | Feature-18 | — |
| More camera families | Project description, stage 12 | An observer with the hardware |

---

## Field validation

What each implemented feature still needs outside the tests. Grouped by the kind of session, so that one night can cover several rows. Details are in each feature's own section in [implemented features.md](implemented%20features.md).

| Session | Feature | What to check |
| --- | --- | --- |
| Camera indoors | Feature-10 | QHY camera: native layout and bits, colour orientation, getters, Stop, unplug and reconnect, sustained frame rate. ZWO: a physical unplug. |
| Camera indoors | Feature-16 | A Player One and a ToupTek camera: RAW8 and RAW16 stream, bit placement, a clip opens in Siril with the right size, depth and times, drops are reported. Needs someone who owns one. |
| Camera indoors | Feature-130 | A real camera with 6 megapixels or more at its full rate, for some minutes of Monitoring: **SDK drops** stays at zero, **Processing** stays below 75%, and the faint search skips no frames. |
| Camera indoors | Feature-25 | A slider drag in Preview reaches the camera once per pause. |
| Mount indoors | Feature-8 | Connect through the ASCOM chooser in the window; EQMOD with the observer's mount. |
| Mount indoors | Feature-32 | EQMOD stops tracking at a scheduled end and after guiding is lost; **Lock lost after** feels right for passing clouds. |
| Mount, outdoors | Feature-78, Feature-82 | A live EQMOD run: check the driver's flip prediction against a planned view, the home check with the pole hidden on the obstruction map, the drift-aware home reading after waiting several minutes at home, and the new diagnostics for a site mismatch or a mount away from home. |
| Indoors | Feature-94 | Open an exported AVI in the flash programs observers use (ALFI, LunarScan): size, orientation, frame count, and which **Grey format** each needs. Export a raw colour recording from a real camera and check its colours. |
| Moon, earthshine (multi-site) | Feature-93 | Run a real multi-site **Watch lunar flashes together (experimental)** session across separate telescopes: check host/invite/approval flow (over LAN, VPN, tunnel or forwarded port), instant solved reports with **Determine Lunar Coordinates** locked, collab_cache/ scratch holds and 4-guard recovery checks on real earthshine, and Host/Client offline reports. |
| Moon, earthshine | Feature-93 (pre-solve) | Test **Determine Lunar Coordinates** (live **Overlay** + **Local only** / **Local -> SkySolver fallback**) on live earthshine in Preview and Monitoring, confirming drift/libration tracking and clean fallback to post-clip solving if stabilization breaks. |
| Laptop | Feature-23, Feature-28 | Check the main window and Measure at 125% scaling on the observing laptop. Verify that box labels are readable. |
| Moon, earthshine | Feature-73 | Measure the unsaturated lit limb, then trace the earthshine at observing exposure. Compare the readings with the recorded frames and check the width in the flash report. |
| Moon, earthshine | Feature-5 | Auto-stretch shows earthshine detail on a 16-bit recording. |
| Moon, earthshine | Feature-8, Feature-50 | Check guiding drift against `guiding.txt` and the mount's actual movement. If the lock score decays, check whether the template refresh preserves the measured drift. |
| Moon, any phase | Feature-10 | An hour on the Moon with each camera: frame rate, drops, detector cost, candidates and write rate. |
| Moon, dark side lit by the Earth | Feature-100, Feature-104, Feature-112, Feature-113, Feature-114, Feature-115, Feature-126 | A whole Flashes watch with **Faint search (experimental)** and **Stabilize detection against drift/shake** on: how many false finds in an hour, how many frames were skipped, how many clips were saved, and whether the camera lost frames (all are in the report). Also how much disk the clips took, now that their number has no limit, and in a group how many false finds the partners had to check. |
| Moon, sunlit | Feature-99 | The report of a Moon time-lapse from another night and telescope, best with the whole disk in the picture and the Moon low at one end: does the measured change fit the calculated one, and does the scale fit the optics? |
| Moon, sunlit | Feature-85 | A whole **Shadows / crossings** watch with **Enhanced shadow detection** and **Filter out lunar edge artifacts** on: how many false triggers in an hour, and whether a predicted ISS or satellite crossing is found. |
| Moon, sunlit | Feature-96 | A Moon time-lapse with **Align tiles in each burst** on and, if the disk allows, **Also save raw SER bursts**: rebuild it with one shift per frame and compare. Then decide whether tiles are on by default for the Moon. Try exclusion zones and points placed by hand on a creeping shadow. |
| Moon, any phase | Feature-40 | Guided lunar run with rough polar alignment and real Dec backlash: verify drift compensation, backlash take-up, and no false fruitless stops. |
| Night sky | Feature-80 | Use **Only keep meteors** on independent nights with different lenses, frame rates and image scales. In each report, inspect **Filtered clips and reasons** and the kept previews of removed clips for faint continuations, edge crossings and simultaneous meteors. |
| Night sky, fixed tripod | Feature-54 | Record a raw sequence at 400–800 mm on a tripod, with a mono and a raw colour camera. Replay the same span with **Compensate for star drift** off and on (`SeleneWatchProbe star-drift INPUT OUTPUT.json` counts both), count candidates and known trails, and check lock recovery through clouds and at slow-watch exposures. Include a bright masked foreground and compare the saved frame pixels to the source. Synthetic stars on capped-camera dark frames from both cameras already gave 0 false candidates with compensation on. |
| Moon, any phase | Feature-119 | Two evenings with your own agent at the telescope: does it set up **Flashes** and a **Time-lapse** as well as you do, does guiding hold afterwards, and where did it guess or ask? Feature-118 on the same evenings: compare the simulated picture with the real one at another phase than those of 13 and 16 December. |
| Moon / planets | Feature-50 | Live telescope check of **Stabilize detection against drift/shake** on earthshine, sunlit Moon, and planetary targets (with and without guiding Feature Lock), plus Release build and desktop GUI E2E check once live observing finishes. |
