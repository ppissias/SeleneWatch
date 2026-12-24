# SeleneWatch features

Open work after the maintainer's field review on 21 December 2026. The [implementation history](implemented%20features.md) preserves the complete original sections. Append completed work there in full, including review notes, decisions and acceptance criteria.

## Contents

| Category | Feature | Remaining work |
| --- | --- | --- |
| Active development | [Feature-78 — Polar alignment and pointing to the Moon](#feature-78--polar-alignment-and-pointing-to-the-moon) | Validate the polar alignment assistant on hardware. Moon pointing remains open. |
| Known issues | [Feature-95 — Code review (22 December 2026)](#feature-95--code-review-22-december-2026) | Eleven essential fixes and 13 small ones, all agreed. Fixes 1 to 7, 9 and 10 are done, with all small ones except `H2` and `H8c`, which are left out. Fix 8 is not implemented; the limitation is accepted. Fix 11 is done. Measure `M1` and `M3` before changing them. |
| Future enhancements | [Feature-71 — Guiding on alt-azimuth mounts](#feature-71--guiding-on-alt-azimuth-mounts) | Keep the Moon in the picture on alt-azimuth mounts with small, checked GoTos of at most 2 arc-minutes. Waiting for a tester; the first step measures how precisely such a mount moves. |
| Future enhancements | [Feature-96 — Tile alignment for steadier, sharper lunar time-lapses](#feature-96--tile-alignment-for-steadier-sharper-lunar-time-lapses) | [Built](#built-parts-a-b-and-c-23-december-2026), waiting for the observer's comparison and the starting values for sharpening. [12 consolidated review points](#consolidated-review-23-december-2026) and [four decisions, one question open](#feature-96-decisions-for-the-maintainer). |
| Future enhancements | [Feature-98 — What this station is doing](#feature-98--what-this-station-is-doing) | Built: a live list of this station's tasks, a history with a filter, and the highlights of the night, in Watch together. Reports made while the connection is lost are sent when it returns. |
| Future enhancements | [Feature-100 — A search for faint flashes](#feature-100--a-search-for-faint-flashes) | Built, off by default: Monitoring also searches the whole picture for flashes too faint for the detection and lists them in the nightly report. Open: a whole night at the telescope, and candidates in Watch together. |
| Future enhancements | [Feature-101 — A Python client for group watches](#feature-101--a-python-client-for-group-watches) | Built: one Python file, with examples, for people who want to take part in Watch together with their own program. Open: a first user and a real watch. |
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

**4D.4 · Simulator assistant, 13 December 2026.** [Automatic alignment · EQMOD simulator…](MANUAL.md#try-automatic-alignment-with-eqmod-simulator) runs the checked sequence in the desktop planner. It requires the current time, an idle session, a free Guiding connection and explicit simulator setup. It shows each planned field, mount position and tracking, checks home and asks for confirmation before starting. Per-slew approval defaults on. STOP cancels pending work or aborts the simulator and checks standstill. A failed synthetic solve can be retried in place. The activity log records UTC. Closing releases only the simulator connection this run opened. No live camera, physical slew or Sync is involved.

**4D.4 simulator validation.** The installed EQMOD Simulator and off-screen assistant completed three moves with per-slew approvals and a forced retry at view 2. At 125% scaling the run took 41.2 s, including the retry. Separate tests pressed STOP and closed the window during departure. Both confirmed cancellation before the simulator connection was released. The tests used a synthetic site and synthetic star positions. The [manual](MANUAL.md#try-automatic-alignment-with-eqmod-simulator) shows the retry state. Physical movement, automatic capture from a moving rig and Moon acquisition remain unverified and unavailable. The separate Release build and all six focused suites passed (dependency rules, plate solving, horizon, polar alignment, guiding and setup turns). Full regression and desktop testing were deferred during an active observing session.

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

**Phase 3, 13 December 2026.** [Session → Manual polar alignment…](MANUAL.md#manual-polar-alignment) uses the three numbered views in the current plan. The observer confirms each settled field and makes the two RA turns. Three fresh solves in live Preview give a total polar error and separate altitude and azimuth adjustments. Refresh at the third view after moving the base. Repeat with three new solves to verify. Starting clears guide lock and calibration. The assistant checks visibility at sampled positions, timing, spacing, turns, image orientation and scale. Failed or stale results cannot guide a new adjustment. No new mount commands were added.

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
8. **Minor boundary point.** `PolarTurn` and `pointingProblem` interpret mount readings and are used by MainWindow and the alignment dialog. They live in [polar_rehearsal_dialog.cpp](src/ui/polar_rehearsal_dialog.cpp). Under [DEVELOPER.md design rule 2](DEVELOPER.md#1-principles-and-design-rules) they belong beside [polar_alignment.cpp](src/sky/polar_alignment.cpp).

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

## Feature-96 — Tile alignment for steadier, sharper lunar time-lapses

*Requested by the observer on 22 December 2026, who finds lunar time-lapses shaky, most visibly in small crops, and the stacks soft. Specification only. No code has been changed.*

[Consolidated review](#consolidated-review-23-december-2026) · [Decisions for the maintainer](#feature-96-decisions-for-the-maintainer) · [Acceptance](#feature-96-acceptance)

**Review recommendation.** Test the small crop offline first. Two findings matter even before tiles are built. [Rebuilding video can restore a rejected stack with a black border](#5-rebuilding-video-can-bring-back-a-rejected-stack-with-a-black-edge) and [the manual overstates transit coverage](#12-protect-transit-coverage-and-the-next-burst).

### Feature-96 decisions for the maintainer

The maintainer answered all five review questions on 23 December 2026. The numbers here follow those questions.

| Question | Decision | Reason and review points |
| --- | --- | --- |
| 1C. Point density | Offer both **Point spacing (px)** and **Number of points**, with one explicit precedence rule when both are specified. | Spacing sets an approximate distance and count sets a maximum. Define clearly which wins when both are set (for example, build from spacing and thin evenly to the maximum without clustering by contrast) and show how many were found and used (2). |
| 2B. Point editor | Include the full editor from the start. | The observer wants to experiment with hand-placed points around moving shadows. Excluding whole areas alone would prevent that experiment (8). |
| 3A. Stretch and skew, **Steady the crop** | Test each addition separately against tiles alone. Include each only if it improves the measured result. | A better whole-image fit can still make a small crop shake more (1, 3, 6). |
| 4A. Burst stacking and raw rebuild | **4A. Test burst alignment offline first.** | Validate burst tile stacking in a `tools/` probe on the three standalone SERs first, deliver Parts A and C, then add the rebuild action and live stacking once verified. Record the missing `crop_roi`, `lock_region`, `period` and `raw_ser` metadata in `timelapse.txt` early so future raw-SER runs are rebuild-ready (9–12). |
| 5. Transit watch | Keep the current pauses during capture and stacking. Allow both options together and explain the cost. | Longer stacking can leave less time to watch for transits even with no dropped frames (12). |

**Question 4 decision (`4A`).** In all three options considered, the observer can use Parts A and C to try different points around a moving shadow on the 114 saved stacks (which have no raw bursts). The maintainer chose **4A**:

- **4A. Test burst alignment offline first (decided).** Use a developer tool to compare ordinary and tile stacking on the same saved frames. Once verified, add the rebuild action and live stacking. Record the missing burst metadata (`crop_roi`, `lock_region`, `period`, `raw_ser`) in `timelapse.txt` early so new raw-SER sessions can be rebuilt cleanly later.
- **4B. Include the rebuild action in the first version (not chosen).** Would bring file matching, missing bursts and crop checks into the first version before the burst method is verified.
- **4C. Start with existing FITS stacks only (not chosen).** Would defer even offline validation of burst stacking.

**Additional maintainer feedback (23 December 2026):**

- **Point density precedence (1C).** Both **Point spacing (px)** and **Number of points** remain available; the design must state one clear rule for which wins when both are entered, and show when the limit applies.
- **Remove automatic shadow protection.** The maintainer decided to drop automatic cross-session shadow-drift detection. Instead, keep the per-stack neighbour consistency check for bad matches and isolated outliers, and let the observer handle advancing shadows near the terminator by drawing exclusion zones or removing points manually, with a clear note in the UI and manual. Removing cross-session shadow tracking also removes the need for a whole-session measurement pass before previewing or editing, so adding or removing a point updates the current preview immediately.
- **Reference stack selection (open question).** Today **Process time-lapse** defaults to the sharpest clear kept stack (`bestStackIndex_`, stack #43 on `20261216-184356-436`) and lets the observer pick any stack manually. Decide whether to keep that default or add a gentle preference for a sharp stack near the middle of the kept run when sharpness is close, to halve worst-case shadow, libration and scale differences.
- **Acceptance guide and late-session blur.** Treat the 20% fine-detail target on the first recording (`20261216-153828-565`) as a guide rather than a hard floor to over-tune toward. On `20261216-184356-436`, stack quality visibly drops past roughly halfway through the session (likely lower altitude and/or focus drift leaving later stacks blurrier); take that degradation into account when measuring shake, drift and acceptance.
- **Original `stacks/` stay unsharpened and untouched.** Confirmed as a strict invariant: live capture writes only unsharpened stacks (`stacks/` with `sharpeningProfile = "none"` and no capture-time sharpening option), and **Process time-lapse** never modifies `stacks/`, always writing processed outputs to separate folders.
- **Apparent lunar disc size change in reports (separate feature).** Promoted to [Feature-99](implemented%20features.md#feature-99--lunar-distance-apparent-size-and-atmospheric-flattening-in-reports).

**Starting values remain proposals.** The original plan was to enable burst tiles for the Moon after one successful real session and processing tiles after several comparisons. The review recommends starting both off. Check memory, cadence and coverage across the intended image sizes and rates before revisiting live use. Check processing on several runs including a short run and a small crop beside the terminator.

### What happens today

- **Inside a burst,** `stackBurst` moves each video frame as a whole, by one shift measured in the lunar anchor or guiding box when available on an uncropped frame. A cropped burst uses the crop.
- **Between stacks,** the capture and **Process time-lapse** fit one shift and rotation. **Auto multi-point** starts with 30 cells at 1280 × 960 (up to 120 with explicit spacing) and matches usable points, but only to fit that single transform. It does not correct tiles.
- Automatic points sit where contrast is strongest in each grid cell. On the Moon that is often the edge of a shadow. A slowly creeping shadow can stay within the 1.75 px initial tolerance.

### What was measured

Prototype scripts outside the repository, reading the observer's files from 16 December 2026 (ZWO ASI120MM Mini, 1280 × 960, 1.289″/px).

**Shake between stacks.** 114 stacks over two hours (`20261216-184356-436`), 505 places tracked in every stack. Shake is the RMS distance of a place from its own median over five neighbouring stacks.

| Alignment | Shake |
| --- | ---: |
| Saved stacks | 0.42 px |
| One new shift and rotation from all places | 0.32 px |
| Plus smooth local correction, tested on places not used for it | 0.13–0.17 px |

The last row is somewhat optimistic, because the measuring boxes of neighbouring places overlap.

**A small crop is a separate case.** In a 150 px crop inside the anchor the saved stacks shook by 0.19 px. The whole-image fit made that crop worse (0.27 px), and a shift measured in the crop gave 0.17 px.

**Slow changes.** After shift and rotation, places still moved by a median of 1.35 px from the start of the session to the end. Allowing stretch and skew left 0.22 px. The cause of the shared motion is uncertain. Only 9 of 505 places then moved by more than 1 px, nearly all in or beside shadows near the terminator.

**Sharpness inside a burst.** Three standalone recordings from the same night, using the first 450 frames (15 s) and the sharpest 25%, as the time-lapse does. Change in fine detail (about 1–2 px) against today's single shift from the anchor box:

| Recording | Whole-frame shift | Tiles every 96 px | Tiles every 32 px | Tiles every 24 px |
| --- | ---: | ---: | ---: | ---: |
| `20261216-153828-565` | +5% | +14% | +23% | +26% |
| `20261216-154430-097` | +12% | +29% | +38% | +41% |
| `20261216-184037-867` | +7% | +23% | +30% | +31% |

- Different parts of a frame moved by 2–3.5 px RMS relative to the whole. Most of the gain is reached with tiles every 32 px. A second pass added almost nothing.
- In the third recording, a whole-frame shift made the area inside the anchor 11% softer than today, while 32 px tiles made it 13% sharper.
- The observer's own multi-point stack of the third recording from another program (285 points, 150 frames) showed +20% by the same measure. It had been enlarged 1.5 times and was scaled back, which costs some fine detail, so this shows similar quality and not a ranking.
- The measure is the contrast of fine detail and can also rise with noise. The frames were the same, coarser detail rose too, and the pictures were compared by eye.
- The prototype took about 4 s for 112 frames with six threads. The program spent about 1.7 s processing a burst in the recorded session. See point 12 for the whole pause.

### Part A. Tile alignment between stacks

Add **Tile alignment (Moon)** to **Re-align** in **Process time-lapse**. **Auto multi-point** stays, renamed **Whole image, multi-point** so that the two are not confused. It works on sessions already recorded.

1. **Whole image first.** Fit a shift and, when enabled, rotation from accepted points. Compare tiles with and without slight stretch and skew offline. Include that extra fit only if it improves independent measurements. Require well-spread support in each stack.
2. **Then tiles.** Measure what movement is left at each point. Reject poor matches and points that disagree with their neighbours. Interpolate the rest into a smooth field that fades to the whole-image fit where there are no points, such as the dark side and smooth ground.
3. **Shadows handled by the observer.** Automatic cross-session shadow protection is removed (maintainer decision, 23 December 2026). Each stack aligns directly against the reference stack without a whole-session pre-scan. The per-stack neighbour check still rejects poor matches and isolated outliers, and the UI and manual clearly advise observers to draw exclusion zones over advancing terminator shadows or remove points sitting on shadow edges.
4. **Resample once.** Combine all steps into one map and interpolate the stack once. Capture already shifts the frames and can resample the combined stack again to align it to the session reference.
5. **Steady crop.** Test **Steady the crop** separately. Include it only if removing the shared shift left after tile correction makes the crop measurably steadier. Report when there are too few usable points.
6. **Show the result.** Report the shake before and after in pixels, for the frame and the crop, measured on points held back from the correction. Name the stacks that could not be aligned well.

The files in `stacks/` are never changed.

### Part B. Tile alignment inside each burst

- `stackBurst` gains the same measuring and smoothing steps: one shift for the whole frame, then tiles against the mean of the sharpest frames, then one interpolation per frame. The code is shared with Part A.
- In the **Time-lapse** panel, **Align tiles in each burst** applies to the Moon preset. The start value is an open decision.
- **Also watch for transits** stays available with burst tiles. Explain beside the control and in the manual, “Transit watching pauses during burst capture and stacking. Aligning tiles can take longer and leave less time to watch for transits.”
- **Capture comes first.** Tile stacking runs on the existing time-lapse worker, within its memory budget. If a burst cannot be finished before the next one, that burst uses the single shift, and this is recorded and shown. No frame is dropped for it.
- **Rebuild stacks from raw SER** in **Process time-lapse** would use all the frames kept by **Also save raw SER bursts** and write new stacks to a separate folder. For example, if capture kept 113 of 450 frames, all 113 go into the rebuild. The other 337 are unavailable. Keep the original raw files and FITS stacks unchanged.
- A bird, aircraft or satellite in a burst must not bend the ground. The neighbour check rejects its points, and the existing sigma clipping still applies.

### Part C. Alignment points

These controls serve both **Whole image, multi-point** and **Tile alignment**.

- Offer **Point spacing (px)** and **Number of points** alongside **Auto**. Spacing requests an approximate distance and count requests a maximum of up to 2,000. Show how many points were found and how many could be used. Bound the search for dense grids while preserving existing whole-image results.
- **Rectangle size** stays. The whole square is matched, so near a crater a smaller one keeps the shadow out.
- **Edit points** on the **Before** preview: click to add, click a point to remove it, **Undo**, **Clear all** and **Back to automatic**. There is no limit on manual points below the total. A point stays exactly where it is placed.
- Points with too little detail to match (or that fail matching / neighbour checks on the previewed stack) are marked, and hovering over a point gives the reason.
- **Several exclusion zones,** each removable. No point's square may overlap one, including a point placed by hand.
- **No silent fallback with manual points.** Today the whole-image starting shift can include an excluded shadow even when the subsequent refinement masks it. With edited points, that stack keeps its existing alignment and is listed.
- Points belong to the reference stack. Changing the reference asks before clearing them.
- The points, zones and settings are saved with the result and can be loaded again.

### Records

- `timelapse.txt` and the FITS header name the burst alignment used, the number of points used and any fallback.
- The processed folder records the method, reference, points, zones, accepted/rejected counts, and shake before and after.

### Limits

- Moon only. A planet turns under its features, and a fixed camera has nothing to align.
- Measured with one small mono camera at one image scale. Auto tile and rectangle sizes for other scales, colour cameras and larger sensors need their own checks. Points are measured on luminance and applied to all channels.
- Better alignment cannot recover detail that seeing blurred within a single exposure.
- The sharpening controls stay as they are. Their starting values are reviewed after Part B, because sharper stacks need less sharpening.

### Feature-96 acceptance

- **Synthetic:** a lunar picture with known shift, rotation, stretch and smooth local distortion is recovered to within 0.1 px RMS where there is detail. Undistorted input is left unchanged to within 0.05 px. Dark and featureless areas are not bent.
- **Shadows:** on synthetic frames with a creeping shadow, removing points on the shadow edge (or covering it with an exclusion zone) keeps the ground beside it still to within 0.1 px while the shadow keeps its own movement; single isolated bad matches are still rejected by the per-stack neighbour check.
- **Session `20261216-184356-436`:** shake on held-back points is at most 0.2 px (0.42 px today). A small crop is no shakier than its saved stacks, and must be steadier with **Steady the crop** for that control to be included. Excluding or removing points on creeping shadow edges lets the shadow keep its slow movement. Take into account that stacks past roughly halfway through this session become noticeably blurrier (lower altitude and/or focus drift).
- **The three recordings:** around 20% more fine detail than today's method on each (treat 20% on the first recording `20261216-153828-565` as a guide rather than a hard floor to over-tune toward), no loss inside the anchor, and no visible seams, doubled edges or bent limb.
- **Capture:** a one-hour run at 1280 × 960 with the transit watch on loses no frames to tile stacking. A forced overload falls back, is recorded, and loses none either. Verify that both controls remain available together, the warning is visible and the recorded pauses cover capture and stacking. Compare time actually watched with burst tiles off and on.
- **Points:** adding, removing, undo, zones, a changed reference, saving and loading work, and too few manual points never fall back to the whole image. Test both density controls and compare automatic points with a saved manual selection on stable terrain beside a moving shadow.
- Whole image, multi-point with unchanged settings gives the same result as before.
- The observer compares old and new animations of this session, whole frame and small crop, side by side.

### Consolidated review (23 December 2026)

**Start with the offline comparison.** A better fit across the Moon made the small crop shakier in the prototype. There is no measurement yet of the crop after tiles alone. A separate crop correction, stretch and skew, and live stacking each need their own evidence.

This is a review of a proposal and the existing time-lapse code at `be83fc7`. The two earlier reviews are preserved together in `git show 88b9276:features.md` (inline review `e938826` and second review `88b9276`). The table maps both to one list, in suggested work order. Paths below start at `src/` unless stated otherwise.

| Area | Work | Earlier review topics and second review IDs |
| --- | --- | --- |
| Measurements | 1. Establish comparable results | Prototype, crop, timing, shake and detail tests |
| Alignment | 2. Choose points · 3. Protect moving shadows | Part C density and search, Part A whole image and drift, original decisions 3–4, 3.1 and 1.4 |
| Exports | 4. Track coverage · 5. Reopen a result · 6. Steady a crop | Part A borders and crop, records, 1.1 and 1.3. Reopen test is new |
| Process time-lapse | 7. Share the session measurement · 8. Edit on the reference | Part A first pass, Part C editing and fallback, 1.2 and 3.2 |
| Bursts | 9. Rebuild the right frames · 10. Protect the ground · 11. Bound memory and work | Part B, records, offline before live, 2.2 and 2.1 |
| Observing | 12. Protect transit coverage and the next burst | Capture acceptance, original defaults 1–2 and 2.1. Manual discrepancy is new |

**Checks made for this review.** Ran the current point selector on all 114 original FITS stacks, checked the capture and transit logs and the first 450 frame times in each standalone SER, and ran two synthetic checks against the existing Release core. Twelve selected cases in `tests/timelapse_tests.cpp` passed, covering existing alignment, clipping, cropping, quality filtering, reopening, raw SER, memory and scheduling. These tests do not exercise proposed tiles. The checks did not include live capture, desktop interaction or independent reproduction of the prototype’s image gains.

#### Measurements

##### 1. Use the same ground and the same frames for each comparison

- **When it happens.** Every comparison with the prototype, particularly a dense grid, a small crop or the first recording, whose reported gain at 32 px is only three percentage points above the target.
- **What happens.** Overlapping boxes can reward the fit for matching its own pixels. The five-stack median hides slow drift. Losing difficult matches or increasing noise can also improve the headline numbers. Comparing different frame selections confuses alignment with sharpness selection.
- **How to reproduce it.** Checked the logs and SER trailers. The first 450 frames span 15.009–15.010 s. At 25% the code rounds up to 113, whereas the prototype timing used 112. Of the 114 actual bursts, 84 kept 113 of 449 and 30 kept 112 of 448 (`timelapse/timelapse_session.cpp:277–287,463–482`). The reported gains above remain unverified.
- **Fix.** In a `tools/` probe freeze frame indices, anchor, exact prototype crop, reference choice and detail formula. Run the fixed comparison and timed replay separately. Before any fit, reserve spatially separate patches that share no pixels with fitting patches, including for crop correction. Keep final test patches separate from those used to choose the method. Compare the same unsharpened terrain and stacks, give failed matches and coverage beside RMS, measure first-to-last drift, check smooth-area noise and inspect the animations. Say when a crop cannot be scored independently. Keep the original acceptance targets above.

#### Alignment across the Moon

##### 2. Show what the grid covers and bound the cost of fitting it

- **When it happens.** Common when asking for dense points on a small crop, changing image size or working near the terminator.
- **What happens.** A smaller requested spacing can produce fewer points. A count cannot specify their distance or guarantee usable terrain. Simply raising the cap makes rotation fitting expensive. At 2,000 matches there are 1,999,000 possible pairs, each surviving pair scored against all matches.
- **How to reproduce it.** Reproduced at 1280 × 960 with each stack as reference and no exclusion. Auto starts with 6 × 5 cells and found 13–17 candidates (median 15). With automatic squares, 32 px spacing gave 10 × 11 cells and median 55 candidates, versus 13 × 9 and 59 at 96 px. These are candidates before matching. Read `timelapse/stack_processor.cpp:1345–1386,1525–1625` for the cap and search.
- **Fix.** Offer both controls, label the count as a maximum and specify burst spacing separately. Show found and accepted counts and positions. For dense grids test a repeatable, limited sample of well-separated pairs, time both rotation settings and keep the original grid and search order for unchanged whole-image settings.
- **Simpler option declined (1C).** Keep **Point spacing (px)** and **Rectangle size**, with Auto and a separate tile limit of 2,000. Show when the limit changes the grid. The observer loses direct count entry. Both tile passes can use one spacing convention. There is no old spacing field to migrate. The dialog resets it on open and passes it separately from the profile (`ui/resharpen_dialog.cpp:2119–2125,3628–3635`, `timelapse/timelapse_settings.cpp:540–555`).

##### 3. Keep moving shadows out of both fits *(simplified on 23 December 2026: automatic shadow protection removed)*

- **Decision.** Automatic cross-session shadow-drift detection and two-pass session refitting are removed. Observers exclude advancing terminator shadows with exclusion zones or manual point removal, and the UI and manual explain this clearly.
- **Still applies.** Keep the per-stack neighbour check for isolated outliers, fade local shifts to the whole-image fit where support ends, allow bounded stretch and skew only with well-spread support and independent improvement (3A), and respect **Correct rotation** in the combined correction.
- **Simpler option.** Compare shift and optional rotation plus tiles with the same method plus stretch and skew in the Step 1 probe. Keeping the former avoids a second global model.

#### Exports and saved results

##### 4. Keep invalid borders out of matching and cropping

- **When it happens.** Shifted stacks are routine. The special case of more than 35% non-positive pixels needs clipped blacks or other zero-filled areas. A dark sky alone does not establish it.
- **What happens.** Existing margins can be marked usable. Replicated burst edges can even be nonzero. A matching square or interpolation can then cross an artificial edge. Capture intersects a burst rectangle with a transformed rectangle without moving the first into the second's coordinates. Export can substitute the full frame for an empty intersection.
- **How to reproduce it.** Reproduced in `fitsValidOverlapRect` on a positive 100 × 100 image zeroed in row order. At 3,500 zeros the valid rectangle began at row 39. At 3,501 it included all 100 rows. The maximum in the 114 mono stacks was only 5.86%. The other paths were found by inspection (`timelapse/stack_processor.cpp:597–601,750–762,826–839,1266–1280,1320–1385`, `timelapse/timelapse_session.cpp:827–845`, `timelapse/video_exporter.cpp:697–740`).
- **Fix.** Carry actual burst coverage through the same map as the pixels, including interpolation support. Check entire matching squares in both images. Save per-stack coverage, include the reference if kept, intersect only kept stacks and report missing or empty coverage when valid overlap is requested. Test a rotated dark field, a displaced edge and no common area. For older files, use available geometry conservatively. `ALIGNDX`, `ALIGNDY` and `ALIGNROT` describe one session transform, insufficient to recover burst edges or previous local warps (`timelapse/fits_io.cpp:266–273`).
- **Simpler option.** Save a conservative valid rectangle per stack. It may trim usable corners but avoids saving dense masks. Flag uncertain legacy borders.

##### 5. Rebuilding video can bring back a rejected stack with a black edge

- **When it happens.** An observer manually drops a poorly aligned stack, exports, then reopens the processed folder to change the video. Changing the quality cut can also bring a stack back.
- **What happens.** All sharpened FITS files remain available. On reopening, manual choices reset but the saved overlap still describes the earlier selection. A newly included frame can show a black strip even with **Crop to valid overlap** on.
- **How to reproduce it.** Reproduced through the processing and rebuild functions. Make three identical 256 × 256 mono stacks with random values from 0.2 to 0.65. Shift the third 32 px horizontally with wraparound and manually drop it. Use the first as reference, Auto multi-point without rotation, sharpening off and linear SER. The first export had two 256 × 256 frames. Reloading the profile and rebuilding without overrides exported three, with 8,192 zero pixels in the last frame. Fresh alignment of all three gave 220 × 256 with no zeros in the last frame. See `ui/resharpen_dialog.cpp:2096–2114,2175`, `timelapse/video_exporter.cpp:353–386,553–582,689–745`.
- **Fix.** Save the stack identities, manual choices and coverage used for each result. Restore those choices on reopen. Recompute overlap if the included set changes and require fresh measurement if the tile solution depends on that set. Test both a manual drop and a changed threshold.
- **Simpler option.** Limit video-only rebuild to the original selection where coverage cannot be recalculated. Changing that selection requires processing the originals again, but the saved crop stays valid.

##### 6. Measure crop shake after tiles before adding a separate shift

- **When it happens.** A small crop is the reported problem. A cropped GIF alongside an uncropped MP4 is a normal export with **GIF only** selected.
- **What happens.** The prototype compared saved, whole-image and crop-only shifts (0.19, 0.27 and 0.17 px). It did not measure a crop after tiles. Moving the shared sharpened image would move other outputs. Interpolating it again just for the GIF risks softening it.
- **How to reproduce it.** Used a separate 150 × 150 square at zero-based (542, 307) centred in the recorded anchor. Auto put zero centres inside on 38 references and one on 76. No automatic square fit fully inside. With both controls at 32 px, two squares fit on every reference. That does not prove a good match or independent measurement. The shared export path is in `timelapse/video_exporter.cpp:436–485,702–756` and `timelapse/timelapse_settings.h:209–222`.
- **Fix.** Test a denser crop grid. Measure tiles alone, then remove only the shared shift left in the crop. If useful, combine it with the sampling map for that output, check coverage and sample the padded crop from the unsharpened source before sharpening. Compare tone and edges and verify unchanged full-frame MP4, SER and FITS alongside the GIF.
- **Simpler option.** Omit **Steady the crop** if it adds no measurable improvement over tiles alone (3A). The observer loses the separate local adjustment. All formats can share one aligned and sharpened image.

#### Process time-lapse

##### 7. Keep preview, export and the saved record consistent *(simplified on 23 December 2026: no whole-session pre-scan)*

- **Decision.** With automatic shadow protection removed, each stack aligns directly against the reference stack. Adding or removing points updates the currently previewed stack immediately without scanning the whole session.
- **Still applies.** Keep single-pair tile preview responsive (avoid stalling the window on dense grids), avoid re-running alignment a second time during export just to compute unsharpened brightness levels (`timelapse/video_exporter.cpp:708–756`), and record source and reference identities, dimensions, settings, points, zones, version, coverage, before/after shake and failures cleanly on disk. Keep processing choices separate from capture and check reload against the actual inputs.

##### 8. Draw zones and edit points on the intended terrain

- **When it happens.** An observer steps away from the reference to inspect a shadow, draws a zone or later changes the reference. This already matters with one zone.
- **What happens.** **Before** can show another stack. The dialog saves the drawn coordinates directly and the selector interprets them on the reference. A late automatic reference choice can also move the ground under a zone. Few matches can lead to a whole-image estimate. The fallback masks a zone in its refinement but the initial shift still sees it.
- **How to reproduce it.** Found by inspection. Choose a shifted stack, draw a tight zone around a known crater, then return to the reference. Check which square is excluded and repeat during automatic reference selection (`ui/resharpen_dialog.cpp:1459–1502,1915–1934,2704–2715`, `timelapse/stack_processor.cpp:1000–1035,1320–1332,1437–1467`).
- **Fix.** Show and pin the reference for edits. Confirm before clearing reference-bound choices. Recheck whole squares against every zone on resize and reload. Keep editing and validation testable outside the window. Preserve exact positions, undo, **Clear all** as an empty selection and **Back to automatic** as a separate state. With insufficient manual matches, retain the saved alignment and list the stack. Show rejection reasons.
- **Simpler option declined (2B).** Automatic points with removable zones would avoid the editor and undo history. They would also prevent the observer from placing individual points beside moving shadows.

#### Burst stacking and raw recordings

##### 9. Rebuild the correct period with the original kept frames and crop

- **When it happens.** Every raw rebuild uses preselected frames. A skipped period, failed write or **Crop around locked feature** makes reconstruction harder.
- **What happens.** Applying 25% twice reduces 113 frames to 29. FITS numbers count completed stacks while raw SER numbers count scheduled periods. A raw write can fail independently. SER contains full frames and the log omits the effective crop and guiding box. Even with the right file the wrong area may determine the sharpest reference.
- **How to reproduce it.** Found by inspection of `timelapse/timelapse_session.cpp:102–113,290–304,463–482,783–819,897–902,973–1007,1092–1135` and `timelapse/stack_processor.cpp:430–484`. In a raw-enabled test skip period 5 (counting from one). FITS 0005 can then belong to SER 0006. Repeat with a missing SER, a partial file and an odd-origin Bayer crop. The 114-stack session has no raw folder.
- **Fix.** Record the actual crop, lock, quality and alignment regions, period, associated file and write outcome. Use all saved frames, ranking again only for the reference. Check frame counts, layout and times. Both filenames use the same window stamp, which can help match older files uniquely. It can be a recording time for undated sources and the first kept frame can be later than window start. Preserve source times, unknowns and gaps. Report ambiguous matches or missing geometry. Never silently substitute a different crop, renumber across gaps or rewrite originals. Compare offline and live stacks from identical kept frames.
- **Simpler option.** Validate in the probe first and initially offer the dialog action only for runs carrying enough metadata. Older runs need the tool and may support only an explicitly labelled full-frame experiment. This avoids guessed matches in the window.

##### 10. Prevent a moving object from bending the ground

- **When it happens.** Occasional birds or aircraft cross several neighbours during a lunar burst. They may also appear in the sharp frames used as the reference.
- **What happens.** Neighbours can agree on the object. A bad reference can move the ground in other frames. Clipping pixel values later cannot undo the displacement and is disabled below six kept frames.
- **How to reproduce it.** Design risk from `timelapse/stack_processor.cpp:608–641,686–732`. Move a synthetic silhouette across adjacent squares, including the reference subset. Compare five, six and 113 kept frames. Check stationary ground before and after the crossing.
- **Fix.** Check suspect matches against unaffected terrain and other times, including while building the reference. Fall back to the supported whole-frame shift where local motion is uncertain. Use one luminance correction for all channels.
- **Simpler option.** Use single-shift stacking for an entire suspect burst. It loses local sharpness there and avoids trying to reconstruct motion under an obstruction.

##### 11. Limit working memory and count each interpolation correctly

- **When it happens.** Ordinary bursts of at least six kept frames, particularly large colour images.
- **What happens.** The mean and clipping passes each decode and warp the originals. That repeats work without resampling the first pass's output. Later stacks can then undergo a second geometric interpolation at capture. OpenCV working images sit outside the burst byte reservation. Storing two full float maps for each of 113 mono 1280 × 960 frames alone would add 1.03 GiB.
- **How to reproduce it.** Code and size calculation, without a measured tile slowdown (`timelapse/stack_processor.cpp:165–206,643–710`, `timelapse/timelapse_session.cpp:159–182,805–845`). Measure peak working memory, total wall time and final saved detail at the original size, then on larger mono and Bayer inputs. Force a low budget.
- **Fix.** Check and reserve working space before starting. Keep compact shifts and reuse map storage. Test holding a band of aligned samples across frames for both mean and clipping, with interpolation and colour margins. Compare with two passes using identical maps and original pixels. Test combining the session transform with burst sampling only if a preliminary stack can establish that transform. Verify seams, clipping and saved detail.
- **Simpler option.** Keep the two passes and existing capture registration if they meet time, memory and quality limits. More computation and a later interpolation remain, but there is no band boundary handling or extra reference-building stage.

#### Observing

##### 12. Protect transit coverage and the next burst

- **When it happens.** Every burst with **Also watch for transits**. Slow stacking, raw writes or a burst delayed by a transit leave less time before the next period.
- **What happens.** The manual says watching continues while stacking (`MANUAL.md:614` at the repository root). The panel and code pause it. A crossing can be missed with zero camera drops. Each extra second of pause per 60 s period costs a minute of coverage per hour. A busy worker at the next period with transit watching enabled can already cause a skip.
- **How to reproduce it.** Checked all 114 periods and corresponding pause/resume pairs. Median processing was 1.6895 s, median pause 16.715 s including the 15 s burst, with zero skipped periods. The prototype's four seconds cover different work. See `ui/timelapse_panel.cpp:152,556–557`, `session/session.cpp:1422–1449,1635–1636` and `timelapse/timelapse_session.cpp:331–339,401–433,783–805,936–960`.
- **Fix.** Keep the existing pause. Correct the manual and warn that burst tiles can reduce transit watching time. Before starting tiles and during matching, reserve enough time for ordinary stacking, registration and writing. Reuse measured shifts on early fallback. Show and record requested and actual methods, counts, timing and reasons per period in the log and relevant FITS fields. Compare identical one-hour runs with and without tiles, raw saving on and off, and forced overload. Count drops, memory refusals, skipped periods and seconds actually watched separately.
- **Alternative declined (5).** Forcing single-shift stacking whenever transit watch is on would avoid extra processing during the pause. The observer wants to retain the choice to use both.

#### Cases checked and left out

- Independent colour-channel shifts are outside the proposed luminance measurement. No need for three alignment solutions has been shown.
- Squares below 8 px and more than 2,000 manual points fall outside the existing square minimum and proposed point limit respectively (`timelapse/stack_processor.cpp:1302–1307`).
- A guaranteed loss of 0.1–0.2 px without stretch and skew, a doubling of processing time and a failure on every crescent have no supporting measurements. Use checks 3, 4 and 11.

#### Suggested order of work

1. Reproduce the benchmarks with the application's own code and known synthetic distortions. Compare the simpler alternatives for the global fit, crop and burst processing. Check the current export and manual findings independently of tile development.
2. Build the shared matching and coverage steps, then Part A with direct stack-to-reference alignment and consistent preview, export and reload (no whole-session pre-scan).
3. Include Part C in the first version. Test both density controls and the full manual editor around moving shadows.
4. Follow the choice for question 4 once decided. For Part B, record the missing burst information, compare rebuilt and live stacks, time the full pauses and force overload before revisiting either default.
5. Review sharpening starting values on the new stacks with the observer.

### Built: Parts A, B and C (23 December 2026)

Steps 1 to 4 of the order above are done. What is left is the observer's own comparison and the starting values for sharpening.

**Measured with the program's own code** (`SeleneWatchProbe tile-stacks` and `tile-burst`). Shake is the RMS distance of a place from its own median over five stacks, at places whose squares share no pixels with the points used for the correction.

Session `20261216-184356-436`, 114 stacks, reference 43:

| Method | Shake, px | 90% of places below | Slow drift, 90% below | Shake in the 150 px crop |
| --- | ---: | ---: | ---: | ---: |
| Stacks as saved | 0.44 | 0.59 | 3.2 | 0.17 |
| **Whole image, multi-point** | 0.37 | 0.48 | 2.9 | 0.34 |
| Tiles every 32 px, without stretch and skew | 0.19 | 0.28 | 1.0 | 0.14 |
| Tiles every 32 px, with stretch and skew | 0.19 | 0.30 | 0.5 | 0.14 |
| **Tile alignment** as built: every 24 px, square 40 px | 0.18 | 0.26 | 0.5 | 0.12 |

- **Process time-lapse** itself reports 0.45 px before and 0.18 px after, at 25 places. All 114 stacks were aligned, with at least 583 of 946 points used in each, and the run took about 20 s with mild sharpening and a SER export.
- **Whole image, multi-point** gives the same numbers as before the change (0.374, crop 0.339).
- Squares of 32 px instead of 40 px were not better on the stacks (0.19 px), and points every 64 px were worse than the saved stacks (0.52 px and more). In the bursts, points every 16 px were only slightly better than every 24 px.

Bursts, first 450 frames, sharpest 25%, gain in fine detail against today's shift from the anchor box, with the program's own burst code:

| Recording | Whole-frame shift | Tiles every 24 px | Inside the anchor box |
| --- | ---: | ---: | ---: |
| `20261216-153828-565` | +5% | +30% | +30% |
| `20261216-154430-097` | +6% | +37% | +17% |
| `20261216-184037-867` | +9% | +36% | +11% |

Noise fell in all three. The usable area is within a few pixels of today's. No seams, doubled edges or bent limb were seen in the first and the third stack, compared side by side with today's.

**Decided by these measurements:**

- **Stretch and skew: included (3A).** They cut the slow drift from 1.0 to 0.5 px and leave the shake as it is. They are fitted only with at least 20 well-spread points and limited to 2%.
- **Steady the crop: left out (3A).** After tiles the crop is steadier than its saved stacks (0.12 against 0.17 px). Removing the shared shift as well gave 0.11 px. A gain of 0.01 px at four places is not a measurable one.
- **Correct rotation** is not shown for tiles, which always follow rotation.
- **Automatic points** stand on an even grid over the lit ground and do not look for contrast. On this session the grid leaves out most of the dim strip beside the terminator, where shadows creep.
- **Precedence of the two density controls (1C).** Points are never closer than the spacing and never more than the number. If the spacing gives too many, it is widened evenly until they fit. With only a number, the spacing follows from it.

**Part B as built:**

- `stackBurst` measures every kept frame against the mean of the sharpest quarter, taken without the darkest and brightest value of every pixel, so that a bird leaves no ghost in it. The mean and the clipping pass then read the original pixels through one map per frame. Starting from the anchor's shift was as good as starting from a whole-frame shift, so a burst that gives up tiles is exactly today's stack.
- The movement that all frames share at a place is taken out. It is the bending of the reference itself, and the stack gets the average shape of the burst.
- **A bird** (point 10): its squares look unlike the same squares in the other frames. They and the squares around them take no part. A dark bird crossing still ground in every frame moved that ground by at most 0.02 px with 5, 6 and 113 frames. A frame with fewer than half of its points usable keeps one shift.
- **Time and memory** (points 11 and 12): the working memory is reserved from the session's budget. Before every frame the worker checks that it will be free for the next burst, with a fifth of the time to spare. Otherwise the burst keeps one shift per frame, and the panel and the log say why.
- **Rebuild stacks from raw SER** (point 9) uses all saved frames, the areas in `timelapse.txt` and the times of the saved stacks, and writes a new session folder. Missing or incomplete recordings are left out and listed. Sessions without the new records are refused. Rebuilt and live stacks were identical in every pixel, for a synthetic session with one shift per frame, a skipped period and a colour crop with an odd corner, and for four real bursts with tiles.

**Capture with the transit watch on**, a 1280 × 960 recording played forward and back at its own speed (`SeleneWatchProbe tile-capture`), a burst of 15 s every 60 s:

| | One shift per frame, 8 minutes | Tiles, 60 minutes |
| --- | ---: | ---: |
| Frames received | 14,266 (29.7 a second) | 107,691 (29.9 a second) |
| Frames in each burst | 448 or 449 | 448 or 449 |
| Bursts stacked | 8 | 57, all with tiles |
| Processing, median and longest | 1.9 s, 2.1 s | 5.1 s, 5.9 s |
| Pause of the transit watch, median | 17.0 s | 20.1 s |

- So tiles cost the transit watch about 3 s in every minute, or 3 minutes in an hour.
- In the hour, three bursts were skipped because a crossing clip was still being saved when they were due. That is the existing rule and not the stacking. The clips came just as often without tiles; they were not examined further.
- **Forced overload**, a burst every 20 s: all 10 bursts kept one shift per frame, said so, and none was skipped.
- Not measured: a run at a real telescope, raw saving on and off over an hour, and larger pictures.

**Open for the maintainer:** which stack is the reference by default. It is still the sharpest clear stack, which was number 43 of 114 here, near the middle.

**Review points settled:** 1 (offline comparison), 2 (both density controls, bounded search), 4 (valid area carried from the burst into the FITS header and through every step), 5 (a rebuilt video keeps the choices made by hand and has no black edge), 6 (crop), 7 (one set of choices for preview, export and record), 8 (zones and points only on the reference, asked before clearing), and from 9 the records: `crop_roi`, `lock_region`, `period` and `raw_ser` in `timelapse.txt`. Part B settled the rest of 9, and 10, 11 and 12; the manual no longer says that the transit watch continues while stacking.

**Limits found:**

- Where the picture is bent strongly within a few squares, part of the movement stays: about 0.08 px for a bend of 0.7 px RMS, and 0.11 px for one of 1.2 px.
- The interpolation (Lanczos, also used by the earlier methods) places detail up to about 0.05 px off by itself.
- An export crop of 150 px holds too few separate places to report its shake. The program says so.

**Still to do:** the starting values of the sharpening are reviewed with the observer, because sharper stacks need less. The observer compares old and new animations of this session, whole frame and small crop, and tries zones and hand-placed points on its creeping shadows.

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
- It is off by default: **List possible faint flashes in the report (experimental)** in the Flashes watch.
- Later, not now: when two stations of a group have a faint find at the same second and the same place on the Moon, show it as a candidate.

### How it works

- `FaintFlashSearch` (detection) works on pictures of half the size. It learns each place's brightness and noise, and looks for spots as wide as a point of light, on one frame and in the sum of three. A spot needs a score of 8.
- About a second later it decides. Too sharp (a particle), irregular (a track), moving in a line (a satellite) and lasting or flickering (a star, bright ground) are counted but not listed.
- `FaintFlashWatch` (session) runs it on a thread of its own at low priority. A camera never waits for it: when four frames are waiting, the next is skipped and counted. A recording does wait, so all its frames are searched.
- Each find gets a line in `faint/faint.txt`, a small SER of the raw frames around it, and a picture of seven frames. At most 200 finds of a watch get files.
- Mono cameras only.

### What was measured

On the 167 clips of two real watches (19 minutes), 2 possible finds were left, both most likely flicker of bright ground. Of flashes drawn into those clips, 9 of 10 were listed from a height of 16 brightness steps. The live detection with the settings of those nights needed about 50 to 60. One frame takes about 6 ms. The full table and its limits are in the [measurement](docs/fainter-live-detection.md#the-search-in-the-program-feature-100).

### Still open

- A whole night at the telescope with the search on: false finds per hour, skipped frames, and whether the live detection's time stays the same.
- The candidates in Watch together (see above).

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
| Moon, dark side lit by the Earth | Feature-100 | A whole Flashes watch with **List possible faint flashes in the report (experimental)** on: how many false finds in an hour, and how many frames were skipped (both are in the report). |
| Moon, sunlit | Feature-99 | The report of a Moon time-lapse from another night and telescope, best with the whole disk in the picture and the Moon low at one end: does the measured change fit the calculated one, and does the scale fit the optics? |
| Moon, sunlit | Feature-85 | A whole **Shadows / crossings** watch with **Enhanced shadow detection** and **Filter out lunar edge artifacts** on: how many false triggers in an hour, and whether a predicted ISS or satellite crossing is found. |
| Moon, any phase | Feature-40 | Guided lunar run with rough polar alignment and real Dec backlash: verify drift compensation, backlash take-up, and no false fruitless stops. |
| Night sky | Feature-80 | Use **Only keep meteors** on independent nights with different lenses, frame rates and image scales. In each report, inspect **Filtered clips and reasons** and the kept previews of removed clips for faint continuations, edge crossings and simultaneous meteors. |
| Night sky, fixed tripod | Feature-54 | Record a raw sequence at 400–800 mm on a tripod, with a mono and a raw colour camera. Replay the same span with **Compensate for star drift** off and on (`SeleneWatchProbe star-drift INPUT OUTPUT.json` counts both), count candidates and known trails, and check lock recovery through clouds and at slow-watch exposures. Include a bright masked foreground and compare the saved frame pixels to the source. Synthetic stars on capped-camera dark frames from both cameras already gave 0 false candidates with compensation on. |
| Moon / planets | Feature-50 | Live telescope check of **Stabilize detection against drift/shake** on earthshine, sunlit Moon, and planetary targets (with and without guiding Feature Lock), plus Release build and desktop GUI E2E check once live observing finishes. |
