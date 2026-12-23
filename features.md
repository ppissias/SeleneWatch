# SeleneWatch features

Open work after the maintainer's field review on 21 December 2026. The [implementation history](implemented%20features.md) preserves the complete original sections. Append completed work there in full, including review notes, decisions and acceptance criteria.

## Contents

| Category | Feature | Remaining work |
| --- | --- | --- |
| Active development | [Feature-78 — Polar alignment and pointing to the Moon](#feature-78--polar-alignment-and-pointing-to-the-moon) | Validate the polar alignment assistant on hardware. Moon pointing remains open. |
| Known issues | [Feature-27 — Sensitivity trace and capture status](#feature-27--sensitivity-trace-and-capture-status) | Explain the peak trace and distinguish automatic clips from continuous recording. |
| Known issues | [Feature-85 — Shadows and guiding reports](#feature-85--moon--sun-shadows-watch-frame-edge-artifacts-the-weak-motion-pass-and-two-report-fixes) | Address false shadow triggers, guiding statistics and report details. |
| Known issues | [Feature-95 — Code review (22 December 2026)](#feature-95--code-review-22-december-2026) | Implement all Group 3 real-world fixes and Group 2 easy fixes; Group 1 edge cases marked won't-implement by maintainer. |
| Future enhancements | [Feature-71 — Guiding on alt-azimuth mounts](#feature-71--guiding-on-alt-azimuth-mounts) | Design guiding for alt-azimuth mounts and field rotation. |
| Future enhancements | [Feature-96 — Tile alignment for steadier, sharper lunar time-lapses](#feature-96--tile-alignment-for-steadier-sharper-lunar-time-lapses) | Proposed; review the specification and its open decisions. |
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

## Feature-95 — Code review (22 December 2026)

*Recorded on 22 December 2026 after a read-only static code review of the 90 code, build, and packaging files (+19,433 / −2,550 lines) changed across 21–22 December 2026 (Polar alignment fixes, Feature-73 Measure Area & Seeing, Flashes **Determine Lunar Coordinates** pre-solve & dark-side earthshine solver, Feature-93 collaborative lunar flash watching, and Feature-94 uncompressed AVI export). Triaged into three maintainer-approved groups on 22 December 2026. No code has been changed by this entry.*

**Follow-up review, 22 December 2026.** The comments below assess the code at `b24246e` and leave the maintainer’s decisions intact. The review combines code tracing with isolated Go, Windows socket, Qt and synthetic recovery probes. No live camera, mount or desktop tests were run. The Go suite passed. The additional store probes used an in-memory database. [Four additional findings](#additional-findings-from-the-follow-up-review) cover memory use, test flashes, recovery measurements and final reports.

**Reality check, 23 December 2026.** Requested by the maintainer: is each issue real, and will an observer ever meet it? Claude Opus 5.6 read the affected code again and added a **Reality check** to every issue. It leaves the decisions below unchanged; where it suggests another priority, that is a proposal.

| How likely in real use | Issues |
| --- | --- |
| **Happens in normal use** (15) | `H8a`, `H9b`, `H9c`, `H7e`, `H12`, `M5a`, `H9e`, `H9f`, `H9g`, `H13`, `M7a`, `M8a`, `M9`, `M6`, `L7a` |
| **Needs particular conditions** (19) | `H1`, `C1`, `C2`, `C3`, `C6`, `H11`, `L8a`, `H4`, `H5`, `H6`, `M3`, `H8d-coloc`, `H7f`, `M1`, `M4a`, `H10`, `H9d`, `M10a`, `L6a` |
| **Unlikely in practice** (15) | `H2`, `C4`, `H7a`, `H7c`, `H7d`, `C5`, `H7b`, `H8b-timeout`, `H8c`, `H9a`, `H3`, `M2`, `L3a`, `L4a`, `L8b` |
| **Test tools only** (1) | `H8e` |
| **Group 1, not implemented** (14) | All theoretical, very rare or simulator-only. The decision stands. |

- **Nearly every issue describes something the code really does.** The exceptions are in Group 1 (`L1`, `L2` and `L6b` could not be shown to fail). What is often overstated is how likely or how serious the effect is, above all for the six marked Critical.
- **Fix first:** `H9g`, `H13`, `H9f`, `H7e`, `H9e` and `H9b`. They lose or misstate results, or stop hosting on a local network, in ordinary use. `M9` is needed before the next release.
- **Do not implement `M1` as written.** With a lock on lunar terrain its fix could add an error of several kilometres. It also raises a question about positions that are already being reported.
- **Suggest dropping `L3a`, and leaving `L8b` until a real recording shows the problem.** `H8b-timeout`, `H8c` and `L4a` are optional.
- **How it was checked:** by reading the code; by repeating `C4`, `H8c`, `H8d-coloc` and the `M7a` invite in a copy of the server; by testing the `M3` threshold on the observer’s recordings; by a geometric model for `M1`; and by listing the modules in the built server for `M9`. Nothing was tested with a live camera, a mount or a running group.

**Codex assessment, 23 December 2026.** The notes below respond to the reality check on all 64 issues. Priority changes are recommendations. The maintainer’s decisions still stand. I recommend investigating M1 before changing lunar coordinates and handling C1 and C6 together with [H14](#additional-recovery-finding-awaiting-triage), a separate recovery problem found after the table above was compiled.

### Maintainer triage decisions (22–23 December 2026)

| Group | Decision | Scope |
| --- | --- | --- |
| **Group 3 — Real-world issues** | **Implement all** | Issues genuinely likely to happen in real backyard/balcony observing, multi-site watching, local playback testing, offline reports, or release packaging (`C1`–`C4`, `C6`, `H1`, `H2`, `H4`–`H6`, `H7a`, `H7c`–`H7f`, `H8a`, `H8d-coloc`, `H8e`, `H9b`, `H9c`, `H9e`–`H9g`, `H11`–`H13`, `M1`, `M3`, `M4a`, `M5a`, `M7a`, `M8a`, `M9`, `L8a`). |
| **Group 2 — Situational / borderline** | **Implement easy fixes; defer complex situational ones** | **2A — Easy fixes (implement):** `C5`, `H7b`, `H8b-timeout`, `H8c`, `H9a`, `H9d`, `H10`, `M6`, `M10a`, `L3a`, `L4a`, `L6a`, `L7a`, `L8b` (plus `++flashesSolveGen_` in `~MainWindow()` from `M2`). **2B — Complex situational (defer):** `H3` (slow serial >2.5 s/poll ASCOM drivers), `M2` (workspace-switch worker slot split). |
| **Group 1 — Theoretical / ultra-rare edge cases** | **Do NOT implement** | Maintainer decision: leave unimplemented to avoid unnecessary complexity for adversarial public-internet scenarios or vanishingly rare corner cases (`H8b-dos`, `H8d-spoof`, `M4b`, `M5b`, `M7b`, `M8b`, `M10b`, `L1`, `L2`, `L3b`, `L4b`, `L5`, `L6b`, `L7b`). |

*23 December 2026 update:* Maintainer accepted all four follow-up findings (`C6`, `H11`, `H12`, `H13`) into **Group 3 (Implement all)**, and adopted the follow-up review's technical refinements (serializing `C3` promotion with `closeWatch()`, bounding uncertainty along the solved route in `H1`, avoiding early finalization of merged holds in `H7b`, matching `M9` notices to Windows `CGO_ENABLED=0 go list -deps`, and keeping any `L3a` SQLite `busy_timeout` short). Implementation deferred until maintainer requests it.

- **Verified clean (no fixes needed):** Feature-94 AVI 1.0 / OpenDML 2.0 binary format (`avi_writer`, `clip_avi`: RIFF/OpenDML chunks, 64-bit offsets, 1 GB part splitting, bottom-up 4-byte padded rows, 8-bit palette, 16-bit/Bayer conversion, CSV timestamps, disk pre-check, `QSaveFile` atomicity); Feature-73 Measure background worker lifetimes and pixel math (`mainwindow_measure`, `auto_tune`, `point_spread`); bearer-token and Earth-GPS privacy across all logs/JSON/CSV/HTML outputs; steady-state **Local only** offline guarantee; raw `Frame::data` immutability; and stabilization drift-sign consistency end-to-end.

---

### Group 3 — Real-world issues (Implement all)

#### 3A. Polar alignment hardware safety

##### H1. Widening mount-vs-solved tolerance from 1° to 8° outgrew the 1.1° arc, obstruction, and meridian safety checks *(High)*
- **Affected code:** `src/session/polar_sequence.cpp:95-97,148-159,174-184`, `src/sky/polar_alignment.cpp:187-197,225-237,327-337`.
- **Scenario (how it is provoked):** An observer on a balcony with a physical obstruction map (`visibilityOnly == false`) starts supervised live polar alignment with a 5°–7° rough polar/home offset. View 1 solves 6° away from the mount's reported position (accepted by the widened 8° limit), and the observer approves the RA slew to View 2 or enters final-view knob adjustment near a roof edge, railing, or meridian.
- **Consequences:** `checkPolarArc` (which sweeps intermediate arc samples, zenith >= 88.9°, 1.1° meridian margin, and 3-minute turn / adjustment drift) and the live-slew watchdog (`polar_sequence.cpp:95-97`) still evaluate only `direction(p)` (the unsynced mount, up to 8° off) with a `1.1°` radius, while `checkPolarTarget` checks only the View 2+ solved endpoint (not the intermediate arc, zenith, meridian margin, or adjustment drift). The real telescope tube can slew mid-arc through a blocked obstruction/meridian or drift into one during knob adjustment without tripping a guard.
- **Proposed solution:** Once at least one solved sample exists, run `checkPolarArc` on the **solved sky trajectory** (`trialField(samples_.back().field, ...)` / `nextPolarField`) as well as on `direction(p)` (for both View 2+ RA turns and final-view adjustment drift), and adjust the live-slew watchdog in `PolarSequence::poll()` to apply the measured `(solved − reported)` sky offset from the latest sample when checking `horizon` clearance during motion.
- **Behaviour after fix:** Rough 3°–8° polar alignment offsets remain usable on open sky, while every View 2+ mid-arc, zenith/meridian margin, final-view adjustment drift, and live-slew watchdog check protects the telescope's actual solved sky position against physical obstructions.
- **Review** — **Real gap in the route check.** `polar_alignment.cpp:187–196` checks the predicted endpoint and a meridian crossing. Only the reported track gets the intermediate clearance and adjustment checks (`polar_sequence.cpp:149–158,183–185`). One solve cannot establish the true rotation axis. A constant azimuth/altitude offset can give false clearance as the mount turns. Keep the driver checks, bound the uncertainty along the solved route and refuse a move if clearance cannot be established. Test an obstruction between two clear endpoints.
- **Reality check** — **Needs particular conditions.** It needs an obstruction map that limits travel (the default for a saved map), a real offset of more than about 1° between the mount’s reported position and the sky, and an obstacle within that offset. A rough balcony alignment can meet all three. The observer approves and watches each turn. Worth fixing.
- **Codex** — Keep High. An observer can approve a turn with both endpoints clear and still encounter a balcony obstruction between them. Include that case in the route tests.

##### H2. Unbounded sidereal-drift acceptance on `verifiedHome` (`goodHome_`) allows slewing far from mechanical pole home *(High)*
- **Affected code:** `src/mounts/polar_turn.cpp:41-67`, `src/sky/polar_alignment.cpp:250-275`, `src/ui/horizon_dialog.cpp:630-637,860-885`, `src/ui/polar_sequence_dialog.cpp:150-153,323-336,355-363`.
- **Scenario (how it is provoked):** The observer opens the Polar Alignment Assistant at pole home with sidereal tracking running, pauses for 1–6+ hours (clouds, focusing, waiting for darkness), or parks/unparks or briefly jogs the mount while the run window stays open, then returns and clicks **Slew from home to View 1**.
- **Consequences:** `homeProblem()` accepts any `p.utc - verified->utc >= 0` with no maximum elapsed-time cap and no bound on how far the hour angle has rotated from ±90°; and transient park/slew/tracking-off states in `PolarSequenceDialog::preflight()` do not clear `goodHome_`. After several hours of sidereal tracking, the RA axis has rotated 15°/hr away from vertical (horizontal at 6 h, counterweights-up past 6 h), yet SeleneWatch still reports `"Confirmed at pole home"` and commands departure.
- **Proposed solution:** Cap tracked-home drift in `homeProblem()` to a safe maximum window (for example <= 20–30 minutes / <= 5°–7.5° of HA drift from ±90°, named constant in `polar_turn.h`), and clear `goodHome_` whenever `preflight()` observes `parked`, `slewing`, `!tracking`, or a non-home declination.
- **Behaviour after fix:** Waiting a few minutes in the planner or checklist still succeeds smoothly without re-homing, while long waits or any intermediate park/slew/stop-tracking requires returning the mount to mechanical pole home and re-verifying before departure.
- **Review** — **Real, with other safeguards.** `polar_turn.cpp:54–64` accepts a sidereal match of any age. `polar_alignment.cpp:290–292` still limits departure direction and travel, so a long wait does not guarantee a slew. Expire the original verification and invalidate it on observed interruptions in both dialogs. The proposed time limit needs mount validation. A driver coordinate alone cannot establish counterweight position.
- **Reality check** — **Unlikely in practice.** The reading is accepted after any wait, but the danger is overstated. The telescope still points at the pole, View 1 is an absolute target, and the route is checked from the current hour angle (`polar_alignment.cpp:290–320`). Departure is refused if the RA turn exceeds 80° or leads away from the meridian, or if the driver predicts another pier side. A time limit is a reasonable extra, not an urgent safety fix.
- **Codex** — Agree on lower urgency. Retain the expiry check as a precaution and test interrupted tracking separately from a long uninterrupted wait. The driver’s coordinates cannot prove mechanical home.

#### 3B. Protecting live capture (evidence & stability)

##### C1. `CollabHoldStore` retains `FramePool` frames outside `MemoryBudget` with an unbounded write queue *(Critical)*
- **Affected code:** `src/recording/collab_hold_store.h:83`, `src/recording/collab_hold_store.cpp:191-237,315-322,651-654`, `src/session/session.cpp:148,154,1560-1589`, `src/core/frame_pool.cpp:47`.
- **Scenario (how it is provoked):** An observer monitors **Moon Flashes** in **Recover** mode on a high-data-rate sensor (e.g. 1920×1080 Mono16 at 60 fps = 249 MB/s, or 4K Mono16 at 30 fps = 498 MB/s) with a 1–2 GiB **RAM ceiling** while a local event clip is open/writing or while partner notices arrive during a momentary disk-write slowdown.
- **Consequences:** `Session::prepareCaptureBudget()` allocates 100% of `RAM ceiling` to detector buffers, `EventCapture`, and `EventWriter`, reserving 0 bytes for `CollabHoldStore`. `CollabHoldStore::onFrame()` holds up to 512 MiB / 10 s of `FramePool` frames (counted against `Session::memory_`) and pushes `FramePtr`s onto an unbounded `jobs_` deque (also not drained on `clearAll()`). `Session::memory_` exceeds `RAM ceiling`, `FramePool::acquire()` throws `MemoryLimitError`, and the camera source thread immediately **aborts live Monitoring** with `"RAM limit reached"`.
- **Proposed solution:** Reserve an explicit bounded share (or cap `liveRingMaxBytes_` + `jobs_` queued bytes strictly inside `Session::prepareCaptureBudget()`, bounded to <= 15–20% of available headroom and zero when headroom is tight), add a hard max-queued-bytes cap to `CollabHoldStore::jobs_` that drops/aborts scratch-hold writes cleanly when full (never blocking or starving `FramePool`), and drain pending `JobKind::Write` frames inside `clearAll()`.
- **Behaviour after fix:** Collaborative scratch holds stay strictly secondary to local evidence capture. Under high frame rates or slow disks, a scratch hold is skipped or truncated cleanly (and counted in hold status) while live Monitoring, `EventCapture`, and `EventWriter` continue without hitting `MemoryLimitError`.
- **Review** — **Real risk of stopping capture.** The ring and jobs share buffers, so counting each reference as another allocation overstates the cost. The problem is that queued writes pin old frames after eviction (`collab_hold_store.cpp:203–226,589–604,651–654`). The budget refuses the next allocation before exceeding its limit (`memory_budget.cpp:17–24`). Bound all recovery references, including frames in use, and test a stalled scratch writer while a local clip closes. See C6 for the separate read path.
- **Reality check** — **Needs particular conditions.** Losing the capture would be serious, but it needs the Recover role and either a very high data rate or a scratch disk that cannot keep up. At 1280 × 960, 8-bit and 30 fps, ten seconds is about 370 MB against the default 2 GiB ceiling, so ordinary use of such a camera should not reach it. 4K, or 16-bit at 60 fps, could. Worth fixing for those cameras; High fits better than Critical.
- **Codex** — High is reasonable. Address this early with C6 and H14. Simply shrinking the ring can protect local capture while making every immediate recovery fail at some camera rates.

##### C2. `Session::onFrame()` (source thread) blocks on `CollabHoldStore::mutex_` held across synchronous disk syscalls *(Critical)*
- **Affected code:** `src/recording/collab_hold_store.cpp:143-177,197,239-248,267,294`.
- **Scenario (how it is provoked):** While Monitoring **Moon Flashes** in **Recover** mode on a spinning HDD, waking USB drive, or antivirus-scanned output folder, a partner notice arrives (`requestNoticeHold()`) or output settings change (`configure()`).
- **Consequences:** `requestNoticeHold()` executes `QDir().mkpath()` and `QStorageInfo::bytesAvailable()`, and `configure()` runs `QDir::removeRecursively()` while holding the same `mutex_` that `CollabHoldStore::onFrame()` acquires on every camera frame on the source thread. Disk stalls of tens to hundreds of milliseconds stall the source thread and cause camera frame drops, violating the non-blocking frame-path rule.
- **Proposed solution:** Never perform filesystem or `QStorageInfo` calls while holding `mutex_`. Run disk-space checks (`hasFreeSpaceForHold()`) and `mkpath` before locking `mutex_` (or asynchronously on the worker thread using a periodically cached free-space reading), and move `purgeStaleCacheDirsLocked()` directory removals onto the background worker thread via a `JobKind::PurgeStale` job.
- **Behaviour after fix:** `CollabHoldStore::onFrame()` contends only on a microsecond in-memory critical section; partner notices and cache cleanup never stall the camera acquisition thread or drop frames.
- **Review** — **Confirmed on notice arrival.** The lock at `collab_hold_store.cpp:267` spans the call at 294, including directory and volume operations at 243–245. The frame callback needs the same lock at 197. Purging runs only on a cache directory change. Move I/O off the lock and recheck the directory and enabled state before accepting the hold. Frame loss depends on the camera buffer and stall duration.
- **Reality check** — **Needs particular conditions.** The lock is held on every new notice, but the disk query is normally very short. A stall long enough to lose frames needs a sleeping or busy disk. The fix is simple and worth doing; Medium fits better than Critical.
- **Codex** — I would keep High. Writing a local clip and a scratch hold to the same drive creates contention during ordinary observing. Simulate a slow volume query and verify that acquisition continues.

##### C3. Promoted recovery clips bypass `Mode::Monitoring` checks and Disk Reserve *(Critical)*
- **Affected code:** `src/session/session.cpp:192-203,337-357`, `src/ui/collab_dialog.cpp:193-227`, `src/recording/collab_recovery_checker.cpp:391-430`, `src/recording/event_writer.cpp:698-710`.
- **Scenario (how it is provoked):** (a) A Recover-mode station receives a partner report 1 s before the observer presses **Stop monitoring** (or switches to **Sky**), and the background recovery worker returns `supporting_signal` after `closeWatch()` ran. (b) Any promoted recovery clip is written when the disk is below **Disk reserve** (default 10 GiB).
- **Consequences:** (a) Neither `CollabDialog::onRecoveryCheckFinished()` nor `Session::promoteCollabRecoveryClip()` verifies that `Session` is still in `Mode::Monitoring` + `Watch::MoonFlashes` with matching `runId`. `EventWriter` writes a stray clip folder and top-level `candidates.txt` directly under `events/moon/` (or writes a Moon recovery clip into `events/sky/`). (b) `evaluateCollabRecovery()` leaves `clip.captureSettings.diskReserveBytes == 0` and `promoteCollabRecoveryClip()` never copies `captureSettings_`, so every promoted recovery clip bypasses Disk Reserve completely.
- **Proposed solution:** Tag every `CollabRecoveryRequest` with the active monitoring `runId`. Inside `Session::promoteCollabRecoveryClip()`, verify under `requestMutex_` that `mode_ == Mode::Monitoring`, `watch_ == Watch::MoonFlashes`, and `clip.runId == runId_.load()` (discarding late promotions cleanly with a log note), and copy `captureSettings_` (including `diskReserveBytes`) into `clip.captureSettings` before calling `writer_.submit()`.
- **Behaviour after fix:** Late recovery results after Stop or watch switch never pollute top-level `events/` or another watch's folder, and promoted recovery clips enforce the exact same Disk Reserve safety limit as triggered clips.
- **Review** — **Confirmed, and the proposed lock alone leaves a race.** A synthetic recovery produced a clip with zero reserve, the struct default (`capture_settings.h:58`). `session.cpp:192–202` assigns the current run at completion. On Stop, `closeWatch` resets the writer root at 357 before the mode changes at 1105, outside `requestMutex_`. Carry the original run and settings and serialize acceptance and submission with watch closure. Test Stop, restart and low disk independently.
- **Reality check** — **Needs particular conditions.** Two cases. (a) The check must finish in the moment around **Stop monitoring**: unlikely. (b) The missing disk reserve applies to every recovered clip, but matters only when the drive is already near the reserve, and each clip is only about four seconds long. Worth fixing; Medium fits better than Critical.
- **Codex** — I would keep High. The risk extends beyond the instant of stopping. A queued result can arrive well into a new watch and take its run ID (`session.cpp:116–118,192–202`). Test a delayed result after restart as well as a nearly full disk.

##### C6. Reading a disk hold can exhaust memory during Monitoring *(Critical — added from follow-up review, 23 December 2026)*
- **Affected code:** `src/recording/collab_hold_store.cpp:455–458,543–584`, `src/core/frame.h:52`, `src/recording/collab_recovery_checker.cpp:478–493`.
- **Scenario & consequences (trigger and impact):** A partner’s delayed solve arrives after the target left the 512 MiB live ring. A six-second hold at 1920 × 1080 Mono16 and 60 fps contains about 1.39 GiB of pixels (and up to ~3.5 GiB for a 15 s merged hold). Reading it alongside an active 1 GiB capture can use more than twice that ceiling, even with a fast disk and an empty write queue. `collab_hold_store.cpp:455–458,543–584` creates a default `Frame` for every SER frame and retains the entire vector outside the session budget (`src/core/frame.h:52`). A small disk probe returned all 120 frames (768,000 pixel bytes) with an unbudgeted allocator. An allocation failure (`std::bad_alloc`) can escape the worker at `collab_recovery_checker.cpp:478–493` and terminate the application. C1’s write queue limit cannot bound this read.
- **Proposed solution & verification (fix and check):** Select only the required time range from the sidecar (`hold_frames.txt`) first before reading pixels from `hold.ser`. Bound disk reads and promoted frames within the recovery memory allowance, catch `std::bad_alloc` inside the worker, and return `unable_to_check` if there is insufficient memory. Force the disk path with the above layout under a small ceiling and verify Monitoring and local recording continue, including on an allocation failure.
- **Behaviour after fix:** Disk-hold recovery reads stay strictly within a bounded recovery allowance, never starve or terminate active Monitoring, and degrade cleanly to `unable_to_check` when memory is tight.
- **Reality check** — **Needs particular conditions.** Reading from disk is common, because a solve that arrives more than ten seconds after the flash needs it. The amount matters only for large or fast cameras. At 1280 × 960, 8-bit and 30 fps a six-second hold is about 220 MB and the longest 15-second hold about 550 MB. A crash needs the whole PC to run out of memory, which is unlikely. Limit the time range read and catch the failure; High fits better than Critical.
- **Codex** — High is reasonable. The budget violation occurs on every disk read, even when the PC has ample memory. Bound total read memory and handle allocation failure before it can terminate the application.

##### H11. An injected test flash can be shared as an ordinary observation *(High — added from follow-up review, 23 December 2026)*
- **Affected code:** `src/ui/mainwindow.cpp:4725–4727,5239–5265,5505–5508,5580`, `src/session/session.cpp:1661,1726,1764–1769`, `src/recording/flash_photometry.cpp:326–334`, `src/recording/collab_recovery_checker.cpp:149–161,386–439`, `src/core/frame.h:134–137`.
- **Scenario & consequences (trigger and impact):** While connected with automatic sharing enabled, an observer clicks **Inject blip** under **Test flash** to check sensitivity on a live lunar image. A passing test spot can appear as an independent report to partners and trigger real recovery work. On the receiving side, the checker classified a synthetic Gaussian spot with a populated `Frame::blip` as `supporting_signal` and promoted the clip (`collab_recovery_checker.cpp:149–161,386–439`). `mainwindow.cpp:4725–4727,5239–5265` permits injection on a running source; `session.cpp:1661,1726,1764–1769` applies the blip before detection and forwards candidates; the immediate path (`mainwindow.cpp:5505–5508`) sends a regular report at 5580; and the fallback (`flash_photometry.cpp:326–334`) checks the source flag alone, whereas `frame.h:134–137` distinguishes injected frames even on a real camera.
- **Proposed solution & verification (fix and check):** Carry the test mark (`Frame::blip` / `containsTestSignal`) with the triggering observation through notices, both solve paths (immediate and post-clip), and prompted recovery checks. Keep marked evidence strictly local and exclude it from ordinary group results (while preserving deliberate simulator tests). Exercise locked and unlocked injection, then a clean flash in the same watch; only the clean observation should count.
- **Behaviour after fix:** Clicking **Inject blip** on a live camera never broadcasts fake flashes to observing partners or promotes injected test spots as real recovery evidence.
- **Reality check** — **Needs particular conditions.** **Inject blip** exists only with **Testing tools** switched on, which is off by default. An ordinary observer cannot do this. A tester connected to a real group can, and would send a false report. Worth fixing, at lower priority.
- **Codex** — Keep High for evidence integrity. A sensitivity check on a live camera is a legitimate use of Testing tools. The marked spot passed the recovery probe. Verify that neither an independent report nor a supporting check can count it.

##### L8a. Raw Bayer colour streams waste RAM/disk holds even though recovery always returns `raw_bayer_unsupported` *(Low -> Real-world)*
- **Affected code:** `src/recording/collab_recovery_checker.cpp:150-156`, `src/recording/collab_hold_store.cpp:191-237`.
- **Scenario (how it is provoked):** An observer connects a raw Bayer colour camera (such as a QHY5L-II colour or ZWO colour camera) and joins a watch group in **Recover** mode.
- **Consequences:** `CollabHoldStore` still retains up to 512 MiB of `FramePool` frames and writes multi-GB `hold.ser` scratch files on incoming notices even though `evaluateCollabRecovery()` always returns `unable_to_check` (`raw_bayer_unsupported`).
- **Proposed solution:** Gate `accepts_notices` and `CollabHoldStore::onFrame()` off for raw Bayer streams (showing a clear status note in the Client tab that Recover holds require mono/RGB frames while Compare reporting still works).
- **Behaviour after fix:** Colour Bayer cameras waste zero RAM or SSD writes on unusable scratch holds while continuing to compare detections normally.
- **Review** — **Confirmed for a locked raw Bayer stream.** `collab_dialog.cpp:198–220` checks role, monitoring and lock only. `collab_recovery_checker.cpp:153–158` refuses the frames after storage. Use the delivered pixel layout for readiness and hold admission. Keep RGB and ordinary reporting available.
- **Reality check** — **Needs particular conditions.** It happens every time for a raw Bayer camera in the Recover role, and never for mono cameras. The cost is wasted memory and disk, with no wrong result. An easy fix.
- **Codex** — Agree. Disable scratch retention for unsupported layouts before taking any frame references. Check that the same camera can still share ordinary reports.

#### 3C. Flashes pre-solve, lunar solver & GUI responsiveness

##### H4. `writeFlashPhotometry()` overwrites `clipView.path = "local-locked"`, breaking SkySolver pre-solves and triggering spurious independent reports on promoted recovery clips *(High)*
- **Affected code:** `src/recording/flash_photometry.cpp:189-207,280-315`, `src/display/lunar_atlas.cpp:259-273`, `src/recording/event_writer.cpp:1441-1452`, `src/ui/mainwindow.cpp:5586-5605`, `src/recording/collab_hold_store.cpp:36-98`.
- **Scenario (how it is provoked):** (a) An observer uses **Local -> SkySolver fallback** or **SkySolver only** in **Flashes** **Determine Lunar Coordinates** and gets a valid SkySolver pre-solve with `confidence < 0.35`, then captures a flash. (b) A Recover-mode station promotes a faint flash from a disk hold (`hold_solve.json`, which omits `confidence`, `runnerUp`, and `verdict`) into `events/`.
- **Consequences:** Overwriting `clipView.path = "local-locked"` forces `isAcceptableLunarSolution()` to apply the stricter local-NCC threshold (`confidence >= 0.35`, margin `>= 0.08`). Valid SkySolver solves and deserialized disk-hold solves are rejected (`usedLockedSolve == false`), or if accepted, mislabelled as `"local-offline (NASA LRO/LOLA)"`. Worse, for promoted recovery clips, `EventWriter` queues a background offline solve whose completion fires `MainWindow::onFlashSolveFinished()` -> `collabDialog_->notifyLocalFlashClip()`, posting a **spurious independent `report`** that can falsely upgrade a `+Recovery` event to `ConfirmedMultiSite` (or cancel an unrelated active notice).
- **Proposed solution:** Preserve the locked solve's true provenance (`local-locked` vs `skysolver-locked`, plus service name in `localSolveToJson()`), serialize `confidence`, `runnerUp`, `verdict`, and `path` in `hold_solve.json`, never queue `PendingFlashSolve` when `!clip.collabOrigin.empty()`, and check `clip.collabOrigin.empty()` in `MainWindow::onFlashSolveFinished()` so promoted recovery clips never trigger outbound independent reports or notice cancellations.
- **Behaviour after fix:** Locked SkySolver pre-solves populate flash worksheets reliably with accurate SkySolver provenance, and promoted recovery clips carry their locked coordinates cleanly without ever emitting duplicate independent reports.
- **Review** — **Partly confirmed.** `flash_photometry.cpp:191–206,305–312` forces local acceptance and attribution. But `collab_hold_store.cpp:43,76,485–489` already saves the path and overlays disk fields onto the in-memory solve, so missing confidence fields retain their values here. A disk round trip preserved confidence 0.72. The outbound risk is real when fallback runs. `PendingFlashSolve` carries a run ID but no origin (541–555). Exclude recoveries from independent reporting and cancellation regardless of solve success. Test with both live and disk frames.
- **Reality check** — **Needs particular conditions.** It needs a lock from SkySolver with confidence below 0.35. Local solves already meet that limit, so their recovered clips keep the locked coordinates and send no second report. For SkySolver locks the wrong service name is written whenever the lock is accepted. How often SkySolver returns less than 0.35 was not measured. Worth fixing, because a false second report could wrongly confirm an event.
- **Codex** — Keep High. Attribution is wrong even for a strong accepted SkySolver lock. A recovered clip must never generate an independent report, whatever caused fallback. Test that rule separately from confidence thresholds.

##### H5. `LunarFloatStacker::finalize()` omits 1280 px downscaling and 2×2 Bayer blur, and runs synchronously on the GUI thread *(High)*
- **Affected code:** `src/display/lunar_atlas.cpp:367-372,552-555,722-793`, `src/display/local_lunar_solver.cpp:950-953`, `src/ui/mainwindow.cpp:5374`.
- **Scenario (how it is provoked):** An observer clicks **Determine Lunar Coordinates** in **Flashes** using a >2200 px camera (e.g. ASI178 3096×2080, ASI585 3840×2160, ASI533 3008×3008, ASI294 4144×2822) or any raw Bayer colour camera (`RAW8`/`RAW16`).
- **Consequences:** `LunarFloatStacker::finalize()` skips both the 2×2 Bayer de-checkering blur and `limitSolveImageSize()` (1280 px cap) used by `buildMoonSolveStack()`, and runs `encodeMoonSolveStack(..., includeGlareFlat=true)` synchronously on the GUI thread inside `showLatestFrame()`. Large sensors freeze the GUI for several seconds during large Gaussian blurs, skip Pass 1 `cs=1.0` (`> 2200` guard), and upload massive unscaled JPEGs in SkySolver modes; raw Bayer frames inject 2×2 checkerboards into column destriping and SIFT matching.
- **Proposed solution:** Move `flashesSolveStacker_.finalize()` off the GUI thread into the lunar solver worker job (handing over the accumulated float buffer/count), apply the same 2×2 Bayer de-checkering blur (when `isRawBayer`) and `limitSolveImageSize(mean, 1280)` scaling as `buildMoonSolveStack()`, and use `BORDER_REPLICATE` (or valid-pixel mask) for uncovered drift edges in `LunarFloatStacker::addFrame()`.
- **Behaviour after fix:** Clicking **Determine Lunar Coordinates** stays completely responsive on 4K/26MP cameras, uploads compact <= 1280 px JPEGs when SkySolver is chosen, and solves reliably on both mono and raw Bayer colour cameras.
- **Review** — **Confirmed work on the GUI thread.** `mainwindow.cpp:5375` finalizes before queuing the worker at 5401. Compare `lunar_atlas.cpp:418–420` with 764–777. Share the Bayer and size preparation, retain native dimensions for projection and move encoding off the GUI thread for both solver modes. The pause duration and solve-rate impact need measurement.
- **Reality check** — **Needs particular conditions.** The work does run in the window’s thread at every solve. At 1280 × 960 no reduction in size is needed, so the pause should be short. Large sensors and raw colour cameras are the real case. The length of the pause was not measured. Worth fixing.
- **Codex** — Agree. Measure the longest GUI pause on both a small mono frame and a large Bayer frame. Check that a known landmark still maps to the same native pixel after resizing.

##### H6. `CollabMoonMapWidget::paintEvent()` blocks the GUI thread on `LocalLunarSolver::impl_->mutex` and runs 2× 8000-keypoint SIFT passes *(High)*
- **Affected code:** `src/ui/mainwindow.cpp:3035`, `src/ui/collab_moon_map.cpp:200-240,274`, `src/display/local_lunar_solver.cpp:645-647,893,1788-1789`.
- **Scenario (how it is provoked):** The user opens **Watch lunar flashes together**, toggles **Phase + Earthshine**, or changes UI theme while any background **Lunar Atlas**, **Determine Lunar Coordinates**, or post-clip flash solve is running.
- **Consequences:** `CollabMoonMapWidget::ensureBaseMoonRendered()` runs inside `paintEvent()` on the GUI thread, calling `solver_->loadMaps()` and `solver_->renderSyntheticMoonJpeg()` twice on the shared `LocalLunarSolver` instance. Because `LocalLunarSolver::solve()` holds `impl_->mutex` for the entire 2–30 s solve (and `renderSyntheticMoonJpeg()` calls `getOrRender()`, which runs two 8000-keypoint SIFT extractions), the entire SeleneWatch desktop UI freezes inside `paintEvent()` for up to 30+ seconds (and evicts cached solver SIFT renders).
- **Proposed solution:** Add a lightweight, SIFT-free render method (e.g. `renderDisplayMoonImage()`) using immutable map data after one-time load (without holding the solve mutex or invoking SIFT), and render the base lunar map image asynchronously on a background worker thread, repainting the widget when the ready `QImage` arrives (showing a simple placeholder disk while loading).
- **Behaviour after fix:** Opening the collaborative dialog or toggling map layers/themes never blocks the GUI thread, even during a 25-second undated lunar plate solve.
- **Review** — **Real contention on a dirty map.** `collab_moon_map.cpp:222–247,307–309` skips clean repaints. A refresh can wait behind a solve and a cache miss builds features (`local_lunar_solver.cpp:644–647,893,1889–1890`). Render off the GUI thread and keep the last image until the new one arrives. Two fresh renders per paint and a 30-second stall are not established.
- **Reality check** — **Needs particular conditions.** The map is redrawn only when first shown, or when the theme or shading changes. A long freeze needs that to coincide with a running solve. Opening the window during a solve is plausible. Worth fixing.
- **Codex** — Agree. The useful test is opening the map during a solve with an empty render cache. Time the first paint separately from later repaints.

##### M3. `hasSatCrescent` fires on post-stretch `nat8 >= 242` (0.4%) and masks Pass 2c (Full Moon) / unsaturated Mono16 frames *(Medium)*
- **Affected code:** `src/display/local_lunar_solver.cpp:824-863,1132,1214-1222`, `src/display/lunar_atlas.cpp:388,431`.
- **Scenario (how it is provoked):** Solving a cleanly exposed Full Moon or bright highland close-up (or a 16-bit lunar frame with peak 1200 ADU where `maxV >= 220.0` trips the 8-bit threshold).
- **Consequences:** Because `nat8` is stretched to 99.8% = 255, >= 0.4% of pixels easily reach `>= 242` even on unsaturated frames, causing `hasSatCrescent = true` and eroding 12–28 px exclusion holes out of bright landmarks (Tycho, Aristarchus, Proclus) inside Pass 2c — the only albedo pass that runs for Full Moon (`phaseFraction > 0.97`). `encodeMoonSolveStack()` (`lunar_atlas.cpp:431`) also triggers saturated-crescent masking on unsaturated Mono16 frames.
- **Proposed solution:** Detect true saturation from the *pre-stretch* native range (e.g. `>= 0.98 * nativeFullScale`) passed into `LocalLunarSolveOptions` (and scale the threshold in `encodeMoonSolveStack()` by native full scale rather than hardcoded `220.0`), and keep Pass 2c unmasked when `phaseFraction > 0.85` (or run an unmasked Pass 2c retry if masked Pass 2c fails).
- **Behaviour after fix:** Full Moon and unsaturated 16-bit views retain all bright crater landmarks for matching while genuinely saturated earthshine crescents still benefit from glare/crescent masking.
- **Review** — **Plausible loss of useful detail.** A stretched JPEG threshold cannot establish sensor clipping. The 99.8th percentile alone does not guarantee 0.4% above 242. The separate pre-stretch test also depends on contrast (`lunar_atlas.cpp:438–452,481–486`). Pass 2c does receive the masks (`local_lunar_solver.cpp:1222–1230`). Compare unsaturated full-disk and clipped crescent recordings before changing thresholds.
- **Reality check** — **Needs particular conditions.** **Checked on 12 of the observer’s Moon recordings and clips, with a copy of the threshold test.** Seven had no clipped pixels, and in six of those the “saturated” test would still trigger (0.4% or more of pixels at 242 or above). So the wrong trigger is common. That it makes a solve fail is not shown, because earlier passes often succeed first. Compare solves with and without the mask before changing it.
- **Codex** — The six false triggers among seven unclipped recordings strengthen the case for revisiting the mask. Compare solve success and position error on the same recordings with and without masking before changing the threshold.

#### 3D. Watch Together server, LAN hosting & process lifecycle

##### C4. Go server `members.station_id PRIMARY KEY` breaks every second group on the same server/DB *(Critical)*
- **Affected code:** `server/internal/store/store.go:235-238,334,355-365,524,549,562,1004-1022,1102,1131-1147,1278,1335-1348`.
- **Scenario (how it is provoked):** A host closes Group 1 and starts Group 2 using the same persistent `server.sqlite` (or running `SeleneWatchServer.exe`), then approves the first observer (`S1`).
- **Consequences:** Every table except `members` scopes its primary key by `group_id`, whereas `members` declares `station_id TEXT PRIMARY KEY` while `ApproveJoin` starts each new group at `S1`. Approving the first member in Group 2 crashes with `500 Internal Server Error` (`UNIQUE constraint failed: members.station_id`). Even with a composite PK, `UpdatePresence`, `PostMessage`, `revokedCh`, `noticeHits`, and `staleNoticeHits` key solely by `stationID`, so `S1` across groups overwrite each other's presence, share rate-limit buckets, and cross-revoke each other.
- **Proposed solution:** Change `members` schema to `PRIMARY KEY (group_id, station_id)` (handling migration if an existing `server.sqlite` has the old schema), add `AND group_id = ?` to all `members` SQL queries (`UpdatePresence`, `PostMessage`, `RevokeMember`, etc.), and key `revokedCh`, `noticeHits`, and `staleNoticeHits` by `groupID + "\x00" + stationID`.
- **Behaviour after fix:** Multiple sequential or concurrent groups on the same `server.sqlite` and server process are completely isolated; approving members, presence updates, rate limits, and revocations in one group never fail or interfere with another group.
- **Review** — **Reproduced with two groups in one in-memory store.** Approving the second group’s first member failed with `UNIQUE constraint failed: members.station_id` even after closing the first group. Desktop hosting normally creates a fresh session database (`collab_dialog.cpp:1920–1927`), so the practical scope is a reused or shared store. Migrate existing databases and test presence, revocation and quota isolation for both S1 members.
- **Reality check** — **Unlikely in practice.** Reproduced on the server, but the SeleneWatch window cannot cause it: every **Start Hosting** creates a new database. It needs someone to run `SeleneWatchServer.exe` by hand and keep one database for several groups. Not Critical for current use. Fix it before a permanent shared server is offered.
- **Codex** — I would defer the schema migration until a shared or persistent multi-group server is needed. Retain the two-group reproduction for that work. The standard desktop workflow isolates sessions.

##### H8a. Server shutdown closes SQLite and audit file before `srv.Shutdown()` and exits `main()` early *(High)*
- **Affected code:** `server/cmd/selenewatch-server/main.go:39,48-53,69-84`, `server/internal/store/store.go:304-319`, `server/internal/httpapi/server.go:315-345`.
- **Scenario (how it is provoked):** The host clicks **Stop Server** (or sends `SIGINT`/EOF) while observers are actively long-polling `/v1/updates` or while `CloseGroup` / `ExportGroup` / `PostMessage` is in flight.
- **Consequences:** `main.go:73` calls `st.Close()` *before* `srv.Shutdown(shutCtx)`, closing `s.auditFile` and `s.db` while handlers still run, and `main()` does not wait for the shutdown goroutine after `srv.Serve()` returns `http.ErrServerClosed`. Polling clients receive `500 sql: database is closed`, in-flight commits can land in SQLite after `s.auditFile == nil` (silently missing from `server_audit.jsonl`), and the final `ExportGroup` / `CloseGroup` response can be truncated on process exit.
- **Proposed solution:** Separate `st.BeginShutdown()` (which cancels/wakes long-pollers cleanly so they return `503` or empty batch without hitting DB) from `st.Close()`, call `st.BeginShutdown()` -> `srv.Shutdown(shutCtx)` -> `st.Close()` in strict order, check `s.closed` under `s.mu` in store write methods, and synchronize `main()` with a `shutdownDone` channel before returning.
- **Behaviour after fix:** Stopping the server drains in-flight requests cleanly, keeps SQLite and `server_audit.jsonl` 100% in sync, and exits cleanly with zero `500` errors.
- **Review** — **Confirmed shutdown ordering defect.** `main.go:69–84` closes storage before draining HTTP and can return before the drain completes. `store.go:304–318` serializes close with store operations, so loss of an audit line mid-transaction is unproven. Wake long polls separately, wait for handlers to finish or cancel, then close storage once. Exercise shutdown with an export and an idle poll outstanding.
- **Reality check** — **Happens in normal use.** The wrong order runs at every server stop, but the effect is small: observers still connected may see an error instead of a clean disconnect, just as the server goes away. Losing a report this way needs a request in progress at that moment. Low priority.
- **Codex** — Agree on lower urgency. Verify a final export can finish during shutdown and that an idle long poll cannot hold shutdown open. A transient disconnect alone has little impact.

##### H8d-coloc. `computeEventTierLocked` ignores `site_group` on checks, misclassifying legitimate co-located checks as `faint_recovery` *(High)*
- **Affected code:** `server/internal/store/store.go:651-705,1703-1727,1953-1964`, `src/collab/collab_types.cpp:344-365`.
- **Scenario (how it is provoked):** Two observers at the same site (`site_group: "athens"`, as in the 6-node demo fleet or a shared star-party field) watch together; Station 1 reports a local glint, and Station 2 submits an ordinary `supporting_signal` check.
- **Consequences:** `computeEventTierLocked()` checks only `station_id` (not normalized `site_group`, and compares `repSites` case-sensitively), so the server's `audit_log`, `server_audit.jsonl`, and `/v1/groups/{id}/export` record `"event_tier_changed": {"tier": "faint_recovery"}`, disagreeing with the client UI (`CoLocatedOnly` / `SingleSite`) and the protocol spec.
- **Proposed solution:** In `computeEventTierLocked()`, normalize `site_group` with `strings.ToLower(strings.TrimSpace(...))` and require a checking station's `site_group` not to be in `repSites` before promoting to `faint_recovery`; re-marshal sanitized `ckObj` (authoritative `nickname`/`site_group`) in `handleCheckLocked` so stored/broadcast checks carry consistent site tags.
- **Behaviour after fix:** Co-located checks never upgrade a single-site glint to `faint_recovery`, and server audit/export tiers match client UI tiers identically.
- **Review** — **Reproduced.** One report and a supporting check from another station at the same site produced `faint_recovery` in the store. The client counts distinct normalized sites (`collab_types.cpp:124–147,191–198`). Use the authenticated site for checks, preserve it for historical reads and test same site, case variants and different sites through both update and snapshot paths.
- **Reality check** — **Needs particular conditions.** Reproduced. It needs two stations at the same site, one reporting and one checking. SeleneWatch works out the verdict on screen itself and gets it right. Only the server’s log and export are wrong. Worth fixing, at lower priority.
- **Codex** — Medium. Fix alongside reporting. The audit log and export can outlive the on-screen verdict, so compare all three for a co-located check and a genuine second site.

##### H8e. Unsynchronized `*math/rand.Rand` data race in `selenewatch-testnode` *(High)*
- **Affected code:** `server/cmd/selenewatch-testnode/main.go:785,860-866`.
- **Scenario (how it is provoked):** Running the 6-node **Test Lab** demo fleet with **Random background detections** ticked while injecting flashes or running recovery checks.
- **Consequences:** `node.rng` is not goroutine-safe; line 865 calls `node.rng.Float64()` after unlocking `node.mu` at line 860 while other goroutines mutate `node.rng` under `node.mu`, causing a data race and potential `index out of range` panic in `math/rand`.
- **Proposed solution:** Compute `flux := 8.5 + n.rng.Float64()*3.0` before `n.mu.Unlock()` at line 860, and verify with `go test -race ./...`.
- **Behaviour after fix:** `SeleneWatchTestNode.exe` runs race-free under concurrent random detections, scenario injections, and recovery checks.
- **Review** — **Confirmed race in the simulator.** The random flash generator unlocks at `selenewatch-testnode/main.go:859` and draws flux at 864 while other goroutines can use the same generator. Draw flux with the other values before unlocking. This needs random detections enabled. A panic was not reproduced.
- **Reality check** — **Test tools only.** Only in the simulator, and only with random detections switched on. It cannot affect an observing session. A one-line fix.
- **Codex** — Agree. Keep the small simulator fix so concurrent manual and random flashes give reliable test runs.

##### H9b. Wildcard bind (`0.0.0.0:8787`) breaks LAN hosting immediately on Windows (`WSAEADDRNOTAVAIL`) *(High)*
- **Affected code:** `src/collab/collab_process.cpp:166`, `server/cmd/selenewatch-server/main.go:66`, `src/ui/collab_dialog.cpp:544`.
- **Scenario (how it is provoked):** A host follows the Listen tooltip recommendation and enters `0.0.0.0:8787` to let observers on the same LAN join, then clicks **Start Hosting**.
- **Consequences:** `SeleneWatchServer` reports `"url": "http://0.0.0.0:8787"` and `CollabServerProcess::onServerStdout()` stores it verbatim in `localUrl_`. On Windows Winsock, connecting to `0.0.0.0` fails with `WSAEADDRNOTAVAIL`, so `hostClient_->createGroup()`, `cloudflared --url`, and local test nodes all fail immediately.
- **Proposed solution:** When `url` has host `0.0.0.0` or `[::]` (or `::`), rewrite `localUrl_` to `http://127.0.0.1:<port>` for local client/tunnel/test-node connections, and display the computer's detected LAN IPv4 address (reusing `remote/phone_link` address discovery) as the shareable URL for LAN observers.
- **Behaviour after fix:** Hosting on `0.0.0.0:8787` creates the group, launches local nodes/tunnels over loopback cleanly, and gives the host a copyable LAN URL for observers on the same network.
- **Review** — **Reproduced on Windows at the socket level.** Connecting to `0.0.0.0` returned 10049 and `127.0.0.1` connected on the same port. `collab_process.cpp:173` trusts the listener address. Handle IPv6 wildcard `[::]` too. Keep separate addresses for local clients and the LAN address observers copy (`collab_dialog.cpp:1006,1303–1305`). Loopback is unusable on another observer’s PC.
- **Reality check** — **Happens in normal use.** Anyone who follows the tooltip to host on a local network meets this, and hosting then fails. Tunnel and same-PC use are not affected. Fix early.
- **Codex** — Fix early. Verify group creation on the host and joining from a second PC. A working loopback address solves only the first half of the LAN workflow.

##### H9c. No Windows Job Object: `cloudflared` and join-waiting `SeleneWatchTestNode.exe` orphan permanently on crash/kill (and stall UI on stop) *(High)*
- **Affected code:** `src/collab/collab_process.cpp:32-47,176-223,255-369`, `server/cmd/selenewatch-testnode/main.go:798-806,868-909`.
- **Scenario (how it is provoked):** (a) `SeleneWatch.exe` crashes or is ended in Task Manager while a `cloudflared` Quick Tunnel or unapproved `SeleneWatchTestNode.exe` is running. (b) The user clicks **Stop All Nodes** while test nodes are still awaiting host approval.
- **Consequences:** (a) Neither `cloudflared` nor a join-waiting `SeleneWatchTestNode.exe` exits on stdin EOF, so `cloudflared` stays alive indefinitely keeping a public `*.trycloudflare.com` tunnel open to `127.0.0.1:<port>`, and waiting test nodes spin in a 400 ms poll loop forever. (b) Because `QProcess::terminate()` is a no-op on Windows console processes, `stopAll()` blocks the UI thread for `2.3 s` per waiting node (~14 s for 6 nodes).
- **Proposed solution:** Create a Windows Job Object (`CreateJobObjectW` with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`) owned by `CollabServerProcess` / `CollabTestFleet` and assign every spawned child (`SeleneWatchServer`, `cloudflared`, `SeleneWatchTestNode`) via `AssignProcessToJobObject`; also start the stdin-EOF goroutine in `selenewatch-testnode/main.go` *before* `joinIfNeeded(ctx)` so `closeWriteChannel()` exits waiting nodes within milliseconds.
- **Behaviour after fix:** Normal stop shuts down all test nodes and tunnels immediately without freezing the UI, and even a hard crash or Task Manager kill guarantees the Windows kernel terminates `SeleneWatchServer`, `cloudflared`, and all test nodes automatically.
- **Review** — **Real lifecycle gap.** The test node waits for approval before starting its stdin reader (`main.go:195–205,798,872`). A lost server can leave it retrying. `collab_process.cpp:362–377` closes all input channels first, then waits serially, so the quoted total is conditional. Watch EOF before joining, supervise child lifetimes on Windows and avoid per-child waits on the GUI thread.
- **Reality check** — **Happens in normal use.** The leftover processes need a crash or a forced close. The pause does not: `cloudflared` does not react to its input closing, and on Windows the polite stop does not reach a console program. Stopping a tunnel therefore probably freezes the window for about 2.3 s each time (1.5 s + 0.8 s waits, `collab_process.cpp:34–48`; read from the code, not timed). Worth fixing.
- **Codex** — Worth fixing. Measure manual tunnel shutdown separately from crash cleanup. The waits in the code do not establish how long the window actually freezes.

#### 3E. Collaborative recovery pipeline & diurnal libration

##### H7a. Backward notice-hold merge lowers `startUtc` without prepending earlier frames to `hold.ser` *(High)*
- **Affected code:** `src/recording/collab_hold_store.cpp:270-291,415-429`.
- **Scenario (how it is provoked):** Station A sends a notice for `t = 10.0 s` (`hold-1` opens at `startUtc = 7.0 s` and begins writing `hold.ser` from `7.0 s`). Half a second later, Station B sends an overlapping notice for `t = 9.0 s` (`reqStart = 6.0 s`, earlier than `7.0 s`, normal with slight clock/network offsets).
- **Consequences:** `requestNoticeHold()` lowers `h->startUtc` from `7.0 s` to `6.0 s` and returns `true` without writing `[6.0 s, 7.0 s)` into the already-open sequential `SerWriter`. Later, `acquireFramesForCheck()` checks `h->startUtc <= needStart` and picks `hold-1` as a full-coverage hold even though `hold.ser` is missing all frames before `7.0 s` — dropping pre-event controls or even B's flash frame itself.
- **Proposed solution:** Only merge a new notice into an existing open hold when `reqStart >= h->startUtc` (extending `endUtc` forward only, up to the 15 s cap). When `reqStart < h->startUtc` and earlier frames exist in `liveRing_`, open a separate hold seeded chronologically from `liveRing_` (or only allow backward merge before the `Open` job has started writing).
- **Behaviour after fix:** Every `hold.ser` file contains the complete chronological frame span advertised by `[h->startUtc, h->endUtc]`, so out-of-order overlapping notices never lose early frames.
- **Review** — **Reproduced.** Two notices requested starts at −4 s and −5 s with both in RAM. The first stored frame remained at −4 s. An overlap changes the advertised start at `collab_hold_store.cpp:284`, but only a new hold seeds older frames at 315–322. Use a separate hold for missing earlier data and rank holds by actual frame coverage. Even a fresh hold can start late if the byte cap already evicted frames.
- **Reality check** — **Unlikely in practice.** The start time is wrong, but the usual case is harmless. Two stations seeing the same flash differ by a fraction of a second, so only a few comparison frames are missing. Each hold starts two seconds before the search window. The flash itself is lost only if the later notice is for something more than two seconds earlier. Low priority.
- **Codex** — Lower priority is reasonable. The lost second was reproducible. Even when it contains only controls, the stored coverage should describe the frames actually available.

##### H7c. Guard 3 ignores `controlSpanSec`, scores all frames of merged 15 s holds, and evaluates control frames in-sample *(High)*
- **Affected code:** `src/recording/collab_recovery_checker.cpp:175-186,209-239,315-318,337-342`.
- **Scenario (how it is provoked):** Two flashes occur 6 s apart and merge into one 15 s hold (`~450–900` frames), or any longer merged hold is checked.
- **Consequences:** `req.controlSpanSec` is unused; every non-target frame in the 15 s hold enters `controlIdx`. A second flash inside the merged hold spikes `controlMax >= limitSigma` and falsely rejects the first flash as `inconclusive` (`elevated_control_noise`). Even on pure Gaussian noise, taking `max` over 500+ control frames against a threshold calibrated for ~60 target frames inflates false-rejection rates dramatically. On tiny control sets (4–8 frames), non-leave-one-out median/MAD suppresses `controlMax`.
- **Proposed solution:** Select control frames strictly within symmetric pre/post bands bounded by `req.controlSpanSec` (e.g. `halfWin + 0.2 s < |dt| <= halfWin + 0.2 s + controlSpanSec`, capped to a comparable trial count with robust/leave-one-out handling).
- **Behaviour after fix:** Control noise is measured consistently regardless of hold merging, dual flashes do not invalidate each other, and `inconclusive` triggers only on genuine elevated seeing/glare noise.
- **Review** — **Reproduced.** Adding a second spot at +2.5 s, outside controls ending at +2.0 s, changed `supporting_signal` to `inconclusive` with `elevated_control_noise`. RAM is trimmed at `collab_hold_store.cpp:393`, while disk supplies the whole hold. The checker uses all off-target frames both to fit the background and to test it (`collab_recovery_checker.cpp:175–186,210–239,314–318`). Apply one time window to both sources and compare the same event alone and in a merged hold. Measure the effect of excluding each control from its own fit before recalibrating.
- **Reality check** — **Unlikely in practice.** The comparison frames are scored only within about 20 px of the reported position. A second flash elsewhere on the Moon does not matter; it must be in almost the same place within 15 seconds. For ordinary noise, a full 15-second hold raises the calculated false-rejection chance to about 3%, not dramatically. Low priority.
- **Codex** — I would retain Medium. The second spot must indeed be nearby, but the 3% estimate has not been validated against correlated lunar noise. Enforce the requested time range first and test threshold changes separately.

##### H7d. Guard 4 tests raw spatial intensity across all control frames, falsely rejecting real flashes on bright lunar features *(High)*
- **Affected code:** `src/recording/collab_recovery_checker.cpp:350-384`.
- **Scenario (how it is provoked):** A real faint lunar impact flash occurs on or beside a bright crater rim, central peak, or bright ray (such as Aristarchus or Proclus) during a hold with `2–4 px` total stabilization drift.
- **Consequences:** Guard 4 checks raw `frameIntensity(f, bestX, bestY)` against the local 5×5 spatial outer-ring median/MAD across *all* control frames — without subtracting the aligned lunar terrain (`bgGrid`) and without filtering to frames that have actually drifted `>= 2 px` away from `(bestX, bestY)` relative to `bestFrameIdx`. Because the real bright crater rim still sits over `(bestX, bestY)` in >= 50% of control frames, Guard 4 falsely rejects the real flash as `checked_negative` (`fixed_sensor_pixel_rejected`).
- **Proposed solution:** Only test fixed-sensor-pixel persistence on control frames whose cumulative drift relative to `bestFrameIdx` is at least `2.0 px` (`hypot(dx - bestDx, dy - bestDy) >= 2.0`), and measure excess over the *lunar-aligned* background rather than raw spatial contrast on un-drifted frames. Add a regression test in `tests/collab_tests.cpp` placing a real flash on a bright lunar crater feature with 3 px drift plus a hot pixel on a drifting scene.
- **Behaviour after fix:** Real flashes on bright lunar features pass Guard 4 cleanly while true fixed-sensor hot pixels (which stay bright on `(bestX, bestY)` even after the Moon has moved >= 2 px away) are reliably rejected.
- **Review** — **Credible false rejection.** A two-pixel span anywhere in the sequence enables the raw ring test for every control (`collab_recovery_checker.cpp:350–378`). Most controls can still show the same bright feature at the peak pixel. Compare controls displaced relative to the peak and test a moving crater rim alongside a fixed hot pixel. Insufficient displacement alone cannot establish a defect.
- **Reality check** — **Unlikely in practice.** The faint flash must fall on a small feature that stands out in single frames in at least half of the comparison frames, while the image also moves by 2 px. The night side is mostly smooth and dim, so this means a few bright spots such as Aristarchus. The result is wrong when it happens, so it is worth a test, but it is rare.
- **Codex** — Agree on the limited scope. Test the same injected flash beside a bright feature with and without drift, alongside a fixed hot pixel, before changing the rejection rule.

##### H7e. Deferred recovery check lacks self-report re-check and group/session generation guard *(High)*
- **Affected code:** `src/ui/collab_dialog.cpp:193-216,1203-1255`.
- **Scenario (how it is provoked):** Two stations detect the same bright flash simultaneously; Partner B's immediate report arrives 200 ms before our own report is acknowledged, so `CollabDialog` schedules a 2.5 s deferred recovery check (or an observer disconnects from Group A and joins Group B while a check is in flight).
- **Consequences:** When the 2.5 s timer fires, it does not re-check `observerClient_->snapshot()` to see if our own station already reported `eventId` (or a related event); it runs recovery on our own bright flash, writes a **duplicate clip** into `events/`, and submits a redundant self-check (or posts Group A's check onto Group B's sequential `eventId`).
- **Proposed solution:** Store a monotonic `observerSessionGen_` incremented on every join/disconnect; capture it in both the deferred `QTimer::singleShot` lambda and `CollabRecoveryRequest`. Before enqueuing on timer fire, re-check `observerSessionGen_` and re-verify that our station has not reported `eventId` (or any `relatedEventIds`) and has no active/queued local report for that UTC window; re-check `observerSessionGen_` again in `onRecoveryCheckFinished()`.
- **Behaviour after fix:** Simultaneous multi-site detections never spawn duplicate promoted clips or self-checks, and switching groups discards all stale in-flight checks cleanly.
- **Review** — **Confirmed.** The duplicate check at `collab_dialog.cpp:1208–1229` precedes the timer. At 1257–1259 only readiness is checked and at 226 promotion precedes even the role check. Revalidate group, station, run and related reports at dispatch and completion. Include pending local solves and queued reports as required by protocol rules 2–3. A ready new group can reuse an event ID.
- **Reality check** — **Happens in normal use.** **One of the most important items.** Two stations seeing the same flash is the purpose of the feature, and a partner’s report can easily arrive before the server has answered ours. In the Recover role this produces a duplicate clip and an unnecessary check. The group switch in the same item is rare. Fix early.
- **Codex** — Fix early. A partner can report while our own result is pending. Recheck before starting work and before promotion. A duplicate clip requires the second search to pass, so it is a possible outcome of the race.

##### H7f. Playback UTC wire alignment late on post-clip solves/clips, undated Frame-0 56-year jump, and real SER playback tagged as `TEST DATA` *(High)*
- **Affected code:** `src/ui/mainwindow.cpp:5576-5577,5590-5591,5857-5858`, `src/recording/collab_hold_store.cpp:566-569,740-742,755`.
- **Scenario (how it is provoked):** An observer tests collaboration locally using a real historical `.ser`/`.avi` recording (dated or undated) without locked pre-solve (post-clip solve), or triggers a Recover hold on a real SER playback.
- **Consequences:** (1) `onFlashSolveFinished()` and `onClipWritten()` stamp `capture_utc = currentDateTimeUtc()` when the solve/write *finishes* (5–30 s after the flash and after `onCandidateStarted()` sent the notice), breaking the server's ±2 s matching window. (2) In `readHoldFromDisk()`, `sourceUtcMs != 0` treats frame 0's `0 ms` relative offset on an undated recording as absent and falls back to `SerWriter`'s anchored 2026 trailer, giving frame 0 a 2026 timestamp and frame 1 `1970-01-01T00:00:00.033Z` (-56 year jump). (3) Passing `frame->testSource || frame->replayed` to `SerWriter::start()` stamps `"SeleneWatch TEST DATA"` into `hold.ser` for *non-test* real SER playbacks, marking promoted clips as `contains_test_signal: yes`.
- **Proposed solution:** (1) Capture the playback wire UTC onset time when the flash episode starts and carry it into `flushImmediateCollabEpisode()`, `PendingFlashSolve`, and `onClipWritten()` so notices and solved reports always share the exact onset wire UTC. (2) Store an explicit `source_utc_known` boolean in `hold_frames.txt` instead of using `0` as a sentinel, and preserve full 100 ns ticks (`ser_ticks`) for dated frames. (3) Pass only `frame->testSource` (not `frame->replayed`) as `testSource` to `SerWriter::start()`.
- **Behaviour after fix:** Local SER/AVI playback testing matches notices and post-clip reports within milliseconds, undated recordings preserve monotonic timestamps across frame 0, and real recordings keep accurate non-test provenance.
- **Review** — **Reproduced the disk errors.** An unmarked undated replay came back marked as test data with frame 0 in 2026 and frame 1 at 0.05 s from the Unix epoch. Completion time can differ from notice time (`mainwindow.cpp:5489,5591,5858`). Carry one playback wall time from onset and retain the original source clock separately. Zero is a valid relative timestamp (`ser_reader.cpp:380–394`). Restore source time at full precision and preserve actual test marks independently of replay (`collab_hold_store.cpp:566–569,740–758`). Test an undated first frame and a delayed solve of a real recording.
- **Reality check** — **Needs particular conditions.** Only when playing back recordings, or for a camera without usable time stamps. Dated live frames are not affected. It matters because playback is how collaboration is tested, and a real recording can be labelled as test data. Worth fixing.
- **Codex** — Keep in the recovery work. Dated live capture avoids this playback problem. Verify a delayed solve against the original notice time and compare the replayed frames’ source times and test flags before and after the disk round trip.

##### H12. Recovery reports substitute the sender’s uncertainty for the measured offset *(High — added from follow-up review, 23 December 2026)*
- **Affected code:** `src/recording/collab_recovery_checker.cpp:109–112,161,207–208,310,324–335`, `src/ui/collab_dialog.cpp:231–241`, `src/collab/collab_types.cpp:497–502`.
- **Scenario & consequences (trigger and impact):** A partner reports a position with 10 km uncertainty. In a synthetic check the predicted and winning pixels were both `(40, 40)`. Changing only the sender’s uncertainty from 4 to 10 km changed the serialized `offset_km` from 4 to 10 (`collab_types.cpp:497–502` writes `check.positionErrorKm` — copied from the sender's uncertainty — directly as `offset_km`). `collab_dialog.cpp:231–241` also copies only part of the outcome, so reviewers lose the actual search window (`checked_start_utc`/`checked_end_utc`), local exposure, valid/dropped frame counts, and `trials_tested` needed to interpret a check. See [the v1 check fields](docs/collab-protocol-v1.md) and M7a.
- **Proposed solution & verification (fix and check):** Calculate actual lunar separation (`offset_km`) at the winning frame from its drift-corrected projection and fitted spot position (omitting `offset_km` when unavailable, e.g. on `checked_negative`/`unable_to_check`), and populate local exposure, actual checked coverage, valid/dropped frame counts, and `trials_tested` on the wire `check` message. Vary only the sender uncertainty for a centered and a displaced synthetic spot and verify the wire values and exported checks.
- **Behaviour after fix:** Wire `check` messages and offline reports show the true measured lunar offset from the reported position along with full local search coverage, frame/drop counts, and trials tested.
- **Reality check** — **Happens in normal use.** Every supporting check sends the wrong value for `offset_km`. It does not change the verdict, but the record states a measurement that was never made. Worth fixing.
- **Codex** — Fix early. A centered spot produced different reported offsets when only the sender uncertainty changed. Keep the measured separation and the search uncertainty separate throughout the check and export.

##### M1. Missing diurnal-libration recomputation in `CollabRecoveryChecker` (and periodic overlay/FOV refresh) *(Medium)*
- **Affected code:** `src/recording/collab_recovery_checker.cpp:130-165`, `src/ui/mainwindow.cpp:3067-3075,5460-5478`.
- **Scenario (how it is provoked):** A Recover-mode watch runs locked for 3–6 hours, during which topocentric diurnal libration shifts the Moon's apparent centre by ~1–2° (~30–60 km).
- **Consequences:** `evaluateCollabRecovery()` projects partner coordinates with the frozen solve-time `lon0Deg`/`lat0Deg`, shifting the predicted pixel outside `searchRadiusKm` (6–35 km) and producing false `checked_negative` or `outside_fov` outcomes; live overlay and `fovProjector_` drift similarly over multi-hour runs.
- **Proposed solution:** Recompute `computeLunarEphemeris(frameUtc, site.latitudeDeg, site.longitudeDeg)` inside `evaluateCollabRecovery()` (matching `flash_photometry.cpp:262-273` and `mainwindow.cpp:5564-5570`) and refresh `lon0Deg`/`lat0Deg` for `fovProjector_` and `updateFlashesLunarOverlay()` periodically (e.g. every 60 s).
- **Behaviour after fix:** Recovery searches, live overlays, and FOV projections stay selenographically accurate across an entire all-night session.
- **Review** — **Real inconsistency, variable impact.** Immediate reports refresh the ephemeris at `mainwindow.cpp:5564–5569`. Recovery and the field projector reuse the original view with translation only. Compare the projected pixel at the same source time across these paths, including dated replay. Preserve fitted or undated geometry when no reliable replacement exists. The size of the miss depends on the observation.
- **Reality check** — **Needs particular conditions.** **Do not implement as written: the proposed fix can make positions worse.** The size quoted (30–60 km) is overstated, because stabilization already follows most of the movement. When the lock is on lunar terrain, the shift already contains the libration, and refreshing the view adds it a second time. A simple geometric model, not the program itself, gave these median errors after 4 hours: **about 2 km with today’s recovery method, about 14 km with the proposed refresh**. With a lock on the whole disk or the limb it is the other way round (about 14 km today, near zero refreshed). **This also raises a new question:** immediate reports and clip worksheets already refresh the view (`mainwindow.cpp:5564–5570`, `flash_photometry.cpp:262–273`), so their positions may drift by about 3–4 km per hour with a terrain lock. Decide by lock type, and test on a long recording first.
- **Codex** — **Investigate before implementation.** I agree that a blanket refresh can count terrain motion twice. The stabilizer can track a surface feature or the disk centroid (`src/session/frame_stabilizer.h:13–22`). Use a long dated sequence with both lock methods and known landmarks near and far from the anchor. Compare recovery, overlay, immediate reports and worksheets at identical source times. The kilometre estimates come from a geometric model. The application’s actual errors still need measurement.

##### M4a. Scalar `activeNoticeObsId_` corrupts overlapping unlocked notices *(Medium)*
- **Affected code:** `src/ui/collab_dialog.h:202`, `src/ui/collab_dialog.cpp:1933-2010`, `src/ui/mainwindow.cpp:5480-5604`.
- **Scenario (how it is provoked):** While unlocked (e.g. noisy seeing/shimmer firing two triggers within ~10 s), Flash 2 triggers while Clip 1 is still finishing its quiet tail / post-clip solve, or a clip is evicted (`skipped_queue_full`) / `not_applicable`.
- **Consequences:** Flash 2 overwrites scalar `activeNoticeObsId_`; when Clip 1 finishes (or fails to solve), it consumes or cancels Flash 2's notice, prematurely deleting partners' scratch holds for Flash 2 and orphaning Flash 1's notice.
- **Proposed solution:** Map notices per clip/candidate (`QHash<uint64_t, QString>` keyed by clip/candidate ID instead of a single scalar `activeNoticeObsId_`), and cancel the specific clip's notice on eviction/`not_applicable`.
- **Behaviour after fix:** Overlapping unlocked flashes maintain independent notice lifecycles without cancelling or orphaning each other's holds.
- **Review** — **Confirmed when a second clip starts before the first solve returns.** `collab_dialog.cpp:2176,2235–2242` assigns and consumes a single ID. Two triggers merged into one clip are a different case. Carry the observation ID through the clip and solve, clear it on disconnect and test reversed completion order with one failed solve.
- **Reality check** — **Needs particular conditions.** Only without locked lunar coordinates, when a second detection comes before the first solve ends (typically 5–30 s). On a night with many false triggers that is plausible. With locked coordinates it does not happen. Worth fixing.
- **Codex** — Agree. False triggers can overlap during an unlocked solve. Completing the second solve first should still resolve the correct notice, even if the first solve fails.

##### M5a. Incomplete promoted-clip metadata, streaming cache-cap enforcement & `Session::watch_` race *(Medium)*
- **Affected code:** `src/recording/collab_recovery_checker.cpp:391-438`, `src/recording/collab_hold_store.cpp:213-235,293-294,559-575,749-758`, `src/session/session.cpp:100-114,163,433,812-826,1020,1727`.
- **Scenario (how it is provoked):** (a) Every time a promoted recovery clip renders `00_overview.png` and `event.txt`. (b) When **Disk reserve** changes via `setCaptureSettings()`, when high-rate streaming holds exceed `cacheBudgetBytes_`, or when UI and source threads concurrently access `Session::watch_` or `lockedLunarSolve_`/`stabilizerGeneration_`.
- **Consequences:** (a) `trig.intervalTime == 0` produces a negative 57-year offset in `00_overview.png`; `framesBefore`/`framesAfter`/`pointWidth`/`steadyTimestamp`/`sourceDroppedFrames` are omitted, and half-integer `cumDx` splits shift by 1 px in `writeFlashPhotometry()`. (b) Streaming writes ignore cache cap/reserve, `setCaptureSettings()` never updates `collabHolds_`, and unsynchronized reads of `watch_` / `(lockedLunarSolve_, stabilizerGeneration_)` are C++ data races.
- **Proposed solution:** Populate `trig.intervalTime`, `framesBefore`/`framesAfter`, `brightPixelCount`, `clip.pointWidth`, `steadyTimestamp`, and `sourceDroppedFrames` (persisting the latter two in `hold_frames.txt`), and store `sensorDx = floor(cumDx)` so `stabilizationDx` stays in `[0, 1)`. Check cache cap inside `workerLoop` before writing frames, call `collabHolds_.configure()` from `setCaptureSettings()`, and protect `watch_` and `(lockedLunarSolve_, stabilizerGeneration_)` consistently under `requestMutex_`.
- **Behaviour after fix:** Promoted recovery clips produce accurate overviews and full evidence metadata, scratch cache caps/reserves stay enforced continuously, and `Session` state access is race-free.
- **Review** — **Several real issues with different causes.** `event_writer.cpp:285–292` subtracts a frame interval from an unset trigger interval. Live intervals use a steady clock, so the quoted offset is not universal. Restore source times, drop counts and trigger metadata, and test ±0.5 px round trips. Check space during appends at `collab_hold_store.cpp:745–765`. `watch_` can race with a preview change (`session.cpp:163,1060`). The locked solve and atomic generation can form a mismatched pair at 101–112, which is a consistency issue. Capture them together.
- **Reality check** — **Happens in normal use.** The missing trigger time affects every recovered clip, and its overview shows a meaningless “before the trigger” time. The disk-limit part needs a nearly full cache. The `watch_` race is theoretical. Fix the clip details first.
- **Codex** — Fix the trigger and frame metadata first. Keep cache limits and consistent state snapshots in scope. Review the unlocked `watch_` read against preview changes even if the timing is difficult to reproduce.

#### 3F. Client/Host offline reports & protocol polish

##### H9e. `syncEventsFromSnapshot()` permanently stamps `fovChecked = true, inMyFov = false` while lunar coordinates are NOT locked *(High)*
- **Affected code:** `src/collab/collab_session_log.cpp:535-550`, `src/ui/mainwindow.cpp:3067-3075`.
- **Scenario (how it is provoked):** An observer connects to a watch group with a camera/SER running in Preview or Monitoring *before* clicking **Determine Lunar Coordinates** (or after losing stabilization lock), receives a partner flash event, and later locks coordinates.
- **Consequences:** `fovProjector_` writes `frameW = lastFrameWidth_; frameH = lastFrameHeight_;` before checking `!flashesLockedSolve_` and returning `std::nullopt`. `syncEventsFromSnapshot()` never checks `context_.lunarCoordsLocked`, so it permanently stamps `fovChecked = true, inMyFov = false` (`"no"` instead of `"unknown"`), never re-checking when coordinates lock and hiding missed in-FOV flashes from Bucket 2 ("Group Hits Inside My FOV").
- **Proposed solution:** Gate the FOV projection block in `syncEventsFromSnapshot()` on `context_.lunarCoordsLocked` (and return `frameW = frameH = 0` from `fovProjector_` when unlocked), keeping unlocked events accurately marked `"unknown"`.
- **Behaviour after fix:** Events arriving while lunar coordinates are unlocked stay accurately labelled `"unknown"` instead of falsely `"no"`, and events arriving while locked populate Bucket 2 accurately.
- **Review** — **Confirmed.** `mainwindow.cpp:3067–3074` returns positive dimensions even without a solve. The logger sets the one-time flag before checking the projection (`collab_session_log.cpp:535–550`). Keep coverage unknown without applicable geometry. A later lock can only establish past coverage if it belongs to the same field and reference.
- **Reality check** — **Happens in normal use.** Any event that arrives before the coordinates are locked is marked “not in my field” for good, so it is missing from the list of events to inspect. Connecting first and locking later is a normal order. Fix early.
- **Codex** — Fix early. Keep coverage unknown until a valid projection is available for that event’s field. A later lock after repointing cannot establish where an earlier flash fell.

##### H9f. `writeClientReport()` misclassifies negative/unable checks as confirming evidence, and `recordLocalClipSaved()` never binds promoted recovery clips *(High)*
- **Affected code:** `src/collab/collab_session_log.cpp:375-391,415-473,866-869,931-954`.
- **Scenario (how it is provoked):** (a) Two partners confirm a flash (`ConfirmedMultiSite`) and our station replies `unable_to_check` or `checked_negative`; or a partner sends a single-site flash and we reply `checked_negative`. (b) Our Recover-mode station detects a faint supporting flash and promotes a clip (`collab_origin:`) into `events/`.
- **Consequences:** (a) `writeClientReport()` treats every non-empty `myContribution != "none"` identically to `supporting_signal`, placing `unable_to_check` / `checked_negative` / `inconclusive` into Bucket 1 ("Confirmed With My Evidence", hiding in-FOV misses from Bucket 2) or Bucket 3 ("My Single-Site Detections"). (b) `recordLocalClipSaved()` only searches `byObsId_` (which recovery checks never populate), so promoted recovery clips always show `"No local clip bound"`; and when a reported clip binds, `byEventId_.insert(...)` overwrites existing FOV fields (`fovChecked`/`inMyFov`/`predictedX`/`predictedY`). Also `recordOutgoingReport()` can bind two simultaneous clips within 2.5 s to the same clip folder.
- **Proposed solution:** (a) Distinguish `iSupported = (link.myContribution == "supporting_signal")` from non-supporting check outcomes so only `iReported || iSupported` enters Bucket 1 or Bucket 3 (keeping `checked_negative`/`unable_to_check`/`inconclusive` in Bucket 2 if in-FOV or Bucket 4 otherwise, with the check status displayed). (b) Pass `collabOrigin` (or `eventId`) from `onClipWritten()` into `recordLocalClipSaved()` to bind promoted clips directly in `byEventId_`; merge clip fields onto existing `byEventId_` entries instead of replacing the struct; and track bound clip paths so two simultaneous reports never bind to the same clip folder.
- **Behaviour after fix:** Client reports categorize observer evidence accurately across all four buckets, preserve FOV hints when clips bind, and link every promoted recovery clip's `event.ser`, `flash-1.html`, and `00_overview.png` cleanly.
- **Review** — **Real report classification and linkage errors.** `collab_session_log.cpp:941–955,1096–1104` counts any check as participation in a detection bucket, even an inability to check. This does not change `ev.tier()`. Show the actual result separately. Saved clips match the first outgoing report within 2.5 seconds at 422–436, so a recovery can even attach to the wrong report. Carry its event ID through the writer.
- **Reality check** — **Happens in normal use.** **One of the most important items.** Every recovery check, even “not seen” or “unable to check”, is counted as the observer’s own evidence. The report can say “Confirmed with my evidence” when the station saw nothing. Fix early.
- **Codex** — Fix early. A negative check is useful evidence of a search, but cannot corroborate a flash. Show negative, inconclusive and unavailable outcomes explicitly and link a promoted clip by event ID.

##### H9g. Finalized Host/Client reports overwritten with empty 0-event snapshots by late `fetchHostExport()` or post-stop clicks *(High)*
- **Affected code:** `src/collab/collab_client.cpp:110-140,563-572`, `src/ui/collab_dialog.cpp:1780-1798,1831,1843,1926-1940,2376-2398`, `src/collab/collab_session_log.cpp:259-271,611-618,922-929`.
- **Scenario (how it is provoked):** (a) The host clicks **Close Group** (which starts async `fetchHostExport`) and immediately clicks **Stop Server** (which writes the real report and calls `disconnectSession()`, wiping `state_ = {}`). (b) After stopping the server or disconnecting, the user clicks **Generate / Open Report** or **Generate / Open My Report** to view the saved report.
- **Consequences:** `fetchHostExport` still runs `callback(false, ...)` after `sessionGen_` changes, and `writeHostReportWithExport` ignores `ok` and re-runs `writeHostReport()` with the wiped empty snapshot — atomically overwriting `group_report.html`, `events.csv`, `observations.csv`, and `group_summary.json` with 0 stations and 0 events. Clicking **Generate / Open Report** after disconnect similarly overwrites saved reports (and clears `collab_summary.json` so `report.html` drops the Collaborative Watch section).
- **Proposed solution:** Suppress `fetchHostExport`'s callback whenever `gen != sessionGen_` (matching `createInvite`) and abort all active host/export replies in `abortActiveReplies()`; cache the last non-empty `CollabSnapshot` (and map PNG) before clearing on disconnect, and when a session is already finalized/disconnected, have **Generate / Open Report** open the existing saved `group_report.html` / `client_report.html` (or regenerate from the cached final snapshot) instead of overwriting with an empty live snapshot.
- **Behaviour after fix:** Finalized Host and Client reports are never clobbered by late callbacks or post-session button clicks, and **Generate / Open Report** reliably opens the completed session report after stopping or disconnecting.
- **Review** — **Confirmed overwrite path.** `collab_client.cpp:594–597` calls back after disconnect. `collab_dialog.cpp:2377–2385` regenerates from the current snapshot even on failure. `closeSession()` retains the directory (`collab_session_log.cpp:261–273`), and the buttons remain enabled at 1844 and 1857. Bind export replies to the original session, open saved files after disconnect and compare their contents before and after a delayed reply. See H13 for an earlier point where results can go missing.
- **Reality check** — **Happens in normal use.** **One of the most important items.** Case (b) needs no special timing: stop or disconnect, then click the report button, which stays enabled. The saved report is replaced by an empty one. Fix first.
- **Codex** — Top priority alongside H13. Test reopening after disconnect and a late export callback independently. Both must leave the saved report, tables and watch summary intact.

##### H13. Opening an interim report can omit the rest of the night from the final report *(High — added from follow-up review, 23 December 2026)*
- **Affected code:** `src/ui/collab_dialog.cpp:1920,1944,1998,2042,2331,2384–2389,2448–2461,2474–2489`.
- **Scenario & consequences (trigger and impact):** An observer generates/opens a Host or Client report mid-watch to preview Event A, then receives Event B (and/or saves more local clips), and later disconnects the client or stops the server. Because `collab_dialog.cpp:2384–2389,2448–2461` marks `hostReportWrittenForSession_` / `clientReportWrittenForSession_ = true` on *any* successful report write, `finalizeHostSession()` / `finalizeClientSession()` (`2474–2489`) skips regenerating on Stop/Disconnect — silently omitting Event B and the rest of the night from the saved HTML and CSV reports. (This occurs independently of, and earlier than, the overwrite race in `H9g`.)
- **Proposed solution & verification (fix and check):** Distinguish an interim live preview from finalization: keep live report generation re-writable, and always write the final report once from the last valid snapshot and evidence links right before clearing/closing the session on Stop/Disconnect (setting the finalized flag only then, so post-stop clicks open the finalized files unchanged per `H9g`). Generate after Event A, receive Event B, then Stop/Disconnect; confirm both events and their links appear in the final HTML and CSV, and verify reopening afterwards leaves the files unchanged.
- **Behaviour after fix:** Checking a report mid-watch never prevents later events or clips from being written into the final end-of-session report.
- **Reality check** — **Happens in normal use.** **One of the most important items.** Opening a report during the watch is natural, and everything after it is then missing from the final report unless the observer creates it again before stopping. Fix first, together with H9g.
- **Codex** — Top priority alongside H9g. Generate a report after event A, receive B, then stop without clicking Generate again. Both events and their evidence links must survive finalization.

##### M7a. `buildCollabCheckJson()` drops `measuredUtc`/`<= 0` sigma; `403 group_closed` shown as `Revoked`; closed/expired group enforcement *(Medium)*
- **Affected code:** `src/collab/collab_types.cpp:486-504`, `src/collab/collab_client.cpp:526-532`, `server/internal/store/store.go:793-824,946-1064`.
- **Scenario (how it is provoked):** (a) A C++ client posts `checked_negative` or `unable_to_check` (often with `peak_sigma <= 0`); (b) a client posts a message right as the host clicks **Close Group**; (c) a host clicks **Approve** or **Generate Invite** after closing a group or after `closes_utc` elapses.
- **Consequences:** (a) `buildCollabCheckJson()` drops `measuredUtc` and `<= 0` sigma, leaving blank UTC columns in `observations.csv` and `client_report.html`. (b) HTTP 403 `{"error":"group_closed"}` sets `CollabConnectionState::Revoked` instead of `Closed`, misleading the observer into thinking they were kicked. (c) `ApproveJoin` and `CreateInvite` succeed on closed groups, and `closes_utc` never closes an unattended group.
- **Proposed solution:** Serialize `measured_utc` and finite `peak_sigma` (including `<= 0`) in `buildCollabCheckJson()`, distinguish `group_closed` (`Closed`) from `forbidden` (`Revoked`) in `CollabClient`, and enforce `groups.closed` and `now < closes_utc` across invites, joins, approvals, and messages.
- **Behaviour after fix:** Check timestamps and residuals appear reliably in reports, closing a group shows `"Closed"` (not `"Revoked"`), and closed/expired groups stop admitting new members cleanly.
- **Review** — **Reproduced both closed-group writes.** The store accepted a new invite and approved an existing pending join after closure. It already rejects new join requests and messages (`store.go:850–852,1271–1274`). Apply the same deadline and closed-state policy consistently. `collab_client.cpp:551–556` conflates closure with revocation. Distinguish an unmeasured score from a measured zero in the wire format. See H12.
- **Reality check** — **Happens in normal use.** Mixed. (a) Every “not seen” or “unable to check” reply lacks its time: normal use. (b) “Revoked” instead of “Closed” needs a message sent just as the group closes: unlikely. (c) Invites after closing were reproduced on the server, but the window disables that button, and an unattended group staying open does little harm. Fix (a); the rest is optional.
- **Codex** — Prioritize missing times and measured zero values. Keep the closed-group enforcement as a separate server correction. A disabled desktop button covers only one way of using the server.

##### M8a. `my_evidence.csv` mixes local checks into partner feedback counts and fails to exclude/mark superseded partner checks *(Medium)*
- **Affected code:** `src/collab/collab_session_log.cpp:958-991`.
- **Scenario (how it is provoked):** A Recover-mode observer exports `my_evidence.csv` for a watch where they submitted a check or where a partner both checked and later reported an event.
- **Consequences:** `supporting_checks`, `negative_checks`, and `inconclusive_checks` include this station's own check (disagreeing with `other_reports` / `feedback_summary`), and `feedback_summary` includes partner checks superseded by an independent report from the same station, disagreeing with `client_report.html`.
- **Proposed solution:** Align `my_evidence.csv` partner check counts and `feedback_summary` with `client_report.html` (excluding self checks and excluding/marking superseded partner checks per Rule 4).
- **Behaviour after fix:** `my_evidence.csv` and `client_report.html` report identical partner feedback numbers.
- **Review** — **Confirmed inconsistency.** `collab_session_log.cpp:979–1000` excludes me from feedback text but counts effective checks for the entire event. The text includes checks superseded by reports. Derive counts and text from the same partner-only selection and mark superseded entries separately. Test one local negative and one partner check followed by a report.
- **Reality check** — **Happens in normal use.** The counts differ whenever this station also sent a check. Only `my_evidence.csv` is affected. A small, easy fix.
- **Codex** — Agree. Check the CSV against the HTML for a local check and a partner check later superseded by a report. Both outputs should count the same effective partner feedback.

#### 3G. Release packaging & license compliance

##### M9. Packaging license notices for 9 indirect Go dependencies & missing CMake `SeleneWatch` -> `SeleneWatchServer` dependency *(Medium)*
- **Affected code:** `packaging/licenses/Go-and-sqlite-LICENSE.txt`, `server/go.mod:7-16`, `CMakeLists.txt:254-288,377`, `packaging/package.cmake:18-21`, `packaging/check_package.ps1:67`.
- **Scenario (how it is provoked):** Building a Release package (`Release-packages`) or running a targeted build (`cmake --build out/build/release --target SeleneWatch`) after editing Go server code, or configuring Release on a machine without Go.
- **Consequences:** 9 indirect MIT/BSD-3-Clause Go modules compiled into `SeleneWatchServer.exe` (`dustin/go-humanize`, `google/uuid`, `mattn/go-isatty`, `ncruces/go-strftime`, `remyoudompheng/bigfft`, `golang.org/x/sys`, `modernc.org/{libc,mathutil,memory}`) lack their notices in `Go-and-sqlite-LICENSE.txt`; `--target SeleneWatch` leaves `SeleneWatchServer.exe` stale; and a Release package built without Go silently passes `check_package.ps1` with a broken **Start Hosting** button.
- **Proposed solution:** Append the verbatim copyright/license notices for all 9 indirect Go modules to `packaging/licenses/Go-and-sqlite-LICENSE.txt`, add `add_dependencies(SeleneWatch SeleneWatchServer)` when `SELENEWATCH_GO` is set, and fail in `make_release.ps1` unless `-AllowWithoutGo` is explicitly passed when packaging Release without Go.
- **Behaviour after fix:** Release binaries satisfy full third-party attribution requirements, targeted builds keep `SeleneWatchServer.exe` fresh, and release builds never silently drop the server binary.
- **Review** — **Partly confirmed.** Windows `CGO_ENABLED=0 go list -deps` for the server found eight of the nine indirect modules listed above. `google/uuid` was absent. Compare notices with the actual release binary and module licenses. `CMakeLists.txt:254–285` uses optional `ALL` targets, so a desktop-only build can skip updates. `check_package.ps1:63–65` checks pairing only. Keep Go optional for development and explicitly check for hosting in releases that promise it.
- **Reality check** — **Happens in normal use.** This concerns every release that includes the server. The current `SeleneWatchServer.exe` contains eight of the listed modules, without `google/uuid`, confirmed from the built file. Their notices are missing. Fix before the next release. The other two parts affect developers only.
- **Codex** — Resolve before the next release. The built executable and the dependency listing agree on eight indirect modules for this build. Check the actual release binary again when packaging.

---

### Group 2 — Situational / borderline issues (Implement easy fixes; defer complex situational ones)

#### 2A. Easy fixes — Implement

##### C5. Use-after-destruction crash in `~MainWindow()` / `~CollabDialog()` *(Critical — 3-line fix)*
- **Affected code:** `src/ui/mainwindow.cpp:1082-1143,3035-3098`, `src/ui/collab_dialog.cpp:157-164,2491-2499`.
- **Scenario (how it is provoked):** Exiting SeleneWatch via a path where `MainWindow` is destroyed without `closeEvent` having finalized the client report (e.g. `QApplication::quit()`, OS session shutdown, test teardown, or an earlier write error in `closeEvent`).
- **Consequences:** `collabDialog_` is destroyed in `~QObject()` *after* `~MainWindow()` resets `session_` and destroys `MainWindow` members; `~CollabDialog()` invokes raw-`[this]` callbacks and crashes.
- **Proposed solution:** In `MainWindow::~MainWindow()` (before `session_.reset()`), call `if (collabDialog_) { collabDialog_->shutdownAll(); delete collabDialog_; collabDialog_ = nullptr; }` (and increment `flashesSolveGen_` + cancel `flashesLunarClient_`), and guard `MainWindow` callbacks with `QPointer<MainWindow>`.
- **Behaviour after fix:** Closing or destroying `MainWindow` by any exit path finalizes reports and stops child processes safely while `Session` is still alive.
- **Review** — **Real lifetime hazard, conditional crash.** `mainwindow.cpp:1142` resets the session before child teardown. An unfinished client report can still call the context provider at 3036–3054 through `collab_dialog.cpp:2426–2436,2483–2499`. Normal close already calls shutdown at 2344. Destroy the dialog and clear its pointer while the window state is valid. Test direct destruction and an earlier report write failure. Cancel the Flashes generation before joining the worker.
- **Reality check** — **Unlikely in practice.** Closing the window normally already shuts this down first. A crash needs an unusual exit, or a report that failed to save during closing. Not Critical, but the fix is small and worth keeping.
- **Codex** — I agree a normal close makes this less likely. Keep the small fix. A failed report write should never leave shutdown dependent on a window whose session has already been destroyed.

##### H10. Pressing Escape during the first 4 s of AVI export hides the viewer and leaves a headless process finishing uncancelled *(High — ~5-line fix)*
- **Affected code:** `src/ui/clip_viewer_dialog.h:53-54`, `src/ui/clip_viewer_dialog.cpp:100-110,892-932`, `src/app/main.cpp:94-101`.
- **Scenario (how it is provoked):** Opening a large SER via **Open in SeleneWatch**, clicking **Export AVI…**, and pressing **Escape** within the first 4 seconds before Qt's default 4000 ms `QProgressDialog::minimumDuration` makes the modal dialog visible.
- **Consequences:** `ClipViewerDialog` overrides `closeEvent()` but not `QDialog::reject()`. Escape hides the sole top-level window, exits `loop.exec()` with `cancel == false`, and blocks `~jthread()` invisibly until the multi-GB export completes uncancelled.
- **Proposed solution:** Override `ClipViewerDialog::reject()` to ignore dismissal while `exporting_` is true, call `progress.setMinimumDuration(0); progress.show();` immediately, and set `cancel = true` if `loop.exec()` exits before completion.
- **Behaviour after fix:** The modal progress dialog appears immediately with a working **Cancel** button, Escape cancels cleanly, and no headless export can linger.
- **Review** — **Credible UI bug, timing overstated.** Only `closeEvent` checks `exporting_` (`clip_viewer_dialog.cpp:100–109`). Escape can reject the viewer before progress becomes visible. The nested loop is explicitly quit by worker completion at 923–927, so hiding the viewer need not itself end the loop. Guard `reject()` during export and provide immediate cancellation. Test the standalone `--open-link` path as well as an embedded viewer.
- **Reality check** — **Needs particular conditions.** Pressing Escape within the first four seconds is a natural way to change one’s mind. The export then continues out of sight and finishes the file. Nothing is damaged. An easy fix.
- **Codex** — Agree. Verify Escape before and after the progress window appears. The user should always have a visible way to cancel until the worker has stopped.

##### H7b. `acquireFramesForCheck()` returns `live_ram` with `< 4` control frames instead of falling back to `collab_cache/` *(High — ~4-line fix)*
- **Affected code:** `src/recording/collab_hold_store.cpp:387-410`, `src/recording/collab_recovery_checker.cpp:175-204`.
- **Scenario (how it is provoked):** A partner report arrives near the 10 s `liveRing_` boundary (or right around `needEnd`) where `liveRing_` holds `[needStart, needEnd]` but fewer than 4 control frames outside it, while a complete disk hold exists in `collab_cache/`.
- **Consequences:** `acquireFramesForCheck()` returns `live_ram` instead of falling back to `collab_cache/`, causing `evaluateCollabRecovery()` to fail with `unable_to_check` (`insufficient_frames`).
- **Proposed solution:** Require Priority 1 (`live_ram`) to have at least 4 (ideally `>= 8`) control frames outside `[needStart, needEnd]` before accepting it; otherwise fall through to `collab_cache/`.
- **Behaviour after fix:** Checks near the RAM ring boundary fall back seamlessly to the saved disk hold.
- **Review** — **Reproduced.** At 640 × 640 Mono8 and 20 fps, a 16 MiB ring returned 40 target frames without controls and `insufficient_frames`. Forcing the disk path returned 81 frames and `checked_negative`. The total and endpoint tests at `collab_hold_store.cpp:396–398` miss this distinction. The checker requires at least two targets and four controls at 189. Use the same window and counts for both sources. Verify actual disk coverage too, especially when an early check would finalize a merged hold still needed by another owner (437–442).
- **Reality check** — **Unlikely in practice.** With the default 512 MiB buffer and one-second search window, this needs roughly 200 MB/s or more, or a report that arrives just as the ten seconds expire. The earlier reproduction used a 16 MiB buffer. At 1280 × 960 and 30 fps (about 37 MB/s) it is not expected. Low priority.
- **Codex** — The original reproduction used a small ring, so lower priority is fair for this exact fallback bug. H14 covers a separate failure at the default 512 MiB limit where there is no disk hold to fall back to.

##### H8b-timeout. Missing per-request read deadline in `httpapi.readBody()` *(High — 2-line fix)*
- **Affected code:** `server/internal/httpapi/server.go:70-74`.
- **Scenario (how it is provoked):** An observer on flaky outdoor Wi-Fi or cellular tethering drops connection mid-request after HTTP headers arrive.
- **Consequences:** With `ReadTimeout: 0`, `io.ReadAll(r.Body)` blocks the handler goroutine indefinitely until OS TCP keepalive expires (hours).
- **Proposed solution:** Set a 10-second per-request read deadline via `http.NewResponseController(w).SetReadDeadline(time.Now().Add(10 * time.Second))` inside `readBody()`. *(Adversarial DoS/admin-token parts are deferred to Group 1.)*
- **Behaviour after fix:** Half-dead mobile/Wi-Fi requests time out cleanly in 10 s without leaking goroutines.
- **Review** — **Real missing deadline.** `main.go:48–53` bounds header reads. `server.go:72–74` bounds body size, leaving a stalled body read without a time bound. Set a body deadline and verify normal long polls remain usable. A dropped connection can already return an error, so an hours-long stall is conditional.
- **Reality check** — **Unlikely in practice.** The stated wait of hours is not realistic: Go’s default keep-alive normally drops a dead connection within minutes, and a waiting request does not block the others. In a group of 2–10 stations the observer would notice nothing. Optional.
- **Codex** — Low urgency for small private groups. A bounded body read is still reasonable if it leaves normal long polling unaffected. No hours-long stall was measured.

##### H8c. Missing `role == "recover"` check on `check` messages in Go server *(High — 3-line fix)*
- **Affected code:** `server/internal/store/store.go:1267-1269,1679-1746`.
- **Scenario (how it is provoked):** A `compare`-only client (or third-party tool) submits a `type: "check"` message.
- **Consequences:** Server accepts `check` from `compare` stations in violation of the `/v1` role model.
- **Proposed solution:** Add `if auth.Role != "recover" { return ErrForbidden }` at the start of `handleCheckLocked`.
- **Behaviour after fix:** Only stations approved for `recover` can submit `check` messages.
- **Review** — **Reproduced at the store boundary.** A Compare member’s check was accepted. The desktop client already enforces Recover at `collab_client.cpp:513–516`, so ordinary desktop use will not trigger this. Enforce the role before inserting or publishing the check and exercise both roles.
- **Reality check** — **Unlikely in practice.** Reproduced on the server, but neither SeleneWatch nor the test node sends a check from a Compare station. Only other software could. Optional.
- **Codex** — I would keep the small server check. The desktop already enforces the role and the store probe accepted a Compare check. The server can enforce the same rule for all clients.

##### H9a. Out-of-order `fetchSnapshot(false)` cursor rewind & unchecked JSON parse errors *(High — ~8-line fix)*
- **Affected code:** `src/collab/collab_client.cpp:615-626,715-735,878`.
- **Scenario (how it is provoked):** (a) `member_joined` triggers `fetchSnapshot(false)` in the exact ~100 ms window a flash report arrives on `/v1/updates`; (b) a captive portal or Cloudflare 502 returns HTTP 200 with HTML or truncated JSON.
- **Consequences:** (a) Older snapshot overwrites newer state and rewinds `state_.cursor`, potentially dropping events; (b) unchecked `QJsonDocument::fromJson()` wipes `state_` to empty and spins at 0 ms delay.
- **Proposed solution:** Ignore non-`restartPoll` snapshots whose `snap.cursor < state_.cursor`, gate `remoteReportReceived` on `!duplicateObs`, and validate `QJsonParseError::NoError && doc.isObject()` on snapshot/updates replies (routing parse failures to `scheduleReconnect()` with backoff while keeping existing `state_`).
- **Behaviour after fix:** Concurrent roster/event updates never lose events, and proxy HTML errors back off calmly without wiping live state.
- **Review** — **Real ordering and parsing bugs.** `collab_client.cpp:645` replaces the whole state while 710–723 can process a newer batch. A rewind can replay updates. An invalid success body can clear the snapshot or trigger immediate retries. Validate the response shape before mutation, reject stale snapshots and ensure roster refreshes cannot skip live report notifications. Test both reply orders.
- **Reality check** — **Unlikely in practice.** (a) The list of stations is reloaded only when someone joins or is removed, so a flash must arrive within that fraction of a second. (b) A failed gateway normally reports an error code, which is already handled. Rare, but an event could be missed on screen, so the small fix is acceptable.
- **Codex** — Keep the fix despite the narrow timing. Exercise a roster refresh overtaken by a report and confirm the report produces exactly one notification. Invalid responses should preserve the last valid snapshot.

##### H9d. Single-quoted HTML `href='...'` with `toHtmlEscaped()` breaks file links on apostrophe paths *(High — ~4-line fix)*
- **Affected code:** `src/collab/collab_session_log.cpp:33-60,765,781`, `src/recording/nightly_report.cpp:924,947,950-952,968,1077`.
- **Scenario (how it is provoked):** An observer's Windows username or output directory contains an apostrophe (e.g. `C:\Users\O'Brien\SeleneWatch\`).
- **Consequences:** `toHtmlEscaped()` does not escape `'`, truncating single-quoted `href='...'` and breaking every link in `group_report.html`, `client_report.html`, and the Collaborative Watch section of `report.html` (and also allowing `'` attribute breakout on `event_id`).
- **Proposed solution:** Escape `'` as `&#39;` in `htmlEsc()` (and `ReportCards::h()`) and switch single-quoted attributes to double quotes (`href="..."`, `id="..."`) matching `nightly_report_style.h`.
- **Behaviour after fix:** Report links work reliably for all Windows paths including apostrophes, and HTML attributes are immune to single-quote breakout.
- **Review** — **Reproduced with Qt 6.12.** The exact `FullyEncoded` and `toHtmlEscaped()` sequence at `collab_session_log.cpp:53–59` yielded `file:///C:/O'Brien/2026%20%231.html`. The apostrophe ends a single-quoted attribute. Use double-quoted attributes with HTML escaping here and at `nightly_report.cpp:947–970`. Fixed links without an apostrophe are unaffected.
- **Reality check** — **Needs particular conditions.** It affects only observers whose folder path contains an apostrophe, but for them every such link fails. An easy fix.
- **Codex** — Agree. The Qt probe reproduced this for an ordinary surname containing an apostrophe. Include such a folder in the report link tests.

##### M6. `onTunnelOutput()` matches `https://api.trycloudflare.com` on error logs and misses split pipe reads *(Medium — ~6-line fix)*
- **Affected code:** `src/collab/collab_process.cpp:216-235`.
- **Scenario (how it is provoked):** `cloudflared` fails to register (offline/firewall) and logs `https://api.trycloudflare.com/tunnel`, an OS pipe read splits the tunnel URL across chunks, or the host clicks **Stop Quick Tunnel**.
- **Consequences:** Displays `https://api.trycloudflare.com` as the live Host Server URL, misses split URLs leaving `"Starting…"`, or leaves a dead tunnel URL displayed after manual stop.
- **Proposed solution:** Line-buffer `tunnelProc_` output in `tunnelBuf_`, exclude `api.trycloudflare.com` (require random subdomain + boundary), and emit `tunnelStopped()` in `stopQuickTunnel()`.
- **Behaviour after fix:** Only valid tunnel URLs appear, split pipe reads parse reliably, and stopping the tunnel reverts the Host URL box immediately.
- **Review** — **Confirmed.** `collab_process.cpp:233–243` searches a single read and accepts the API hostname. Buffer complete lines and match the issued tunnel URL. Manual stop disconnects the signal and clears only the internal URL at 224–230. Restore the displayed local address and status at `collab_dialog.cpp:1965–1971` too.
- **Reality check** — **Happens in normal use.** The stopped tunnel’s address staying on screen happens at every manual stop. The wrong address needs a failed tunnel start, and the split line is rare. An easy fix.
- **Codex** — Restore the displayed host address on every manual stop. Also test a split success line and an error containing the API hostname so neither leaves observers with an unusable address.

##### M10a. Clicking **Start Monitoring** while a limb measurement is active leaves `"Measuring the limb…"` stuck *(Medium — ~4-line fix)*
- **Affected code:** `src/ui/mainwindow.cpp:4867-4873`, `src/ui/mainwindow_measure.cpp:328`.
- **Scenario (how it is provoked):** The observer starts **Measure on the limb** and clicks **Start Monitoring** before all 30 frames finish.
- **Consequences:** `startStream(Monitoring, true)` cancels `limbRun_` without updating `limbResult_`, leaving `"Measuring the limb on the live image…"` stuck permanently on the Seeing tab.
- **Proposed solution:** When `startStream()` cancels an active `limbRun_`, restore the prior valid seeing summary or set `limbResult_` to `"Limb measurement stopped when Monitoring started."`.
- **Behaviour after fix:** The Seeing tab immediately reflects that measurement stopped (and shows any preserved prior width).
- **Review** — **Confirmed for live camera reopen with unchanged layout.** `mainwindow.cpp:4960–4968,4867–4873` cancels the run. `mainwindow_measure.cpp:344,352` sets the progress text then ignores the old completion. Clear that text only for an active measurement and retain a completed reading.
- **Reality check** — **Needs particular conditions.** It needs monitoring to start within the short limb measurement. Only a message is wrong; no measurement is lost. An easy fix.
- **Codex** — Agree. Clear the progress message only when a running measurement is cancelled. Preserve any completed width that is still valid for the reopened camera.

##### Easy Low fixes (L3a, L4a, L6a, L7a, L8b)
- **L3a (`store.go:322-324`):** Set `PRAGMA busy_timeout=5000` on SQLite *(1-line fix)* so opening `server.sqlite` in an external viewer mid-watch never triggers immediate `SQLITE_BUSY` 500s.
  - **Review** — **Situational.** WAL already permits ordinary readers (`store.go:323`). A competing writer can still cause a busy error. A bounded wait can help but five seconds under the shared store lock can delay every station. Test actual contention.
  - **Reality check** — **Unlikely in practice.** Each hosted session uses its own database, in memory or in its session folder. It needs another program to write to that file during the watch. **Suggest dropping it.**
  - **Codex** — I would drop the proposed timeout unless real contention is observed. A normal viewer reading a WAL database does not justify delaying all stations behind a writer.
- **L4a (`server/cmd/selenewatch-server/main.go:25,48-52`, `store.go:1080-1104`):** Clamp `pollTimeout` before setting `srv.WriteTimeout` and delete a revoked station's active notices in `RevokeMember` *(~5-line fix)*.
  - **Review** — **Both valid.** `httpapi.New` normalizes a nonpositive poll duration while `main.go:48–53` uses the raw flag. Use one effective value. `RevokeMember` at `store.go:1077–1104` leaves notices behind. Clear them in the transaction and refresh connected clients.
  - **Reality check** — **Unlikely in practice.** SeleneWatch always starts the server with a wait of 2–60 s, so the first part cannot happen from the window. A removed station’s notices expire within two minutes. Optional.
  - **Codex** — Low priority. Handle timeout normalization with server configuration work and notice removal with revocation. Test both independently.
- **L6a (`collab_client.cpp:47,50,122-149,368-417,778-805`):** Add in-flight guard to `pollPendingJoinStatus`/`refreshPendingJoins`, sweep expired `activeNotices` on a timer (so crashed senders' notices clear automatically), and reset sent-counters in `disconnectSession()` *(~10-line fix)*.
  - **Review** — **Confirmed.** Timer requests can overlap (`collab_client.cpp:383–420`). Clearing a session at 132–147 leaves send counters intact. Guard pending replies by session, reset the counters and expire displayed notices independently of scratch files.
  - **Reality check** — **Needs particular conditions.** Overlapping requests need a slow connection and are mostly harmless. Old notices stay on screen only if a station disappears before cancelling. Cosmetic.
  - **Codex** — Mostly low priority. Two outstanding approval polls can each process approval (`collab_client.cpp:391–420`). Guard that path first, then address stale display state.
- **L7a (`collab_dialog.cpp:1082,1661-1725`, `mainwindow.cpp:4832-4908`):** Diff pending/roster lists before rebuilding Host tab Approve/Revoke buttons every 1.5 s (so slow clicks aren't interrupted), and call `invalidateFlashesLunarSolve()` if live-camera reopen fails in `startStream()` *(~10-line fix)*.
  - **Review** — **Real but limited.** `collab_dialog.cpp:1700–1729` recreates buttons during refresh. Preserve unchanged rows. `mainwindow.cpp:4892–4906` can leave a stale lock visible if reopen fails and no new preview arrives to invalidate it.
  - **Reality check** — **Happens in normal use.** The buttons are rebuilt about every 1.5 s while hosting. A click held for 0.1 s has roughly a 7% chance of being lost, so a host will sometimes have to click **Approve** twice. The second part is rare. Fix the buttons.
  - **Codex** — Keep the button fix. The 7% figure is a timing estimate. Test a press held across a refresh and confirm the intended station receives exactly one action.
- **L8b (`collab_recovery_checker.cpp:274-278`):** Subtract local patch DC offset in `scoreFrame()` pre-screen before the `2.5σ` gate *(~5-line fix)* so brief thin-cloud dips don't filter out a real flash before `fitFlashSpot()`.
  - **Review** — **Plausible.** The center gate at `collab_recovery_checker.cpp:278` runs before the background-fitting step at 295. Test injected spots during brightness dips and compare false positives and runtime before changing this gate.
  - **Reality check** — **Unlikely in practice.** It needs a passing dip in brightness during the short flash, and a flash that is only just detectable. No example is known. **Suggest leaving it until a real recording shows it**, because it changes the detection limit.
  - **Codex** — I would defer the threshold change until a real recording demonstrates a missed flash. Compare injected signals and false positives on the same variable-brightness sequence.

#### 2B. Complex situational issues — Defer (only revisit if that setup is encountered)

##### H3. Slow serial ASCOM preflight extended to 10 s, but `PolarTurn::observe()` (3 s / 2 s) and standstill loop (6 s) still time out mid-slew *(High — Deferred)*
- **Affected code:** `src/guiding/guider.cpp:646-699`, `src/mounts/polar_turn.cpp:102-112`, `src/mounts/ascom_mount.cpp:427-446`.
- **Scenario (how it is provoked):** Only on older slow serial/Bluetooth ASCOM drivers where ~22 COM property reads in `position()` take 2.2–2.9 s (modern USB/EQMOD/GS Server takes <100 ms).
- **Consequences:** Passes the 10 s preflight, dispatches `SlewToCoordinatesAsync`, then trips `now - last_ > 3s` (or the 2 s UTC-vs-steady check due to `UTCDate` sampled before 21 slow COM reads) and aborts mid-slew, potentially hitting `State::Unknown` on the 6 s standstill check.
- **Proposed solution (if needed later):** Sample `UTCDate` last in `AscomMount::pointing()`, stamp `start_` at `origin`, and scale per-poll/standstill timeouts from measured preflight latency (capped at 8 s / 15 s).
- **Status:** Deferred until tested on a physical slow serial mount driver.
- **Review** — **Conditional, defer as planned.** `polar_turn.cpp:115` limits the entire poll interval and clock discrepancy. `guider.cpp:646–699` includes dispatch, waits and driver calls. A 2.5-second read alone does not prove a timeout. Simulate delayed reads and delayed abort confirmation before relaxing any safety deadline.
- **Reality check** — **Unlikely in practice.** No such mount has been reported. Deferring is right, and loosening a safety timeout without that hardware would be a risk.
- **Codex** — Agree with deferral. Preserve the current safety deadlines until driver timings can be measured, including the time needed to confirm standstill after an abort.

##### M2. Shared single-slot `lunarAtlasPendingJob_` between Lunar Atlas and Flashes pre-solve *(Medium — Deferred, except 1-line shutdown fix in C5)*
- **Affected code:** `src/ui/mainwindow_atlas.cpp:365-378,593-604`, `src/ui/mainwindow.cpp:1118-1129,1765-1780,5338-5440`.
- **Scenario (how it is provoked):** Clicking **Determine Lunar Coordinates** in **Flashes** and immediately switching to **Lunar Atlas** and clicking **Identify Moon** or **Clear** within ~3 s while the Flashes job is still queued.
- **Consequences:** Single-slot `lunarAtlasPendingJob_` overwrites/clears the Flashes job without invoking its completion callback, leaving `"Solving…"` stuck until Preview restarts or lock breaks.
- **Proposed solution (if needed later):** Give Flashes and Lunar Atlas separate pending job slots or fire a cancellation callback on replacement. *(Note: the 1-line `++flashesSolveGen_` in `~MainWindow()` is included with C5 in Group 2A.)*
- **Status:** Deferred (rare workflow).
- **Review** — **Possible while queued.** Switching to Atlas can retain the Moon Flashes watch (`mainwindow.cpp:1779–1780`). Clear or replacement at `mainwindow_atlas.cpp:380,605` can discard a pending callback. The worker takes the job at 568–571, so this does not explain a job already executing. A cancellation callback would suffice if reproduced.
- **Reality check** — **Unlikely in practice.** The worker normally takes the job at once, so another task must already be running. The result is only a message that stays on screen. Deferring is right.
- **Codex** — Agree with deferral. Cancel active Flashes work at shutdown under C5. Revisit queue replacement only if workspace switching can reliably strand the pending solve.

---

### Group 1 — Theoretical / ultra-rare edge cases (Maintainer decision: Do NOT implement)

*Maintainer decision on 22 December 2026: **do not implement** the items below. SeleneWatch collaborative sessions are private 2–10 observer groups among trusted peers (not hostile public-internet services), and the remaining items are extreme timing/geometry/input corner cases that do not justify added complexity.*

| ID | Affected code | Scenario (how it would be provoked) | Consequences if provoked | Why not implemented (maintainer decision) |
| --- | --- | --- | --- | --- |
| **H8b-dos** | `server/cmd/selenewatch-server/main.go:48-53`, `server/internal/httpapi/server.go:108-127`, `server/internal/store/store.go:1110-1166,1420-1510` | Hostile attacker discovers an ephemeral tunnel URL and floods unauthenticated `POST /v1/groups`, 256 KB `notice_cancel` bodies, or `PUT /v1/presence` / `report` floods. | Disk/CPU exhaustion or `410` update-window eviction. | Private one-night friend groups on unindexed ephemeral URLs/LAN; adding `--admin-token` and multi-endpoint rate-limiting complexity is unnecessary (10 s body timeout is kept in Group 2A as `H8b-timeout`). |
| ↳ Review | Exposure-dependent. | The server bounds individual bodies and notice rates. The proposed load scenario is outside the stated private-watch workflow. No evidence of exhaustion at normal group sizes. | | |
| ↳ Reality check | Theoretical for private groups. Agree: do not implement. | | | |
| ↳ Codex | H8b-dos | Keep deferred for the stated private-watch use. Reassess if hosting expands to a persistent public service. | | |
| **H8d-spoof** | `server/internal/store/store.go:1703-1727`, `src/collab/collab_types.cpp:344-365` | A malicious participant crafts raw JSON injecting a forged `site_group` into a `check` payload to spoof a different location. | Could falsely upgrade a single-site glint to `+Recovery`. | Trusted private group; SeleneWatch never sends spoofed `site_group`s (and re-marshaling authoritative fields in Group 3D `H8d-coloc` largely mitigates it anyway). |
| ↳ Review | Conditional. | The snapshot uses stored check JSON (`store.go:1953–1965`) and the client fills only missing fields from its roster. H8d-coloc can use the registered site consistently without a separate task. | | |
| ↳ Reality check | Needs a dishonest participant. Agree. H8d-coloc covers the useful part. | | | |
| ↳ Codex | H8d-spoof | Keep deferred. Using the registered site consistently for H8d-coloc also addresses the useful part of this concern. | | |
| **M4b** | `src/ui/mainwindow.cpp:5480-5604`, `src/session/session.cpp:86-90` | A real flash triggers while locked, emits an immediate report after 0.4 s, and stabilization lock breaks during the exact 3 s quiet tail before clip close. | Post-clip solve runs and sends a second duplicate report for the same flash. | Narrow simultaneous failure window; rare in practice. |
| ↳ Review | Possible duplicate, limited impact. | Immediate and later reports use different observation IDs (`collab_dialog.cpp:2188,2235–2238`). A second report from the same site cannot establish a second site. Cover this when testing M4a. | | |
| ↳ Reality check | Rare, and a second report from the same site cannot confirm an event. Agree. | | | |
| ↳ Codex | M4b | Keep deferred. Test loss of lock after an immediate report when covering M4a. Duplicate observations still come from one site. | | |
| **M5b** | `src/recording/collab_hold_store.cpp:147-178,297-298,446-452` | Observer changes **Output folder** while a scratch hold is open; two SeleneWatch instances share the same default output folder simultaneously; or `acquireFramesForCheck()` hits the 1500 ms timeout during deletion. | Orphaned `collab_cache/hold-*` directory or cross-instance hold collision. | Unrealistic concurrent workspace operations during active Monitoring. |
| ↳ Review | Real shared-directory behavior. | Purge treats every `hold-*` directory as stale (`collab_hold_store.cpp:165–176`). Two-window replay is documented, so use separate output roots for that test. The scope here is scratch data. | | |
| ↳ Reality check | Rare. Temporary holds last at most two minutes and are never the original evidence. Agree. | | | |
| ↳ Codex | M5b | Keep deferred for separate output roots. Two-window replay is realistic, so document separate output folders for that test while directory cleanup is shared. | | |
| **M7b** | `server/internal/matcher/matcher.go:80-95`, `server/internal/store/store.go:1207-1210,1352`, `src/collab/collab_types.cpp:131-145,331-344` | Malformed report sends year `0001`/`2999` (`UnixNano()` wrap) or `time_error_ms = 1e308`; far-future notice timestamp; backward NTP step reorders `updates_log` inside a 15-min window; or a co-located station is revoked immediately after sending a supporting check. | Over-broad match, silent cursor gap instead of `410`, or revoked station losing `site_group` fallback. | SeleneWatch clients never send malformed dates or multi-hour uncertainties; combined NTP/revoke timing is vanishingly rare. |
| ↳ Review | Mixed. | Age-based pruning and the oldest-cursor check can miss an internal gap after a clock reversal (`store.go:1206–1208,2196–2205`). No ordinary client input was found for the extreme date and error values. | | |
| ↳ Reality check | No SeleneWatch client sends such values. Agree. | | | |
| ↳ Codex | M7b | Keep deferred. Clock reversal and invalid third-party inputs are separate scenarios. Neither has a demonstrated ordinary observing failure here. | | |
| **M8b** | `src/collab/collab_session_log.cpp:38-48,683-698,721-723,765-840,1183-1213` | A participant sets their nickname/site to start with `=`, `+`, `-`, `@` (Excel formula injection) or contain `%1`..`%9` (Qt chained `.arg()` shifting). | Formula evaluation in Excel or shifted HTML/CSV columns. | Trusted private astronomy watch groups do not use Excel payloads or `%1` format strings as callsigns. |
| ↳ Review | Input-dependent. | CSV quoting at `collab_session_log.cpp:38–48` handles delimiters only. Spreadsheet interpretation depends on the viewer. Percent substitution requires a later chained `arg()` call. No routine failure established. | | |
| ↳ Reality check | Needs an unusual nickname. Agree. | | | |
| ↳ Codex | M8b | Keep deferred. Revisit spreadsheet interpretation if exports start including names supplied by untrusted participants. | | |
| **M10b** | `src/ui/mainwindow.h:381-391`, `src/ui/mainwindow.cpp:2767-2777,4861-4875` | Observer without focal length configured changes camera binning (1×1 -> 2×2) while keeping the exact same output pixel ROI dimensions (or shifts a same-size ROI origin) between Preview and Monitoring. | Stale seeing width (px) or Measure area carries across Monitoring reopen. | Very niche combination of unset focal length + identical post-binning ROI dimensions. |
| ↳ Review | Possible with unchanged layout and scale. | `mainwindow.cpp:2771–2775,4861–4865` omits ROI origin and binning from this comparison. Normal size or scale changes already invalidate the measurement. | | |
| ↳ Reality check | Rare, and it affects a displayed measurement only. Agree. | | | |
| ↳ Codex | M10b | Keep deferred. A same-size ROI move with unchanged scale is the specific case to revisit if an observer reports a stale measurement. | | |
| **L1** | `src/sky/polar_alignment.cpp:227-235`, `src/sky/horizon.cpp:41-49,70-88` | Planned polar field lands within `~10⁻¹⁴°` below `88.9°` altitude (`sin(1.1°)/cos(alt) > 1.0`). | `asin` returns `NaN` azimuth padding, reporting unobstructed. | Theoretical `10⁻¹⁴°` IEEE-754 sliver; impossible in practice. |
| ↳ Review | Not reproduced. | The next representable double below `90.0 - 1.1` kept the ratio within range in an MSVC probe. The boundary itself is rejected at `polar_alignment.cpp:235`. No actionable finding. | | |
| ↳ Reality check | Cannot happen in practice. Agree. | | | |
| ↳ Codex | L1 | No change recommended. The numerical probe did not reproduce an out-of-range value at the closest permitted altitude. | | |
| **L2** | `src/ui/clip_viewer_dialog.cpp:924-928`, `src/timelapse/stack_processor.cpp:133` | Exporting a degenerate 1-pixel-wide raw Bayer SER throws an uncaught `cv::Exception` inside the AVI worker thread. | Calls `std::terminate()`. | No real camera or recording is 1 pixel wide. |
| ↳ Review | Specific failure unverified. | The worker at `clip_viewer_dialog.cpp:923–926` has no exception handler. A call to `cv::demosaicing` alone does not establish that the stated width throws. No ordinary export failure demonstrated. | | |
| ↳ Reality check | No camera produces such a recording. Agree. | | | |
| ↳ Codex | L2 | No change on this evidence. The claimed exception for a one-pixel image remains unverified. | | |
| **L3b** | `server/internal/store/store.go:639-649,1304` | `auditFile.Sync()` runs under global `s.mu` ignoring errors, and dedup retries / stale notices wake all long-pollers. | Minor lock contention / extra poll wakeups under heavy traffic. | Irrelevant at 2–10 station observing rates. |
| ↳ Review | Real but impact unmeasured. | `store.go:639–648,1303` performs synchronous audit I/O and wakes listeners after a successful operation. Ignored sync errors concern audit durability separately from contention. | | |
| ↳ Reality check | No noticeable effect with 2–10 stations. Agree. | | | |
| ↳ Codex | L3b | Keep deferred. If missing audit entries are reported, investigate write errors independently of how often the server wakes clients. | | |
| **L4b** | `server/internal/httpapi/server.go:100`, `server/internal/store/store.go:955-966` | Unauthenticated caller probes `ApproveJoin` (`404` vs `403` `join_id` oracle) or inspects raw `500` error text. | Minor metadata disclosure to an external attacker. | Private trusted watch groups; no adversarial probing. |
| ↳ Review | Limited to the stated exposure. | `server.go:85–103` distinguishes errors and includes internal details on a 500. No failure in the ordinary approval workflow was established. | | |
| ↳ Reality check | Needs an attacker. Agree. | | | |
| ↳ Codex | L4b | Keep deferred for private groups. No ordinary host approval failure was demonstrated. | | |
| **L5** | `server/cmd/selenewatch-testnode/main.go:318-344,695-757` | Local `SeleneWatchTestNode.exe` receives malformed HTTP 200 JSON over localhost or `410` snapshot failure spin / pending-solve retry drop. | Simulator spins or drops a synthetic deferred check. | Dev/demo simulator running over loopback only. |
| ↳ Review | Confirmed in the simulator only. | `main.go:318–343` immediately repeats after a failed reload and ignores a batch parse error. This code does not run on the camera client. | | |
| ↳ Reality check | Simulator only. Agree. | | | |
| ↳ Codex | L5 | Keep deferred. A failed simulator snapshot reload does not affect the desktop camera pipeline. | | |
| **L6b** | `src/collab/collab_process.cpp:299-301,447-487`, `src/collab/collab_client.cpp:838,877-879` | Signal re-entrancy UAF if a future slot calls `stopAll()`/`disconnectSession()` inside `nodeEvent`/`eventUpdated`; throwaway test-node invite/token visible in local CLI args / timeline. | Latent UAF only if new slots are wired that way; local process-list visibility of demo tokens. | Currently unreachable in SeleneWatch; test-node tokens are throwaway local demo values. |
| ↳ Review | No current lifetime failure identified. | The connected handlers at `collab_dialog.cpp:1078,1274` do not synchronously tear down the sender. Test-node arguments at `collab_process.cpp:299–302` are a separate local visibility concern. | | |
| ↳ Reality check | Not reachable in the current program. Agree. | | | |
| ↳ Codex | L6b | Keep deferred. Revisit lifetime handling if a connected callback starts destroying the sender synchronously. | | |
| **L7b** | `src/ui/mainwindow.cpp:5376,5432`, `src/display/local_lunar_solver.cpp:1295-1297,1677-1679` | User switches `Local -> SkySolver fallback` to `Local only` during the exact 2 s local solve window; or solves a `< 48 px` tall scaled narrow strip ROI in Pass 2d. | Stale captured mode runs one fallback, or Pass 2d distorts aspect on a tiny strip. | Extreme timing and geometry corner cases. |
| ↳ Review | Mode change is possible. | `detection_panel.cpp:482–484` saves the new selection while `mainwindow.cpp:5434` uses the mode captured for the existing request. Clarify when the choice applies. The 48-pixel floor at `local_lunar_solver.cpp:1302` concerns very narrow images. | | |
| ↳ Reality check | Rare timing, or a very narrow strip of the Moon. Agree. | | | |
| ↳ Codex | L7b | Keep the geometry case deferred. For the mode switch, I recommend checking the selected mode again before starting an online fallback so an observer selecting Local only can prevent a pending upload. | | |

### Additional findings from the follow-up review

*Maintainer decision on 23 December 2026: all four additional findings from the 22 December follow-up review were accepted into **Group 3 (Implement all)** and moved into their respective subsections above (preserving full evidence and verification checks):*

- **C6** (unbudgeted disk-hold read memory exhaustion) → **Group 3B**
- **H11** (injected test flash shared/recovered as ordinary observation) → **Group 3B**
- **H12** (recovery `offset_km` substituting sender uncertainty & missing coverage/trial fields) → **Group 3E**
- **H13** (opening an interim report skipping final report generation on Stop/Disconnect) → **Group 3F**

### Additional recovery finding awaiting triage

##### H14. Immediate reports can outlast the default recovery buffer *(High, proposed)*

- **When it happens.** A partner with locked lunar coordinates sends an immediate report without an earlier notice. The receiving station monitors in Recover mode at 1920 × 1080 Mono16 and 60 fps. By the time the scheduled check starts, the flash has already left RAM. With no overlapping hold, the station returns `frames_expired_before_report` even if the report arrived promptly.
- **Why.** The locked path skips the notice (`src/ui/mainwindow.cpp:5484–5493,5576–5583`). A notice normally starts the disk hold (`src/ui/collab_dialog.cpp:1184–1196`). The default check waits until 3 s after the reported time, allowing 1 s for the search, 1.5 s for controls and 0.5 s extra (`src/ui/collab_dialog.cpp:696,1247–1259`). The ring keeps at most 10 s and normally caps stored pixel bytes at 512 MiB (`src/recording/collab_hold_store.h:77–89`, `src/recording/collab_hold_store.cpp:200–210,386–434`). At this rate only 129 frames fit. H7b concerns selecting RAM when a better disk hold exists. Here there is no such hold.
- **What was tested.** A C++ probe fed synthetic timestamps to `CollabHoldStore` and requested frames at +3 s with the default ring cap, a valid lock and no notice. It reused a single frame of the stated byte size to exercise retention and selection. These results measure coverage only. No camera, network, disk throughput or photometry was tested.

| 1920 × 1080 layout | Rate | Retained frames | Earliest retained time relative to flash | Acquisition result |
| --- | ---: | ---: | ---: | --- |
| Mono8 | 30 fps | 258 | −5.57 s | RAM selected |
| Mono16 | 30 fps | 129 | −1.27 s | RAM selected |
| Mono8 | 60 fps | 258 | −1.28 s | RAM selected |
| Mono16 | 60 fps | 129 | +0.87 s | Frames expired |

- **Proposed fix.** On receipt of an eligible immediate report, preserve the available pre-event frames and collect the remainder of the requested window before evaluating it. Reuse an existing hold when possible. Enforce the memory and disk limits from C1 and C6, release the hold if H7e cancels the check, and report insufficient coverage explicitly if the station cannot retain the window.
- **Acceptance check.** Repeat all four cases with a known flash and an immediate report arriving while the required history is available. Verify the flash and controls survive until evaluation, including at 60 fps Mono16. Repeat with constrained memory and disk space and verify that local capture continues and missing coverage never becomes a negative observation.

---

## Feature-96 — Tile alignment for steadier, sharper lunar time-lapses

*Requested by the observer on 22 December 2026, who finds lunar time-lapses shaky, most visibly in small crops, and the stacks soft. Specification only. No code has been changed.*

### What happens today

- **Inside a burst,** `stackBurst` moves each video frame as a whole, by one shift measured in the lunar anchor or guiding box when there is one.
- **Between stacks,** the capture and **Process time-lapse** fit one shift and rotation. **Auto multi-point** measures about 30 points (at most 120), but only to fit that single transform. It does not correct tiles.
- Automatic points sit where contrast is strongest in each grid cell. On the Moon that is often the edge of a shadow. Points that disagree by more than about 1.5 px are rejected, so a slowly creeping shadow can stay in the fit.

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

**Slow changes.** After shift and rotation, places still moved by a median of 1.35 px from the start of the session to the end. Allowing stretch and skew left 0.22 px, so most of this is the changing view of the whole Moon and not shadows. Only 9 of 505 places then moved by more than 1 px, nearly all in or beside shadows near the terminator.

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
- The prototype took about 4 s for 112 frames with six threads. A whole period takes 1.7 s in the program today.

### Part A. Tile alignment between stacks

Add **Tile alignment (Moon)** to **Re-align** in **Process time-lapse**. **Auto multi-point** stays, renamed **Whole image, multi-point** so that the two are not confused. It works on sessions already recorded.

1. **Whole image first.** Fit shift and rotation from all accepted points, as now. Then allow slight stretch and skew when enough well-spread points support it, for the slowly changing view of the Moon.
2. **Then tiles.** Measure what movement is left at each point. Reject poor matches and points that disagree with their neighbours. Interpolate the rest into a smooth field that fades to the whole-image fit where there are no points, such as the dark side and smooth ground.
3. **Shadow protection.** Measure every stack before warping any. Seeing moves a place about at random, while a shadow creeps steadily. A point whose movement drifts steadily away from its neighbours' is left out for the whole session, and its area follows its neighbours. The shadow then moves naturally over still ground.
4. **Resample once.** Combine all steps into one map and interpolate the stack once. Stacks on disk were already interpolated once during capture.
5. **Steady crop.** When an export crop is drawn, **Steady the crop** (on) also removes the movement the crop's points have in common. It says so when the crop has too few usable points.
6. **Show the result.** Report the shake before and after in pixels, for the frame and the crop, measured on points held back from the correction. Name the stacks that could not be aligned well.

The files in `stacks/` are never changed.

### Part B. Tile alignment inside each burst

- `stackBurst` gains the same measuring and smoothing steps: one shift for the whole frame, then tiles against the mean of the sharpest frames, then one interpolation per frame. The code is shared with Part A.
- In the **Time-lapse** panel, **Align tiles in each burst** applies to the Moon preset. The start value is an open decision.
- **Capture comes first.** Tile stacking runs on the existing time-lapse worker, within its memory budget. If a burst cannot be finished before the next one, that burst uses the single shift, and this is recorded and shown. No frame is dropped for it.
- **Rebuild stacks from raw SER** in **Process time-lapse** makes new stacks in a new folder for sessions saved with **Also save raw SER bursts**. Other existing sessions cannot gain sharpness this way, because their frames were not kept.
- A bird, aircraft or satellite in a burst must not bend the ground. The neighbour check rejects its points, and the existing sigma clipping still applies.

### Part C. Alignment points

These controls serve both **Whole image, multi-point** and **Tile alignment**.

- **Number of points** replaces **Point spacing**: **Auto**, or up to 2000. The preview shows how many were found. The whole-image fit compares every pair of points, so it needs a bounded search before it can take that many.
- **Rectangle size** stays. The whole square is matched, so near a crater a smaller one keeps the shadow out.
- **Edit points** on the **Before** preview: click to add, click a point to remove it, **Undo**, **Clear all** and **Back to automatic**. There is no limit on manual points below the total. A point stays exactly where it is placed.
- Points with too little detail to match are marked, as are points that shadow protection leaves out. Hovering over a point gives the reason.
- **Several exclusion zones,** each removable. No point's square may overlap one, including a point placed by hand.
- **No silent fallback with manual points.** Today, too few matches fall back to the whole image, shadows included. With edited points, that stack keeps its existing alignment and is listed.
- Points belong to the reference stack. Changing the reference asks before clearing them.
- The points, zones and settings are saved with the result and can be loaded again.

### Records

- `timelapse.txt` and the FITS header name the burst alignment used, the number of points used and any fallback.
- The processed folder records the method, reference, points, zones, points left out as shadows, and shake before and after.

### Limits

- Moon only. A planet turns under its features, and a fixed camera has nothing to align.
- Measured with one small mono camera at one image scale. Auto tile and rectangle sizes for other scales, colour cameras and larger sensors need their own checks. Points are measured on luminance and applied to all channels.
- Better alignment cannot recover detail that seeing blurred within a single exposure.
- The sharpening controls stay as they are. Their starting values are reviewed after Part B, because sharper stacks need less sharpening.

### Order of work

1. A probe in `tools/` that repeats the measurements above with the program's own code, and synthetic tests with known distortion.
2. Part A with automatic points.
3. Part C.
4. Part B, then **Rebuild stacks from raw SER**.
5. Review the sharpening starting values on the new stacks.

### Decisions for the maintainer

1. **Start value of tile alignment in bursts.** Proposed: off until it has run through one real session, then on for the Moon.
2. **Default in Process time-lapse.** Proposed: **Re-align** stays **Off** until Part A has been compared on several sessions, then **Tile alignment** for the Moon.
3. **Number of points instead of Point spacing.** Proposed: replace it, since both set the same thing.
4. **Stretch and skew in the whole-image step.** Proposed: always on for **Tile alignment**, and never for **Whole image, multi-point**, whose results stay as they are.

### Acceptance

- **Synthetic:** a lunar picture with known shift, rotation, stretch and smooth local distortion is recovered to within 0.1 px RMS where there is detail. Undistorted input is left unchanged to within 0.05 px. Dark and featureless areas are not bent.
- **Shadows:** on synthetic frames with a creeping shadow, the ground beside it stays still to within 0.1 px, and the shadow keeps its own movement.
- **Session `20261216-184356-436`:** shake on held-back points is at most 0.2 px (0.42 px today). A small crop is no shakier than its saved stacks, and steadier with **Steady the crop**. The shadow places keep their slow movement.
- **The three recordings:** at least 20% more fine detail than today's method on each, no loss inside the anchor, and no visible seams, doubled edges or bent limb.
- **Capture:** a one-hour run at 1280 × 960 with the transit watch on loses no frames to tile stacking. A forced overload falls back, is recorded, and loses none either.
- **Points:** adding, removing, undo, zones, a changed reference, saving and loading work, and too few manual points never fall back to the whole image.
- Whole image, multi-point with unchanged settings gives the same result as before.
- The observer compares old and new animations of this session, whole frame and small crop, side by side.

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
| Mount, outdoors | Feature-78, Feature-82 | A live EQMOD run: check the driver's flip prediction against a planned view, the home check with the pole hidden behind a visibility-only map, the drift-aware home reading after waiting several minutes at home, and the new diagnostics for a site mismatch or a mount away from home. |
| Indoors | Feature-94 | Open an exported AVI in the flash programs observers use (ALFI, LunarScan): size, orientation, frame count, and which **Grey format** each needs. Export a raw colour recording from a real camera and check its colours. |
| Moon, earthshine (multi-site) | Feature-93 | Run a real multi-site **Watch lunar flashes together (experimental)** session across separate telescopes: check host/invite/approval flow (over LAN/VPN or external cloudflared), instant solved reports with **Determine Lunar Coordinates** locked, collab_cache/ scratch holds and 4-guard recovery checks on real earthshine, and Host/Client offline reports. |
| Moon, earthshine | Feature-93 (pre-solve) | Test **Determine Lunar Coordinates** (live **Overlay** + **Local only** / **Local -> SkySolver fallback**) on live earthshine in Preview and Monitoring, confirming drift/libration tracking and clean fallback to post-clip solving if stabilization breaks. |
| Laptop | Feature-23, Feature-28 | Check the main window and Measure at 125% scaling on the observing laptop. Verify that box labels are readable. |
| Moon, earthshine | Feature-73 | Measure the unsaturated lit limb, then trace the earthshine at observing exposure. Compare the readings with the recorded frames and check the width in the flash report. |
| Moon, earthshine | Feature-5 | Auto-stretch shows earthshine detail on a 16-bit recording. |
| Moon, earthshine | Feature-8, Feature-50 | Check guiding drift against `guiding.txt` and the mount's actual movement. If the lock score decays, check whether the template refresh preserves the measured drift. |
| Moon, any phase | Feature-10 | An hour on the Moon with each camera: frame rate, drops, detector cost, candidates and write rate. |
| Moon, any phase | Feature-40 | Guided lunar run with rough polar alignment and real Dec backlash: verify drift compensation, backlash take-up, and no false fruitless stops. |
| Night sky | Feature-80 | Use **Only keep meteors** on independent nights with different lenses, frame rates and image scales. In each report, inspect **Filtered clips and reasons** and the kept previews of removed clips for faint continuations, edge crossings and simultaneous meteors. |
| Night sky, fixed tripod | Feature-54 | Record a raw sequence at 400–800 mm on a tripod, with a mono and a raw colour camera. Replay the same span with **Compensate for star drift** off and on (`SeleneWatchProbe star-drift INPUT OUTPUT.json` counts both), count candidates and known trails, and check lock recovery through clouds and at slow-watch exposures. Include a bright masked foreground and compare the saved frame pixels to the source. Synthetic stars on capped-camera dark frames from both cameras already gave 0 false candidates with compensation on. |
| Moon / planets | Feature-50 | Live telescope check of **Stabilize detection against drift/shake** on earthshine, sunlit Moon, and planetary targets (with and without guiding Feature Lock), plus Release build and desktop GUI E2E check once live observing finishes. |
