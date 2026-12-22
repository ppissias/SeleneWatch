# SeleneWatch features

Open work after the maintainer's field review on 21 December 2026. The [implementation history](implemented%20features.md) preserves the complete original sections. Append completed work there in full, including review notes, decisions and acceptance criteria.

## Contents

| Category | Feature | Remaining work |
| --- | --- | --- |
| Active development | [Feature-78 — Polar alignment and pointing to the Moon](#feature-78--polar-alignment-and-pointing-to-the-moon) | Validate the polar alignment assistant on hardware. Moon pointing remains open. |
| Known issues | [Feature-27 — Sensitivity trace and capture status](#feature-27--sensitivity-trace-and-capture-status) | Explain the peak trace and distinguish automatic clips from continuous recording. |
| Known issues | [Feature-85 — Shadows and guiding reports](#feature-85--moon--sun-shadows-watch-frame-edge-artifacts-the-weak-motion-pass-and-two-report-fixes) | Address false shadow triggers, guiding statistics and report details. |
| Future enhancements | [Feature-71 — Guiding on alt-azimuth mounts](#feature-71--guiding-on-alt-azimuth-mounts) | Design guiding for alt-azimuth mounts and field rotation. |
| Future enhancements | [Feature-93 — Watch lunar flashes together](#feature-93--watch-lunar-flashes-together) | Review the private flash collaboration protocol with other observers. |
| Future enhancements | [Feature-94 — Export a SER recording to uncompressed AVI](#feature-94--export-a-ser-recording-to-uncompressed-avi) | Proposed; decide the open questions before implementation. |
| Future enhancements | [Ideas not yet proposed](#ideas-not-yet-proposed) | Suggestions awaiting data, hardware or a decision. |
| Field validation | [Remaining field checks](#field-validation) | Observations and hardware checks still requested. |

<a id="feature-69--earthshine-guiding-stabilisation-and-glare-edge-protection-with-an-overexposed-sunlit-limb"></a>

[Field review decisions](implemented%20features.md#tracker-review--21-december-2026) cover nightly review in Feature-27 and closure of Features 66, 69, 76 and 84. See also the [closed field checks](implemented%20features.md#field-checks-closed--21-december-2026) and [deferred Feature-66 items](implemented%20features.md#maintainer-feedback-and-updated-behavior) on incomplete writes, test marks and recursive directory links.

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

## Feature-27 — Sensitivity trace and capture status

**Two UI changes remain.** Nightly review is implemented and field follow-up closed on 21 December 2026. [Original proposal and nightly review](implemented%20features.md#feature-27--detector-tuning-capture-status-and-nightly-review)

### 1. Explain what the sensitivity trace measures

Correct the [slider help](src/ui/detection_panel.cpp) and trace label. The ten-second trace shows the strongest pixel change in noise units. A single pixel can cross K while the patch or confirmation checks reject it. Point observers to **Would trigger** for the detector's decision and a marked test flash to check recovery.

### 2. Say what is being saved

An observer can press **Record** in Preview and see “capture OFF” above a running recording readout. Name the two activities explicitly. For example, while a SER is being written in Preview, show **Automatic event clips off · Continuous recording on**. In Monitoring, show whether automatic clips are armed and whether a continuous recording is also running. Keep recording failures visible. [Mode banner](src/ui/mainwindow.cpp) · [Observing modes](MANUAL.md)

### Acceptance

- In Preview, use an isolated above-K pixel that fails the configured minimum patch size. The trace shows the peak and the detector reports no candidate. The quick start and in-app help explain both readings consistently.
- Exercise Preview and Monitoring with continuous recording both on and off. In each combination the banner correctly names both activities, including after recording stops or fails.

## Feature-85 — Moon / Sun shadows watch: frame-edge artifacts, the weak motion pass and two report fixes

*Proposed on 17 December 2026 after reviewing the 16 December 2026 time-lapse transit watch report (`captures/timelapses/20261216-184356-436/transits/`) and all 49 saved clips frame by frame. No code has been changed.*

### What the night showed

The **Moon (or Sun) shadows** watch ran inside a Moon time-lapse from Glyfada on 16 December 2026, 18:43:56–20:37:22 UTC: ZWO ASI120MM Mini, 3000 µs, gain 9, 1280 × 960, 1.289″/px. Monitoring covered 81.6 min in 114 intervals of about 43 s, with the ~15 s time-lapse burst pausing the watch each minute. The settings were K = 11.9 σ, minimum 8 px, one-frame confirmation, 2 s reference, stabilization on, **Enhanced shadows on** and **lunar artifacts kept**. The report showed 49 events in 49 clips (35 brief, 12 other, 2 moving), 186 triggers, all darkenings.

Checking all 49 clips (11,779 frames, about 6.6 min of footage) against the trigger journal, the event metadata and the guiding log found no crossing, flash or other real event. The 186 triggers are two kinds of false positive:

| Trigger | Count | Events | Where |
| --- | ---: | ---: | --- |
| Newly exposed strip (`fresh_reference=yes`) | 87 | 2 | outer 20–30 px band of the right and top edge, 20:27:44.603 and 20:28:48.151 |
| Frame-border row or column, not flagged fresh | 53 | 14 | 1-px-thick boxes on row y=0–1, column x=1279 or x=0 (one at x=1277), 11–54 σ |
| Lunar surface: single-frame crater-shadow flicker | 46 | 35 | interior; 42 from the Enhanced shadows motion pass, 4 from the standard pass |

Of the 49 events, 33 hold only lunar-surface flickers, 12 only border triggers, 2 a mix of border and flicker (18:54:20.882 and 19:21:18.898), and 2 the newly exposed strips.

What the frames show:

- **Lunar-surface triggers (46).** Every one is a one-frame darkening on a crater shadow. The peak pixel lies at the 98th–99th percentile of the local brightness gradient; the box mean dips 5–25 ADU for one frame and recovers the next (18:46:33.382: 107 → 83 → 95 ADU); the terrain moved 1.9 px (median; up to 5.4 px) between the trigger frame and its neighbours. No object moves across the surface.
- **Frame-edge triggers (140).** Raw frames show ordinary terrain up to the edge. The trigger frames coincide with a change of the stabilizer's sub-pixel shift; the signed difference is the whole frame resampling. The 87 fresh ones are already tagged "Newly exposed strip" and are rejected when lunar artifact filtering is on. The 53 border ones carry no tag and `followsLunarLimb()` does not look for the frame edge, so the lunar filter would not remove them either.
- **The two moving events are chains of unrelated seeing flickers.** At 19:18:54.921 three triggers at (219,323), (830,133) and (915,92): 638.5 px in 1.136 s (562 px/s, −17°) then 93.5 px in 0.067 s (1395 px/s, −26°). At 19:21:18.898 the first two triggers, (400,0) and (720,1), lie on the top frame row (35 and 11 σ) and the third, (977,47), is a shadow dip; the frame-to-frame shift at that moment was 0.0 px. Both chains pass `fitStraightLine`'s Moon rules with three points: the steady-motion tolerance is 20% of the line length (21.7 px of 146 allowed, 15.5 px of 116), and the motion pass allows the second step to be 0.4–2.5× the first.
- **Guiding.** 984 guide pulses of 3 s in 81.6 min; the pulse-and-settle window covered 52% of monitored time, and 157 of 186 triggers (84%) fell inside one. The guide offset ranged dx −82.9…−14.6 px (median −40.4) and dy −53.0…+19.6 px (median −10.5); the raw frame drifted about 0.15 px per frame (≈ 4.5 px/s) in the clips measured.
- **Independent scan.** A frame-by-frame scan of all 49 clips for bright and dark transients, including the dark sky and terminator, found only recurring shimmer on fixed terrain (bright crater rims near (500,247) and (1030,555), terminator edges near (1025,557) and (496,328)). A lunar flash would be a brightening and is not a candidate of this watch; none was found either.

### 1. Frame-border patches must not become candidates

**Problem.** `ShiftedView` in [flash_detector.cpp](src/detection/flash_detector.cpp) samples the frame at the stabilizer's shift and defines a valid interpolation area. The only guard on the border is `freshReference` (`referenceAge_[peakAt] < starWarmup`, about 1 s from `referenceWarmupFrames()`). Once a border strip has aged past that it is no longer flagged, although the outermost row or column is the interpolated boundary of the stabilized view and changes with the sub-pixel shift. `followsLunarLimb()` in [lunar_limb.cpp](src/detection/lunar_limb.cpp) recognises a retreating lunar limb arc only. So border patches fire as 11–54 σ candidates on both the filter-off and filter-on paths. On this night 10 patches along row 0 fired in one frame (19:33:22.897) and 4 along column 1279 in one frame (18:54:20.882); examples are boxes `(210,0,12,1)`, `(1279,174,1,10)` and `(0,75,1,9)`.

- **Fix:** do not admit patches that touch the outer 1–2 rows or columns of the stabilized view while stabilization is on, or mark them like `freshReference` (for example `frame_edge=yes`) and reject them when lunar artifact filtering is on. As the source fix, include the boundary ring of the valid area (`view.rxMin`, `rxMax`, `ryMin`, `ryMax` inset by one pixel) in the strip handling so its `referenceAge_` restarts whenever the shift's integer part moves the boundary.
- **Test:** a drifting stabilized series over sharp terrain at the frame edge produces no frame-edge candidate, while a real darkening a few pixels inside the frame still triggers; replaying the 16 December clips produces none of the 53 border triggers.

### 2. Keep lunar artifacts is the default; turn the filter on for this watch

`DetectionSettings::filterLunarArtifacts` in [detection_settings.h](src/detection/detection_settings.h) defaults to false ("keeps and labels"), and the night ran with `lunar_artifacts=keep`. With filtering on, a standard trigger with `freshReference || limbMotion` is rejected before admission ([flash_detector.cpp](src/detection/flash_detector.cpp), the `if (settings_.filterLunarArtifacts)` block), and the motion pass already skips fresh pixels. [shadow-motion.md](docs/shadow-motion.md) records that the filter preserved both real ISS crossings. On this night it removes the 87 fresh-strip triggers and the two events they form (20:27:44.603 and 20:28:48.151) and nothing else.

- **Proposal (maintainer decision):** make "discard" the default for a new Moon / Shadows watch configuration, or keep "keep and label" as the default and have the report say plainly at the top of Events when artifacts are being kept, with one link to the setting. Leave existing saved settings as they are.
- **Test:** the 16 December strip clips with the filter on produce no trigger; a marked darkening in the same frames is still recovered.

### 3. The Enhanced shadows motion pass is too sensitive at K = 6, 6 px

The pass (`DetectionSettings::kMotionSigma = 6`, `kMotionMinPixels = 6`; `ShadowMotion::matches` in [shadow_motion.cpp](src/detection/shadow_motion.cpp)) needs three consecutive locked frames of weak dark patches: each step 12–400 px, the second 0.4–2.5× the first, a turn of at most 15°, the two step lengths within 16 px (the 8 px midpoint test), areas within a factor of 4, boxes up to 96 px. The trigger is the third frame. On this night it fired 48 times in 81.6 min (about one every 100 s): 42 were interior crater-shadow flickers forming 33 events, 5 were on the frame border and 1 was near it. The control sets in [shadow-motion.md](docs/shadow-motion.md) totalled 171 usable seconds; this night gives the rate on a real Moon in ordinary seeing.

- **Proposal, in order of effect (maintainer decision on the values):**
  - Raise the weak pass to about K = 8–10 and 10–12 minimum pixels, or keep K = 6 and require the patch on a fourth frame (a four-frame path).
  - Reject weak patches whose peak lies on a strong terrain gradient (the 16 December lunar-surface triggers sat at the 98th–99th percentile of the local gradient), or whose frame-minus-reference is a dark/bright dipole: an edge that moved or sharpened, not an absorbing object.
  - Keep the step speed consistent from frame to frame, for example each step 0.7–1.4× the previous one instead of 0.4–2.5×.
- **Moving group.** `fitStraightLine` in [clip_groups.cpp](src/recording/clip_groups.cpp) accepts the two "moving" events of three triggers each because the Moon's steady-motion allowance is 20% of the line length (`kMaxUnsteadyShare`) and the offset tolerance 5% (`kTrackTolerance`). For the Moon require at least four triggers (or at least 0.2 s across four frames) and check each consecutive pair's speed against the steady fit within a fixed allowance, for example 20–25% of the fitted speed. The border fix above alone removes the 19:21:18.898 chain (its first two triggers are border ones); the speed rule removes 19:18:54.921.
- **Test:** a regression fixture of the 16 December interior clips and the two moving clips yields no moving event and no Enhanced shadows trigger after the change, while a synthetic steady crossing on four or more frames at the same speeds is still recovered.

### 4. Report bug: Lock coverage reads 0.0% when guiding is locked

The report's Guiding section reads "Lock coverage 0.0% (0 locked, 6782 lost)" for this night, while all 6,782 `guide_offset` lines in `guiding.txt` say `state="locked" … valid=yes`. `lockStateName()` in [lock_tracker.cpp](src/guiding/lock_tracker.cpp) writes "locked", [guider.cpp](src/guiding/guider.cpp) writes that into the log, and `parseOffset` in [nightly_report.cpp](src/recording/nightly_report.cpp) accepts only `state == "Locked"` (capital L). Every sample is therefore counted as lost, the lock-coverage line warns, and the RMS and peak-excursion rows (inside `if (guiding.validSamples > 0)`) are left out altogether.

- **Fix:** compare against `lockStateName(LockState::Locked)`, or drop the state test because `valid=yes` already carries the verdict. Add a unit test with `state="locked" valid=yes`, `state="locked" valid=no` and lost states; the 16 December `guiding.txt` must give 100% (6,782 of 6,782) and show the RMS and peak values.

### 5. Let the report say what the weak pass and the mount tags measured

- **Motion-pass triggers.** 29 of the 35 brief events were one-frame cards ("the overview saw activity on 1 frame") produced by a three-frame path. For a `shadow_method=motion` trigger show the path's three frames and the measured speed (for example "Path frames 350170 → 350171 → 350172, about 47 px per frame"), so a weak motion hit is not read like a single-frame flash.
- **Guide pulse.** The `during_mount_correction` tag appears on 157 of 186 triggers while pulse windows cover 52% of the monitored time: enriched (84% against 52%), but not discriminating. Prefer the measured value in the trigger line: the stabilizer shift at the trigger and how it changed from the previous frame. Keep the tag as a secondary note.
- **Detector context.** Show the shift and `sensor_offset` of each trigger, and the artifact labels, next to the measurements; today they are only in `event.txt`.

### Acceptance

- On a replay of the 16 December 2026 `transits` watch with the fixes, no frame-border or newly-exposed-strip triggers, no `moving` events, and the only remaining events are the standard-pass lunar-surface triggers: 18:54:26.732 (1245,333), 19:19:31.960 (984,254) and 19:39:26.769 (845,131 and 874,167) — 4 triggers in 3 events.
- A unit test of the report writer with the 16 December `guiding.txt` shows 100% lock coverage (6,782 of 6,782 locked) and the RMS and peak-excursion rows.
- Tests as listed under items 1–3. The new values for the motion pass and the moving-group rule are decided by the maintainer before implementation.

## Feature-71 — Guiding on alt-azimuth mounts

*Initial draft proposed on 10 December 2026 (promoted from Feature-8 open decisions; work in progress).*

SeleneWatch currently refuses to calibrate or guide any ASCOM mount that reports `AlignmentMode == algAltAz` ([src/mounts/ascom_mount.cpp](src/mounts/ascom_mount.cpp#L309), [src/guiding/calibrator.cpp](src/guiding/calibrator.cpp#L30)). While live software stabilisation, Sky star-drift tracking, and Lunar time-lapse / Re-sharpen rotation alignment already cope with Alt-Az field rotation, long monitoring runs and time-lapses on tracking Alt-Az mounts (such as GoTo Dobsonians, fork mounts, or harmonic/dual-mode mounts in Alt-Az mode) still drift off-sensor without guiding corrections.

### Initial scope

Keep a lunar feature or planetary disc centred on a tracking Alt-Az mount while preserving SeleneWatch's existing guiding safety rules (bounded corrections, automatic stop on lost lock or runaway, and no slews or unrequested tracking changes).

### Key differences from equatorial guiding

1. **Mount command interface:**
   - Support ASCOM Alt-Az mounts that implement `PulseGuide` (`CanPulseGuide = true`) first, where self-terminating pulses preserve the existing crash-safe motion model.
   - Evaluate whether a bounded `MoveAxis` fallback is needed for Alt-Az drivers that report `CanPulseGuide = false`.
2. **Changing axis orientation and scale (field rotation & altitude):**
   - On an Alt-Az mount, the sky rotates continuously relative to the camera, and azimuth motion shrinks with `cos(altitude)` (becoming ill-conditioned near the zenith).
   - Keep the 2D calibration matrix current during a session (for example by gently updating axis vectors from observed pulse results, rotating/scaling from mount telemetry, or re-calibrating when drift/error cues indicate axis skew) and stop cleanly near a configurable zenith exclusion limit.
3. **Feature lock under field rotation:**
   - Keep `LockTracker` locked as lunar detail slowly rotates on the sensor (e.g., gradual template refresh or small-angle rotation handling); planetary `DiskCentroid` tracking is already rotation-invariant.
4. **Clear status & safety:**
   - Replace the blanket `alt-azimuth` refusal with explicit Alt-Az status indicators (including field-rotation / zenith warnings) while keeping all existing pulse-rate, stale-frame, and give-up safety guards active.

### Open design questions

- Which Alt-Az mount(s) and ASCOM drivers should be targeted first (`PulseGuide` only vs. `MoveAxis` support)?
- Preferred strategy for tracking changing axis angles/scales over a long run (online calibration adaptation from actual pulses vs. sky-geometry model using mount Alt/Az + site latitude vs. periodic quick recalibration)?
- Minimum/maximum altitude guard (e.g., pausing or stopping guiding above ~75–80° altitude where azimuth rates spike)?
- Any additional ideas from the maintainer to fold in before finalizing the specification.

### Validation (initial outline)

- Extend `SimulatedMount` with an Alt-Az mode (field rotation + altitude-dependent azimuth rate) and add unit/integration tests covering calibration, multi-minute drift tracking under rotation, and zenith refusal.
- Hardware check on a real tracking Alt-Az mount over ASCOM.

---

## Feature-93 — Watch lunar flashes together

**Draft, 20 December 2026 (revised 21 December 2026 after 7-node protocol simulation).** Share a flash candidate with a private group and see live feedback from the other observers.

### The two use cases

1. **Independent detection.** I detect a flash, share it and find out whether other observers independently detected it too.
2. **Supporting evidence.** Another observer detects a flash. My detector didn't trigger, but I can check my frames at that time and place for a fainter signal and report what I found.

### The three messages

| Message | What it means |
| --- | --- |
| **Notice** | “I detected something at this time. Keep about three seconds of frames around it.” (An optional **notice cancellation** lets partners release that hold early if the local solve fails or the trigger is rejected.) |
| **Report** | “I've located the flash on the Moon. Here are the time, duration, lunar coordinates and measurements.” |
| **Check** | “I examined my frames for this event. Here's what I found.” |

### What happens when five people detect the same flash?

Each observer sends one solved report. The server compares the capture intervals and lunar positions and gives the matching reports **one shared event ID**.

```text
Observer A ── Report ──┐
Observer B ── Report ──┤
Observer C ── Report ──┼── Server ── Event #1042
Observer D ── Report ──┤             5 independent detections
Observer E ── Report ──┘
```

Everyone sees the same event card update as the reports arrive. Nobody needs to confirm the other four reports separately or search the same frames four times.

If only three detectors fired, the other two observers could check their frames. The card might then look like this.

> **Event #1042 · 21:14:08 UTC**
>
> 🟢 3 independent detections (3 separate sites)
>
> 🟡 1 supporting signal
>
> 🔵 1 checked — nothing above local limit (4.4σ)

A **checked negative** means the station examined usable, continuous frames covering the configured search window (for example ±1 s around the reported time and the reported position box) and saw no PSF-like brightening above its local noise and empirical detection limit. It cannot prove a flash was absent — a smaller aperture, readout dead time, thin haze, worse seeing or a partner's clock or solve offset can all hide a real flash — so label it neutrally (e.g. **Checked — nothing above local limit**) rather than rejecting the event. Alongside optional coarse optics (`aperture_mm`) and `exposure_ms`, it separates “actively watched this spot with nothing found” from “didn't check” and helps prioritise morning review. If a station couldn't check, show why. If it stayed silent, show **No reply**. A match deserves review. A negative check never marks a recording false or deletes it.

### Start a watch

Create a group with a closing time. Each observer joins with a single-use invitation and host approval confirmed with a short matching verification code, chooses a nickname, declares whether their station is at a separate site or co-located with another group instrument (without revealing exact coordinates, so two scopes metres apart do not mistake a shared satellite glint for parallax-confirmed independence), and selects **Follow only**, **Compare my detections** or **Recover supporting evidence**. Make sharing reports, provisional times and check results explicit choices. Show who is online, ready to report or accepting early notices, with report counts per station.

At the intended exposure, settle guiding if used, check the PC clock against NTP and solve the Moon. Where earthshine is too faint or glare-heavy for an initial local solve, allow solving once at a short sunlit-crescent exposure in Preview before stepping up exposure without moving the mount. Verify the map after Monitoring starts. Track shift and rotation against the solved reference, and recompute the topocentric lunar ephemeris (`computeLunarEphemeris`) at each flash's UTC rather than reusing a static `LunarView` across a multi-hour watch — diurnal libration shifts the apparent centre by up to ~1° (~30 km) over several hours. Re-solve when alignment becomes unreliable. Offer automatic SkySolver fallback for difficult earthshine with separate upload consent. Use the geometry and timing uncertainty of the actual exposure. An approximate map can guide a search. A published position or negative requires a verified fit.

### How the stations and server coordinate

**Before the solve (hybrid RAM ring + disk-spilled scratch holds).** Keep SeleneWatch's existing **7–10 second RAM ring buffer** for continuous pre-notice history — avoiding both multi-gigabyte RAM pressure and continuous all-night SSD writes while keeping full symmetric pre/post search and control windows for immediate reports in RAM with zero scratch disk spill. A `notice` carries the station's observation ID, capture UTC, exposure, timing uncertainty and expiry, reaching partners in ~1–3 seconds. When a recovery station receives a notice, it first checks whether an active or recently saved local `events/` clip (or active continuous `Record` file) already covers that UTC span; if so, it skips spilling a redundant scratch copy and reads directly from that immutable local clip if a simultaneous second flash occurs in the same span. Otherwise it **spills just the ~3-second window around `capture_utc`** (about 110–370 MB) onto disk in a dedicated scratch folder (`collab_cache/`, completely outside `events/`) using `SerWriter`/`SerReader` plus a small metadata sidecar holding hardware `frameIndex`, dropped-frame gaps and stabilizer shifts, then immediately frees RAM. Index holds by **UTC span** with ref-counted lease owners so overlapping notices share one scratch hold and any matching report arriving first (for instance when B solves before A) can inspect those frames. Checking an event removes only `(sender, observation_id)` from the hold's lease set rather than deleting the scratch file immediately; retain the shared hold until all lease owners resolve **and** a brief simultaneous-flash grace window (~30–45 s after `capture_utc`, always capped at the 120 s hard maximum) expires. If the local solve fails or the trigger is rejected, send `notice_cancel` so partners can drop that lease early. Clients drop unsent queued `notice` / `notice_cancel` messages once `now - capture_utc` exceeds the RAM-ring horizon (~7–10 s) while keeping solved `report` messages queued; the server ignores notices older than ~12 s without broadcasting and clamps `expires_utc` to at most `now + 120 s`. A solved `report` reuses the observation ID and adds verified coordinates, duration, uncertainties and measurements; it also works without a prior notice against the live RAM ring or an active continuous `Record` file on disk.

**At the server**, process each report in a single write transaction. Ignore retries by station and observation ID. Match two independent reports when their exposure/duration intervals (using a pragmatic amateur tolerance of **±0.5 s to ±1.0 s** when camera latency is uncalibrated, while always displaying the actual measured Δt) and lunar position error regions agree within bounded limits. Join an existing event only if the report agrees with every independent report already in it; otherwise create a new event. Because pairwise agreement is not transitive, define a deterministic tie-breaker when a report matches multiple events (e.g. closest in time/position, never blindly merging cliques) and return/emit optional `related_event_ids` and an ambiguity flag so clients can flag it for review and avoid running duplicate recovery searches on overlapping events. Whenever a later report retroactively adds `related_event_ids` or sets `ambiguous: true` on any existing event, emit a lightweight `event_link` update for each affected event in the same write transaction so live long-poll clients remain consistent with `/v1/snapshot`. Keep simultaneous flashes at different locations separate.

**At each station (preventing sub-threshold false positives).** Check local detections first. If a local detection covering the same `capture_utc` is still solving or its `report` is queued for upload, defer any prompted `check` until that local solve either succeeds (publish the independent `report` and cancel the deferred `check`) or fails (then run the `check` on the saved local clip). Recovery stations skip duplicate searches on already-checked `related_event_ids` and run at most one prompted search per event. When a site with a pre-solved tracked lunar map posts an immediate `report` (0.25–1.5 s, no prior `notice`), recovery partners defer photometry until `now >= max(required_end + clock_latency_pad, required_end + local_readout_latency)`, where `required_end = capture_utc + half_win + post_control_span` (typically 2.3–3.2 s after `capture_utc`), so symmetric pre/post control windows are complete, readout and clock offsets are absorbed, and local blind detectors can finish confirming first. Four checks protect against false confirmations:

1. **PSF-matched spot scoring.** Reuse `fitSpot` ([flash_match.cpp](src/detection/flash_match.cpp)) rather than single-pixel peak ADU: it fits 2D Gaussian spots (FWHM 2–4 px), projects out local background slopes and sub-pixel shift derivatives (suppressing crater-rim seeing jitter), and rejects 1-pixel cosmic rays and hot pixels.
2. **Trials-corrected threshold.** Scale the required significance threshold automatically to the effective number of independent PSF × frame trials (`trials_tested`) in the configured space–time search box for a fixed per-check false-alarm target (for example α = 0.5%: roughly 3.3σ for a tight box, 4.0σ for a medium box, and 4.5σ for a wide ±1 s window).
3. **Empirical off-time control windows.** Run the exact same scorer and spatial box on 5–10 non-overlapping control windows right before and after the target time window inside the same held clip. Require a `supporting_signal` to beat both the theoretical trials-corrected floor and the worst control window by a clear margin (for example ≥1.3× `control_max_sigma`). If boiling seeing or crater-rim shimmer spikes the control windows too, report `inconclusive` (or raise the empirical detection limit) instead of reporting a false signal.
4. **Physical sanity checks.** Reject spots pinned to a fixed sensor pixel when the Moon drifted by ≥2 px across the clip, and include the recovered signal's own `peak_utc`, `offset_km` and `trials_tested` in the `check` message.

For a qualifying `supporting_signal`, promote those lossless scratch frames (with their sidecar's frame indices, gaps and timestamps) into an immutable local clip folder (`event.txt` + `complete: yes`). Attach the check to the shared event ID and release this observation's lease on the temporary scratch hold (deleting the scratch file only once all overlapping owners and the brief grace window expire, or at the 120 s hard cap). A check never starts another check. If an independent report arrives later from that station, keep both records, exclude stations present in `reports` from the event card's `checks` tally (keeping any earlier check in audit history only), and count the station once as independent. Chime at most once per event.

### What the group needs

**Host on this computer.** Bundle a separate `SeleneWatchServer.exe` with SeleneWatch. When the organiser clicks **Create group**, SeleneWatch starts the server in the background on localhost, waits for it to be ready and, if configured, launches an optional user-installed `cloudflared` ([Cloudflare Quick Tunnel](https://developers.cloudflare.com/tunnel/get-started/quick-tunnels/)) for ad-hoc pilot tests (detected by path like FFmpeg, ASTAP or Watney rather than inflating the installer with a ~40 MB binary and its security updates). It then creates the group, generates invitations and joins as an ordinary participant. The temporary HTTPS address is public, so every observer still needs verified host approval. No router port forwarding is required. Keep server long-poll timeouts well below Cloudflare's ~100 s HTTP read timeout (for example **25–30 s**) to avoid `524` errors. Note that Quick Tunnel URLs are ephemeral — restarting `cloudflared` or putting the host laptop to sleep drops the group URL — so Quick Tunnel is for short ad-hoc pilots while a small always-on club or VPS host is recommended for multi-hour group watches. When the group closes, stop only the processes SeleneWatch started.

**Join an existing server.** The same server can run independently on a club or cloud host without the desktop application. It keeps group data in [SQLite](https://www.sqlite.org/whentouse.html) and needs no access to cameras, mounts or recordings. If the server or tunnel fails, show the connection loss and continue local detection and recording.

**Implementation proposal.** Keep the server and its tests under `server/` in this repository. Evaluate Go first with pure-Go SQLite (such as `modernc.org/sqlite` to avoid MinGW/CGO on Windows) for a portable standalone service, with C++ and Qt Network as the alternative. Keep the desktop client in C++ and Qt. Check licensing and redistribution terms before adding any new dependencies (`cloudflared` is Apache-2.0, compatible with BSD-2-Clause, if ever distributed separately).

Document a versioned JSON protocol so other programs can join. Clients post messages and keep one [long poll](https://www.rfc-editor.org/rfc/rfc6202.html) open (25–30 s server wait) for updates after their last sequence number. Resume there after a disconnect. Consider MQTT if measured delays or scale justify a broker.

The host can read group data. Check membership and permissions on every request. Expire notices promptly and purge membership, presence and comparison records after the stated review period. Keep raw video, exact site and camera identifiers local. Exclude test data and replay.

**Protect capture.** Run scratch disk writes on a separate, lower-priority queue strictly behind `EventWriter` and `RecordingWriter` so a partner's notice can never delay local evidence or continuous recording. Honour **Disk reserve**, enforce a hard scratch cache cap (for example 2 GB), per-partner rate limits, total pending work caps and supporting-clip write quotas. Expire and delete scratch holds automatically after at most two minutes from receipt (even offline) and clean up any leftover `collab_cache/` files on startup without ever touching `events/`. Under load fall back to comparing detections. Keep ordinary clip lengths, timestamps, gaps and the candidate journal intact.

### Suggested implementation phases

1. **Phase 0 — Earthshine solving & diurnal-libration tracking (standalone value).** Validate and improve offline earthshine lunar solving (including the short sunlit-exposure anchor option) and libration-aware shift/rotation tracking on real recordings. Improves Lunar Atlas and flash worksheets immediately even offline.
2. **Phase 1 — Open v1 protocol, standalone server & independent comparison.** Build `server/` + `report`-only path (**Follow only** and **Compare my detections**) + an independent Python test client. Delivers Use Case 1 with zero scratch-hold or sub-threshold calibration risk and validates the protocol with colleagues.
3. **Phase 2 — Hosting ergonomics.** Add one-click local `SeleneWatchServer` launch + optional external `cloudflared` integration (or club host setup).
4. **Phase 3 — Live sub-threshold recovery.** Add `notice` / `notice_cancel`, disk-spilled scratch holds with metadata sidecars, `fitSpot` + trials-corrected + off-time control-window `check` photometry, and supporting-clip promotion.

### Validation and randomized multi-station simulation

**Deterministic pilot checks.** Replay a five-station flash, two simultaneous flashes at different locations and a weak signal with a delayed solve. Test retries, outages, disk-reserve limits and notice floods. [Earlier design notes and test cases](https://github.com/ppissias/SeleneWatch/blob/c08a630b52e9e2ddf2065b70a4e2599e47a6db2a/features.md#feature-93--watch-lunar-flashes-together) record the options considered.

**Seeded randomized simulation (at least 5 participants across multiple scenarios).** Before a live pilot, run an automated multi-station harness against the real collaboration server with **at least 5 heterogeneous simulated stations** (for example 5–10 stations spanning **Follow only**, **Compare my detections** and **Recover supporting evidence**; varied apertures, exposures/frame rates and full-disk vs. partial lunar crops; separate sites plus one co-located pair) over many randomized nights and scenarios, logging the RNG seed so any surprising outcome can be replayed deterministically:

- **Injected station & network randomness:** random clock offsets, NTP jitter and uncalibrated readout latencies (plus occasional clock steps); random solve delays (2–90 s) and solve failures (`notice_cancel`); position errors (including larger limb errors and borderline non-transitive distances); passing clouds, seeing bursts (spiking off-time control windows), glare, dropped frames and fixed hot pixels; network jitter, message reordering, duplicate retries, mid-watch disconnects/reconnects (including `410` expired-cursor snapshot recovery) and a noisy flooding station.
- **Multiple mixed scenarios per simulated watch:** bright flashes seen independently by all stations in random solve order; immediate notice-less reports (0.25–1.5 s from pre-solved tracked maps) including delayed blind-detector confirmation and mixed immediate+slow simultaneous flashes; faint flashes that trigger large scopes, appear sub-threshold (3.5–5σ) in medium scopes, fall below noise (`checked_negative`) in small scopes and fall outside the field or under cloud (`unable_to_check`) elsewhere; two simultaneous flashes at different lunar locations; single-station cosmic rays and satellite glints (including a glint seen by both co-located scopes, verifying it displays as one site rather than two); borderline/ambiguous cliques under randomized arrival orders; and unfulfilled notices from failed solves or disconnected stations.
- **Measured outcomes and hard invariants across runs:** record event-grouping accuracy (true joins vs. splits and accidental merges), faint-flash recovery rate vs. empirical false `supporting_signal` rate (confirming `fitSpot` + trials correction + off-time control windows hold the target α), CPU/RAM/disk usage, and assert on every seed: zero lost or altered local evidence, zero orphaned `collab_cache/` scratch files after expiry or group close, zero check loops, bounded scratch disk and memory under floods, and consistent event tallies across all stations after reconnects. An initial 7-node, 50-seed, 13-scenario discrete-event simulation validated the seven hardening rules above (0 view mismatches, 0 lost simultaneous checks, 0 check+report races, 0 premature post-window checks, 0 orphaned holds, 37.4% fewer scratch spills, and 0.10% calm / 0.00% boiling-seeing null false-confirmation rate across 1,000 checks).

### Open JSON protocol and services

**Proposed v1 for review.** Companion `v1-draft` contract files: normative node behaviour in [docs/collab-protocol-v1.md](docs/collab-protocol-v1.md), OpenAPI 3.1 / JSON Schema in [server/openapi.yaml](server/openapi.yaml), and 12 shared golden conformance vectors in [server/testdata/vectors/v1_conformance.json](server/testdata/vectors/v1_conformance.json). Any detector that speaks HTTPS and JSON could join a private group. A first integration could publish solved reports alone. A viewer could just read updates. Early notices and recovery are optional. Clients must ignore unknown JSON fields so optional v1.x fields can be added without breaking older clients. The server manages membership, delivery and event grouping. Each detector owns its measurements and recordings.

#### Services

Paths below start with `/v1`. The organiser uses a separate host credential. Station credentials identify one group and station, so clients never choose the author of a message.

| Service | Request | Result |
| --- | --- | --- |
| Host a watch | `POST /groups`, then `POST /groups/{id}/invites` | Set the closing time and issue one expiring, single-use invitation per station. |
| Join | `POST /joins` | Submit the invitation, nickname, coarse site independence (`site_group`) and capabilities in the body. Receive a short verification code and a pending credential limited to polling `GET /join` for approval. |
| Manage access | `GET /groups/{id}/joins`, `POST /joins/{id}/approve`, `DELETE /groups/{id}/members/{station}` | The host confirms the verification code out-of-band, reviews requests, grants permissions or revokes access. Once approved, the joining client receives its station ID and token through `GET /join`. |
| Show who's observing | `PUT /presence` | Refresh the station's status, willingness to receive notices and optional coarse optics (`aperture_mm`). An expired heartbeat marks it offline. |
| Exchange observations | `POST /messages` | Send one notice, notice cancellation, report or check. The server acknowledges it and returns `event_id` (plus optional `related_event_ids`) for a solved report. |
| Join or catch up on the feed | `GET /snapshot` | In one SQLite read transaction, return the current roster, active notices, events and the exact cursor marking the last included update. |
| Follow the group | `GET /updates?after=41` | Wait (up to 25–30 s, safe under reverse-proxy timeouts) for authorised presence, notice, event and `event_link` updates. Return a batch and the next cursor, even when the wait times out. |

Use `Authorization: Bearer <token>` over HTTPS once a credential has been issued. Keep credentials out of URLs and logs. Check group membership and permissions on every request, including delivery after a wait. Enforce size and rate limits. Only approved stations with the relevant permission may read or publish group messages.

#### Three worked exchanges

All times, measurements and thresholds below are illustrative. Each station posts its own messages to `/v1/messages`. The server identifies the sender from its credential and delivers updates through `/v1/updates`, adding `station_id` and (for reports) the assigned `event_id` in the update envelope. An **observation ID** follows one station's detection from notice to report or cancellation. An **event ID** links everyone's evidence.

##### 1. Early notice, disk-spilled hold, solved report and a checked negative

**A detects a bright frame.** While its solver runs, A sends this notice.

```json
{
  "type": "notice",
  "observation_id": "a-17",
  "capture_utc": "2026-12-20T21:14:08.342Z",
  "exposure_ms": 20,
  "time_error_ms": 50,
  "expires_utc": "2026-12-20T21:16:08.342Z"
}
```

*(If A's solve fails or A rejects the trigger as an artifact, A posts `{"type": "notice_cancel", "observation_id": "a-17", "reason": "solve_failed"}` so partners can drop their scratch holds immediately.)*

**B and C receive the notice.** B has opted into recovery. It spills about three seconds of original frames around 21:14:08.342 UTC from its live RAM ring into `collab_cache/` (with a small metadata sidecar of frame indices, drops and stabilizer shifts) and frees RAM immediately. C only compares its own detections, so it writes nothing. Neither station knows where to look yet.

**Forty seconds later**, the flash has long aged out of B's 7–10 s RAM ring, but the scratch SER on disk is still available. A sends its solved report using the same `a-17` ID.

```json
{
  "type": "report",
  "observation_id": "a-17",
  "capture_utc": "2026-12-20T21:14:08.342Z",
  "time_basis": "host_arrival_estimated",
  "exposure_ms": 20,
  "duration_ms": 40,
  "frame_count": 2,
  "time_error_ms": 50,
  "latitude_deg": 18.42,
  "longitude_deg": -23.15,
  "position_error_km": 6,
  "peak_sigma": 8.2
}
```

**The server replies to A** with `{"event_id":"1042"}` and distributes the report (with `"event_id": "1042"` in the update envelope). C finds no matching trigger. B maps A's coordinates onto its scratch SER frames, verifies continuous coverage over its configured ±1 s window (`dropped_frames_in_window: 0`), runs `fitSpot` over the search box and off-time control windows, and finds no PSF-like brightening above its empirical 4.5σ limit (best score 2.0σ; worst control window 2.6σ). B posts this check and releases its lease on the temporary scratch hold (which is deleted once any overlapping owners and the brief grace window expire).

```json
{
  "type": "check",
  "event_id": "1042",
  "result": "checked_negative",
  "checked_start_utc": "2026-12-20T21:14:07.342Z",
  "checked_end_utc": "2026-12-20T21:14:09.342Z",
  "valid_frames": 60,
  "dropped_frames_in_window": 0,
  "exposure_ms": 33,
  "search_radius_km": 10,
  "trials_tested": 1480,
  "peak_sigma": 2.0,
  "limit_sigma": 4.5,
  "control_max_sigma": 2.6,
  "peak_excess_adu": 10,
  "noise_adu": 5,
  "detection_limit_adu": 23,
  "aperture_mm": 203
}
```

**A receives B's check** on event 1042. C's lack of a trigger adds no negative vote. A keeps its original clip. If A's report had never arrived, B's scratch hold would have expired and been deleted automatically without a check.

> **Event #1042 · 1 independent detection · 1 checked — nothing above local limit (4.5σ)**

##### 2. Five stations independently detect the same flash

Assume a real 60 ms flash reaches all five cameras (at five separate sites). A sends an early notice. The other detectors have already triggered independently, even though their solves are still pending. Recovery stations reuse the frames in their local clips wherever possible; any non-triggering recovery station holding A's scratch span indexes it by UTC so it can inspect those frames immediately even if B's solved report arrives before A's.

```json
{
  "type": "notice",
  "observation_id": "a-18",
  "capture_utc": "2026-12-20T21:32:10.100Z",
  "exposure_ms": 20,
  "time_error_ms": 40,
  "expires_utc": "2026-12-20T21:34:10.100Z"
}
```

**B finishes solving first** and posts its own report. B needs neither A's observation ID nor an event ID.

```json
{
  "type": "report",
  "observation_id": "b-41",
  "capture_utc": "2026-12-20T21:32:10.118Z",
  "time_basis": "host_arrival_estimated",
  "exposure_ms": 33,
  "duration_ms": 66,
  "frame_count": 2,
  "time_error_ms": 45,
  "latitude_deg": 12.31,
  "longitude_deg": -8.42,
  "position_error_km": 4,
  "peak_sigma": 9.1
}
```

The server creates event 1043 for B and delivers `{"station_id":"B","event_id":"1043","message":{...}}` to the group. Each row below is a separate `report` in arrival order, using the same schema as B. All five positions and exposure intervals agree within the example limits (and the UI displays the actual measured Δt spread of 29 ms).

| Station | Observation ID | Capture UTC | Duration | Latitude | Longitude | Peak | Server reply |
| --- | --- | --- | --- | --- | --- | --- | --- |
| B | `b-41` | 21:32:10.118 | 66 ms (2 f) | 12.31° | −8.42° | 9.1σ | `{"event_id":"1043"}` |
| A | `a-18` | 21:32:10.100 | 60 ms (3 f) | 12.30° | −8.40° | 8.6σ | `{"event_id":"1043"}` |
| D | `d-07` | 21:32:10.096 | 40 ms (2 f) | 12.32° | −8.41° | 7.3σ | `{"event_id":"1043"}` |
| E | `e-12` | 21:32:10.125 | 50 ms (1 f) | 12.29° | −8.43° | 6.8σ | `{"event_id":"1043"}` |
| C | `c-23` | 21:32:10.109 | 60 ms (3 f) | 12.30° | −8.42° | 7.9σ | `{"event_id":"1043"}` |

Everyone sees one card grow from one detection to five. No station sends a `check` for its own independent detection. If D retries after losing the reply, the server returns 1043 again and the count stays at five. The group can now review the flash together.

> **Event #1043 · 5 independent detections (5 separate sites) · 0 prompted checks**

##### 3. A solved report draws two trials-calibrated supporting checks

**A sends a report without a notice.** The server creates event 1044.

```json
{
  "type": "report",
  "observation_id": "a-19",
  "capture_utc": "2026-12-20T22:06:51.240Z",
  "time_basis": "calibrated_midpoint",
  "exposure_ms": 20,
  "duration_ms": 40,
  "frame_count": 2,
  "time_error_ms": 15,
  "latitude_deg": -6.21,
  "longitude_deg": 14.33,
  "position_error_km": 5,
  "peak_sigma": 8.7
}
```

**B and C receive the report four seconds later.** Both still have the frames in their 7–10 s RAM ring (if an immediate report arrives within ~1 s of capture, partners wait until the trailing search and control window — typically 2.3–3.2 s after `capture_utc` — is captured before scoring). Neither detector reached its normal 6σ blind trigger threshold. Each station runs `fitSpot` over its search box (here a tighter ±0.25 s window because both stations have calibrated timing, ~240 effective trials → 4.1σ theoretical floor) plus off-time control windows from the same clip. B scores 4.8σ against a worst control window of 2.6σ (ratio 1.85×); C scores 4.4σ against a worst control window of 2.4σ (ratio 1.83×). Both pass the sensor-fixed pixel check, save a short immutable local clip and post their measurements.

**A receives both checks** in the next `GET /v1/updates?after=86` response. Each `message` below is the body the station posted; the server adds `station_id` and `next_cursor`.

```json
{
  "updates": [
    {
      "station_id": "B",
      "message": {
        "type": "check",
        "event_id": "1044",
        "result": "supporting_signal",
        "checked_start_utc": "2026-12-20T22:06:50.990Z",
        "checked_end_utc": "2026-12-20T22:06:51.490Z",
        "peak_utc": "2026-12-20T22:06:51.252Z",
        "offset_km": 3.2,
        "valid_frames": 15,
        "dropped_frames_in_window": 0,
        "exposure_ms": 33,
        "search_radius_km": 8,
        "trials_tested": 240,
        "peak_sigma": 4.8,
        "limit_sigma": 4.1,
        "control_max_sigma": 2.6,
        "peak_excess_adu": 48,
        "noise_adu": 10,
        "detection_limit_adu": 41,
        "aperture_mm": 150
      }
    },
    {
      "station_id": "C",
      "message": {
        "type": "check",
        "event_id": "1044",
        "result": "supporting_signal",
        "checked_start_utc": "2026-12-20T22:06:50.990Z",
        "checked_end_utc": "2026-12-20T22:06:51.490Z",
        "peak_utc": "2026-12-20T22:06:51.236Z",
        "offset_km": 4.1,
        "valid_frames": 25,
        "dropped_frames_in_window": 0,
        "exposure_ms": 20,
        "search_radius_km": 8,
        "trials_tested": 220,
        "peak_sigma": 4.4,
        "limit_sigma": 4.1,
        "control_max_sigma": 2.4,
        "peak_excess_adu": 22,
        "noise_adu": 5,
        "detection_limit_adu": 21,
        "aperture_mm": 130
      }
    }
  ],
  "next_cursor": 88
}
```

A updates the original card and resumes at `after=88`. Neither check starts a new search. If another station has already lost the frames, it can return `unable_to_check` with that reason.

> **Event #1044 · 1 independent detection · 2 supporting signals**

#### Reading the messages

Use UTC with fractional seconds. State `time_basis` explicitly (`gps_midpoint`, `calibrated_midpoint`, or `host_arrival_estimated` when readout/USB latency is uncalibrated) alongside `exposure_ms`, `duration_ms`, `frame_count` and `time_error_ms`. Preserve original source times locally. Unknown timing errors cannot count as zero. Lunar latitude is north-positive and longitude east-positive from −180° to +180°. `position_error_km` is a **~95% confidence surface radius** (roughly 2.45σ in 2D, not a 1σ standard error) so multi-station bright flashes do not falsely split under the strict all-members clique rule. ADU values are local camera counts; `peak_sigma`, `limit_sigma`, `control_max_sigma`, `exposure_ms` and optional `aperture_mm` allow cross-station interpretation without comparing raw ADUs directly. Use `unable_to_check` when no measurement was possible and `inconclusive` when the result is unreliable (for example boiling seeing in the off-time control windows, glare, masking or dropped frames in the window). Include the reason. Clients ignore unknown JSON fields for forward compatibility within v1.

**Retries and reconnects.** Keep observation IDs unique per station within the group. Deduplicate notices, notice cancellations and reports separately by station, type and observation ID, and checks by station and event ID. Identical retries return the original acknowledgement. Conflicting reuse returns `409`. Save the cursor after processing the batch. If the cursor has expired, return `410` so the client can show the gap and request a fresh snapshot. On `/v1/snapshot` catch-up after `410` (or fresh join), only run prompted checks for events whose frames exist locally (in the live RAM ring, an existing scratch hold or an active continuous recording); skip older offline events without posting `unable_to_check`.

**For colleagues to review.** Can your detector supply the exposure/duration timing, `time_basis` and position errors above? Are the `checked_negative` fields (coverage span, dropped frames, `limit_sigma`, `control_max_sigma`, `exposure_ms` and optional `aperture_mm`) enough to interpret a non-detection from another telescope? Before freezing v1, publish JSON schemas and test these exchanges with an independent Python client and the seeded randomized 5+ station simulation above.

## Feature-94 — Export a SER recording to uncompressed AVI

*Proposed on 22 December 2026. No code has been changed.*

Some lunar impact flash programs read only AVI. SeleneWatch records SER. This feature converts a finished SER, or part of one, to an uncompressed AVI those programs can open.

### Approach

**Convert afterwards; do not record AVI beside SER.** A second uncompressed file would about double the disk writes for 8-bit video during capture and raise the risk of dropped frames. SER also keeps a UTC time for every frame and the full bit depth, so it remains the evidence and the AVI is a derived copy. Converting afterwards also works on existing recordings.

### 1. Export AVI… in the recording viewer

The report's **Open in SeleneWatch** link (`selenewatch:view`) already opens a SER in `ClipViewerDialog`, which has a Start/End frame range and GIF export. Add **Export AVI…** there.

- It exports the selected frame range, which starts as the whole recording, at full frame size. The GIF crop and the display stretch are not applied.
- The dialog states the pixel conversion, the frame rate, the estimated size and the number of files before writing.
- The suggested name is `<stem>_export.avi` beside the SER. It must differ from the SER's stem: `AviReader` takes a FireCapture log from `<stem>.txt`, and that log describes the original recording. Existing files are not replaced without confirmation.
- The export shows progress and can be cancelled. A cancelled or failed export leaves no file that looks complete. The SER is only read.

A direct **Convert to AVI** report link and conversion of whole folders with `SeleneWatchCli` are possible later steps, outside this first version.

### 2. Pixel formats

| SER frames | AVI written | Pixel values |
| --- | --- | --- |
| Mono, 8-bit | 8-bit grey DIB | Identical |
| Mono, 9–16 bits | 8-bit grey DIB | Reduced to 8 bits |
| Raw Bayer, 8-bit | 8-bit grey DIB holding the mosaic | Identical, but shows the colour grid |
| Raw Bayer, 9–16 bits | 8-bit grey DIB holding the mosaic | Reduced to 8 bits |
| RGB, 8-bit | 24-bit DIB | Identical |

The reduction is linear and the same for every frame, so relative brightness between frames is preserved apart from rounding and clipping. By default it maps the full range of the recording's significant bits and alignment to 0–255. The observer can instead use the viewer's **Black** and **White** levels, which keeps more steps for faint detail but clips values outside them; the dialog says so. Gamma and Asinh are never applied, and nothing is stretched per frame.

The result is called lossless only where the table says Identical.

### 3. Frame times

Standard AVI stores a frame rate, not a time per frame. The rate is the mean measured from the exported frames' SER times, or the reader's nominal rate when the SER has none.

A file `<stem>_export_times.csv` is written with the AVI. Its header lines name the source SER, the exported range, the conversion and levels, the frame rate and whether the times are recorded or nominal. Then one row per frame gives the AVI part, the frame in that part, the SER frame and its UTC time. Times the SER marks as undated are given as relative times, never as UTC. Test recordings are marked as test data.

A frame missing from the SER is not invented in the AVI. The CSV reports intervals much longer than the median as gaps in time, without claiming how many frames were dropped.

### 4. Long recordings

Split long exports into separate AVI files (`_part01`, `_part02`, …), each playable by itself, below 1 GB each. NASA's old LunarScan guidance recommends segments under 1 GB. This also keeps every file inside the plain AVI 1.0 layout (`idx1` index), which is likely to be read by more old programs than OpenDML. Check free disk space before starting.

### Implementation outline

- `AviWriter` in `src/recording/`: a streaming writer for 8-bit grey and 24-bit DIB frames, tested without a window.
- An export function reads through `SerReader`, converts, splits, and writes the CSV. The viewer runs it off the UI thread, and a later CLI command can reuse it.
- No new dependency, and FFmpeg is not needed.
- Update MANUAL.md, README.md, DEVELOPER.md and ReleaseNotes.md with the feature.

### Decisions for the maintainer

1. **Target programs.** Which must open the file (ALFI, LunarScan, others)? Their exact pixel format requirements are not confirmed. ALFI is described as accepting only monochrome AVI.
2. **Colour cameras.** Export the raw mosaic only (proposed for the first version), or also offer a debayered mono version, whose pixel values are derived?
3. **Reduction to 8 bits.** Full range as the default (proposed), or the viewer's levels?
4. **Splitting.** Always below 1 GB (proposed), or a choice of size?

### Acceptance

- An 8-bit mono, an 8-bit Bayer and an RGB SER exported and read back with `AviReader` give identical pixels, the right way up, including widths that need row padding.
- 10-, 12-, 14- and 16-bit SERs, low- and high-aligned, give the documented 8-bit values, with one mapping for all frames.
- A frame range, a split export, a cancelled export, a full disk, an undated SER and a SER with a time gap behave as described. The source SER is byte-identical afterwards.
- CSV rows match the SER's frame times and the AVI's frame positions across parts.
- Before the documentation names a program as compatible, a sample export opens in it with the right size, orientation and frame count.

---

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
| Time-lapse: local de-warping and automatic PNG copies of stacks | Feature-18 | — |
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
| Mount, outdoors | Feature-78, Feature-82 | A live EQMOD run: check the driver's flip prediction against a planned view, the home check with the pole hidden behind a visibility-only map, the drift-aware home reading after waiting several minutes at home, and the new diagnostics for a site mismatch or a mount away from home. |
| Laptop | Feature-23, Feature-28 | Check the main window and Measure at 125% scaling on the observing laptop. Verify that box labels are readable. |
| Moon, earthshine | Feature-73 | Measure the unsaturated lit limb, then trace the earthshine at observing exposure. Compare the readings with the recorded frames and check the width in the flash report. |
| Moon, earthshine | Feature-5 | Auto-stretch shows earthshine detail on a 16-bit recording. |
| Moon, earthshine | Feature-8, Feature-50 | Check guiding drift against `guiding.txt` and the mount's actual movement. If the lock score decays, check whether the template refresh preserves the measured drift. |
| Moon, any phase | Feature-10 | An hour on the Moon with each camera: frame rate, drops, detector cost, candidates and write rate. |
| Moon, any phase | Feature-40 | Guided lunar run with rough polar alignment and real Dec backlash: verify drift compensation, backlash take-up, and no false fruitless stops. |
| Night sky | Feature-80 | Use **Only keep meteors** on independent nights with different lenses, frame rates and image scales. In each report, inspect **Filtered clips and reasons** and the kept previews of removed clips for faint continuations, edge crossings and simultaneous meteors. |
| Night sky, fixed tripod | Feature-54 | Record a raw sequence at 400–800 mm on a tripod, with a mono and a raw colour camera. Replay the same span with **Compensate for star drift** off and on (`SeleneWatchProbe star-drift INPUT OUTPUT.json` counts both), count candidates and known trails, and check lock recovery through clouds and at slow-watch exposures. Include a bright masked foreground and compare the saved frame pixels to the source. Synthetic stars on capped-camera dark frames from both cameras already gave 0 false candidates with compensation on. |
| Moon / planets | Feature-50 | Live telescope check of **Stabilize detection against drift/shake** on earthshine, sunlit Moon, and planetary targets (with and without guiding Feature Lock), plus Release build and desktop GUI E2E check once live observing finishes. |
