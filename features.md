# SeleneWatch features

Open work after the maintainer's field review on 21 December 2026. The [implementation history](implemented%20features.md) preserves the complete original sections. Append completed work there in full, including review notes, decisions and acceptance criteria.

## Contents

| Category | Feature | Remaining work |
| --- | --- | --- |
| Active development | [Feature-78 — Polar alignment and pointing to the Moon](#feature-78--polar-alignment-and-pointing-to-the-moon) | Validate the polar alignment assistant on hardware. Until then it is switched off in releases ([Feature-116](implemented%20features.md#feature-116--stabilization-on-from-the-start-polar-alignment-switched-off-and-missing-credits)). Moon pointing remains open. |
| Known issues | [Feature-95 — Two measurements left](#feature-95--two-measurements-left) | The code review of 22 December 2026 is done and [in the history](implemented%20features.md#feature-95--code-review-22-december-2026). `M1`, positions that may drift during a long watch, and `M3`, the mask over bright ground, are to be measured before anything is changed. |
| Known issues | [Feature-123 — Code review (27 December 2026)](#feature-123--code-review-27-december-2026) | Twenty findings from reviewing Features 96–122 and the code around them. Built: 1, 3, 6, 8, 9, 10, 12, 17, 18, 19, 20 and the privacy sentence of 16. Fixes 2, 5a, 7, 11, 13 to 15 and the rest of 16 come after 2026.12-04. [What was decided](#third-review-and-decisions-27-december-2026) |
| Known issues | [Feature-146 — Design review (1 January 2027)](#feature-146--design-review-1-january-2027) | **Built:** five of six findings (recording completeness, test marks in time-lapses, clips of faint finds on a slow disk, memory of the sky tracer, Flashes solver setting). Wrong times of an interrupted recording are set aside as an edge case. |
| Future enhancements | [Feature-71 — Guiding on alt-azimuth mounts](#feature-71--guiding-on-alt-azimuth-mounts) | Keep the Moon in the picture on alt-azimuth mounts with small, checked GoTos of at most 2 arc-minutes. Waiting for a tester; the first step measures how precisely such a mount moves. |
| Future enhancements | [Feature-102 — Working with your own AI agent](#feature-102--working-with-your-own-ai-agent) | Built with [Feature-119](implemented%20features.md#feature-119--your-agent-sets-up-the-watch): the prompt for a question. Proposal: commands that give an agent data, frames and trial results, and a board where it shows them and the observer answers. The four questions [are decided](#feature-102-decisions). Work starts when the maintainer says so. |
| Future enhancements | [Feature-136 — Export a flash candidate for the LIF website](#feature-136--export-a-flash-candidate-for-the-lif-website) | **Proposed.** Review one candidate in SeleneWatch and save its original frames, pictures, analysis and LIF form data in a ZIP for manual upload. Confirm the import rules with LIF. |
| Future enhancements | [Feature-141 — HDR time-lapse of a planet and its moons](#feature-141--hdr-time-lapse-of-a-planet-and-its-moons) | **Built, for planets only:** a smooth picture of a planet and its moons in **Process time-lapse**, a second, longer exposure for the moons in each interval, and a helper that finds the two exposures. **Open:** [an evening with a real planet](#work-plan-for-part-b). |
| Future enhancements | [Feature-143 — Go to the Moon and the planets](#feature-143--go-to-the-moon-and-the-planets) | **Built, waiting for a real mount.** One button for the Moon, Jupiter, Saturn, Uranus and Neptune: solve, one Sync, slew, and correct until the target is near the middle. |
| Future enhancements | [Feature-144 — Asteroid occultations: go to the star, know it, and time it](#feature-144--asteroid-occultations-go-to-the-star-know-it-and-time-it) | **[Built](#the-design-that-is-built), waiting for a real star.** Name the star, let **Go to…** find it, see its name in the picture, and record the event with times whose accuracy is known. Open: a night with a real mount and star, the delay of the cameras, and a video opened in PyMovie and Tangra. |
| Future enhancements | [Feature-145 — Velocity-consistent sky track fitting and faint streak continuation](#feature-145--velocity-consistent-sky-track-fitting-and-faint-streak-continuation) | **Built, both parts.** Reject far-away outliers and stationary twinkling-star pairs in sky track fitting, and trace faint meteor streaks across neighbouring frames in saved clips. [First review](#review-of-feature-145-1-january-2027), [second review](#second-review-of-feature-145-1-january-2027). What was built: [Part 1](#what-was-built-for-part-1-of-feature-145-1-january-2027), [Part 2](#what-was-built-for-part-2-of-feature-145-1-january-2027). A night under the sky with the new program is open. |
| Future enhancements | [Feature-147 — Focus a wide lens with a star](#feature-147--focus-a-wide-lens-with-a-star) | **Built, and used on one evening with a real lens.** The fixed exposure and the better search that came [out of it](#after-the-first-evening-with-a-real-lens-2-january-2027) wait for the next one. A **Focus** tab in **Measure**: SeleneWatch finds a star and a fitting exposure, you turn the lens by hand and see whether the star gets sharper or wider. [What was built](#what-was-built-for-feature-147-1-january-2027), [the design](#the-design-to-build-1-january-2027), [design review](#review-of-feature-147-1-january-2027). |
| Future enhancements | [Feature-148 — A live search for faint meteors](#feature-148--a-live-search-for-faint-meteors) | **Built, and waiting for its first night.** The box **Faint meteors (experimental)** in **Fast sky events** is [off at first](#what-was-built-in-step-3-2-january-2027). [Counted on saved clips](#what-was-built-and-measured-in-step-1-2-january-2027): all 65 known paths, 18 unnoticed meteors and one false find in 51 minutes. A second look at every frame of **Fast sky events**, for meteors whose light is drawn out into a faint line. It fits itself to the camera's frame rate and to the computer. [Design review](#review-of-feature-148-2-january-2027), [what was decided](#what-was-decided-after-the-review-of-feature-148-2-january-2027). |
| Future enhancements | [Feature-149 — A focus meter for the telescope](#feature-149--a-focus-meter-for-the-telescope) | **[Built](#what-was-built-for-feature-149-2-january-2027), waiting for a trial at the telescope.** In the Moon watches and in **Time-lapse**, **Measure → Focus** shows the width of the edge or a star, the best so far and a graph. [Reviewed](#review-of-the-implementation-of-feature-149-2-january-2027): five small changes are proposed. The [field checks](#still-open-for-feature-149) need a real turn through focus. |
| Set aside | [Feature-142 — Flash persistence, motion and the lunar limb](#feature-142--flash-persistence-motion-and-the-lunar-limb) | **Set aside on 31 December 2026.** SeleneWatch already shows nearly all of it. |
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

## Feature-95 — Two measurements left

The code review of 22 December 2026 is finished, and its full text is [in the history](implemented%20features.md#feature-95--code-review-22-december-2026). Everything that was agreed is built. Two points have to be measured before anything is changed:

- **`M1` — Do reported positions drift during a long watch?** In a simple geometric model, reports that are sent or saved hours after **Determine Lunar Coordinates** drift by 3 to 4 km an hour when the stabilization follows a patch of ground. The program itself has not been measured. This needs a dated recording of several hours. ([Full text](implemented%20features.md#m1--do-reported-positions-drift-during-a-long-watch))
- **`M3` — Does the mask over bright ground remove useful detail?** It also switches on for pictures without any overexposed pixel. Whether a solve ever fails because of it is not known. ([Full text](implemented%20features.md#m3--does-the-saturated-crescent-mask-remove-useful-detail))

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

- **Same results.** For the same settings, a stack from `try` equals the one from **Process time-lapse** in every pixel, for **Off**, **Feature box** and **Multi-point (tile alignment)**, with and without sharpening. The numbers from `night` and `event` equal those in the report, for a Flashes, a Shadows and a Sky watch.
- **Nothing changed.** After every new command, all files of the session have the same content and the same dates, and the saved settings are the same.
- **Nothing private.** A session with an invented name, site, serial number and partner is read with every new command. None of these values appears in the output, the prompt, a picture or a board.
- **A running watch.** The heavy commands refuse during a watch, a recording and a time-lapse, and run again after a normal end and after a crash. The lock file costs no frame.
- **Board.** Panels appear while it is open. Marks survive a restart, a changed panel and a removed panel. A damaged file, a missing picture and a path outside the folder give a clear message.
- **Use these settings** fills in every value, and starts and saves nothing.
- **With a real agent.** Given only the copied prompt, an agent answers these questions on the two sessions of 16 December: suggest a sharpening in at most three rounds, pick the three best candidates of the night with reasons, and explain the hour with the most triggers. The maintainer judges whether it was more useful than the agent alone. Any place where the agent had to write its own program is a gap in the commands and is listed.

---

## Feature-123 — Code review (27 December 2026)

*Review of the code up to commit `029e182`, focusing on Features 96–122 and the surrounding capture, detection, Watch together, AI agent, simulator and time-lapse code. Only real observer use cases that can fail, crash, freeze the window or silently produce wrong results are included; cosmetic issues, unrealistic edge cases and items already settled under [Not now](implemented%20features.md#not-now) or [Decisions that stand](AGENTS.md#decisions-that-stand) are left out. Nothing is changed until the maintainer decides which fixes to take.*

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
| 17 | Right, and small. | **Built** with [Feature-124](implemented%20features.md#feature-124--a-simulated-sky-for-the-polar-alignment-assistant), in 2026.12-04 |
| 13, 14, 15 | Right, and small. | After 2026.12-04 |
| 4 | One fit takes 0.35 to 0.72 s, so the window waits less than a second, and only if a watch is started during the measurement. | Not now |

**What was built**

- **Fix 1.** The panel no longer sends a change while it switches to a Sky watch.
- **Fix 3.** A K from an earlier batch always brings its minimum patch. If the patch does not fit `--max-pixels`, the recording is reported as an error. `--tune-once` uses the first recording that can be measured, and a resumed batch goes on looking for one.
- **Fix 6, one rule for all three checks (decision of the maintainer).** *Since [Feature-126](implemented%20features.md#feature-126--faint-finds-like-all-other-finds) there are no small recordings any more, and the length of a clip is counted from the flash.* The clip of a faint find already used the same **Pre-event history** and **Quiet tail** as every other clip. Now the choice to leave out the videos of clips from a recording also holds for every faint find, with or without a clip. The report names the frame in the recording. With a camera, in a loop and for a test flash the small recording stays, because the frames are nowhere else. A small recording of an undated source no longer carries the year 1970; it is marked as undated and has the time of writing, like every other SER.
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

## Feature-136 — Export a flash candidate for the LIF website

**Proposed on 28 December 2026.** The observer chooses a flash in the report, checks the evidence in SeleneWatch and saves one ZIP to upload by hand to the Lunar Impact Flashes (LIF) website. Confirm the import rules with LIF before calling the file ready to upload.

### How it fits

Add **Prepare LIF ZIP…** beside **Flash Analysis** for each Moon flash in the nightly and batch reports. The observer sees the exact frames, pictures, measurements and personal details that would leave the computer. Saving stays local.

Use the per-trigger panel in `src/recording/report_cards.cpp`, the checked report links in `report_links.cpp` and the application handler in `src/app/main.cpp`. Read the saved clip facts, reuse the measurements behind Flash Analysis, the SER clip exporter and the existing MP4 writer. Nothing new runs on arrival of a frame.

| Check | Answer |
| --- | --- |
| Evidence, test flashes | Export a candidate. Keep full original samples separate from marked pictures. Block submission packages for simulated, injected or mixed test material. |
| Time, place | Use the selected source frame's UTC and keep the clock and gap warnings. Distinguish the observing site, a camera pixel and a position on the Moon. |
| Modes and watches, all clips | Work from a finished Moon flash report, including one made by the CLI. Require an identifiable local candidate and retrievable original frames. A manual save or recovered clip alone establishes no detection. Exclude shadows, sky watches and time-lapses. |
| Three flash checks, more than one | A joint find has one export. Every separate candidate in the same clip has its own selection, even at the same pixel. A faint find keeps its actual search window. |
| Colour | Preserve mono, Bayer order or RGB and the original 8 or 16 bits. Apply stretching, debayering and marks only to labelled viewing copies. |
| Frame path, window, memory and disk, ending | Run a cancellable worker on saved files, with bounded buffers, RAM ceiling and Disk reserve. Defer heavy work during capture. On close, cancellation or error discard the unfinished export. |
| Group watch, privacy | No partner message or transfer. Review identity, exact site, notes and embedded media metadata before saving. Leave partner information out. |
| Output | Explain the action, eligibility, file contents and manual upload in MANUAL §8 and the batch instructions. Keep the report and evidence files unchanged when exporting. |
| Does not apply | No change to detection settings, camera operation, mount, collaboration protocol or live capture. No new saved preference needed for the first version. |
| Simpler | Start with one selected candidate, a timed SER source and one ZIP. Leave account storage, network submission, whole-night export, calibration packages and multipart ZIPs out. |

### What the example establishes

Compared the 28 December archive with its unpacked copy, the 15-page print of the LIF form, the MoonStrike 0.3.6 Technical Manual §10.1 (pp. 13–14), the User Guide and the originating SeleneWatch clip. All seven files passed the ZIP integrity check and matched the extracted files byte for byte. The archive is 55,729,891 bytes. Keep the private examples out of the repository.

**The web form and ZIP importer are different routes.** The printed survey asks for the campaign, observer and site, preparation checks, equipment, recording, conditions, interruptions and comments, then up to four videos and four pictures with their own descriptions. It shows whole seconds, a 300 MB limit per attachment and no SER choice in the displayed video formats. The ZIP carries millisecond event times and a SER. The print and JSON even refer to different campaigns. Use the form to explain fields and identify missing observations. It cannot establish the ZIP schema or supply defaults for another night.

**MoonStrike packages a source video.** Its manual describes one ZIP per qualifying video, full clips for up to ten events and parts under 300 MB each with separate manifests. The observer uploads these by hand. MoonStrike's separate **Submit** operation sends more data to its archive. Our desired unit is one selected candidate. Agree with LIF how two exports from one video should be identified and counted before releasing this workflow.

The sample has a flat root. Five files appear under `events[0].documents`. Their common stem is UTC to seconds and an event identifier, like `YYYY-MM-DDTHH-mm-ss_E0000001`. The ID matters when two flashes occur in the same second.

| Member | What was found | Proposed SeleneWatch output |
| --- | --- | --- |
| `lif_upload.json` | UTF-8 header, one event and five document records. MoonStrike format version `1.0`. | Write only agreed fields, with the actual producer and version. Validate all references before saving. |
| `…_H.png` | `IMG/H`, brightened peak, 1880 × 1812. | Clean full-resolution view of the selected frame with the display stretch described. |
| `…_L.png` | `IMG/L`, 1024 × 987, a small ring. | Same frame and stretch, scaled to 1024 pixels wide, with a ring clear of the flash. |
| `…_summary.png` | `IMG` with empty `DOCS`, measurements, field, crops and differences. | A static SeleneWatch analysis sheet, readable without HTML or the application. |
| `…_L.mp4` | `VID/L`, 24 frames at 6 fps, 1400 × 1348. Acquisition was 29.39 fps. | Small preview around the flash. State playback rate and any alignment. Preserve the order and disclose gaps. |
| `…_f115-138.ser` | `VID/H`, 24 original full frames, 81,757,810 bytes before compression. | Lossless original excerpt. Show the inclusive source indices and times before saving. |
| `MS_other_detections.json.gz` | Separate data for 84 other detections, outside the five documents. | Ask whether this member can be omitted. Never classify unselected finds as rejected or send the rest of the watch implicitly. |

### What comparing the frames revealed

**This example is test data.** The source `event.txt` records a test source and a four-frame injected flash. MoonStrike labelled it **High Confidence**. Its score cannot establish the origin of the light. Check `contains_test_signal`, frame and source markers including `test_source` and `test_blip`, and available recording metadata before preparing a ZIP. Preserve the meaning of `hasTestFlash` and `isTestFrame`. Block known tests even if an observer changes the frame range. If provenance conflicts or cannot be verified, explain what is missing and keep the analysis local.

The source clip has 248 frames and two triggers. The later faint find on watch frame 4294 belongs to a different candidate. The earlier event gives three defensible times for three different measurements.

| Measurement | Watch frame | Zero-based clip frame | UTC on 28 December |
| --- | ---: | ---: | --- |
| SeleneWatch trigger and beginning of the injection | 4235 | 125 | 13:25:17.225 |
| Peak of the SeleneWatch aperture measurement | 4236 | 126 | 13:25:17.258 |
| MoonStrike representative frame and `DORI` | 4237 | 127 | 13:25:17.288 |

All 24 pixel arrays and per-frame timestamp entries match source indices 115 through 138 inclusive. The example uses 12 frames before its representative frame and 11 after. Use this as a starting view for a short flash. The manual specifies no fixed frame count for a candidate. The excerpt's SER header still gives the parent start at 13:25:12.972 although its first timestamp is 13:25:16.880841. Write the excerpt's actual start and preserve the original frame times at full available precision. Check both header and trailer on reopening.

**Recommendation.** Show onset, trigger, measured peak and the frame proposed for LIF side by side. Start on the selected candidate's measured peak when reliable. Ask the observer to review the choice, particularly for a summed faint find. Keep the marked interval and its surrounding baseline in view. Use the agreed LIF definition of `DORI` and label any difference from the illustrated frame. Never substitute a stronger event elsewhere in the clip, the faint search's later decision time, file time or today's clock.

### What can be filled in

Treat these as observed mappings to check against LIF's field dictionary (`scheda_lif1.xlsx`, referenced in the manual). Show where each value came from. Keep missing optional form strings empty when the schema calls for it. Preserve numeric types and nulls where specified. Require a value or stop for a missing mandatory field.

| Fields in the example | Source and review |
| --- | --- |
| `CPA`, `CTY`, `GEPG`, `GEPL`, `GEPA` | Observer selects the campaign and confirms country code, site longitude east-positive, latitude and altitude. Offer the recorded site only with review. The example includes LIF username and email for cross-checking. Ask for the agreed identity fields locally. |
| `CAMY CAMS CAMF CAMX CAMN` | Prefill recorded camera facts. Check model, pixel size in µm, IR blocking, other filters and notes. Unknown filter state stays unknown. |
| `TELY TELA TELF TELC TELN`, `MNTY MNTA MNTG` | Review telescope, aperture and focal length in mm, optical accessories, notes, mount, alignment and guiding. Use the setup at capture. |
| `RESY RESV REDF REDX` | Original acquisition software and version, acquisition fps and exposure in ms if known. A batch scan may have been recorded by another program. Frame spacing alone cannot supply exposure. |
| `REDB REDE TRT` | Review source interval in UTC and effective recording time after interruptions. The example reports 13:25:12–13:25:21 and 00:00:09 for the parent clip. Its excerpt spans under a second. Neither establishes the entire night's coverage. Avoid double counting repeated or overlapping exports. |
| `REDT REDS REVS REVC REVO OSS` | Observer reviews transparency and seeing (1 best to 5 worst, or blank), slews, clouds, other events and comments. Never infer the form's preparation checks from a successful capture. |
| `events[].DORI DORM DORG DORL` | UTC as `YYYY-MM-DD hh:mm:ss.sss`. Leave magnitude empty without calibration. Supply lunar coordinates only from a checked solution for this candidate. Confirm the two field assignments, sign and precision with LIF. Both are blank here. Never use site coordinates or sensor pixels. |
| `documents[]` | `DOCP` and `DOCS` follow the table above. `DOCT` describes the actual file. `DOCR` and `DOCN` both match its exact basename. The example uses `DOCV=Local`, `DOCW=Y`, `DOCD` matching the campaign and `DOCY=High`. Confirm meanings and allowed values before using them. |

MoonStrike maps **High Confidence** to **High** and **Needs Review** to **Low** in `DOCY`. Its `MS_*` entries include producer, identity, score, class, time source, frame, duration and other analysis details. SeleneWatch has different measurements. Do not copy that identity, claim a MoonStrike score, convert σ into a probability or treat a faint find as automatically low confidence. Request an accepted way to record a reviewed candidate and identify SeleneWatch. Keep measurements on the sheet unless LIF agrees to corresponding machine-readable fields.

### What the report should keep for a later LIF export

**Highest priority.** Keep the observing log once per source recording or live watch, then show a short **LIF evidence** line beside each flash. An observer returning months later should know which facts are on file, which need review and whether the originals can be recovered. The report can still help someone filling in the form by hand.

For example, a candidate in a dated recording might show *Original frames in source SER · UTC from frame timestamps · Lunar position needs review · Magnitude unavailable*. The example examined here should instead lead with **Test signal — no submission ZIP**. Distinguish a missing optional measurement from a reason the export cannot proceed. Recheck access to the frames when opening the export, since a static report cannot know whether a file has moved.

#### Once per watch or recording

Extend **Setup** and **Coverage** with a collapsed **Observing log**. Reuse the saved session and clip facts. Add only facts that are missing, with the time or source range each applies to.

| Information | What would help the observer later |
| --- | --- |
| Source and equipment | Distinguish live capture, playback and batch analysis. Keep the original recorder and version separately from the SeleneWatch analysis version. Record the filter and IR cut, reducer or Barlow, effective focal length, mount type, alignment and whether guiding was active when known. Show any change of setup affecting the selected flash. |
| Pixel size and field | `ObservingSite::pixelSizeUm` describes the imaged pixel after binning. Keep physical pixel width and height separately when known. Show binning, region of interest, delivered dimensions and calculated image scale. Check which size LIF expects for `CAMS`. A 2×2 binned image of 3.75 µm pixels has 7.5 µm sampling. |
| Acquisition and clock | Show exposure, gain, offset, channel or Bayer pattern, depth, stated frame rate and measured cadence separately. Give the timestamp source, what moment it represents if known, clock check and any discontinuities. A timestamp printed to milliseconds alone says nothing about clock accuracy. |
| Time observed | Show the original UTC recording intervals, frame counts, known losses and interruptions alongside Monitoring time and retained clip duration. `nightly_report.cpp` uses host UTC for Monitoring. A scan that runs in two minutes can cover an hour of original video. A watch saving only events can have hours of monitoring and seconds of stored video. Neither case supplies `TRT` automatically. |
| Observer's log | Offer optional campaign, seeing, transparency, clouds, slews, focus or equipment changes and brief observing notes while still fresh. Allow UTC ranges for changing conditions. Keep a reason with each interruption. Overlapping exclusions count once within the relevant recording. A gap of unknown cause stays unexplained. |

For a first version, collect missing entries in the export review. A later option could let the observer record conditions during the watch without interrupting capture or making **Get ready** compulsory. Keep observer additions separate from measured facts. Never apply today's profile or the first recording's setup across a batch.

#### For the selected flash

- **Which original frames?** Show the candidate ID, contributing searches, clip and source indices, first and last signal frames, available context on both sides and any missing frames. Distinguish a measured duration from a search window. Link back to the full analysis for the chosen trigger.
- **Where on the Moon?** Reuse the position and estimated error in kilometres from `report_cards.cpp` when available. Include the solution method, whether an earlier lock was used and a link to check the crater overlay. If only the disk was found, leave the candidate coordinates empty. Optionally show calculated lunar altitude and illumination at the event UTC as context.
- **Can the brightness be interpreted?** Show the channel or passband, saturation, aperture, local background and whether a matching calibration exists. If calibrated, identify the reference, its date, the method and uncertainty. Keep a measured intensity in ADU separate from magnitude. There is no need to build a calibration tool for this export.

Read structured values from saved records for both the report and the exporter. Keep a source label such as *recorded*, *calculated*, *observer supplied* or *unknown* with each value. Avoid scraping formatted HTML. Keep LIF account details, email and exact site disclosure in the local review. Extra context can remain in the report or on the reviewed summary sheet without inventing JSON fields.

### Observer workflow and implementation

1. **Open the selected flash.** Extend the checked local report link to request review only. Resolve the saved watch or batch entry, clip and one-based trigger number. Cross-check the saved candidate ID, frame and position where available. Reject stale or ambiguous matches. No output path, command, upload or automatic save from HTML. A copied report with missing originals explains how to locate them.
2. **Check the source and range.** Prefer `event.ser`. For [video left in the recording](implemented%20features.md#feature-106--evidence-without-videos), verify the original and its frame mapping before reading. Show indices in the actual source, UTC, gaps and missing context at either edge. Let the observer extend or trim context while retaining the complete selected signal. Preserve each available frame once. Stop on missing signal frames, unverifiable mapping or unknown absolute time. Dated replay uses original UTC. Reject ambiguous loops and nominal timing presented as measured.
3. **Review the sheet.** Reuse `flash_photometry.cpp`, `flash_light_curve.cpp` and `flash_neighbours.cpp`. Show the marked field, before / during / after crops on one scale, labelled differences, a light curve with axes and the selected interval, frame numbers, UTC and timing quality. Include aperture and background definitions, saturation, gaps and relevant warnings. For a faint find show [Feature-135](implemented%20features.md#feature-135--flash-evidence-for-faint-finds)'s saved spot width, one- or three-frame window and search readings separately from aperture photometry. Label a summed view and its constituent frames. Leave unavailable measurements out. Say **candidate** throughout.
4. **Review disclosure.** Show the proposed name, manifest values and all attachments, including any identifying SER header fields. Use an explicit list of permitted data. Exclude local paths, serial numbers, credentials, unrelated events and private notes. Never bundle the complete `event.txt`, interactive analysis HTML or report. Let the observer cancel before writing.
5. **Save and verify.** Reuse `clipSerBytes` and `exportSerClipSer` in `src/timelapse/clip_ser.cpp` with the full frame and check `nominalTimes`. Test native samples and timestamp precision through the writer. Use `Mp4Stream` in `src/recording/ffmpeg_video.h` and check playback with LIF. Use a maintained streaming ZIP writer, reviewing any new dependency under `THIRD_PARTY_LICENSES.md`. Stage privately, check free space for temporary files and archive, then reopen and validate CRCs, JSON, unique safe basenames, media, counts and references. Publish atomically to the observer's chosen location without silent replacement.
6. **Keep the finished ZIP under 300 MB.** Use a conservative 300,000,000-byte limit pending confirmation. A 24-frame, 9-megapixel, 16-bit excerpt alone takes about 432 MB uncompressed. Estimate first and measure the final ZIP. Offer a shorter reviewed context if safe, otherwise stop. Never drop the signal, reduce the raw depth, substitute the MP4 or silently split the event. On success offer **Show in folder** for manual upload.

### First decision and acceptance

**Ask LIF for a field dictionary and a private import test.** Confirm whether another producer can use this route, the filename (MoonStrike uses `MoonStrike_LIF_<username>_<UT date>_<video>.zip`), version, required extensions and identity, document codes, event time convention, allowed media, size limit and omission of other detections. Resolve the video versus candidate question and how repeat submissions affect coverage. If one record per source is required, let the selected flash start a list of reviewed candidates for that source. If the importer is restricted, the sheet, pictures, preview and field list are still useful for manual entry. Do not label such a bundle upload-compatible.

- Build a synthetic, anonymous fixture for offline tests. Match the root layout, field types, UTC precision, document links and file contents. Test Unicode, empty optional values, collisions within a second and a UTC date change. Verify a permitted sample with LIF outside the production database before advertising compatibility.
- Select each of two flashes in one clip, a joint find, a three-frame faint find, a single-frame find and two at the same place. Check the chosen frame, range, time, ring, sheet and light curve against the originals. No unrelated candidate or duplicate document appears.
- Compare every exported sample and timestamp with the source for mono, Bayer and RGB at supported depths, including a dated replay and an externally retained SER. Test a gap, missing trailer, replaced recording, short context, undated input and a loop. A failed check gives a reason and leaves the originals untouched.
- Rebuild an older report with missing fields and a batch report with two different setups. Check binning, source versus host times, overlapping interruptions and two candidates sharing one recording. The same saved facts must give the same proposed values after a profile change. Missing optional fields stay blank and private export details stay out of the report.
- Verify that simulated, injected and mixed test clips cannot produce a submission ZIP, including the pattern found here. Exercise missing metadata, oversized output, disk full, encoder failure, cancellation, closing and malicious report links. Check no partial archive, unintended personal data or network traffic remains.

**Verification to date.** File inspection and source comparison only. No website import, production upload or LIF approval has been attempted.

## Feature-141 — HDR time-lapse of a planet and its moons

**Status: built on 31 December 2026, part A and part B. A first evening with a real planet is open, see the [work plan](#work-plan-for-part-b).** Proposed on 30 December 2026, designed again on 31 December 2026. Raised by the maintainer: show a bright planet and its much fainter moons, such as Uranus and its satellites, in one smooth time-lapse.

**Decided by the maintainer on 30 December 2026:**

- **For planets only,** to keep it simple. The Moon and its earthshine are not part of it.
- **Guiding goes on during the long exposure,** on the middle of the overexposed disk.

**Decided by the maintainer on 31 December 2026:**

- **The planet is captured as usual,** with high gain and a very short exposure, also Uranus. The second exposure is for the moons.
- **Part A is built first, part B after it.** Part B uses the same gain for both exposures, and at most 0.9 s for the long one.
- **One short and one long burst in each interval.** Guiding pauses while the exposure changes, and goes on by itself.
- **A helper measures whether the planet and a chosen moon are well exposed.** It only shows, and changes the camera only when a button is pressed, as **Get ready** does.
- **Detail on a moon is kept** where there is any.

**The plan in short.** Two parts. The first is useful by itself.

| Part | What it does | What it touches |
| --- | --- | --- |
| [A. A smooth picture](#part-a--a-smooth-picture) | Shows a planet and its moons together without a false ring and in the right place | **Process time-lapse**, also for one exposure and for sessions already captured. The better alignment helps new captures. |
| [B. A second exposure](#part-b--a-second-exposure) | Saves a long exposure for the moons in each interval, and combines both | Capture, cameras, guiding and **Process time-lapse** |

### How it fits

**What the observer gets.** A video in which the planet looks natural and its faint moons are clearly visible beside it. With part B, moons that are too faint for the planet's short exposure can be seen as well.

**Where it joins.**

- **Part A** changes two existing calculations: the display of **Dual-region** in **Process time-lapse**, and the alignment of planet stacks during the capture, which **Rebuild stacks from raw SER…** shares.
- **Part B** gives a period of `TimelapseSession` two time slots instead of one. Each slot is a burst as today, with the same `stackBurst()`, queue, memory budget, FITS writer and log. Combining writes ordinary stacks to a new session folder, as **Rebuild stacks from raw SER…** does, so that nothing after it has to change.

| Check | Answer |
| --- | --- |
| Evidence | **A:** stacks already saved stay as they are; only their preview and video change. New stacks are shifted by a better measured amount, which their header gives as today. **B:** both stacks are kept unchanged. The combined file is derived, says so in its header and names its two sources. A faint dot beside a planet is not called a moon: it can be a star or a hot pixel. |
| Test flashes | None is drawn during a time-lapse. The simulated camera is named in the header, as today. |
| Time | **A:** no change. **B:** live cameras only, because the exposure of a recording is fixed; the option is grey there and says why. Each stack has its own times, and a combined file gives the times of both. |
| Modes and watches | Time-lapse with the **Planet** preset only. **Moon** and **Fixed camera** stay as they are, also in **Dual-region**: there, the light outside can be the earthshine. **B** cannot be used together with **Also watch for transits**. `SeleneWatchCli` captures no time-lapses. |
| Place | Everything belongs to the planet in the aligned stacks. Hot pixels stay with the camera, see [Limits](#limits). |
| Colour | Mono, Bayer and RGB. The glow is measured for each colour. A pixel counts as burnt out when any of its colours is. 8 bits work too: in long frames the noise is larger than one step. |
| Frame path | The source thread only asks for the exposure and goes on. The camera applies it between two frames, as it does in Preview. |
| Window | All of it runs in the workers that process stacks today, with progress and **Cancel**. |
| Memory and disk | **B:** each burst is charged to the **RAM ceiling** and **Disk reserve** is checked before each stack, as today. Twice as many stacks are saved. |
| Ending | The exposure goes back to the observer's own after the last burst, after **Stop** and after an error. When the camera is closed, the next start sets it anyway. |
| Settings | Saved with the other time-lapse settings and in the sharpening profile. A profile saved earlier gives the same **Dual-region** picture as before. |
| Output | MANUAL chapter 3 and its table of controls, the list of saved files, `timelapse.txt`, and the time-lapse settings of the observer's agent. |
| Does not apply | The three flash checks, clips, several flashes in one clip, Watch together. No new personal data is saved. |

**What could be left out.** Everything under [Left out at first](#left-out-at-first).

### Part A — A smooth picture

Joining two exposures is not what makes a picture look unnatural. The display of it is, and that is so with one exposure too.

**1. No false ring.** *Built on 31 December 2026.* **Dual-region** stretches the planet gently and everything outside strongly. The outside contains the planet's own glow. So the glow is lifted too, and the picture gets a dark ring around the planet and a bright one around that. With the start values it is hardly visible, but neither are faint moons.

*New:* the planet's own stretch is used for the whole picture. Outside the planet, only what stands above the glow is added, with the strong stretch. The glow is the median brightness of all pixels at the same distance from the planet's edge, so a moon does not change it. The program already calculates these distances for the soft edge.

| Picture | False ring before, in % of white | Now |
| --- | ---: | ---: |
| Jupiter, a recording of 2012 with two moons in the picture | 42 | 0 |
| Jupiter, a recording of 2013 with a moon near the planet | 29 | 0 |
| Saturn, a recording of 2018 | 27 | 0 |
| Uranus, drawn | 22 | 0 |
| Saturn, drawn | 25 | 0 |
| Saturn, one stack of the time-lapse of 9 December 2026 | 4 | 0 |
| Saturn, 30 of these stacks together | 15 | 0 |

*How much brighter the picture becomes again, going outwards from the planet. Both columns are the program's own code with **Outer gain** 20 and **Outer asinh (moons)** 200. The recordings are averages of 118 to 150 frames of the maintainer's.*

**A bright moon keeps its detail.** The strong stretch would turn Ganymede into an even white dot. So a moon that is bright enough to be seen in the planet's own stretch is lifted as a whole, by one factor for the spot. In a trial outside the program with a drawn Ganymede, the contrast between its dark and bright side was 34% in the stack, 33% with this rule and 0% without it. The change begins at 15% of the brightness of the planet and is complete at 40%. The moons in the recordings above are fainter and are lifted for each pixel, so they keep their size.

In the window this is one checkbox in **Dual-region**, **Remove the planet's glow**, on for new **Planet** sessions. A profile saved earlier that uses **Dual-region** starts with it off. **Moon** and **Fixed camera** do not offer it.

**2. The brightness stays as it is.** The plan was to let **Match planet brightness** compare the total light of the planet instead of the median of its disk, because seeing hardly changes the total. It was built on 31 December 2026, measured and taken out again. The total is the better measurement, but not the better picture: the blurring itself then shows as flicker.

| Flicker from stack to stack, rms | Median of the disk, as today | Total light |
| --- | ---: | ---: |
| Disk of a drawn Uranus | 0%, by its definition | 11% |
| Three moons of the drawn Uranus, their brightest pixels | 7 to 10% | 8 to 15% |
| Disk of the maintainer's Saturn, two time-lapses of 9 December 2026 | 0%, by its definition | 2 to 3% |
| Titan in them, its brightest pixels | 9 and 11% | 9 and 14% |

**3. The planet stays in its place.** *Built on 31 December 2026.* The alignment used everything that is bright, so moons counted too. *New:* only the largest bright area counts. For a drawn Saturn with a moon like Titan, the error between a short and a burnt-out long stack falls from 0.46 to 0.05 pixels. For Uranus both are 0.05 or better. A bright moon that touches the planet's glow still counts.

### Part B — A second exposure

#### Why one exposure is not enough

Planets are captured with short exposures because short frames freeze the seeing. This holds for Uranus too. [One guide](https://skyatnightmagazine.com/astrophotography/astrophoto-tips/how-take-photo-uranus-neptune) gives 10 to 20 ms for a low-noise infrared camera, and 100 ms or more for older ones. Its moons of Uranus were exposed separately. An earlier version of this proposal wanted to try one exposure of 0.45 s at the lowest gain first. That is withdrawn, because it would give up the sharp disk.

**Measured in the maintainer's Saturn time-lapse of 9 December 2026** (ASI120MM, 1.3″ per pixel, 10 ms at gain 32, RAW8): of about 449 frames in each burst of 15 s, 30 were kept, so a stack holds 0.3 s of light. Titan reaches only 0.55% of the brightness of the disk, which is 1.2 of 255 steps.

| Signal-to-noise in one stack | Titan | Dione | Tethys | Enceladus |
| --- | ---: | ---: | ---: | ---: |
| **Measured:** 30 frames of 10 ms, RAW8 | 20 | 2 | not measured | not measured |
| Calculated for the same settings | 28 | 4 | 6 | 1 |
| Calculated: 200 frames of 10 ms, RAW16 | 40 | 6 | 7 | 2 |
| Calculated: second burst, 16 frames of 0.1 s | 180 | 41 | 35 | 10 |
| Calculated: second burst, 16 frames of 0.9 s | 700 | 190 | 140 | 45 |

*The light of Titan and the glow of Saturn were measured in the stacks. Positions and magnitudes come from JPL Horizons, and the noise of the camera was [measured](implemented%20features.md#feature-118--a-simulated-camera-with-a-real-looking-moon) for the simulator. Compared with the measured row, the calculation is 1.4 times too good for Titan and about 2 times for Dione.*

- **Saturn:** Titan is already well above the noise. It is hard to see because it is so much darker than the disk, and part A helps with that. Dione needs the second exposure. Tethys and Enceladus would have enough light, but they were close to the rings, where the glow is strong. Whether they can be shown is open.
- **Jupiter:** its four large moons are 7 to 20 times brighter than Titan. By the same calculation they are well above the noise even in frames of 3 ms, so part A should be enough. They burn out from about 60 ms on.
- **Uranus:** the second exposure matters most here. For a 200 mm telescope at 0.39″ per pixel, one exposure of 50 ms at gain 50 gives 6 for Titania, 4 for Ariel, 2 for Umbriel and 1 for Miranda. A second one of 0.9 s at the same gain gives 68, 47, 27 and 6. This is a calculation; no real pair of exposures exists yet.
- **More short frames hardly help.** The fixed pattern of the camera is the same in each of them and adds up with the light. A long frame puts far more light on top of the same pattern.

#### Which moons can show detail

| Moon | Size in the sky | What it can show |
| --- | ---: | --- |
| Ganymede, Callisto | 1.6″, 1.5″ | Dark and bright areas, with a large telescope and very good seeing. Ganymede has been [mapped with an 11-inch telescope](https://www.space.com/17782-jupiter-moon-ganymede-amateur-astronomy.html). |
| Io, Europa | 1.1″, 1.0″ | At best a small disk |
| Titan | 0.8″ | At best a tiny disk |
| Rhea, Titania, Oberon, Triton | 0.1 to 0.2″ | Always a point |

*Sizes calculated for the distances around the end of 2026. A 200 mm telescope separates about 0.6″, a 280 mm telescope about 0.4″.*

- **Detail needs the planet's own exposure.** By the JPL figures, the surface of Ganymede is almost as bright as that of Jupiter (5.8 and 5.5 magnitudes per square arc-second), Callisto's is about a quarter of it. So with a long focal length the short exposure already fits, and the long one burns these moons out. Combining then takes them from the short stacks, as it does for every burnt-out place.
- **Points have no detail to lose,** so a longer exposure costs nothing there.

#### Finding the two exposures

A helper in the time-lapse panel, for the **Planet** preset in Preview. It measures and shows. It changes the camera only when the observer presses a button.

1. **Planet.** SeleneWatch finds the planet itself and shows its brightest part as a share of the range, for example "48%, aim 50 to 75%", and the exposure that would give 70%. **Use** sets it.
2. **Moons.** **Try long exposure** switches Preview to it. The observer clicks a moon. SeleneWatch averages the frames of a few seconds and says one of three things: **burnt out**, with a shorter exposure to try; **clear**, with its signal-to-noise; or **too faint**, with a longer exposure to try, or that 0.9 s is not enough.

For a faint moon the histogram is the wrong measure. In the calculation above, Titania fills only 1% of the range in 0.9 s and is still very clear in the stack. So a moon is never called underexposed because of the histogram. The helper speaks of a spot, because a star or a hot pixel looks the same.

It uses what **Measure → Area** has today: `areaHistogram()` with its share of burnt-out samples, the band that marks an aim, and clicks on the picture. New are the measurement of a spot and the search for the planet, which is the one of part A.

#### The capture

Each interval has two time slots with a wait after each:

```text
short burst   wait   long burst    wait    …   next interval
   15 s      3.7 s      20 s      3.7 s
```

1. The first slot is the burst of today, with the observer's own exposure.
2. The time-lapse asks for the long exposure. The camera reports the change, and then all frames are left out for twice the long exposure plus 1 s. The camera adapters already use this estimate, because the cameras do not say which exposure a frame had. Frames that still do not fit their burst in brightness are left out and counted in the log.
3. The long burst keeps all its frames, up to 200. The sharpness of a burnt-out disk says little.
4. The time-lapse asks for the short exposure again.

The plan allows **three times the long exposure plus 1 s** for each wait, because a long exposure that is running has to end first. That is 3.7 s for 0.9 s, and 1.1 s for 30 ms. A camera that needs longer shortens the burst after it, and the plan stays the same.

**One pair of bursts in each interval.** Each change of the exposure costs a wait. With the times above, one pair takes 42.4 s, of which 7.4 s are waits. Three shorter pairs with the same light take 57 s, of which 22 s are waits. An observer who wants more pairs chooses a shorter interval. With a long exposure of 30 ms for Jupiter, bursts of 10 s and 5 s fit into 18 s.

Only two new controls: **Long exposure** and its **Capture window**. The panel shows the shortest possible interval, here 42.4 s. Short stacks stay in `stacks/`, long ones go to `stacks_long/`, and `timelapse.txt` names the exposure of each. The gain is the same for both. The best long exposure depends on the planet: 0.9 s for Uranus, less for Saturn.

**The long exposure is limited to 0.9 s.** For the moons of Uranus this gives about a third less than 2 s on an ASI120MM, and it avoids three problems: QHY cameras restart their video from 1 s on, the search for a lost lock starts after 2 s without a match, and guiding needs three measurements within 3 s.

**Changes in the code**

| Topic | What the code does now | Proposal |
| --- | --- | --- |
| Changing the exposure | `Session::cameraSettingsEditable()` allows it only in Preview, and `Session::onSettingsChanged()` ends the stream if it happens in another mode. | One narrow exception: the running time-lapse may change the exposure, and nothing else. |
| Asking for it | `requestExposure()` belongs to the camera panels in the window. | One function on `FrameSource`. All four camera families already accept a live request from any thread. |
| When a burst starts | At a multiple of **Interval**. | A small function that gives the start, end and exposure of each slot. With one exposure it gives the times of today. |
| `EXPTIME` in the FITS header | Read once, when the time-lapse starts. | Record it for each burst. |
| Guiding | A planet's lock rejects a disk whose area leaves 65% to 145% of that at the lock. | Remember one area for each exposure. See [below](#guiding-on-the-overexposed-disk). |
| One of the two stacks is missing | A period can be skipped for lack of time or memory. | Keep the other one, log it, and leave the pair out of the combined stacks. |

#### Combining

**Process time-lapse** offers **Combine the two exposures…** for such a session. It writes a new session folder and opens it. There is nothing to set.

1. Both stacks already lie on each other, because the capture aligns them on the planet alone, with a short stack as the reference.
2. Every place that is burnt out in any long stack of the session, and 2 pixels around it, comes from the short stacks. A soft edge of 4 pixels leads over to the long ones. It is kept narrow because the inner moons are close to the planet. This map is the same for the whole session.
3. The long stack is brought to the scale of the short one: `sky of the short stack + (long stack − its sky) / ratio of the exposures`.

This was chosen by comparing drawn sessions of Uranus and Saturn with 30 pairs each, with changing seeing and haze:

| Question | Result |
| --- | --- |
| Does the join add flicker? | No. The glow changes by 6% from pair to pair for Uranus and 18% for Saturn. With a perfect camera, in which nothing burns out, it is 9% and 20%. |
| Does the width of the margin or of the soft edge matter? | No. From 2 and 4 pixels to 8 and 30 pixels, the results differ by less than one percentage point. So there are no controls for it. |
| One map for the session, or one for each pair? | One for the session. With a map for each pair, Titan's brightness changed by 11% instead of 6%. |
| Should the brightness of both stacks be matched where they meet? | No. It follows the seeing there, and made four of the five moons flicker about twice as much or more. |

Levelling the haze is left to **Match planet brightness**, which works on the combined stacks as on any other.

#### Guiding on the overexposed disk

For a planet, `FeatureLock::measureDiskCentroid()` counts a pixel fully soon after it rises above a quarter of the disk's brightness. It measures the outline and hardly the brightness, so a burnt-out disk has the same middle.

The same calculation on drawn disks, with the lock taken at the short exposure:

| Drawn planet | Long exposure | Error of the place, rms | Area, compared with the lock | Today |
| --- | --- | ---: | ---: | --- |
| Like Uranus, 14 px wide | 5 to 100 times | 0.05 to 0.06 px | 186 to 600% | Rejected |
| Like Saturn, 70 px wide, a moon in the search box | 5 to 50 times | 0.05 to 1.9 px | 124 to 183% | Rejected from 20 times |
| Like Jupiter, 120 px wide | 5 to 50 times | 0.05 to 0.06 px | 114 to 144% | Accepted |
| Like Jupiter, a bright moon in the search box | 5 to 50 times | 1.0 to 3.1 px | 116 to 150% | Rejected at 50 times |

*A simulation outside the program: 60 random positions each, round disks, a blur of 8 pixels (full width at half maximum) with wide wings, and even noise. No seeing that bends the disk, and no mount.*

Guiding corrects only beyond its **Tolerance**, 3% of the picture's shorter side at the start: 14 pixels in a picture of 480 rows. All of these errors are smaller. In a very small region of interest a bright moon could matter.

**One area for each exposure.** The lock keeps the area of the short exposure and learns that of the long one from the frames after the wait, close to the last known place. The check goes on catching clouds and a disk at the edge of the picture.

**Guiding pauses during the waits.** No correction is sent and no frame is judged while the exposure changes, so the lock is not counted as lost. Then guiding goes on by itself with the same lock. The observer does nothing.

A lock on surface detail, such as a box drawn on a part of a planet, does not survive burning out. With such a lock the time-lapse does not start with two exposures while guiding is on, and says why.

### Limits

- **Hot pixels.** Time-lapses use no dark frames. Averaging removes a hot pixel only if the picture moves on the sensor. With good guiding, it looks exactly like a moon. The manual must say so.
- **Haze between the two bursts of a pair** changes the moons against the planet. The middles of the bursts are about 20 s apart.
- **Movement between the two bursts** is small: 0.12″ for Io, 0.01″ for Miranda. Over hours, background stars drift past Uranus.
- **A moon close to the planet's edge** lies within a soft edge and is lifted less. In a drawn Saturn at the scale of 9 December 2026, Titan and Dione were clearly visible after combining. Tethys and Enceladus were not.
- **The glow of a real evening is stronger than drawn.** In the stacks of 9 December 2026 it was 4 to 10 times stronger than in the drawn Saturn at the same distance.

### Left out at first

- **A gain of its own for each exposure.** The ratio of two exposures is known. Gain numbers mean something different for each camera maker, and gain also changes noise and black level.
- **Exposures of 1 s and longer.** They need changes to guiding that concern every time-lapse.
- **Dark frames**, more than two exposures, an exposure chosen by the program, a combined picture during the capture, transits between the bursts, and raw SER bursts together with two exposures.

**Not planned: the Moon and its earthshine** (maintainer, 30 December 2026).

### Order of work

1. **Part A.** Built on 31 December 2026.
2. **Part B,** in the steps of the [work plan](#work-plan-for-part-b): the capture and guiding, combining, then the helper. The simulated camera has no planets. With a short focal length its Moon is a disk of less than 600 pixels, which guiding treats like a planet, and it burns out as a real one does. So the change of exposure and the guiding can be tried without hardware.
3. **A first real evening** on Saturn or Uranus.

**Real data can be captured before anything is built:** a time-lapse as usual, and right after it a second one of about ten minutes with the same gain, 0.9 s, **Keep best** 100% and **Max frames/period** 200. The planet burns out in the second one, as intended.

### Work plan for part B

This is written so that another agent can take over after any step. Each step is one commit on `main`, with its tests and its part of the manual. The program works after every step. Whoever finishes a step marks it here and writes down what turned out differently.

| Step | State |
| --- | --- |
| [1. Ask a camera for an exposure](#step-1--ask-a-camera-for-an-exposure) | Done, 31 December 2026 |
| [2. Guiding through a change of the exposure](#step-2--guiding-through-a-change-of-the-exposure) | Done, 31 December 2026 |
| [3. Two bursts in one interval](#step-3--two-bursts-in-one-interval) | Done, 31 December 2026 |
| [4. The panel, the agent and the manual](#step-4--the-panel-the-agent-and-the-manual) | Done, 31 December 2026. Both exposures can be captured. |
| [5. Combine the two exposures](#step-5--combine-the-two-exposures) | Done, 31 December 2026. The video can be made. |
| [6. The helper](#step-6--the-helper) | Done, 31 December 2026 |
| [7. The whole way with the simulated camera](#step-7--the-whole-way-with-the-simulated-camera), all test suites, and a check of the list at the top of `AGENTS.md` | Done, 31 December 2026 |
| 8. A real evening, by the maintainer | Open |

#### Step 1 — Ask a camera for an exposure

**Now:** each camera family has `requestLiveControls()` and `applyLiveControls()` in `src/cameras/*_source.cpp`. The camera's worker applies a request between two frames, asks `FrameSourceListener::cameraSettingsEditable()` first, and reports the new values with `onSettingsChanged(info, 2 × longest exposure + 1 s)`. The window's `requestExposure()` in `src/ui/cameras/*_panel.cpp` builds such a request.

**New in `src/sources/frame_source.h`:**

- `FrameSource::acceptsExposure(double seconds)`: false for everything but a live camera whose range contains it.
- `FrameSource::requestExposure(double seconds)`: a request that changes the exposure and nothing else. The panels use it too, so that there is one implementation.
- `FrameSourceListener::exposureEditable(double seconds)`: asked instead of `cameraSettingsEditable()` when a request holds only the exposure. By default it returns the same.

**Shared by the four families:** `src/cameras/live_exposure.h`.

**Tests:** `tests/exposure_only.h`, called from `zwo_tests`, `qhy_tests`, `playerone_tests` and `touptek_tests` with their fake cameras: a request in range is applied and reported, one outside the range is refused, and a request with a second control is still refused when only the exposure is allowed.

#### Step 2 — Guiding through a change of the exposure

It is the same for every change of the exposure of a live camera, also in Preview. A change of other controls does nothing new.

- `Session::onSettingsChanged()` calls `Guider::exposureChanged(seconds, settling)` instead of `setLiveExposure()`. If the exposure is really another one, the guider takes no frame until the settling time is over, forgets the frame that is waiting, and gives no correction for a measurement made before. `freshFrames()` counts from the end of the pause, so the frames are not called stale.
- `LockTracker::exposureChanged(bool asAtLock)`: at the next frame, the time since the last valid match starts again, and the estimate starts afresh. The lock, its place and the drift stay.
- `FeatureLock` keeps the area at the lock and gets a second one for the present exposure. With a longer exposure than at the lock it starts with the area at the lock, and every whole disk near the last place can raise it. With a shorter one the first whole disk sets it, if it is not more than 125% of the area at the lock. It is learned again after each change, so one cloud cannot spoil the whole night. Back at the exposure of the lock, the first area counts again.
- *Known limit:* a disk that is half hidden in a burnt-out frame can be as large as the whole disk at the lock. Then its middle is up to a quarter of the disk away from the right place.
- While the lock is searched for, no area is learned.

**Tests in `guiding_tests`,** with a drawn disk that burns out 20 times and a scripted mount: the lock stays through several changes, no pulse is sent during a pause, the place is right within 0.1 px, a cloud and a clipped disk are still rejected in the long exposure, and a change of the gain alone does not pause.

#### Step 3 — Two bursts in one interval

**Settings,** `src/timelapse/timelapse_settings.{h,cpp}`: `longExposureSeconds` (0 means one exposure) and `longWindowSeconds`. `twoExposures()` and `shortestInterval()`. `valid()` allows two exposures only for the **Planet** preset, up to 0.9 s, without transits and raw SER bursts, and with an interval that is long enough.

**Times:** a pure function gives each burst its place, `BurstSlot{period, longExposure, start, end}` for the slot with a given number. With one exposure there is one slot in each interval, at the times of today. `TimelapseSession` counts slots instead of periods. Everything that is done once for a period now (missed window, overload, memory, log line) is done for a slot.

**The change of the exposure in `TimelapseSession`:**

1. When a slot has ended or was skipped, the exposure of the next slot is asked for, through `Config::requestExposure`, on the source thread. If the camera has not reported it 10 s later, it is asked for again.
2. `exposureChanged(seconds, settling)` is called by `Session::onSettingsChanged()`. It stores the exposure the camera really has and the time from which its frames count.
3. A slot starts when it is due, the camera has the right exposure and the settling time is over. It ends at its planned end. If that comes first, it is logged as skipped, with the reason `exposure change not finished`.
4. Frames that do not fit: for each frame, the light of the bright area above the background is measured. A frame of a burst that is closer to the typical value of the other exposure than to that of its own burst is left out, and `wrong_exposure=` in the log counts them. A long burst that is as a whole not at least 10% brighter than the last short one, or a short one not darker, is not saved: the camera did not change, or a cloud came. Its reason in the log is `brightness does not fit the exposure`.

**What is saved:** short stacks in `stacks/`, long ones in `stacks_long/`, each with its own numbers from 1. `EXPTIME` is the exposure that the camera reported for that burst. `timelapse.txt` gets `long_exposure_seconds:` and `long_window_seconds:`, and `exposure=short` or `exposure=long` in each line about a stack or a skipped burst. A pair is a short and a long stack with the same `period=`. With one exposure, no file and no line changes.

**Registration:** both kinds are put onto a short stack, never onto a long one, unless there is no short one yet. Then the first short stack takes over as the reference. A long stack is not used to judge clouds.

**Counting:** the number of stacks in the panel, and **Stop after** a number of stacks, count the short ones. The time-lapse ends after the long burst of the last pair, or when the next short burst would begin if that long one was lost.

**In `Session`:** `exposureEditable()` also allows exactly the exposure that the time-lapse has asked for. `cameraSettingsEditable()` stays as it is, because the window uses it to lock its controls. `startTimeLapse()` refuses two exposures if the source does not accept the long one, if it is not at least three times the present one, or if guiding is on with a lock on surface detail. The exposure goes back when the time-lapse is no longer active, whatever ended it: the source thread asks for it at the next frame or idle call. Until then no other time-lapse starts. If the stream is closed first, the next start sets the exposure from the camera panel, which never shows the long one.

**Tests:** `tests/two_exposure_tests.cpp`. A camera on simulated time gives `TimelapseSession` a drawn planet, so that minutes pass in a second, and one test goes the whole way through `Session` with a fake ZWO camera. They cover the points of the [acceptance list](#acceptance) that concern the capture. The drawn planet is in `tests/drawn_planet.h`, which `timelapse_tests` uses too.

#### Step 4 — The panel, the agent and the manual

- `src/ui/timelapse_panel.*`: **Long exposure** in milliseconds, with **Off** as its lowest value, and its **Capture window**. Both are shown for the **Planet** preset only. With a recording, **Long exposure** is grey and says why. Both are saved with the other settings. A change of any time that needs a longer interval raises the interval. The line with the estimates names the shortest interval and counts both stacks. **Also watch for transits** and **Save raw SER bursts** are hidden while two exposures are on, and a line under the two controls says why. The choice for the transit watch is kept.
- `src/ui/live_agent_commands.cpp`: `longExposureMs` and `longBurstSeconds` for the observer's agent.
- MANUAL chapter 3 with its table of controls, the list of saved files and the agent's settings, README if it lists the features, and `AGENTS.md` (the line under "Decisions that stand" and the picture of the modes).

#### Step 5 — Combine the two exposures

- New files `src/timelapse/combine_exposures.{h,cpp}`, called from `ResharpenDialog` like `rebuildStacksFromRaw()`: a worker thread, progress and **Cancel**, a new session folder beside the old one, which is only read.
- The part of `raw_rebuild.cpp` that reads `timelapse.txt` is in a file of its own, `session_log.{h,cpp}`, so that both use it. **Rebuild stacks from raw SER…** leaves lines with `exposure=long` out.
- The calculation is the one [below](#combining). Burnt out means that the long stack, lightly blurred, reaches 90% of the range in any colour. If nothing does, everything above half of the brightest place counts instead, so that the planet always comes from the short, sharp stacks. The sky of each stack and colour is the median of its border, without the areas that not every stack covers.
- The header of a combined stack takes times, exposure and gain from the short one, and adds the file names, times and exposures of both. Its line in the new `timelapse.txt` does the same. A period without both stacks is listed with the reason.
- **Tests in `two_exposure_tests` and `ui_tests`,** with drawn pairs: a moon has the right brightness against the planet, the sky has no step at the seam, a burnt-out moon comes from the short stack, a missing partner is left out and named, and the old folder is unchanged.

#### Step 6 — The helper

- The measurements are pure functions in `src/autotune/`, beside `areaHistogram()`: the planet (largest bright area, its brightest part, the exposure for 70%), and a spot in an average of several frames (light above the ring around it, its noise, burnt out or not).
- A spot is **clear** from a signal-to-noise of 10 in the stack that the settings would give, **too faint** below it, and **burnt out** when its brightest pixels reach the end of the range. The exposure to try is calculated from the measured light. For a spot that is too faint, it is never more than 0.9 s.
- The window collects the frames of Preview, only while the helper is open. The exposure is asked for through step 1. When the helper is closed, the observer's own exposure comes back.

**As built.** `src/autotune/planet_exposure`, `src/ui/planet_exposure_dialog` and `src/ui/mainwindow_planet.cpp`.

- The helper is a modal window with its own picture, not a part of the panel. So no recording, watch or time-lapse can start while the long exposure is being tried, and a click on a moon does not compete with the drawing tools of the preview.
- **Use** for the planet is an edit of the observer's exposure, like in the camera panel. **Try** changes only the camera, as the plate solver does, and closing waits until the camera has confirmed the observer's exposure.
- The noise around a spot has two parts. One changes from frame to frame and becomes less in a stack, the other is the pattern of the camera and stays. The glow of the planet is fitted as a curved surface: with a tilted plane, the curve of the glow counted as noise and clear moons were called too faint.
- The light of a spot that is barely visible is only known to about a fifth. The longer exposure is therefore chosen for a signal-to-noise of 12.5, not 10.
- In 40 drawn spots around the limit, no spot well above it (13 or more) was called too faint, and none well below it (7.5 or less) clear.

#### Step 7 — The whole way with the simulated camera

`twoExposuresOfASmallDiskWhileGuiding` in `simulated_camera_tests` goes from the camera to the joined pictures. At a focal length of 100 mm, the simulated Moon is a disk of about 240 pixels, which SeleneWatch treats like a planet. The simulated mount drifts by about a pixel a second. The disk is found and measured as by the helper, locked, the mount calibrated and guided, and four pairs are captured with 1 ms and 60 ms, then combined.

| Measured | Result |
| --- | --- |
| Guiding through all changes of the exposure | Never interrupted, no new lock. The disk stayed within 6 pixels of its place, with a tolerance of 5. |
| The observer's exposure | Back at the end |
| The disk in the joined pictures | The same pixels as in the short stacks |
| The noise of the sky | About 17 times less than in the short stacks |

`closingDuringALongBurst` in `ui_tests` closes the program while the camera has the long exposure.

**Seen on the way, not part of this feature:** the calibration counts all north pulses until the picture has moved 4 pixels as slack of the declination gear, also the real movement. Guiding adds that time at each reversal. A mount without slack then goes 4 to 10 pixels too far. With **Tolerance** at its usual 3% of the frame's shorter side this has no effect on most frames (14 pixels on a frame 480 pixels high), because a reversal within twice the tolerance is held back. It can matter when the tolerance is less than about 5 pixels: a small frame or a low percentage. With 2 pixels, the simulated Moon swung by 10 pixels to each side, with one exposure as with two. Nothing was changed; the maintainer decides.

**Not tried:** a real camera, a real mount and a real planet, and a full disk during a long burst.

### Acceptance

**Part A**

- The recordings and drawn planets above: no false ring, and every moon that is visible today stays visible.
- A profile saved earlier gives the same **Dual-region** picture as before. Moon and fixed camera sessions do not change at all.
- Drawn planets with moons and known shifts: the error of the place is below 0.1 pixels.

**Part B**

- With one exposure, the saved files, the log and the settings are the same as before.
- The helper, on drawn planets with moons: it finds the planet, names a burnt-out spot as burnt out, and does not call a clear spot too faint.
- With a fake camera of each family that delivers old frames after a change, no frame of the wrong exposure reaches a stack.
- Every FITS file carries the exposure, the gain and the times of its own burst.
- **Stop**, a camera that is unplugged, a refused exposure and closing the program are tried in both bursts and in both waits. The observer's exposure comes back whenever the camera still answers.
- A skipped burst, a full disk and too little memory each leave a clear line in the log and no wrong pair.
- Guiding goes on through both exposures and both waits without a new lock. A cloud, and a disk at the edge of the picture, are still rejected in both.
- The option is not offered for **Moon**, **Fixed camera** or a recording.
- A drawn session: the combined stacks flicker no more than those of a camera in which nothing burns out, and the sky shows no step.
- On a real camera of each family at hand: the time a change needs, and no frame of the wrong exposure in an hour.

**Verification to date.** The code named above was read. The display, the levelling and the alignment of today were run in the program's own code, on drawn planets and, for the display, on three recordings of the maintainer. The signal of Titan and Dione was measured in a saved time-lapse of 9 December 2026. Part A was tried in the program's own code, on these recordings and on stacks of that time-lapse. No detail on a real moon was available. Part B was tried with drawn planets, fake cameras of all four families, and the simulated camera and mount. No real camera, mount or real pair of exposures was used.

### Implementation review of Feature-141 (1 January 2027)

I would fix H1 first because it affects the captured stacks. H2 can be corrected by combining the original stacks again.

#### H1. The first short stack can contain the long exposure just tried

- **When it happens** — A quick start after closing **Find the two exposures…** or shortening the exposure in Preview. Most likely to matter with a short capture window and a small percentage kept.
- **What happens** — The camera has confirmed the short setting, but a bright frame from the old setting can still arrive. In the test the only frame kept for the planet was burnt out. Its FITS file said 50 ms. Combining takes the planet from that stack.
- **How to reproduce it** — Reproduced with a temporary drawn source driving [`Session`](src/session/session.cpp). Report 50 ms with 2.8 s of settling after 900 ms. Start a 0.4 s short burst 150 ms after readback and keep 1%. Deliver one old frame at 300 ms, then normal frames every 50 ms. The saved peak was 1.0 instead of 140/255. [`PlanetExposureDialog::readback`](src/ui/planet_exposure_dialog.cpp) lets the window close on confirmation. `Session::onFrame` hands frames to the time-lapse before checking `settlingUntil_`. [`cameraReady` and `leaveOutWrongExposureLocked`](src/timelapse/timelapse_session.cpp) start with no wait and no previous long burst to compare against.
- **Fix** — Let the first eligible frame after Preview settles start the interval clock. Wait for any pending camera edit before taking the short setting. A simpler option is to keep **Start time-lapse** unavailable until then, with the same check in `Session`. The observer would have to wait before clicking.

#### H2. A small burnt-out moon can still come from the long stack

- **When it happens** — A compact moon clips in just a few central pixels while the exposure is long enough to show fainter moons. This depends on the image scale and seeing.
- **What happens** — The combined picture understates the moon's brightness. In the drawn example the peak fell from 0.1132 to 0.0675 of full scale and the measured light was 7.1% low. The original stacks were intact.
- **How to reproduce it** — Reproduced in a temporary copy of [`bothExposuresBecomeOnePicture`](tests/two_exposure_tests.cpp), mono, with the existing 20-fold exposure ratio. Set the moon at (−30, −14) to 0.6 instead of 1.5 and use a width at half maximum of 2 pixels in every pair. The long stack reached 1.0 at (30, 46). [`keepBrightest`](src/timelapse/combine_exposures.cpp) blurs it below the 90% threshold before `shareOfShortStack` decides which pixels to protect. This follows the rule above, but misses the case promised in [the manual](MANUAL.md#two-exposures-for-a-planet-and-its-moons).
- **Fix** — Add small groups of adjacent clipped pixels from the unblurred long stacks to the common mask before applying the margin and soft edge. Test a compact moon alongside an isolated hot pixel. Protecting every clipped pixel is simpler, but would also take the noisier short exposure around each hot pixel.

**Checks** — The two-exposure and general time-lapse suites passed apart from two optional inputs that were absent. Both findings used temporary tests against the local build. No real camera or planet was used.

### What was done about the implementation review of Feature-141 (1 January 2027)

Both findings are right. The maintainer decided on the same day to fix H1 and to leave H2 for later.

- **H1 is fixed.** The first interval of a time-lapse begins when the camera has settled after its last change, with one exposure as well as with two. `Session` knows when that is and tells `TimelapseSession` with each frame. The observer can press **Start time-lapse** at any time. `theFirstStackWaitsForTheCamera` starts right after a change while the camera still delivers old bright frames. Without the fix it fails.
- **H2 waits** under [Not now](implemented%20features.md#not-now). Calculated for the worst case, a round moon that is only just burnt out in the long stack: it loses nothing from a width at half maximum of 8 pixels, at most 1.6% of its light at 5 pixels, 5.5% at 4, about 33% at 3 and 55% at 2. The captured stacks stay as they are, so a session can be combined again after a fix. The [manual](MANUAL.md#two-exposures-for-a-planet-and-its-moons) names this limit.

## Feature-142 — Flash persistence, motion and the lunar limb

**Status: set aside by the maintainer on 31 December 2026. Not built.** The three parts add too little to what the observer already has:

| Part | What SeleneWatch shows already |
| --- | --- |
| Light left in the next exposure | **Flash evidence** gives the σ of the frames before and after the flash, and the light curve gives the brightness of every frame. The new line would only divide two of these numbers. |
| Movement | The nightly report |
| Distance to the edge of the Moon | The page says when a flash is outside the lunar disk |

The decision to [keep flashes outside the lunar disk](#3-where-it-was-relative-to-the-edge-of-the-moon) stays in force. The proposal is kept below as it was.

**Proposed on 31 December 2026, made smaller the same day after a review.** Three additions to the [Flash Analysis page](MANUAL.md#the-flash-page), almost entirely from what SeleneWatch already measures.

### How it fits

**1. What the observer gets.** The page of a flash says how much of its light was left in the next exposure, what was measured about movement, and how far the flash was from the edge of the Moon.

**2. Where it joins.** `EventWriter` already makes each `flash-<n>.html` in its worker, and everything needed is at hand there:

- the light on the trigger frame and on the next one, from [the neighbour check](src/recording/flash_neighbours.cpp);
- movement and shape, from the [spot checks](src/recording/spot_checks.cpp) and the [tracks of the clip](src/recording/clip_groups.cpp), which today go to `event.txt` and the nightly report;
- the fitted disk of the Moon, which the [page](src/recording/flash_review.html) already uses for the coordinates.

No new search, fit or lunar solve.

**3. Checks against the project rules**

| Row | Answer |
| --- | --- |
| Evidence, test flashes | Only the page gets more lines. Frames, journals, scores, labels, filters and counts stay as they are. The page of a test flash stays marked as test data. |
| Time | The next exposure is the next frame number without a gap. Its share needs no clock, so it also works for undated recordings. Two passes of a loop are never joined. |
| Place | The light is read at the same place on the Moon, as the neighbour check does today. The distance to the edge uses the trigger frame's own shift. |
| Modes and watches, all clips | Every clip that gets a Flash Analysis page today, from Monitoring or a batch scan, also when its video is left out. Nothing changes in other modes and watches. |
| Three flash checks | The position is given for all three. A find of the faint search keeps its own readings of the frames around it ([Feature-135](implemented%20features.md#feature-135--flash-evidence-for-faint-finds)) and gets no share. The spot checks do not cover these finds today, and the page says so. |
| More than one | One page for each trigger, as today, each with its own values. |
| Colour | The neighbour check needs mono frames. A colour page says why the share is missing. The position works for both. |
| Frame path, window, memory and disk | A few numbers for each page, worked out in the writer or in the page. No extra frames are kept. |
| Ending | The lunar solution can arrive after the page is written. The page works out the distance from that solution, as it does with the coordinates, so no new late result exists. |
| Output | MANUAL, "The flash page". Reports and the list of files stay as they are. |

Settings, group watch and privacy are not affected.

**4. What could be left out.** The movement facts, because the nightly report shows them already. The next exposure and the distance to the edge are the core.

### 1. The next exposure

One line in **Flash evidence**, for example: **Next exposure: 30% ± 6% of the trigger's light.**

- It divides two values that the neighbour check already has: the light on the next frame by the light on the trigger frame. The uncertainty comes from the measured noise of both.
- **More than 100% is normal** when a flash starts late in an exposure. The page says so.
- The share is not a duration, and it does not confirm a flash. A flash that fits in one exposure keeps its standing.
- **Never move to a brighter pixel nearby.** The place is the trigger's, corrected only for the measured shift.
- When the trigger frame is saturated, the real share is smaller than the number. The page says so.
- When the next exposure is missing, the page shows **Next exposure unavailable**. When the neighbour check could not measure, it gives that check's reason. When the trigger is too weak for a useful share, it says that instead of a number.

**Why not compare with the trigger's own pattern of light?** The first version of this proposal did. The noise of the trigger frame then counts as flash, and faint flashes read too low. This was tried on drawn flashes 3 pixels wide in even noise, all fully lit in the next frame, so 100% is right. It is a simulation, not a recording.

| Peak above the noise | Trigger's own pattern, 17 × 17 pixels | Trigger's own pattern, 5 × 5 pixels | Today's fit of the neighbour check |
| ---: | ---: | ---: | ---: |
| 3 σ | 14% | 65% | 96% (± 22) |
| 8 σ | 53% | 93% | 99% (± 8) |
| 15 σ | 80% | 98% | 100% (± 4) |

### 2. What was measured about movement

A few lines in **Flash evidence**, with the values that `event.txt` already has for the trigger: on how many frames in a row the spot was lit, how far it moved over them, how long and thin it was, and whether it lies on a track that was found in the clip.

- The page gives the measurements and does not name an object.
- It describes its own clip. A track that shows only when several clips are put together is known when the nightly report is made, and stays there.

**Not part of this feature: a deeper search for faint tracks** through the spot. A fixed number of frames on either side does not suit it. Calculated for 30 frames a second and 0.33 to 1.29″ per pixel, a geostationary satellite moves about 0.4 to 1.5 pixels from one frame to the next, and a satellite 500 km away about 80 to 310 pixels. The first hardly moves in four frames, and the second leaves a small search area at once. Such a search becomes a feature of its own if a trial on real recordings finds tracks that today's checks miss, without joining stationary flashes to unrelated lights.

### 3. Where it was relative to the edge of the Moon

**Maintainer decision, 31 December 2026.** Keep candidates outside the lunar disk. Their position alone must never mask, reject, hide or downgrade them. The observer's mask and brightness exclusions stay as set.

One line in **Lunar position**: **Inside lunar disk**, **Outside lunar disk**, **Near lunar limb — uncertain** or **Lunar position unavailable**, with the distance to the edge in pixels. Arcseconds are added only when the pixel scale is known. Today the page only says when a flash is off the disk.

- The distance comes from the fitted centre and radius of the disk and the place of the trigger. It is worked out again after **Re-solve online (SkySolver)**.
- **Near lunar limb — uncertain** means that the distance is smaller than the position error. That error is the estimate used everywhere else, four pixels and at least 4 km (`lunarPositionErrorKm`). It is not a measurement of this solution, and the page says so. Mountains at the edge can add some kilometres.
- A flash outside the disk gets no coordinates on the Moon.
- Detecting and saving a flash never waits for a solution.

### Checks before accepting it

1. **Next exposure.** Draw flashes with a known share, including none, into real lunar recordings. Compare the share on the page with the true one: how far off, how much scatter, and how often a flash of one frame seems to last. Include drift, a saturated trigger and a missing next frame. Set the limit for a trigger that is too weak from this.
2. **Movement.** The values on the page agree with `event.txt` and the nightly report, for a stationary flash, a crossing and a streak.
3. **Edge of the Moon.** Known places inside, outside and near the edge, on a partial disk, after a late solution and without one. Every candidate stays as visible as before, also one outside the disk.
4. **Nothing else changes.** The same frames give the same clips, scores, labels, counts and graphs as before, in Monitoring and in a batch scan. Pages of earlier watches are not touched.

## Feature-143 — Go to the Moon and the planets

**Status: built on 31 December 2026, and waiting for a real mount.** It works with drawn stars and the mount simulators of ASCOM and EQMOD; see [What was built](#what-was-built-for-feature-143). It extends [Go to the Moon](implemented%20features.md#feature-129--go-to-the-moon), so that one button also finds Jupiter, Saturn, Uranus and Neptune, for example for the [HDR time-lapse](#feature-141--hdr-time-lapse-of-a-planet-and-its-moons).

### How it fits

**1. What the observer gets.** One button **Go to…** with a list of targets. SeleneWatch solves the stars to find out where the telescope looks, tells the mount, slews after one approval, and corrects until the target is close to the middle of the picture.

**2. Where it joins.** In the window and the steps of **Go to the Moon** (now [GotoRun](src/session/goto_run.h), [target_aim](src/sky/target_aim.h) and `Guider::requestSlew`), which then serve every target. New are:

- the positions of the planets, in `src/sky/`;
- one Sync, through the same narrow way to the mount as the slew (`SetupMotion`);
- the repetition, and the check at the end.

**3. Checks against the project rules**

| Row | Answer |
| --- | --- |
| Safety (not in the list) | As in **Go to the Moon**: the Sun below the horizon, the target at least 10° high, the mount unparked and tracking, guiding off, and **STOP** at any time. New: no slew without a solve, and none when the mount refuses the Sync. |
| Evidence, modes and watches | Preview only, and never while something is recorded or watched. The command line, the phone and the observer's agent cannot start it. |
| Frame path, window | Solving runs in a worker, as today. |
| Ending | An approval counts for one run on one connection. After **STOP**, an error or a closed window nothing starts again by itself. |
| Settings | None are new. |
| Output | Nothing is written into a watch. MANUAL, "Go to the Moon", and its sentence that nothing is changed in the mount. |
| Privacy | Everything is calculated on this computer. The place is not sent anywhere. |

The other rows do not apply.

**4. What could be left out.** The Moon's stop beside it (step 5 below), if a real night shows that the stars can be solved close to the Moon.

### One run

1. **Start from any place.** SeleneWatch does not ask how the telescope got there. Two ways are usual:
   - The mount is switched on at home and then moved with its own controls. It has counted every step, so the Sync is small wherever the telescope looks.
   - The tube is moved by hand before the mount is switched on. The mount then believes that it is at home. The closer to home the tube really is, the better.
2. **Where am I?** One picture is solved. The search goes on around the mount's own position, far enough for a wrong start.
3. **Approve.** The window shows how far off the mount is, where the target is, how far the telescope will travel, and on which side of the pier the mount believes the tube to be, now and after the slew. The observer compares this with the real mount. One picture of the stars cannot tell the two sides apart. **A mount that is far off gets a warning, not a refusal:** the Sync may fail, and the limits of the mount may be wrong. The warning says what to do then: switch the mount off, move the tube to about its home position, and switch it on again.
4. **Sync once, then slew.** The Sync is sent after the first solve that is at least 15° from the pole. SeleneWatch reads the position back. If the mount refuses the Sync or the position does not agree, there is no slew, and the window says why. Closer to the pole right ascension says little about the axis, so a run that starts at home slews first with the correction of Feature-129 and sends the Sync at the end of that slew.
5. **Solve again and correct,** up to three times without a new question, as long as a correction is shorter than 8° and stays on the same side of the pier. Otherwise the window asks again. These corrections send no further Sync.
6. **Arrived** means that the target is within a quarter of the picture's shorter side from the middle. For the Moon the last solve is made about 5° beside it, away from its glare, followed by one short move. The observer then looks for the Moon in the picture.

Guiding is not needed. The mount only has to track, because the exposures last a few seconds.

### When the Sync works

What counts is how wrong the mount is, not where the telescope looks. Tried with the EQMOD ASCOM simulator 1.0:

| Situation | Result |
| --- | --- |
| Sync up to 22° away on one axis | Accepted |
| Sync 25° away or more on one axis | Refused. The mount keeps its wrong position. |
| The tube was moved 3 h and 70° by hand before switching on | Sync refused. A slew was accepted afterwards as if nothing were wrong. A real tube would have ended as far off as it started. |
| Switched on at home, moved away by the mount, then one Sync 0.8 h and 12° away and a slew | Arrived at the right coordinates |
| A small second Sync, then a slew to the other side of the pier | Arrived at the right coordinates |
| About fifteen contradictory Syncs one after another | The next slews ended far from their targets |

- **EQMOD keeps each Sync as an alignment point.** So one run sends one Sync, never one in every round.
- **EQMOD counts its RA limits in motor steps from the place where the mount was switched on.** A start far from home would shift the limits as well, and a Sync does not put that right.
- Until now Go to the Moon refused a mount that was more than 10° off, because it had no Sync. With the Sync this has become the warning of step 3.

### Can the stars be solved at a long focal length?

Pictures drawn from real Gaia stars at eight places near the four planets in January 2027, solved with ASTAP at full resolution, with a hint 0.5° away. A 200 mm telescope and a mono camera with 1280 × 960 pixels of 3.75 µm:

| Focal length | Picture | 2 s | 3 s | 5 s | 10 s |
| ---: | --- | ---: | ---: | ---: | ---: |
| 1260 mm | 13.1′ × 9.8′ | 3 of 8 | 5 of 8 | 8 of 8 | 8 of 8 |
| 2000 mm | 8.3′ × 6.2′ | 0 of 8 | 0 of 8 | 1 of 8 | 2 of 8 |

- **The large star database D80 gave the same numbers as D50.** It is not needed for this.
- With a start position that was wrong by 10° the solver needed 3 to 8 seconds, and with 20° between 12 and 26 seconds. At 20° one of four places was not found.
- *A simulation: seeing of 3″, a sky of magnitude 19.5 per square arc-second, a read noise of 5 e⁻, no tracking errors, and no glare from a bright planet.* A real night has to confirm it.

### Positions of the planets without the internet

Compared with JPL Horizons for the centre of the Earth, on 487 dates from 2026 to 2045. Largest error in arc-minutes:

| Method | Jupiter | Saturn | Uranus | Neptune |
| --- | ---: | ---: | ---: | ---: |
| Simple orbits (JPL, "Approximate Positions of the Planets") | 6.6 | 7.8 | 2.0 | 1.0 |
| Compact theory of Simon and others, 1994 (`plan94` in ERFA) | 0.6 | 1.1 | 1.1 | 0.1 |

The second is accurate enough for the 13.1′ × 9.8′ picture above. ERFA has a BSD-3-Clause licence. If its code is used, it is listed in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

### Decisions of the maintainer on Feature-143

31 December 2026:

- **One button** for the Moon and the planets.
- **One approval for a whole run.** Until now each slew needs its own.
- **The first Sync is essential,** so that the mount knows where it is before it turns. The first proposal had no Sync.
- **No limit of SeleneWatch's own for the first Sync.** The mount decides. SeleneWatch warns when the mount is more than 10° off.
- **No fixed rule about the start.** The observer may start near home by hand, or switch on at home and move the telescope with the mount's controls. If the mount is far off, a warning says that the first Sync may fail.
- **For the maintainer only, for now.** It is on in the source for the test on the real mount. If a release is built before that test, the maintainer says so, and it goes off together with the polar alignment.

### What was built for Feature-143

31 December 2026, by Claude Code:

- **The steps** are in [GotoRun](src/session/goto_run.h), the way to the target in [target_aim](src/sky/target_aim.h), the planets in [planet_position](src/sky/planet_position.h), the Sync in `Guider::requestSync`, and the window in [goto_dialog](src/ui/goto_dialog.cpp). They replace the files of Feature-129.
- **The Sync has one narrow way.** The guide thread sends it only from the approved place, with guiding off, and reads the position back. A driver's error, or a position that is still more than 0.1° away, is a refusal, and nothing moves. A mount that is off by less than 0.1° gets no Sync.
- **Corrections up to 8°, not 5°.** The Moon's last move is 5° long, and the correction comes on top of it.
- **A driver without a Sync** is slewed with the error taken into account, as in Feature-129.
- **Left out of the first version: looking for the Moon in the picture by itself.** This needs real pictures of the Moon and its glare to set its limits. The window asks the observer to look.
- **The simulated sky knows a Sync now.** The mount simulator gives another place, but its tube stands still, so the drawn stars must stay too. Until this was right, each practice Sync turned the drawn sky.

Found while testing, and corrected:

- **The first Sync would have been refused** in every run that starts away from the pole. The window clears the guide calibration at the approval, and the guide thread takes no other command until that is done. The tests with the scripted mount now do the same as the window.
- **A mount that did not track when the window opened** made the window useless until it was closed. It now notices when the tracking starts. Feature-129 had this fault too.

### Checks before accepting it

1. The planets agree with Horizons to 2′ on dates that were not used for the comparison above.
2. Whole runs with drawn stars and the simulators of ASCOM and EQMOD: from home, from another place, after a move with the mount's controls, with the mount 5°, 15° and 40° off, with a refused Sync, with a change of the pier side, with a failed second solve, and with **STOP** in every step.
3. On a real night, first without any movement: **Test plate solving…** at the planet's focal length with 3, 5 and 10 seconds.
4. On the real mount, with a hand on the switch: a short run first, then the Moon and one planet. Is Jupiter's glare a problem for the solver?

## Feature-144 — Asteroid occultations: go to the star, know it, and time it

**Status: built on 31 December 2026, with what is best from the reviews, and waiting for a real star. [The design that is built](#the-design-that-is-built) at the end is what counts.** The sections before it are the proposal and its history. **Go to…** ([Feature-143](#feature-143--go-to-the-moon-and-the-planets)), which it uses, still waits for its test on a real mount. [An independent review](#independent-review-of-feature-144-31-december-2026) and [comments on it](#comments-on-the-independent-review-31-december-2026) follow at the end. Where they differ from the proposal, the comments are newer.

The [second review](#second-review-of-feature-144-31-december-2026) tests the revised plan.

An asteroid passes in front of a star, and the star disappears for some seconds. Where and when is predicted. The observer has to point at the right star, record it with trustworthy times, and measure the video afterwards.

### How it fits

**1. What the observer gets.** You type the name of the star from the prediction. SeleneWatch looks it up, takes the telescope there, shows its name in the live picture, and records the minutes around the event with times that say how accurate they are.

**2. Where it joins.** **Go to…** gets one more target, **A star**. A star is a fixed place in the sky, so [GotoRun](src/session/goto_run.h) stays as it is, with its approval, its Sync, its corrections and **STOP**. The recording is the present one ([RecordingWriter](src/recording/recording_writer.h) and **Schedule a recording…**). The brightness at each place comes from the star database of ASTAP, which [StarCatalogue](src/simulation/star_catalogue.h) already reads. New are the look-up of a name, the mark on the picture, a lock that follows stars, and the measured camera delay.

**3. Checks against the project rules**

| Row | Answer |
| --- | --- |
| Evidence | Pixels and frame times in the SER file stay as they are. The camera delay is written beside them, with its uncertainty, and never added silently. The mark is drawn only in the window and in a separate picture. |
| Time | The heart of the feature, see [How the time is made accurate](#how-the-time-is-made-accurate). Only for a live camera. |
| Modes and watches | Pointing and marking in Preview. Recording as today. The command line does not get it. |
| Place | The mark belongs to the star, so it follows the drift of the picture. |
| Colour | The lock and the mark work on raw Bayer and mono frames, 8 and 16 bits. Not tried yet. |
| Frame path, window | The look-up, the solving and the star positions are found in workers. The recording comes first. |
| Memory and disk | As for each recording. Four minutes with 1280 × 960 pixels, 16 bits and 10 frames a second are about 6 GB. |
| Ending | A lost lock stops the guide pulses, never the recording. Today guiding that stops by itself ends a guided session, so this has to be different here. |
| Settings | The last star and its data, and the measured delay of each camera and format. |
| Output | A folder with the video, the two pictures and a text file. MANUAL: a new section. |
| Privacy | A look-up sends only the name or the position of the star, and only when the observer presses the button. Never the observer's place or name. |

The other rows do not apply: there are no flashes, no clips and no partners in this feature.

**4. What could be left out.** A list of coming events: no documented way was found to read the predictions of Occult Watcher from another program. The light curve: PyMovie, PyOTE and Tangra make it. Guiding could come later, because the mark follows the star without it too.

### One evening

1. **Before, with internet.** The observer opens **Star…**, types the name and the predicted time, and presses **Look up**. SeleneWatch shows what it found: the Gaia number, the position, the brightness and how high the star will be at that time. The observer compares this with the prediction. The star is saved, and from here on nothing needs the internet.
2. **Go to…**, as for a planet.
3. **The star is marked** with its name, like the names of craters on the Moon. SeleneWatch says when no star of about this brightness is there, and when a neighbour is so close that the two cannot be told apart. It saves **two pictures**, one as the camera saw it and one with the mark, so that the star can be found again in the video.
4. **Exposure.** The star must be clear in every single frame and not overexposed. SeleneWatch shows both values, measured as in **Find the exposures…**. The shortest exposure that does this gives the best timing.
5. **Guiding** is recommended, not required.
6. **Record** from 2 minutes before to 2 minutes after the predicted time. The IOTA primer recommends 1 to 2 minutes on each side.
7. **Afterwards** the video goes to PyMovie or Tangra. That the star did *not* disappear is a result too, and IOTA wants to have it.

### How the name is found

The database of ASTAP has positions and brightness but **no names**. So the name needs one question to a catalogue on the internet, as SpacePixels does it:

| What is typed | Who is asked | Tried on 31 December 2026 |
| --- | --- | --- |
| UCAC4 number, usual in predictions | The UCAC4 catalogue at VizieR, then Gaia at this place | `UCAC4 380-168166`: found, and exactly one Gaia star within 20″. SIMBAD does not know this name. |
| Gaia DR3, TYC, HIP or HD number, or a proper name | SIMBAD, then Gaia at this place | SIMBAD found one of each kind. |
| Coordinates from the prediction | Nobody | Works without internet |

- **Against a wrong star.** The answer is shown before it is used. After the slew it must agree with the picture: the solved picture says which pixel the star is on, and there must be a star of about the right brightness. The star of the example is in D50 too, 0.8″ from its UCAC4 place. That is its own motion since the year 2000.
- **The star's own motion** counts. Gaia gives the place for 2016 and the motion. The places in D50 are for 2025 (checked with two fast stars) and are stored in steps of less than 0.1″.
- **The field is not downloaded.** SpacePixels fetches all Gaia stars of a picture, because it needs exact places, colours and names for hundreds of them. Here one small question is enough: the star itself and what is within 20″ of it. All other stars come from D50, which is already on the PC. A picture of 13.1′ × 9.8′ had 93 to 182 of its stars at four places in the sky.
- **Why the 20″ are asked.** D50 holds about 5000 stars in a square degree at most, so in crowded fields a close neighbour can be missing there. A neighbour that melts into the star would make the drop in brightness look smaller.
- **The services can be down.** So SeleneWatch asks the same copies in the same order as SpacePixels: for names SIMBAD in South Africa, at Harvard and in France; for Gaia VizieR in France, ESA, Heidelberg, and VizieR at Harvard and in South Africa. A UCAC4 number, which SpacePixels does not need, goes to the three copies of VizieR. On 31 December 2026 only Heidelberg and the two in South Africa answered, and that was enough. The star is looked up before the evening, and coordinates always work.

### Guiding on stars

*Corrected on 31 December 2026: a small box on a neighbouring star works with the present lock, so no new one is needed. See [Two mistakes in the proposal](#two-mistakes-in-the-proposal).*

**The present lock cannot do this.** Tried with drawn stars, seven in a picture of 1280 × 960 pixels, 25 frames for each value:

| Star's peak over the noise of one pixel | Box of 40 × 40 pixels on the star | Box over the field, or the whole picture |
| ---: | --- | --- |
| 5, 10 and 20 | Refused: too little contrast | Refused |
| 50 | Holds within 0.03 pixels. **Lost in every frame in which the star is gone.** | Refused |

- **The occulted star must not be the one that is guided on.** It disappears at the very moment that counts.
- So a second kind of lock is needed. It measures the middle of several **neighbouring** stars and takes their common shift, without the target. One star that fades or a satellite then does no harm.
- The same shift moves the mark, with or without guiding.
- A cloud hides all stars. Then the pulses wait, as today, and the recording goes on.
- Neighbours are also needed for the measurement: when all stars fade together, it was a cloud. So SeleneWatch says when there is none in the picture.

### How the time is made accurate

IOTA asks for a tenth of a second at least, and preferably much better. SeleneWatch writes the moment at which a frame **arrives** at the PC. What is wanted is the middle of the exposure:

`middle of the exposure = arrival − camera delay − half the exposure`

So two things must be known: how wrong the clock of the PC is, and how long the camera delays a frame.

| What others do | Accuracy that they found |
| --- | --- |
| Camera with a GPS receiver, which stamps each exposure (QHY174M-GPS) | 0.00 ms, scatter 0.03 ms ([Strenua campaign, 2026](https://arxiv.org/pdf/2610.27453)) |
| The same camera without GPS, PC clock set by NTP | About 15 ms off, but steady: scatter 0.7 ms (same paper) |
| PC clock set by a good NTP program | About 5 to 10 ms ([Camilleri, 2026](https://occultations.org.nz/meetings/TTSO20/Camilleri%20NTP%20for%20Occultations.pdf)) |
| Camera delay measured with a light that flashes by GPS | 7.4 ms, scatter 0.5 ms over 9 hours and 27,042 flashes (same talk) |
| Times not verified, during the occultation that showed the rings of Chariklo | Two stations side by side differed by 1.6 s. Another one had an error that nobody could determine, so its data were not used ([SEXTA, 2015](https://arxiv.org/pdf/1503.05705)). |

What follows from this:

- **The delay is steady, so it can be measured once** for a camera, a picture format and a speed, and used afterwards. Most sensors expose one row after the other, so the row of the star counts too.
- **Windows' own time service is not enough.** The usual way is the free NTP program of Meinberg. It needs from 10 minutes (Camilleri) to 2 hours (Strenua campaign) to settle. SeleneWatch already compares the clock with an NTP server at each Start. For an occultation it does this shortly before and after the recording.
- **Measuring the delay.** The proven way is a small light driven by a GPS receiver, for about 50 to 80 Australian dollars. *An idea that nobody has tried here:* a light on a USB adapter that SeleneWatch switches itself. The delay counts from the clock of the PC, so no GPS would be needed for this part. The delay of the adapter would have to be checked.
- **Without a measured delay** the text file says so. It never shows an accuracy that was not measured.
- Tangra has a field for the camera delay. SeleneWatch writes the value for it into the text file.

**The videos fit the other programs.** The [source code of PyMovie](https://github.com/bob-anderson-ok/pymovie) reads the time of each frame from the end of a SER file, in the layout that SeleneWatch writes. This was compared in the code of both. No SeleneWatch video has been opened in PyMovie or Tangra yet.

### Work plan

1. **The delay of the observer's cameras.** It needs nothing else of this feature, and flashes and Watch together gain from it too.
2. **A star as a target:** look-up, saved star, **Go to…**, mark, the two pictures and the text file.
3. **The recording around the event** with the clock checks before and after, and the values for the exposure.
4. **The lock on neighbouring stars,** for the mark and for guiding.

### Decisions of the maintainer on Feature-144

31 December 2026:

- **Guiding is recommended, not enforced.**
- **The name of the star is shown in the picture,** as the names are on the Moon, and a picture is saved to recognise it later.
- **The camera delay is to be measured,** so that the real time of the exposure is known.
- **Other programs measure the video,** at least in the beginning.
- **It must stay easy:** choose the star, go there, record.
- **The same catalogue copies as in SpacePixels.**
- **An occultation is recorded in Preview,** switched on by the observer after pointing and setting the exposure.
- **A running recording keeps its own end,** whatever happens to the schedule meanwhile.
- **Build it, with what is best from the reviews.**

### Open questions on Feature-144

- How large is the delay of the observer's cameras? The maintainer's QHY has no GPS receiver, so the way is a good NTP program and a measured delay.
- How faint can a star be with the observer's telescope at 10 frames a second?
- The solver needs seconds of exposure, and at 2000 mm it mostly failed in the [simulation of Feature-143](#can-the-stars-be-solved-at-a-long-focal-length). Is a focal reducer needed?

### Checks before accepting it

1. A look-up of each kind of name, with a wrong name, without internet and with the first server down.
2. Drawn stars: a whole run with **Go to…**, the mark within 2 pixels of the star, and a drift over the whole recording. The star disappears for 5 seconds: the mark stays, guiding goes on, the recording has no gap.
3. A cloud over all stars for longer than **Lock lost after**: the recording goes on.
4. The delay of a camera measured twice, on two days.
5. A SeleneWatch video opened in PyMovie and in Tangra: the times agree with `frames.txt`.
6. A real star at night, and then a predicted occultation.

### Independent review of Feature-144 (31 December 2026)

Reviewed against the current code at `236a3d5`, [PROJECT_DESCRIPTION.md](PROJECT_DESCRIPTION.md) and [DEVELOPER.md](DEVELOPER.md). The overall direction—keeping occultation capture simple and leaving photometry to PyMovie/Tangra—fits SeleneWatch well, and several parts (`SerWriter` trailer ticks, `frames.txt`, `FrameTimingMeter`) already match the goal. Nine concrete issues should be resolved before implementation begins; several also allow a simpler design.

#### Timing, clock checks and camera delay

##### 1. `QhySource` polling adds up to 15.6 ms of timestamp jitter on Windows

- **When it happens:** Every live QHY capture on Windows, including the maintainer's own QHY camera.
- **What happens:** Frame arrival timestamps carry random jitter of up to one Windows timer tick (typically 15.6 ms by default, ~7.8 ms mean bias), which adds directly to the scatter of any camera-delay calibration and every recorded occultation timestamp.
- **How to reproduce it:** Found by reading the code. [qhy_source.cpp](src/cameras/qhy_source.cpp) calls `std::this_thread::sleep_for(std::chrono::milliseconds{2})` when `GetQHYCCDLiveFrame` is not ready, while `FineSleepResolution` (`timeBeginPeriod(1)` in [fine_sleep.cpp](src/sources/fine_sleep.cpp)) is currently held only by `RecordingSource` and `SyntheticFrameSource`, not by `QhySource`. Even with a 1 ms timer period, a 2 ms polling sleep adds 0–2 ms of uniform jitter.
- **Fix:** Hold `FineSleepResolution` while `QhySource::run` streams and shorten the idle wait (or test whether a 1 ms / yield wait removes the jitter without noticeable CPU load). Verify with a hardware flasher that QHY arrival scatter drops below ~1–2 ms; check ZWO, Player One and ToupTek blocking reads the same way.

##### 2. Camera delay is not a single constant per "camera and format"

- **When it happens:** Whenever the observer measures a camera's delay at one setup (for example full frame at one exposure/FPS) and later records an occultation with an ROI, different binning, different exposure/frame rate, or with the star near the top vs. bottom of the sensor.
- **What happens:** The stored delay can be wrong by tens of milliseconds while appearing verified. On rolling-shutter CMOS sensors, readout from top to bottom is often 15–50 ms at full frame and shrinks proportionally with ROI height (and shifts with ROI vertical origin `y`, bit depth, USB traffic and high-speed mode). In addition, vendor SDK live-video buffers can introduce an exposure- or frame-interval-dependent delay component (e.g. one buffered frame), so arrival minus a fixed constant is not guaranteed to hold across exposures.
- **How to reproduce it:** Found by reading the proposal (`How it fits → Settings` stores delay per "camera and format") alongside [zwo_source.cpp](src/cameras/zwo_source.cpp) and [qhy_source.cpp](src/cameras/qhy_source.cpp), which stamp host arrival UTC after buffered SDK live reads.
- **Fix:** Key each stored calibration to the full readout configuration (camera identity, format/bit depth, binning, ROI size and origin, USB traffic / high-speed mode, and exposure/FPS) and store both the base delay and the rolling-shutter row slope (`t0 + y * dt_per_row`). If any of those settings differ from a calibrated entry, report the delay as **unmeasured** rather than applying a mismatched value. Check empirically in Work plan step 1 whether delay varies with exposure/FPS on each camera.

##### 3. Meinberg NTP breaks `clockWarning()`, and pre/post NTP checks clash with offline observing

- **When it happens:** First, whenever an observer installs Meinberg NTP as Feature-144 recommends. Second, whenever Preview stays open for an hour before an occultation, or the observer records at a dark site without internet.
- **What happens:**
  1. Meinberg NTP disables the Windows Time service (`w32time`) so the two daemons do not fight over the clock. [clockWarning](src/recording/metadata_text.cpp) treats a stopped `w32time` as a fault and instructs the observer to run `net start w32time`, which would conflict with Meinberg.
  2. [Session::startClockCheck](src/session/session.cpp) runs only once when the stream starts (and [SiteDialog](src/ui/site_dialog.cpp) defaults NTP comparison to off), and [RecordingWriter](src/recording/recording_writer.cpp) writes `clock_check:` only at recording start—never after. A clock check from stream start can be an hour old by event time.
  3. Step 1 of **One evening** promises *"from here on nothing needs the internet"*, yet [queryNtp](src/session/clock_check.cpp) sends 4 back-to-back UDP queries to a single internet server (`pool.ntp.org`). Without internet at the observing site (and without a local GPS/PPS reference), neither Meinberg nor `queryNtp` can verify the clock before and after the recording.
- **How to reproduce it:** Found by reading [clock_check.cpp](src/session/clock_check.cpp), [metadata_text.cpp](src/recording/metadata_text.cpp), [session.cpp](src/session/session.cpp), [recording_writer.cpp](src/recording/recording_writer.cpp) and [site_dialog.cpp](src/ui/site_dialog.cpp).
- **Fix:** Query Meinberg's local daemon (`ntpq -c rv` / `ntpq -p`) alongside `w32tm`, suppress the `net start w32time` warning when Meinberg NTP is running and synchronized, and log its offset, jitter and stratum. Trigger fresh clock checks just before and just after an occultation recording (waiting for the post-check in `Session::finishingWork()` before finalizing the occultation summary). Make the offline limitation explicit: internet (e.g. phone hotspot) or a local GPS/PPS source is needed for verified NTP clock checks at the event; otherwise the text file must mark the clock offset as unverified.

##### 4. USB-switched LED vs. GPS 1 PPS LED, and Tangra / PyMovie delay sign ambiguity

- **When it happens:** When measuring camera delay and later entering that number into Tangra or PyMovie.
- **What happens:** A PC-driven USB adapter LED adds unmeasured USB frame/buffer/OS scheduling latency that cannot be calibrated without another reference, and it cannot detect a hidden offset in the PC's own NTP clock. Separately, occultation programs differ on the sign of the delay field and on whether they also subtract half the exposure from SER arrival timestamps; writing a single unlabelled "camera delay" risks flipping the sign or double-subtracting `0.5 × exposure` (a 50 ms error at 10 fps).
- **How to reproduce it:** Found by reading the proposal (`How the time is made accurate`).
- **Fix:**
  - *Simpler alternative for calibration:* Skip building USB-adapter flasher control in SeleneWatch. A cheap GPS module's 1 PPS output driving an LED (or a standard GPS flasher) requires zero driver/calibration code in SeleneWatch and measures total timing error (PC clock offset + camera delay + rolling-shutter row slope) directly against UTC.
  - In the occultation text file, state explicitly that SER trailer timestamps are **host UTC on frame arrival**, print each term separately (measured camera base delay, rolling-shutter offset at the star's row `y`, and `−0.5 × exposure`), and print the exact signed total offset `exposure_midpoint − ser_timestamp`. Verify the exact field name and sign in both PyMovie and Tangra during Check #5.

#### Recording mode, scheduling and the solve-to-record transition

##### 5. Scheduled recording only runs in Monitoring, which reopens the camera, stops guiding and fights `Feature-32`

- **When it happens:** Whenever an observer follows **One evening** (point in Preview, optionally guide, then use **Schedule a recording…** around the predicted time).
- **What happens:** [Session::updateRecording](src/session/session.cpp) fires scheduled recordings only while `mode == Mode::Monitoring`. Entering Monitoring on a live camera calls [MainWindow::beginMonitoring](src/ui/mainwindow_agent.cpp), which closes and reopens the camera: that turns guiding off (`Session::start`), clears preview overlays ([mainwindow.cpp](src/ui/mainwindow.cpp)), runs `FlashDetector` / `FaintFlashWatch` (creating unwanted event clips that compete for RAM and disk), prompts for `MountAtEnd`, and activates `Feature-32`'s `endSession()` on unplanned guiding stops. Conversely, pressing **Record** in Preview avoids all of those problems—**except** that `Schedule a recording…` does not run in Preview, and `guider_.offer(published, mode_.load() == Mode::Monitoring)` ([session.cpp](src/session/session.cpp)) does **not** log guide pulses during Preview recordings, violating Evidence Rule 9 if guiding is active. In addition, [MainWindow::mountRunProblem](src/ui/mainwindow_mount.cpp) blocks **Go to…** whenever a recording schedule is already set.
- **How to reproduce it:** Found by reading [session.cpp](src/session/session.cpp), [mainwindow_agent.cpp](src/ui/mainwindow_agent.cpp), [mainwindow.cpp](src/ui/mainwindow.cpp) and [mainwindow_mount.cpp](src/ui/mainwindow_mount.cpp).
- **Fix (simpler design):** Run occultation recording—including scheduled start/stop—in **Preview**, not Monitoring (extend scheduled recording to trigger in Preview, locking camera controls during the active recording just as **Record** already does, and log guide pulses into the recording folder whenever guiding is active during a recording). This eliminates the camera reopen, preserves guiding, avoids flash-detector overhead, and removes any need to add an exception to `Feature-32`'s `endSession()`. Keep the star's saved predicted time separate from the active recording schedule so it does not block **Go to…**.

##### 6. Moving from full-frame long-exposure solving to short-exposure / ROI recording invalidates the mark, finder pictures and `SpotMeasurement`

- **When it happens:** After **Go to…** solves a 3–10 s full-frame image and the observer switches to ~0.1 s (and often an ROI) for the occultation recording. On larger sensors (e.g. 3008 × 3008 16-bit), full frame at 10 fps is ~181 MB/s (~43 GB in 4 minutes), which quickly saturates `RecordingWriter`'s `memoryBytes / 8` queue allowance ([session.cpp](src/session/session.cpp)) and disk reserve unless the observer crops to an ROI.
- **What happens:**
  1. Changing ROI or binning restarts Preview, clearing overlays and shifting pixel coordinates by `(roiX, roiY)` and `bin`. Also, `GotoDialog`'s `kNearShare = 0.25` ([goto_dialog.cpp](src/ui/goto_dialog.cpp)) can leave the target up to a quarter-frame off-centre—outside a small centred ROI.
  2. [GotoRun::solved](src/session/goto_run.cpp) currently discards everything in `PolarSample` except `{raDeg, decDeg}` (dropping scale, orientation, mirror flag and the solved frame), forcing an unnecessary extra solve after arrival.
  3. Reusing `SpotMeasurement` ([planet_exposure.cpp](src/autotune/planet_exposure.cpp)) from **Find the exposures…** as-is computes **stacked** SNR over a 20 s burst (`sqrt(plan.frames(seconds))`, ~10× higher than single-frame SNR) while averaging frames at a fixed pixel `(x_, y_)` without drift tracking—smearing an unguided star and misreporting both SNR and peak saturation.
  4. The proposal does not specify whether the two saved pictures come from the deep 5 s solve frame (where a mag 10 star is saturated and 100 background stars appear) or the 0.1 s recording frame (where only 1–3 stars appear), nor where they are saved before recording starts.
- **How to reproduce it:** Found by reading [goto_dialog.cpp](src/ui/goto_dialog.cpp), [goto_run.cpp](src/session/goto_run.cpp), [planet_exposure.cpp](src/autotune/planet_exposure.cpp) and [recording_writer.cpp](src/recording/recording_writer.cpp).
- **Fix:**
  - Retain the final solved `PolarSample` (with full WCS) and solved frame from `GotoRun` so the mark appears immediately on arrival.
  - Transform the marked pixel across ROI/binning changes (or offer an "ROI around star" crop after solving), and attach the finder pictures and text summary to the `RecordingWriter` folder using the same sidecar pattern as `setLunarAtlas` in [recording_writer.cpp](src/recording/recording_writer.cpp), rendered outside `PreviewWidget` (Evidence Rule 3) and clearly labelled as viewing aids with their exposure (deep solve frame and/or recording-start frame).
  - For Step 4's exposure readout, measure **single-frame** aperture SNR and peak saturation (reusing `frameBurntOutCode` and Bayer cell handling, not `LongBurstPlan` stacking) while centroiding the star on each frame, and warn above ~80–85% full scale so scintillation spikes do not clip during the event.

#### Star lookup, catalogues and pixel projection

##### 7. Catalogue lookup and projection traps: dependency boundary, dropped WCS matrix, proper motion, Milky Way neighbours and saturated stars

- **When it happens:** During implementation (build/dependency checks), during lookups of high-proper-motion stars or stars near the Galactic plane (Sagittarius, Scorpius, Gemini, Taurus—all crossed by the ecliptic), and when marking stars through a focal reducer or in a 5 s solve frame.
- **What happens:**
  1. **Dependency boundary:** [StarCatalogue](src/simulation/star_catalogue.h) currently lives in `src/simulation/` (with simulation-specific error text). [dependency_rules_tests.cpp](tests/dependency_rules_tests.cpp) forbids `sky/`, `session/` and `recording/` from including `simulation/`.
  2. **Closed target enum:** [SkyTarget](src/sky/target_aim.h) is a fixed enum (`Moon`..`Neptune`) with no coordinate payload, so `GotoRun` and `target_aim` need a target type that can also carry a named J2000 star position.
  3. **Dropped WCS matrix:** [readSolution](src/sky/plate_solve.cpp) collapses `CRPIX` and the 2×2 `CD` matrix into a single averaged scalar `arcsecPerPixel` (while accepting up to 10% axis-scale difference and 2% skew). With a focal reducer (Open question #3), losing the full matrix or distortion can push star marks past the 2 px requirement in Check #2.
  4. **Proper motion across epochs:** UCAC4 is epoch 2000.0, Gaia DR3 is 2016.0, D50 is 2025.0, and the event is 2027+. A 0.5–1″/yr star moves 8–16″ between 2000 and 2016 (and 13–27″ by 2027): querying Gaia around raw UCAC4 2000.0 coordinates without propagating UCAC4 proper motion to 2016.0 and checking magnitude can match the wrong star or miss it. The final target coordinates must also be propagated from Gaia 2016.0 to the event date (keeping the J2000/ICRS frame for `GotoRun` and ASTAP).
  5. **Unfiltered 20″ Gaia cone search:** In Milky Way fields along the ecliptic, a 20″ radius contains 10–50 faint `G = 19–21` Gaia stars (<0.1% flux of a mag 12 star). Without a brightness cut (e.g. within ~4 mag of the target), the UCAC4→Gaia match is ambiguous and the close-neighbour warning triggers on almost every Galactic-plane event.
  6. **Brightness check on a saturated solve frame:** At 5 s exposure, a mag 9–11 target star is saturated, so comparing against D50 can only verify *"a star at least this bright is present"* (with ~1–2 mag colour-band allowance), not exact magnitude, until exposure is shortened.
- **How to reproduce it:** Found by reading [star_catalogue.h](src/simulation/star_catalogue.h), [dependency_rules_tests.cpp](tests/dependency_rules_tests.cpp), [target_aim.h](src/sky/target_aim.h) and [plate_solve.cpp](src/sky/plate_solve.cpp), plus standard Gaia DR3 Galactic-plane star counts.
- **Fix:** Move `StarCatalogue` into `src/sky/` with neutral errors; keep `CRPIX`/`CRVAL`/`CD` in `StarSolution`; propagate UCAC4 (2000→2016) and Gaia (2016→event date) proper motions; filter 20″ Gaia neighbours to those bright enough to affect photometry (e.g. within 4 mag of target); and treat a saturated star at the predicted pixel in the deep solve frame as a lower-bound brightness confirmation rather than a mismatch. Also allow marking the star from a single Preview solve without **Go to…**, so the mark, exposure check and timed recording work even without an equatorial GoTo mount (or while `kGoToEnabled` is off in releases).
- **Simpler alternative:** Every Occult Watcher, Occult Watcher Cloud and Lucky Star prediction already displays the star's **J2000 coordinates (at event epoch), magnitude, ID and UTC time** together. Making offline-first paste/entry of those fields the primary path works for *every* catalogue (including 2MASS and NOMAD) with zero external server or mirror maintenance; online SIMBAD/VizieR name lookup and 20″ Gaia neighbour queries can be an optional button (or later addition) rather than a prerequisite.

#### Tracking and guiding on stars

##### 8. Sparse star fields at 0.1 s, overlap with `StarDriftTracker`, cleared calibration and guide-pulse smearing

- **When it happens:** During a real 10 fps (0.1 s) occultation at 1260–2000 mm focal length, especially away from the Milky Way or inside an ROI.
- **What happens:**
  1. **Too few neighbours for a 3-star lock:** At 1260 mm with 1280 × 960 pixels of 3.75 µm (13.1′ × 9.8′ = 0.036 deg²) and 0.1 s exposure (~mag 12–13 single-frame limit on a 200 mm scope), typical non-Milky-Way fields contain only ~1–3 stars total—often **0, 1 or 2** neighbouring stars besides the target (and fewer inside an ROI). SeleneWatch already has a multi-star centroid tracker ([StarDriftTracker](src/session/star_drift_tracker.cpp), Feature-54, which already handles Mono8, Mono16, raw Bayer and RGB888), which the proposal does not mention; however, `StarDriftTracker` requires `kMinStars = 3`, runs `FeatureLock::take` per star, lives in `src/session/` (which `guiding/` cannot include per [dependency_rules_tests.cpp](tests/dependency_rules_tests.cpp)), and replaces stars every 6 s (which would let a guiding/mark reference random-walk over 4 minutes).
  2. **Calibration wiped by `Go to…`:** [GotoDialog::act](src/ui/goto_dialog.cpp) calls `discardForSlews()` on every slew approval, clearing any existing guide calibration. Guiding in Step 5 therefore requires re-calibrating on the star field after **Go to…** (moving stars by tens of pixels and taking ~30–60 s).
  3. **Photometry disturbance during pulses:** [GuideController](src/guiding/guide_controller.h) uses a 10 px dead-band and up to 3000 ms pulses with 0.6 s settling. A large correction firing during a 5-second disappearance can smear the star across pixels or shift it out of a small photometric aperture.
- **How to reproduce it:** Found by reading [star_drift_tracker.cpp](src/session/star_drift_tracker.cpp), [goto_dialog.cpp](src/ui/goto_dialog.cpp), [guide_controller.h](src/guiding/guide_controller.h) and star-density calculations for a 0.036 deg² field.
- **Fix (if star guiding is built):** Extract a shared star-centroid helper usable by both `StarDriftTracker` and `guiding/` (Principle 5: one implementation), keep anchor stars fixed (no rolling replacement) excluding a zone around the target star, allow locking on **1 or 2 neighbours** when fewer than 3 are visible (falling back cleanly to unguided recording with 0 neighbours), and log all guide pulses into the recording folder during Preview recordings (Evidence Rule 9).
- **Simpler alternative:** Defer Step 4 (**guiding on stars**) until after several real unguided occultations are recorded. On a mount polar-aligned to <3′, 4 minutes of sidereal tracking drifts smoothly by only a few to ~20 pixels, which PyMovie and Tangra track natively without guide-pulse disturbances or post-slew calibration.

#### Interoperability with PyMovie and Tangra

##### 9. Raw Bayer SER photometry and timing sign conventions remain unverified in PyMovie and Tangra

- **When it happens:** When recording an occultation with a colour camera (raw Bayer SER, `ColorID = 8..11` in [ser_writer.cpp](src/recording/ser_writer.cpp)) or entering SeleneWatch's camera delay into PyMovie/Tangra.
- **What happens:** If a photometry tool reads raw Bayer pixels without debayering (or handles 16-bit Bayer unexpectedly), a 1-pixel star drift moves the PSF between green and red/blue sites and injects a periodic brightness ripple into the light curve. Separately, Check #5 currently checks only that raw frame timestamps agree with `frames.txt`, not that the delay and half-exposure convention gives the right midpoint time in both tools.
- **How to reproduce it:** Found by reading the proposal (`Colour: Not tried yet`, `No SeleneWatch video has been opened in PyMovie or Tangra yet`) and [ser_writer.cpp](src/recording/ser_writer.cpp).
- **Fix:** Expand Check #5 to open both **Mono (8 and 16 bit)** and **raw Bayer (8 and 16 bit)** SeleneWatch SER recordings in PyMovie and Tangra, checking: (a) raw timestamps against `frames.txt`, (b) the exact signed camera-delay / half-exposure entry needed to recover the true exposure midpoint, and (c) whether colour cameras need specific debayering settings or a note recommending mono cameras where available.

#### Checked and left out as not needed

- **`SerWriter` layout and mid-run clock jumps:** [ser_writer.cpp](src/recording/ser_writer.cpp) already writes `LUCAM-RECORDER`, `LittleEndian = 0`, UTC `DateTime`/`DateTime_UTC` and 100 ns `.NET` trailer ticks; `frames.txt` logs `ser_utc_ticks` per frame; and [FrameTimingMeter](src/recording/frame_timing.cpp) already records `largest_utc_minus_monotonic_step_ms` in `recording.txt` if NTP steps the clock mid-recording.
- **Differential refraction and light-time / parallax:** Across a 13′ field above 10° altitude over 4 minutes, differential refraction shift is under 0.2″ (<0.3 px), and stellar parallax/light-time are handled downstream by PyOTE/Occult4; neither needs code in SeleneWatch.

#### Suggested order of work

1. **Timing foundation first (Work plan step 1):** Fix `QhySource` timer resolution (#1) and Meinberg NTP recognition in `clockWarning()` (#3); measure real camera delays across ROI, exposure and sensor row with a GPS 1 PPS LED (#2, #4); and open real Mono and raw Bayer SeleneWatch SER files in PyMovie and Tangra to pin down the exact delay sign and colour behaviour (#4, #9).
2. **Star target, marking and exposure readout (Work plan step 2):** Move `StarCatalogue` to `src/sky/`, keep WCS in `StarSolution`/`GotoRun`, build offline-first star entry (with optional online lookup properly handling proper motion and brightness-filtered 20″ neighbours), standalone/post-GoTo star marking with ROI-aware coordinates, sidecar finder pictures in `RecordingWriter`, and a single-frame centroiding exposure check (#6, #7).
3. **Preview scheduled recording with pre/post clock checks (Work plan step 3):** Allow scheduled recording in Preview with pre- and post-recording clock checks and guide-pulse logging (#3, #5).
4. **Star guiding only if real nights show the need (Work plan step 4):** Try unguided 4-minute recordings first; if guiding is added, share centroid code with `StarDriftTracker`, support 1–2 neighbours, and keep anchors fixed (#8).

*Review scope: read Feature-144 and the current source at `236a3d5` with field-density and data-rate calculations. No live camera, mount, online catalogue query, or PyMovie/Tangra import was executed.*

### Comments on the independent review (31 December 2026)

*By Claude Code, who wrote the proposal. Each point was compared with the code at `2818a2a`, and some were tried with small programs outside the repository. Drawn stars only; no camera, no mount. No code of SeleneWatch was changed.*

**In short:** the review is good, and most of it should be kept. It found a real fault in the QHY code, a wrong piece of advice about the clock and a simpler way to record. Some parts are not needed, or not as written. It also led to two mistakes in the proposal itself.

| Point | Keep? | Comment |
| --- | --- | --- |
| 1. QHY frame times | **Yes, and now** | Confirmed. The wait of 2 ms in [qhy_source.cpp](src/cameras/qhy_source.cpp) lasted 15.8 ms (median) on the maintainer's PC, and 2.2 ms with the fine timer. So a frame can be stamped up to 16 ms late, at random. This concerns the times of flashes too, not only occultations. Measured in a small program, not with the camera. *Later measured with the camera: [31 ms, now 3 ms](#step-1-is-built-31-december-2026).* |
| 2. The delay depends on the settings | **Yes, but simpler** | Right, and *camera and format* in the table of the proposal was too short. No collection of calibrations and no row formula at first: measure with the settings of the evening, save these settings beside the value, and write "not measured with these settings" when they differ. |
| 3. Meinberg and the clock warning | **Yes** | Confirmed in [metadata_text.cpp](src/recording/metadata_text.cpp): when Windows' time service does not run, SeleneWatch advises to start it. [Meinberg writes](https://www.meinbergglobal.com/english/info/ntp-w32time.htm) that its installer will probably have switched that service off. Asking Meinberg's program with `ntpq` can be left out: our own comparison with a time server already measures the error. The proposal also contradicted itself. *Nothing needs the internet* is true for the star, not for the clock check. |
| 4. GPS light instead of a USB light | **Yes** | The USB idea of the proposal is dropped. But the measurement is not free of work: somebody has to find the frame and the row in which the light goes on, and to subtract the clock error of that moment. A small script outside SeleneWatch is enough. Writing each term with its sign into the text file is right. |
| 5. Record in Preview, not in Monitoring | **Yes, the best idea of the review** | Confirmed: a schedule runs only in Monitoring, and starting that reopens a live camera and ends the guiding. In Preview no session ends when guiding stops, so the exception in the proposal is not needed. One reason does not hold: flash detection runs in Preview as well, it only saves nothing by itself. |
| 5b. Guide pulses during a recording in Preview | **Yes** | Confirmed, and it is so today: the pulses are logged only while Monitoring. Evidence rule 9 wants each one logged. |
| 6. From the long exposure to the short one | **Partly** | Keep: use the last solved picture for the mark, measure the star in **single** frames, say from which exposure each saved picture is. Later: moving the mark when the picture is cropped. Both cameras of the maintainer have 1280 × 960 pixels, which is 25 MB a second at 10 frames, so nobody has to crop for speed. Until then a change of the size asks for a new solve. |
| 7. Star data | **Mostly** | Keep: move `StarCatalogue` to `src/sky/`, count the star's own motion from one catalogue to the next, ask only for neighbours that are bright enough to matter, and mark a star without **Go to…**. The full matrix of the solver is not needed: its distortion is not in there either, and the mark can snap to the star that is nearest to the calculated place. |
| 7b. Pasted coordinates as the main way | **No** | The maintainer has decided on the name and the catalogue copies of SpacePixels. Both fields stand in the same window, and coordinates work without internet, as proposed. If both are given, SeleneWatch compares them. That is the best protection against a typing error. |
| 8. Few neighbours, and the star tracker | **Yes** | See below. The proposal had overlooked [StarDriftTracker](src/session/star_drift_tracker.h). |
| 8b. Guiding only after several nights without it | **No change needed** | The maintainer wants guiding as a recommendation. It is the last step of the plan already. The estimated drift of a few to 20 pixels leaves out the periodic error of the mount, which can be larger. |
| 9. Colour cameras in PyMovie | **Keep the test, no special work** | PyMovie does treat raw colour frames as mono; its source code says so. But calculated for a star that moves by 2 pixels, its brightness changes by only 0.05% when the star is 3 pixels wide, by 4.6% at 2 pixels and by 22% at 1.5 pixels. So it matters only for very sharp stars, at a short focal length. |

#### How many neighbours are there?

Counted in D50, in 120 fields within 10° of the ecliptic, where the asteroids are, for the 1280 × 960 pixels of 3.75 µm:

| Focal length | Stars brighter than 13: none | 1 or 2 | 3 or more |
| ---: | ---: | ---: | ---: |
| 1000 mm | 7% | 33% | 59% |
| 1260 mm | 20% | 35% | 43% |
| 2350 mm | 60% | 33% | 5% |

So the review is right that three neighbours are often not there. At 2350 mm there is mostly none at all. This is one more reason for a focal reducer.

Its number of 10 to 50 faint Gaia stars within 20″ is right for Sagittarius only. Asked from Gaia at one place each: 19 and 106 in Sagittarius, about 3 in Taurus and in Gemini, 1 in Scorpius, 0.3 in Leo. The brightness limit is right all the same.

#### Two mistakes in the proposal

**1. "The present lock cannot do this" is wrong.** Only boxes of 40 pixels and more had been tried. With a box of 10 × 10 pixels the present lock holds one star within 0.1 pixels when its peak is 20 times the noise. At 12 times the noise it was refused in about half of the tries.

What happens when that star disappears for 5 or 30 seconds, tried with the lock of the guider:

| Peak over the noise | No other star within 64 pixels | Another star 40 pixels away |
| ---: | --- | --- |
| 20 and 50 | The lock pauses while it is gone, and is back on the star after 0.6 s | **On the wrong star in all 24 tries** |

So the rule stays: do not guide on the star that will be occulted. But **no new lock is needed.** A small box on one bright neighbour does it with the present guider. The calibration on such a star has not been tried.

**2. The mark does not need a new lock either.** `StarDriftTracker`, which the sky watch uses, was run for 4 minutes with a drift and a target that was gone for 5 seconds:

| Neighbours besides the target | Result |
| ---: | --- |
| 3 or 5, peak 20 times the noise | Held in 2397 of 2400 frames, also while the target was gone. Error at most 0.2 pixels. |
| 2 | Lost when the target disappears, and 15 pixels wrong afterwards |
| 1 | Never holds |

The review expects its reference to wander within 4 minutes, because it replaces stars. In this test it did not. With fewer than 3 neighbours the mark is hidden while the target is gone, and is shown again when a star is back at its place.

#### What would change in the plan

1. **Before the feature, useful for flashes as well:** the wait in the QHY code, the advice about the clock, and the guide pulses of a recording in Preview.
2. **Two tests without new code:** one mono and one colour video opened in PyMovie and in Tangra, and the delay of both cameras measured with a GPS light. The ZWO camera of the maintainer is a USB 2 model. Camilleri calls USB 2 cameras unsuitable for *estimating* the delay, so it has to be measured.
3. **The star:** name or coordinates, **Go to…** or a single solve, the mark with `StarDriftTracker`, the two pictures.
4. **The recording:** a schedule that also runs in Preview, with a clock check before and after.
5. **Guiding:** the present guider with a small box on a bright neighbour. SeleneWatch could suggest which one.

*Another way to get the time, from the [IOTA primer](https://occultations.org/documents/OccultationObservingPrimer.pdf):* the GPS light flashes into the telescope shortly before and after the event, within the same recording. PyOTE takes the times of these flashes and calculates the time of each frame between them. Then neither the clock of the PC nor a saved delay matters, and SeleneWatch has nothing to build. The primer calls the results acceptable, not perfect.

#### For the maintainer to decide

- ~~Shall the recording of an occultation run in Preview (point 5)?~~ Yes, decided on 31 December 2026.
- ~~Shall the three small corrections of step 1 be made now, before the feature?~~ Yes, and [they are built](#step-1-is-built-31-december-2026).

### Second review of Feature-144 (31 December 2026)

Reviewed the proposal and the comments above against `4cad022`. **I recommend recording in Preview, with the observer arming this recording after pointing and setting the exposure.** Keep the existing Monitoring schedule for its present uses. The main risks are putting a name on the wrong star and giving a more precise time than the observation supports.

**On the three early corrections**, change the clock advice and check the replies together. Test the finer QHY wait before measuring camera delay, so the calibration describes the program that will record the event. The sleep measurement above shows a reason to try it. Only a camera test can show the change in arrival times. I would do the guide log with the recording work below. A change to the logging switch alone would put the pulses in the wrong folder.

#### Time and coverage

##### T1. A time server can answer while its own clock is out of sync

- **When it happens** — Occasionally, for example when a local time server is starting up or has lost its reference. The proposed checks before and after the event both depend on this.
- **What happens** — SeleneWatch can quote a very small uncertainty for a bad comparison. A short journey across the network says nothing about the error of the clock at the other end.
- **How to reproduce it** — Reproduced with [`queryNtp` and `clockCheckText`](src/session/clock_check.cpp) and a server on this PC. Echo the request time, set server mode, leap indicator 3 and stratum 16, and put the server one second ahead. The result was `server_minus_pc_ms=999.0 round_trip_ms=2.0` with the assurance that the true offset was within half the round trip. Both flags mean unsynchronised under [RFC 5905, section 7.3](https://www.rfc-editor.org/rfc/rfc5905.html#section-7.3). The code checks only for a nonzero stratum, server mode and the echoed time.
- **Fix** — Reject unsynchronised replies, strata outside 1–15 and unusable timestamps before choosing the shortest trip. Keep the comparison time, offset and round trip. Remove the unconditional accuracy claim. The simple first version can report just those measurements and leave absolute accuracy unknown. Give a failed check its own reason in [the clock summary](src/recording/metadata_text.cpp).

##### T2. One delay for the evening still needs a place on the sensor

- **When it happens** — On a rolling-shutter camera, even with identical settings, when the star falls on a different row from the calibration light. The telescope can stop up to a quarter of the short side from the centre, or 240 pixels on a 1280 × 960 frame.
- **What happens** — The measured delay may be right for the light and wrong for the star. Also, a GPS flash compared with the PC includes the PC clock error at calibration. Counting that error again on the night can move every time in the same direction.
- **How to reproduce it** — Found by comparing [the pointing tolerance](src/ui/goto_dialog.cpp) with [IOTA's rolling-shutter instructions, page 5](https://occultations.org/documents/LimovieTutorialRollingShutter.pdf#page=5). On each camera, measure the same unsaturated GPS transitions in narrow strips at the top, middle and bottom, twice, at the recording settings. This hardware test is outstanding.
- **Fix** — Keep one calibration as proposed. Record the rows tested, scatter, exposure and clock comparison used to separate camera delay from total error. If the rows differ, measure near the star's row or include the measured spread in the uncertainty. Outside the tested range say what is unknown. No fitted row formula is needed for that. For example, with server minus PC **+10 ms**, end-of-exposure to arrival **15 ms** and exposure **80 ms**, midpoint minus SER time is **+10 − 15 − 40 = −45 ms**. Check that result in the receiving program as well as the raw ticks.

##### T3. A finished video can miss the event

- **When it happens** — A late start, an early Stop, a disk reaching its reserve, or a gap near the prediction. Especially important when the star appears never to have dimmed.
- **What happens** — `complete: yes` means the SER closed successfully. The observer could still have missed part or all of the requested interval. On [QHY](src/cameras/qhy_source.cpp) the host numbers delivered frames consecutively, so zero index gaps cannot establish uninterrupted exposure. Interpolating between two GPS flashes by frame number alone can also misplace a disappearance across a missing frame.
- **How to reproduce it** — Ran the disk-reserve case of [`aStoppedScheduledRecordingStaysStopped`](tests/session_record_tests.cpp). It deliberately stops inside the requested interval and checks for `complete: yes`. For the proposed GPS alternative, omit one exposure between the flashes at 10 fps. A frame counted straight across that gap is 100 ms out at the nominal rate. See [Camilleri on dropped frames](https://occultations.org.nz/meetings/TTSO18/Camilleri%20-%20Flash%20Timing.pdf#page=19).
- **Fix** — Keep the completion marker. Show requested and actual first and last times, stop reason, known losses and uncertain intervals together. [`FrameTimingMeter`](src/recording/frame_timing.cpp) keeps the largest absolute clock step but loses its sign and location. [`Session`](src/session/session.cpp) logs individual large steps only in Monitoring. Add elapsed monotonic time beside each live frame in [`frames.txt`](src/recording/recording_writer.cpp) so a reviewer can locate a clock change or pause. Leave the SER untouched and the conclusion about a miss to the observer.

#### Recording in Preview

##### R1. Clearing the schedule can remove the stopping time of a running recording

- **When it happens** — The observer clears the schedule after recording starts, or enters a second event while the first is running. This is possible in Monitoring today.
- **What happens** — Clearing lets the video run past its end. Replacing the schedule gives the first video the second event's end. At the proposed rate each extra minute costs about 1.5 GB.
- **How to reproduce it** — Reproduced using a temporary variant of [the scheduled recording test](tests/session_record_tests.cpp). Schedule frames 1 through 29, call `cancelSchedule()` after at least four saved frames, and keep replaying. The schedule was empty and recording was still active after 61 saved frames. [`updateRecording`](src/session/session.cpp) reads the end from the current schedule. [Clear the schedule](src/ui/mainwindow.cpp) removes it.
- **Fix** — Copy the end and event details into the running recording when it starts. Let **Stop** end it early. Simpler if only one event is needed at a time, disable editing and clearing while that recording runs and explain how to stop it. The observer then has to wait to enter another schedule.

##### R2. The exposure can change between arming and the first frame

- **When it happens** — A late exposure adjustment, or **Follow the sky's brightness** left on from a sky watch. This is a risk when extending the schedule to Preview.
- **What happens** — The star and camera delay were checked with one exposure. Recording may start with another, even while old frames are still arriving. A pending schedule can also survive a change of source.
- **How to reproduce it** — Found by reading [`checkSkyExposure`](src/ui/mainwindow.cpp) and [`cameraSettingsEditable`, `onSettingsChanged` and `updateRecording`](src/session/session.cpp). A future schedule leaves the controls editable. Only the manual start request checks `settlingUntil_`. [QHY](src/cameras/qhy_source.cpp) estimates settling at twice the longer exposure plus one second, 11 seconds for a change from 5 s to 0.1 s. [`Schedule`](src/session/session.h) holds only two times.
- **Fix** — Keep a saved prediction separate from an armed recording. Arm after the camera settles and guiding calibration ends, if used. Bind the recording to this live Preview run, star and camera readback. Pause the follower and lock the settings until cancelled or finished. Cancel visibly on a source change. Test with delayed camera readback and a switch to a dated replay. Start from the first eligible frame even if the clock check is late. Attach each check to its recording so a late answer cannot replace the next event's result.

#### Finding and following the star

##### S1. The nearest star offered by the solver can be the neighbour

- **When it happens** — A bright target clips in the long solve exposure, with another star close by. Particularly easy to miss offline when the 20″ neighbour query was never made.
- **What happens** — Snapping to the nearest listed star can give the neighbour the target's name in both the live picture and the saved finder. The offline coordinates alone cannot certify brightness or isolation.
- **How to reproduce it** — Reproduced the input to the proposed snap. In a drawn 320 × 240 Mono8 frame, put two Gaussian peaks 10 pixels apart, background 30, width σ = 1.35 pixels, heights 230 and 130 above background, clipped at 255. [`measureStarField`](src/sky/plate_solve.cpp) counted two peaks but returned just the fainter one at (170.5, 120.5). [The solve dialog](src/ui/plate_solve_dialog.cpp) passes that list on. The snap itself is still a proposal.
- **Fix** — Keep the predicted position distinct from a measured match. Require a unique plausible match within a tested error limit on the short exposure before attaching the name to a measured star. Otherwise show an estimated position or an ambiguity. Never follow the nearest remaining star through a disappearance. Try this pair mirrored and rotated, and with no internet. A [Watney-only installation](MANUAL.md#plate-solve-a-star-field) need not have D50. Mark unavailable checks as such and still allow recording.

##### S2. A new lock has a new zero

- **When it happens** — After a cloud, when changing from the solve exposure to the recording exposure, or after enough drift for the detector to move its reference. No crop is required.
- **What happens** — A lock can be good again while the old finder position is many pixels wrong. Hiding the mark just while the lock is lost does not solve this.
- **How to reproduce it** — Reproduced with [`StarDriftTracker`](src/session/star_drift_tracker.cpp), five drawn stars in 480 × 360 at 10 fps, drifting right one pixel every five frames up to 40 pixels. At 32 pixels the tracker returned a recenter step of 32 and a shift close to zero. At 40 the shift was 7.99. After five blank seconds the stars returned at the same 40-pixel offset and the new lock reported zero. [A camera settings change](src/session/session.cpp) also resets the tracker.
- **Fix** — Carry the accumulated recenter steps from the solved frame and invalidate that reference on a reset. Re-identify the field before restoring the name. If that fails, keep recording with the live mark hidden and retain the dated finder. For acceptance require the two-pixel limit while the reference holds, and no false identification after loss. Test sparse fields separately, including three neighbours sharing one of the tracker's nine tiles.

#### Optional guiding

##### G1. A good lock does not mean guiding can start

- **When it happens** — At the proposed 10 fps with the example optics, or when the observer selects a sky watch to follow the stars.
- **What happens** — [The window](src/ui/mainwindow.cpp) releases the lock and hides Guiding for both sky watches. [Session](src/session/session.cpp) uses the star tracker only for Sky with drift compensation enabled. Even with the controls available, the guider can refuse the measured speed after calibration.
- **How to reproduce it** — Read the window paths and ran [`GuideController::refusal`](src/guiding/guide_controller.cpp) with a valid lock, equal axis speeds, 3.75 µm pixels, 100 ms intervals and the [simulated mount's](src/mounts/simulated_mount.h) 3.75″/s. At 1000, 1260 and 2350 mm the results were **0.48, 0.61 and 1.14 px/frame**. All exceeded [0.25](src/guiding/guide_controller.h). Also tried [the lock](src/guiding/feature_lock.cpp) on drawn stars. A 10 × 10 box worked on mono and was refused on raw Bayer because it becomes 5 × 5 cells. A 16 × 16 Bayer box worked.
- **Fix** — Let the star mark use the tracker independently of the selected watch. Make the optional guiding controls available during star setup without changing normal sky watches. Use at least 16 × 16 on Bayer. Show likely refusal before calibration when the rate and scale are known, keep the measured speed check, and let the observer record unguided. Test **Calibrate** and **Start guiding** at the final cadence.

##### G2. A passing cloud can transfer guiding to the target

- **When it happens** — A fainter guide star is near the target and a cloud dims both. A completely opaque cloud, as in acceptance check 3, misses this case.
- **What happens** — The field stood still in the test. The guider nevertheless requested a three-second correction and stayed on the target when the cloud cleared.
- **How to reproduce it** — Reproduced with [`LockTracker`](src/guiding/lock_tracker.cpp) and [`GuideController`](src/guiding/guide_controller.cpp), without sending any pulse. Use 1280 × 960 Mono8, 10 fps, background 40, noise σ = 2 (`mt19937` seeded with 711 + frame index on MSVC), Gaussian stars σ = 1.35 pixels. Lock a 10 × 10 box on a peak of 50 above background at (600, 480), with a peak of 200 exactly 40 pixels to its right. Reduce all star signals tenfold on frames 30–79. At frame 58 the median offset was **39.98 px**. With 2 px/s along each image axis and 28.8 px tolerance the decision was **3000 ms**. The wider search accepts two matches at the same place, even on a different star.
- **Fix** — For a suggested guide star check the whole [64-pixel search radius](src/guiding/lock_tracker.h) in the picture for competing stars, including the target. At 1000 mm that is about 50″, well outside the 20″ catalogue query. After loss, require agreement with the field before resuming. A simpler first version could stop guiding when the wide search begins and let the observer restart it. That gives up unattended recovery but keeps the video running.

##### G3. A pulse can already be in progress at the first saved frame

- **When it happens** — Guiding starts before the scheduled video, as proposed. A pulse or its settling time straddles the start.
- **What happens** — Logging only commands issued during recording misses motion in the opening frames. Turning on the existing log alone writes to the event writer's current folder, separate from the Preview recording.
- **How to reproduce it** — Found by tracing [`Guider::execute`](src/guiding/guider.cpp), [`EventWriter::logGuiding` and `appendLog`](src/recording/event_writer.cpp) and [`Session::beginRecording`](src/session/session.cpp). Test a 3 s pulse starting 1 s before the first frame, then two consecutive recordings. Check both folders.
- **Fix** — Include the initial guiding state and any overlapping pulse and settling interval, then log subsequent corrections to that recording's own folder. Keep the existing Monitoring log. Check that a late write stays with its recording and a log failure is visible without stopping capture.

#### Suggested order and limits of this review

1. Check the clock replies and QHY polling, then measure the cameras and verify signed times in PyMovie and Tangra (T1–T2).
2. Test the recording boundaries and coverage with a fake camera, including Stop, disk reserve and a delayed clock answer (R1–R2, T3).
3. Test identification and recovery first with a single solve, then with **Go to…** after Feature-143's real mount trial (S1–S2). Keep name lookup and the agreed catalogue copies.
4. Try optional guiding last, including a partial cloud and the first frame of the video (G1–G3).

Nine existing recording, timing and disk test cases passed. The extra probes used temporary programs outside the repository. No live camera, mount, GPS light, online star lookup or photometry import was used. No change to detection, mount limits, SER timestamps or group messages is proposed here.

### Step 1 is built (31 December 2026)

The maintainer agreed to the three small corrections. They help every watch, not only occultations. The feature itself is not built.

**1. The QHY camera's frame times.** SeleneWatch asks the camera again and again whether a frame is there. It now uses the fine timer of Windows for this, and adds no wait of its own when the QHY software has already waited. Measured with the maintainer's two cameras: 1280 × 960 pixels, 8 bits, 10 ms exposure, about 235 frames in each run, the QHY twice before and twice after:

| Camera | One frame in | Arrival times lie within | Scatter |
| --- | ---: | ---: | ---: |
| QHY before | 34.02 ms | 31.3 and 31.7 ms | 9.0 ms |
| **QHY now** | 34.02 ms | **2.2 and 2.8 ms** | **0.6 ms** |
| ZWO, not changed | 33.43 ms | 1.1 ms | 0.1 ms |

- The fault was about twice as large as the reviews and the comments had calculated, because the QHY software waits with the same coarse timer.
- No frame was lost in these runs. The work for the processor rose from about 1.5% to about 3% of one core.
- **What this does not say:** how late *all* frames are. That fixed delay still has to be measured with a GPS light, and only now is it worth measuring. Only this one QHY model was tried.

**2. The advice about the clock.** When the time service of Windows does not run, SeleneWatch asks this computer whether another time program keeps the clock, such as Meinberg's. If one answers that it is synchronized, there is no warning. Otherwise the advice to start the service of Windows now begins with "If no other time program does". From finding T1 of the second review: a time server that says that its own clock is not synchronized is refused, and the warning and the report give that reason. The note about half the round trip now says "if the server is right". Tried with small time servers made for the test, not yet with Meinberg's program.

**3. The guide pulses of a recording in Preview.** They are now written into a `guiding.txt` beside the video, with the calibration and what happened to the mount. From finding G3 of the second review: its first line tells the state of the guiding when the recording starts, and the last pulse before it, which may still be moving the picture. Without a mount there is no such file. `recording.txt` names the file, and says so when a line could not be written. A watch keeps its own `guiding.txt` as before. The measured offsets, one a second, are still written only in a watch.

**Tests.** A pretend QHY camera that delivers a frame every 37 ms: the median frame must be stamped within 4 ms, and SeleneWatch must not ask without a pause. Time servers that are right, wrong and silent. A recording in Preview with the simulated mount: it must hold every pulse of a calibration, and one that starts during guiding must name the pulse before it.

**Still open from the second review, and not part of this step:** all other findings. R1 concerns the program as it is today: clearing or changing the schedule while its recording runs also removes or changes the end of that recording.

### The design that is built

*31 December 2026. Written before the code, so that anybody can continue. The table at the end shows how far it is.*

**What the observer does:** **Occultation** in the **Tools** bar opens one window beside the main window. It has the steps from top to bottom: the star and the time, find it, exposure, guiding, time, record. The main window stays usable.

| Part | What it does | Where |
| --- | --- | --- |
| Name to star | Understands UCAC4, TYC, HIP, HD and Gaia DR3 numbers, proper names, and coordinates in the usual ways of writing. Asks the catalogue copies in the decided order. When one does not answer within 4 seconds, the next one is asked as well, and the first good answer counts. When no copy of Gaia answers within 20 seconds, ASTAP's star database on this computer gives the brightness and the close stars. (On the evening of 31 December 2026 Strasbourg was down, ESA answered with an error and Harvard redirected in a circle.) | `sky/star_lookup` (names, questions, answers; no network), `ui/star_lookup_client` |
| Gaia account | Optional, wish of the maintainer on 31 December 2026, as in SpacePixels: **Settings → Gaia account…** keeps the name and the password of the observer's free account at the Gaia archive of ESA. With it, this archive is asked first, logged in, and logged out afterwards. The password is encrypted by Windows, goes to ESA only and is written nowhere else. When ESA does not accept the account, the question is asked without it and the observer is told. | `settings/gaia_account`, `ui/gaia_account_dialog` |
| Star database of ASTAP | Moves from `simulation/` to `sky/`, because it is no longer for the simulation only | `sky/star_catalogue` |
| Stars in a frame | Finds stars and measures their light, their place and their brightest pixel, also overexposed ones and on raw Bayer. The place of a star in a solved picture, made exact with the stars of D50 around it. | `sky/star_finder` |
| Which one is it | Compares place and brightness. The name is only given to a star that is there, alone and about as bright as expected. Otherwise the place is shown as calculated, with the reason. | `sky/star_finder` |
| The mark stays on the star | Compares the stars of each frame with those of the solved picture. So nothing can creep, and after a cloud the field has to be recognised again, by at least three stars, before the mark is back. A short exposure shows fewer stars than the solved picture: one other star is enough to go on, and with none the mark waits at its place for 15 seconds. When the observer makes the camera's region smaller, the field is recognised there in the same way: in 40 drawn regions the name never went to a wrong place, and only two regions with fewer than five stars were not recognised. | `sky/star_finder` |
| Go to… | One more target: the chosen star. The picture that was solved last also gives the mark. | `sky/target_aim`, `session/goto_run`, `ui/goto_dialog` |
| Recording in Preview | The schedule can belong to Preview. It then ends with that Preview, visibly. A running recording has its own end. | `session/session` |
| Clock | Compared with the time server shortly before and right after the recording, whatever the setting for a watch is | `session/session` |
| Files | In the folder of the recording: `occultation.txt`, `star.png`, `star_marked.png`, beside what is there today | `recording/occultation_note`, written by the thread of the recording |
| The run | Holds star, mark, recording, clock checks and files together, also while its window is closed | `ui/occultation_watch`, shown by `ui/occultation_dialog` |

**What is taken from the reviews**

| Finding | What is done |
| --- | --- |
| First review: Preview, the mark from the last solved picture, single frames for the exposure, only bright neighbours, the star's own motion, 1 or 2 neighbours, signs of the terms in the text file | All of it |
| Second review, T1 and G3 | Built in step 1 |
| T2, the delay needs a place on the sensor | The delay is entered with a note where on the sensor it was measured. SeleneWatch keeps the settings of that moment and says when those of the recording differ. |
| T3, a finished video can miss the event | `occultation.txt` shows asked and real first and last times, the reason of the end, losses, the longest gap and the largest jump of the clock. `frames.txt` gets the steady time of each live frame. |
| R1, a cleared schedule removes the end | The running recording keeps a copy of its end. |
| R2, the exposure can change before the start | **Partly.** The recording belongs to its Preview, waits for a settled camera, and the exposure follower pauses. The settings are *not* locked while it waits. Over an evening the sky changes, and an observer who has to cancel the recording for a new exposure may forget to switch it on again. That would lose the event. They lock when the recording starts, as today. |
| S1, the neighbour gets the name | Overexposed stars are found too, and the name needs place and brightness. |
| S2, a new lock has a new zero | Does not arise: the stars are compared with the solved picture itself. |
| G1, guiding can be refused | The limit of 0.25 pixels a frame protects the flash search. With a guide star of this window nothing is searched, so it does not apply. Guiding is offered with every watch while the window is open. Boxes: 10 pixels, 16 on raw Bayer. |
| G2, guiding changes to the target | SeleneWatch offers only a guide star that is at least twice as bright as every other star within the 64 pixels in which the lock searches, and never one with the target there. When there is none, it says so. The first rule, no star with 3% of its light, refused all stars of a rich field. Measured with drawn clouds that let 2% to 30% of the light through: a neighbour four times as bright took the lock over in 25 of 48 passages, one as bright as the guide star or fainter in none of 240. |

**Practice.** With the simulated camera and its stars, the star disappears for 5 seconds at the predicted time. Everything is marked as simulated.

**What stays out:** a list of coming events, a light curve, the measurement of the delay itself, and a guide lock on several stars.

| Step | Contents | State |
| --- | --- | --- |
| 2 | Schedule in Preview with its own end, steady times in `frames.txt` | built |
| 3 | Name to star | built |
| 4 | Stars in a frame, which one it is, the mark | built. In seven fields drawn from D50 and solved by ASTAP, north and south, turned and mirrored, all 28 tried stars got their name, at most 0.4 pixels from where they were drawn. Following takes about 0.7 ms a frame |
| 5 | **Go to…** a star | built, tried with the simulated mount |
| 6 | The window, the run and the files; practice | built. In a recording of a drawn field with frames of 0.1 s, the star was gone from 0.9 s before to 1.1 s after the predicted time, as it was drawn |
| 7 | Guide star | built, tried with drawn stars. A box of 10 pixels in mono and 16 in raw colour frames held a wandering, twinkling star to 0.12 pixels or better while the star of the event was gone. Calibration and guiding were tried in the real window with the mount simulator of ASCOM |
| 8 | Manual and other documents, whole runs with drawn stars | built. `recordsAnOccultation` goes the whole way in the real window with ASTAP and the mount simulator of ASCOM: a slew of 65° to the star, its name, a guide star, calibration, guiding, and a recording of 24 s with 384 frames and no loss |

**Waiting for the observer:** a video opened in PyMovie and Tangra, the delay of both cameras with a GPS light, a real star at night.

### Implementation review of Feature-144 (1 January 2027)

I would address O1 and O2 together before relying on an unattended recording, then O3 and O4 before using the pictures and timing corrections as evidence.

#### Keeping the recording for the event

##### O1. Leaving Go to… open can lose the entire event

- **When it happens** — An observer opens **Go to…** from the occultation window more than two minutes before the start and leaves it open while waiting for approval or after pointing. Occasional, and easy to miss because the recording still says “Switched on”.
- **What happens** — Preview keeps receiving frames, but the schedule is gone until the dialog closes. Closing late loses the beginning. Closing after the end leaves no video at all.
- **How to reproduce it** — Traced [`openGoToStar`](src/ui/mainwindow_occultation.cpp) through [`dialog.exec()`](src/ui/mainwindow_mount.cpp). The two-minute check runs on entry. Reproduced the effect without moving a mount in a temporary variant of [`aRunRecordsTheWholeTime`](tests/occultation_tests.cpp). Hold [`pause()`](src/ui/occultation_watch.cpp) across the whole scheduled interval while feeding frames and calling `tick()`. The state stayed `Waiting` with no schedule. On `resume()` it reported “Nothing was recorded.” **Find it in the picture** uses the same pause while solving.
- **Fix** — Prefer finishing pointing and solving before **Record it**. Disable those two actions while armed and explain how to cancel. This costs a cancel and a new **Record it** if the telescope must move again. To keep late pointing, show the suspension explicitly and warn before the deadline, allowing time to end the operation safely and restore the camera.

##### O2. An ordinary recording can take the occultation's notes

- **When it happens** — A short test with the main **Record** button while waiting for the event. The button stays available even after the occultation window closes.
- **What happens** — The test gets the occultation details and the window finishes following it. The scheduled video can then be saved without `occultation.txt`. A manual recording left running also lacks the scheduled stop.
- **How to reproduce it** — Reproduced with the [drawn source](tests/occultation_tests.cpp) at 20 frames/s. Arm a start 4.5 s ahead, call `requestRecording(true, 20)` and keep ticking. The watch reached `Done` with the schedule still present. Only the early folder had `occultation.txt`. The later folder had `recording.ser` and the writer reported the scheduled end. [`beginRecording`](src/session/session.cpp) gives any Preview start the note and [`tick`](src/ui/occultation_watch.cpp) accepts any active recording.
- **Fix** — Reserve the recorder while armed. Disable manual starts in [the window](src/ui/mainwindow.cpp) and reject them in `Session`, keeping **Stop** available. If separate test videos must remain possible, attach the note and follow the recording only when its schedule identifier matches, and handle an overlap explicitly.

#### The finder picture and the camera delay

##### O3. A practice picture can appear beside a real video without its test label

- **When it happens** — Moving from practice to a live camera in the same window, keeping the same star and recording without a fresh solve. Less common, but practice with a simulated version of the observer's camera makes this plausible.
- **What happens** — The folder can contain a simulated star field and mark presented as the finder picture for the live video. The video pixels themselves are unaffected.
- **How to reproduce it** — Reproduced with two kinds of drawn input in [the recording test](tests/occultation_tests.cpp). Mark a solved frame with `testSource=true`, then supply frames from a differently named camera with `testSource=false` at the same size. The saved folder contained `star_marked.png` and a solved picture entry with no test warning. [`addFrame` and `takeMark`](src/ui/occultation_watch.cpp) retain the old solve when the camera changes. [`saveOccultation`](src/recording/occultation_note.cpp) labels the picture using the recording's test flag.
- **Fix** — Forget the solve, pending work and readings on a change of camera or between practice and live input. Keep the chosen star and time. Allow recording without a solve, and show that a new one is needed for a finder picture. Check the picture's own origin again when saving it.

##### O4. A changed readout can still be described as the calibrated one

- **When it happens** — An observer who measured a camera delay changes QHY transfer speed or moves the capture region to different sensor rows while keeping its size. This matters when reusing a calibration.
- **What happens** — The window marks the delay as matching. The file says it was measured with the recording settings and gives the sum without the usual qualification. The size of any timing error needs a measurement on that camera.
- **How to reproduce it** — Found by reading the code. Keep the exposure, gain, format, binning, dimensions and USB traffic fixed. Change only transfer speed or the region's Y origin. [QHY readback](src/cameras/qhy_source.cpp) reports both, but [`cameraSettingsLine`](src/ui/mainwindow_occultation.cpp) includes neither. [The preparation step](src/ui/occultation_steps.cpp) and [the saved note](src/recording/occultation_note.cpp) compare that same text. [Saved delays](src/settings/camera_delay_settings.cpp) also use the camera name, so two units of the same model can share a calibration.
- **Fix** — Compare the readout speed and full sensor region along with the existing settings. Distinguish devices locally where a stable identifier is available. Keep older measurements visible with the existing qualification when a match cannot be established.

**Checks** — Reviewed the implementation through `6c4518b`. The star finder suite passed. The Gaia account check passed on rerun with Windows account encryption available. The optional online catalogue test was off. The original [video timing test](tests/occultation_tests.cpp) twice failed to find 20 peaks before solving. Its field depends on the current sidereal time. With the test field fixed at right ascension 10° and declination 55°, ASTAP identified the star and the saved video passed the disappearance and return checks. No real camera, mount or GPS timing reference was used.

### What was done about the implementation review of Feature-144 (1 January 2027)

All four findings are right. The maintainer agreed to fix them on the same day.

| Finding | What is done |
| --- | --- |
| O1 | **Go to…** and **Find it in the picture** work only before **Record it**. While the recording waits they are switched off and say how to go on: cancel it, move or solve, switch it on again. The pause of the schedule is gone. |
| O2 | While the recording waits, the ordinary **Record** is switched off, in the window and in `Session`. **Stop** works as before. |
| O3 | A solved picture is forgotten when the frames come from another camera, or from drawn stars instead of real ones. The star and its time stay. A recording without a solved picture is possible, as before. `star_marked.png` says SIMULATED when the solved picture itself was drawn. |
| O4 | The settings to which a measured delay belongs now also hold the transfer speed of QHY cameras and the place of the region on the sensor. **Left out:** telling two cameras of the same model apart. Delays measured before this change are shown as measured with other settings. |

**The test of the video's times** depended on the time of day, because its drawn stars did. It now always uses the same field.

**Moved on the same day, wish of the maintainer:** the three tools for the telescope are opened from the **Tools** bar only and no longer from the **Session** menu. The occultation has a button and an icon of its own there: an asteroid in front of a star. The button says **Occultation**, because the longer name did not fit beside the others on a laptop with 1536 pixels. When the names do not fit, these three tools show only their icons.

## Feature-145 — Velocity-consistent sky track fitting and faint streak continuation

**Proposed on 1 January 2027.** [Part 1](#what-was-built-for-part-1-of-feature-145-1-january-2027) and [Part 2](#what-was-built-for-part-2-of-feature-145-1-january-2027) are built, with [three changes after the night of 1–2 January](#after-the-night-of-12-january-2027). Motivated by three real Fast sky cases from the 30–31 December 2026 observing session (`session-20261230-222544-843`, 1,112 clips recorded with **Only keep meteors** on, 19 clips kept with `event.ser`).

### How it fits

**1. What the observer gets.** Moving sky tracks in the nightly report ignore far-away stray triggers and stop turning pairs of twinkling stars into false moving objects, giving accurate paths, directions and speeds. When a fast, faint meteor triggers the live detector on only one or two frames, a post-clip trace looks closely along the streak on neighbouring frames so the full path and speed appear in `event.txt`, `00_overview.png` and the report.

**2. Where it joins.**

- **Part 1 (track fitting and outlier rejection)** lives in [`src/recording/clip_groups.cpp`](src/recording/clip_groups.cpp) (`fitStraightLine`, `straightTrack`, `describeClip`, `skyMotion`, `clipsIntoEvents`), reusing the constant-velocity pair-seeding approach already used by `triggerLines` in the same file, and the `places >= 3` and `steady` checks already built for `TrackRules::Moon` in [Feature-79](implemented%20features.md#feature-79--fewer-false-flash-candidates-on-an-earthlit-crescent). Because both `EventWriter` and the nightly report call `describeClip`, and `meteor_filter` calls `skyMotion`, all three benefit from one implementation.
- **Part 2 (faint-streak continuation)** extracts and extends the neighbour-frame streak check that already exists in [`src/recording/meteor_filter.cpp`](src/recording/meteor_filter.cpp) (`checkNeighbours`, `streakAxis`, `lineScore`, `litThreeFramesAway`, `staysInPlace`) using [`frameIntensity`](src/core/frame_intensity.h) and `MemoryBudget`. `EventWriter` ([`src/recording/event_writer.cpp`](src/recording/event_writer.cpp)) runs it once on the writer worker when saving a Sky clip and writes the traced points to `event.txt`; [`src/recording/event_metadata.cpp`](src/recording/event_metadata.cpp), [`src/recording/clip_overview.cpp`](src/recording/clip_overview.cpp), [`src/recording/report_cards.cpp`](src/recording/report_cards.cpp) and `meteor_filter` then read that one result instead of checking adjacent frames twice.

**3. Checks against the project rules**

| Row | Answer |
| --- | --- |
| Evidence | Raw pixels, frame timestamps, gaps, `trigger:` lines, `patch:` lines and `candidates.txt` are never altered. Live `FlashDetector` thresholds do not change. Traced faint-streak points are stored under their own `streak_trace:` lines in `event.txt` so the nightly report still builds strictly from saved files without re-opening `event.ser`, and the wording states what came from the detector vs. what was traced at lower threshold. Reports keep stating measurements only ([Feature-46](implemented%20features.md#feature-46--a-nightly-report-that-shows-what-was-measured)). |
| Test flashes | `hasTestFlash` and `isTestFrame` handling stays unchanged; test clips keep their test markings in `event.txt`, `00_overview.png` and reports. |
| Time | Part 1 uses relative `after_s` / frame intervals from `event.txt` and works on live cameras, dated recordings, undated recordings and loops without assuming wall-clock time. Part 2 checks consecutive source frame indices from the clip ledger and rejects gaps or irregular cadence (`dt` consistency check, as `checkNeighbours` already does). |
| Modes and watches | Applies to Sky watches (`TrackRules::Sky`: Fast sky and Slow sky) in both live Monitoring and `SeleneWatchCli` batch scans. `TrackRules::Moon` already enforces 3-place and steady rules and keeps its lunar behaviour unchanged; TimeLapse and Preview are unaffected. |
| Place | Sky clips work in frame coordinates (or star-drift-compensated detector coordinates from `patch_records`). Part 2 checks stationary background objects at the same frame coordinates (`!litInBackground && !staysInPlace`) so twinkling stars are never traced as moving streaks. |
| All clips | Clips saved without `event.ser` (including video left in a continuous recording, or older clips) still get full Part 1 trajectory fitting from `event.txt` (`patch:` / `trigger:` lines) and skip Part 2 cleanly. |
| Colour | Part 1 is pixel-format agnostic. Part 2 reads pixels through `frameIntensity` (the same path `meteor_filter` already uses for Mono8, Mono16, raw Bayer and RGB). |
| Frame path and window | Nothing runs on the source thread or the UI thread. Part 1 runs in milliseconds on small metadata vectors; Part 2 runs on the `EventWriter` / batch worker thread, bounded in frame count and seed count. |
| Memory and disk | Part 2 reads one frame at a time into a single `Frame` buffer charged to the shared `MemoryBudget`, with small local ROIs (like `meteor_filter`'s 129 × 129 tile). No extra video files are written. |
| Ending | Runs inside the existing clip-save pipeline (`EventWriter` / `Session::finishingWork`) and respects cancellation / shutdown so late work never lands in another watch or report. |
| More than one | Part 1 pair-seeding naturally separates a meteor from unrelated star triggers in the same clip and can report multiple tracks if needed (e.g. meteor + aircraft, or two meteors in one clip) without blending them. |
| Settings | No new user settings are needed. |
| Output | Updates `event.txt` (adds optional `streak_trace_records:` / `streak_trace:` lines), `00_overview.png`, `report.html`, `events/event-NNNN.html`, batch reports and [MANUAL.md](MANUAL.md) section 8. |
| Privacy | No observer name, site, coordinates, camera serial or local paths are written or referenced. |

Three flash checks (lunar flashes), group watch (lunar flashes) and mount/guiding are not affected.

**4. What could be left out to keep it simpler.** Part 1 alone requires zero video reading, touches only `clip_groups` (plus tests), immediately works when re-generating reports on existing `event.txt` files, and fixes **9 of the 11 broken clips** from the 30–31 December 2026 night (all 4 false-moving twinkling-star clips, 4 of the 5 outlier-corrupted meteors, and 1 split-track meteor; it also stops Event 1 from reporting a bogus 1,233 px/s track). Part 2 can be built cleanly as a second step on top of Part 1, starting with the single strongest faint streak per clip rather than multi-object video re-scanning.

---

### What was seen in the 30–31 December 2026 Fast sky session

Session `session-20261230-222544-843`: 1280 × 960 Mono8, 30 ms exposure (~29.9 fps, 33.43 ms/frame), 8 mm lens (96.69″/px), `K = 4.5`, `min_pixels = 4`, `meteor_only: yes`. Of 1,112 clips recorded overnight, **19 clips** kept `event.ser`: **12 real meteors**, **2 real blinking aircraft** (Events 10 and 16) and **5 stationary twinkling-star clips** (Events 14, 15, 17, 18 and 19).

Three observer-reported cases exposed broader issues affecting **11 of the 19 kept clips**:

1. **Outlier trigger corrupts trajectory, direction and speed — Event 1 (`20261230-225537-429`) and Events 7, 8, 9, 13 (5 of 12 real meteors):**
   - In **Event 1**, a real meteor moved down-left across frames `53627`–`53628` (`(493, 577) → (485, 581)`), with fainter frames `53629`–`53630` continuing along the same line. Half a second later (`+0.501 s`, frame `53642`), an unrelated twinkling star triggered 623 px to the right at `(1108, 638)`. Because the track fitter accepted all 3 triggers into one line, the report showed **Moving from (493, 577) to (1108, 638) at 1,233 px/s (33.13°/s)** — wrong direction and roughly 2.5× too fast.
   - The same defect corrupted **4 other real meteors** the same night:
     - **Event 7 (`20261231-010618-215`)**: clean 8-frame meteor `(621, 550) → (562, 625)` at **417 px/s (11.19°/s)** was pulled 570 px right by a stray trigger to report **884 px/s (23.75°/s)**.
     - **Event 8 (`20261231-014928-250`)**: clean 11-patch meteor `(1189, 767) → (1111, 826)` at **292 px/s (7.85°/s)** was pulled 456 px left to report **740 px/s (19.87°/s)**.
     - **Event 9 (`20261231-020823-212`)**: clean 4-patch meteor `(1275, 194) → (1260, 246)` at **541 px/s (14.52°/s)** was pulled 535 px away by an earlier star and reported **backwards** at **740 px/s (19.88°/s)**.
     - **Event 13 (`20261231-030214-776`)**: clean 7-patch meteor `(786, 802) → (758, 828)` at **197 px/s (5.28°/s)** was pulled 450 px up-right by later stars and reported **backwards** at **78 px/s (2.09°/s)**.
   - In addition, **Event 3 (`20261230-231032-529`)** had 7 meteor patches split across two detector track IDs; because `followedFrom` follows one track ID, only 4 frames (`(423, 8) → (409, 48)`) were reported instead of all 7 (`(423, 8) → (395, 89)`).

2. **Stationary twinkling stars mistakenly correlated as `Moving` — Event 14 (`20261231-030936-814`) and Events 15, 17, 18 (4 of 5 star clips):**
   - In **Event 14**, there is no moving object — just two stationary stars near `(962, 795)` and `(1188, 824)` twinkling on 7 frames over 4.0 s. The dominant-track fallback drew the line joining those two fixed stars, dropped backtracking triggers until only 4 triggers remained (`A, B, B, B` — 2 distinct places, 0 px perpendicular error, 0 backtrack), and reported **Moving from (963, 796) to (1188, 825) at 61 px/s (1.63°/s) (4 of the 7 triggers)**.
   - The exact same two-star correlation turned **Events 15, 17 and 18** into false `Moving` tracks as well. On **Event 18**, that false track also passed `skyMotion()` inside `meteor_filter`, causing its video to be kept under the reason *Fast motion on successive frames*.

3. **Faint meteor streak detected on only 1 frame despite clearly continuing across neighbouring frames — Event 2 (`20261230-230931-524`), Event 5 (`20261231-001528-788`) and the tail of Event 1:**
   - In **Event 2**, the live detector (`K = 4.5`, `min_pixels = 4`) fired once on frame `78580`, so the clip was classified **Brief: 1 trigger, followed on 1 frame** — directly contradicting **Meteor filter: Likely meteor · Streak continues in an adjacent frame** printed right underneath, alongside a noisy **clip-only check saw activity on 30 frames over 3.2 s, moving 153 px**.
   - Direct pixel measurements on `event.ser` show the meteor is actually present on **13 consecutive frames** (`78575`–`78587`, 0.40 s) travelling in a razor-straight horizontal line from `(564.5, 364.1)` to `(363.3, 380.9)` (**201.5 px**, **507 px/s / 13.61°/s**, perpendicular RMS **0.19 px**). On frames `78575`–`78587`, **5 to 30 connected pixels** exceed `2.5 σ` (integrated significance `S = sum(z) / sqrt(n) = 8.3` to `22.2 σ`, peaks `4.4` to `8.8 σ`), yet at `K = 4.5` the thin 1-pixel spine breaks into disconnected 1–3 pixel beads so only frame `78580` happened to connect 4 pixels at `>= 4.5 σ`.
   - The same happened on **Event 5** (1 trigger on frame `196963`, actually a 3-frame streak `196962`–`196964` from `(295.2, 526.5)` to `(297.6, 538.9)` at **189 px/s / 5.08°/s**, perpendicular RMS **0.19 px**; frame `196962` missed `min_pixels = 4` by 1 pixel with `n4.5 = 3`, `n2.5 = 8`, `peak = 6.8 σ`) and on **Event 1** (frame `53629` had `n2.5 = 13`, `S = 13.8 σ`, `peak = 6.7 σ`, `n4.5 = 3` — again 1 pixel short of `min_pixels = 4` — plus a fading frame `53630` with `n2.5 = 6`, `S = 8.2 σ`).

---

### Root causes in the current code

1. **`TrackRules::Sky` skips `places >= 3` and `steady` ([`src/recording/clip_groups.cpp`](src/recording/clip_groups.cpp), `fitStraightLine`).**
   `if (length >= kMinTrackPixels && (rules == TrackRules::Sky || lunarRules) && ...)` disables both the 3-distinct-places check (`places >= kMinTrackPlaces`) and the constant-velocity check (`steady`) on Sky clips. That was left on Feature-46's older rules during Feature-79 so Sky tests would not change, but it lets two fixed twinkling stars firing in `A, B, B, B` order pass with zero geometric error.
2. **Unbounded proportional tolerance and geometric-only outlier removal (`fitStraightLine` and `straightTrack`).**
   `track.tolerance = std::max(kTrackJitter, kTrackTolerance * length)` (`5%` of total span) inflates to **23–31 px** — and allowed backtrack `2 * tolerance` inflates to **46–62 px** — whenever a single stray star fires 450–623 px away. `fitStraightLine` then succeeds *with* the outlier still included, so `straightTrack`'s outlier loop never drops it; and when it does fail, `worst` scores geometric perpendicular/backtrack error rather than `(x(t), y(t))` constant-velocity error.
3. **`describeClip` returns on trigger-only fits before consulting `patch_records`, and `followedFrom` is single-track-ID only (`describeClip`).**
   `if (!patchRecords || rules == TrackRules::Sky) return *crossing;` exits immediately on the trigger-only line even when `patch_records` holds a cleaner multi-frame sequence (Events 8 and 9). When falling through to `followedFrom`, only patches sharing one `track` ID are grouped, splitting tracks like Event 3 in half.
4. **Neighbour-frame streak checking in [`src/recording/meteor_filter.cpp`](src/recording/meteor_filter.cpp) (`checkNeighbours`) is disconnected from clip description and stops at `±1` frame.**
   `checkNeighbours` already demonstrates that a local background + streak-axis lower-threshold check rescues faint meteors (Events 2 and 5) while rejecting stationary stars (`litThreeFramesAway`, `staysInPlace`). Because it runs only after `event.txt` and `00_overview.png` are written, only when **Only keep meteors** is on, and only returns a yes/no verdict on `±1` frame, its measurements are thrown away and the report still calls the clip **Brief: followed on 1 frame**.

---

### Proposed design

#### Part 1 — Velocity-consistent sky track fitting and outlier rejection (`clip_groups`)

1. **Apply 3-place and constant-velocity (`steady`) checks to `TrackRules::Sky` too.**
   Require at least 3 distinct frames and at least 3 distinct places (`places >= kMinTrackPlaces`) advancing steadily in time, closing the two-star loophole (Events 14, 15, 17, 18) while keeping steady meteors and blinking aircraft (Events 10 and 16).
2. **Bound the spatial tolerance and fit `(x(t), y(t))` with pair-seeded consensus.**
   - Cap perpendicular tolerance (e.g. `min(10 px, max(3 px, 0.03 * span))` instead of unbounded `0.05 * span`) so a far-away stray cannot inflate the corridor to 30 px.
   - Seed candidate constant-velocity trajectories from pairs of points `(a, b)` at different times (the same principle already in `triggerLines` in [`src/recording/clip_groups.cpp`](src/recording/clip_groups.cpp), capped to the strongest seeds so cost stays tiny), gather all points consistent in both perpendicular offset and time-predicted position `p(t) = p_a + v * (t - t_a)`, refit least-squares `(x(t), y(t))`, verify `>= 3` frames, `>= 3` places, `span >= 8 px`, tight perpendicular and along-track RMS, and monotonicity, and pick the track with the most frames (tie-breaking by total signal).
   - Because each candidate is seeded from pairs and scored in `(x, y, t)`, a stray trigger 500 px away is simply never an inlier of the meteor's pair — even when outliers outnumber or match the meteor triggers (Event 9: 4 meteor patches vs. 4 star patches; Event 13: 7 vs. 7).
3. **Prefer `patch_records` over `triggers` alone when present.**
   When `patch_records` is available on a Sky clip, fit the velocity-consistent track across all recorded passing patches (regardless of detector `track` ID breaks, unifying Event 3's 7 frames), and map inliers back to triggers for trigger counts and `onMovingTrack`. Clips saved without `patch_records` fall back cleanly to `triggers`.
4. **Share the improved fit with `skyMotion()` while keeping Feature-80's standing retention rule.**
   `skyMotion()` in `clip_groups.cpp` automatically uses the improved velocity-consistent fit, stopping bogus two-star tracks (Event 18) from qualifying as *Fast motion on successive frames*. Per the standing 31 December 2026 decision ([Feature-80](implemented%20features.md#only-likely-meteors-keep-their-video-31-december-2026), *"A few false ones are fine: no stricter rule"*), `meteor_filter`'s 2-frame `fastTrack` wobble tolerance is **not** tightened here so real meteors on wide lenses or fast cameras are never lost.
5. **Cross-clip linking (`clipsIntoEvents`).**
   Evaluate applying the same `straightTrack` + steady-speed gap check to `TrackRules::Sky` in `clipsIntoEvents` so steadily moving aircraft and satellites still merge across clip boundaries while unrelated twinkling-star clips do not.

#### Part 2 — Clip-level faint-streak continuation tracing (`EventWriter` + `meteor_filter`)

Keep live `FlashDetector` untouched. Add one shared clip-level faint-streak tracer (used by both `EventWriter` on Sky clips and `meteor_filter`, replacing `meteor_filter`'s separate `±1`-only `checkNeighbours` per Principle 5):

1. **When it runs.** On Sky clips with frame pixels available (live `EventWriter` worker or `SeleneWatchCli` batch scan), when a clip has at least one detector patch and either (a) no Part-1 3-frame track yet (e.g. Events 1, 2, 5), or (b) optionally to extend faint start/end tails of short tracks (e.g. Events 9 and 12). Never runs on the source thread or UI thread.
2. **Seeding.**
   - **2-frame moving pair** (e.g. Event 1's frames `53627`–`53628`): consecutive patches `1–2` frames apart moving `3.5–60 px/frame` directly seed `(f0, x0, y0, vx, vy)`.
   - **1-frame patch / streak** (e.g. Events 2 and 5): measure the local `z >= 2.5` component on the seed frame (and its PCA axis when elongated, `elongation >= 1.8` and `length >= 4 px`), then search `±1` frame within a local radius for a non-stationary moving continuation (`step = 3.5–35 px`, roughly aligned within ~35° of the streak axis when elongated) to lock initial velocity `(vx, vy)`.
3. **Quiet local background and stationary-star rejection.**
   - For each small ROI around the predicted position, estimate per-pixel mean and noise floor from a subsample of quiet frames in the clip at least ~12–15 frames away from the event (falling back gracefully near clip edges), reading one frame at a time via `frameIntensity` charged to `MemoryBudget`.
   - Reject any candidate whose pixels are already lit on the seed frame (`staysInPlace`), or remain lit on both `f - 2..3` and `f + 2..3` (stationary twinkling star or hot-pixel cluster).
4. **Bounded frame-by-frame marching.**
   - Starting from the seed, march forward (`+1, +2, …`) and backward (`-1, -2, …`) up to a small cap (e.g. `±25` frames, stopping after 1 consecutive miss before 4 frames are confirmed, or 2 misses once `>= 4` frames are confirmed).
   - Predict `(x, y)` from the running linear `(x(t), y(t))` fit and accept a lower-threshold component (`z >= 2.5`, `>= 3` pixels, integrated significance `S = sum(z) / sqrt(n) >= 7.5–8.0`) inside a tight aligned corridor (`perp <= 3.5 px`, `along <= max(5 px, 0.45 * step)`).
   - *Design detail noted on Event 1 frame `53627`*: when a faint streak splits into two collinear beads on one frame, merging collinear `z >= 2.5` beads within a short gap along the streak corridor (combining connected components with `meteor_filter`'s line-corridor integration) recovers the true streak midpoint instead of locking onto one bead.
   - Accept the traced path only when it spans `>= 3` frames, total span `>= 10 px`, speed `>= 45 px/s`, `rms_perp <= 2.5 px` and `rms_total <= 4.5 px`.
5. **Recording and presentation (Evidence rules).**
   - Append separate lines to `event.txt` (leaving `trigger:` and `patch:` untouched):
     - `streak_trace_records: frames=13 detected=1 traced=12 method=corridor_z2.5`
     - `streak_trace: frame_index=78575 after_s=-0.167150 centre=(564.5,364.1) pixels=8 peak_sigma=5.6 integrated_sigma=10.3 source=traced`
   - `EventMetadata` reads `streak_trace:` lines so the nightly report builds from saved files without opening `event.ser`.
   - `describeClip` and the event page clearly distinguish detector frames from lower-threshold traced frames, e.g. *"1 trigger, traced on 13 frames (1 detected, 12 traced at lower threshold) along a straight line from (564, 364) to (363, 381) at 507 px/s (13.61°/s)"*.
   - `00_overview.png` draws traced points with distinct secondary/dashed markers beside the solid detector markers.
   - `meteor_filter` consumes the same result so `meteor.txt` and the clip summary always agree (ending the contradiction seen on Events 2 and 5).

---

### Measured prototype results on all 19 clips (30–31 December 2026)

Both Part 1 (velocity-consistent pair-seeded fit on `patch_records`) and Part 2 (faint-streak marching on `event.ser`) were prototyped read-only against all 19 kept clips from `session-20261230-222544-843`:

| Event | Clip (UTC) | Real object | Current report | Part 1 (metadata fit) | Part 1 + Part 2 (faint-streak trace) |
| --- | --- | --- | --- | --- | --- |
| **1** | `20261230-225537-429` | Meteor (2 det + 1 star) | **Wrong:** Moving `(493,577)→(1108,638)` at **1,233 px/s (33.13°/s)** | Star rejected; no fake track (2 det frames) | **Fixed:** 3–4 frames (`53627`–`53629`/`53630`), `(499,574)→(469,588)`, **501 px/s (13.45°/s)**, `rmsP 0.12 px` |
| **2** | `20261230-230931-524` | Meteor (1 det, faint) | **Incomplete:** Brief (1 frame), contradicts meteor filter | Still 1 det patch | **Fixed:** **13 frames** (`78575`–`78587`), `(564,364)→(363,381)` (201.5 px), **507 px/s (13.61°/s)**, `rmsP 0.19 px` |
| **3** | `20261230-231032-529` | Meteor (7 patches, 2 IDs) | Half track: 4 frames `(423,8)→(409,48)`, 423 px/s | **Fixed:** all **7/7** frames `(423,8)→(395,89)`, **430 px/s (11.55°/s)**, `rmsP 0.1 px` | Same (7+ frames) |
| **4** | `20261230-235258-530` | Meteor (7 patches) | Moving (3 trig) `(488,702)→(479,744)`, 214 px/s | All **7/7** frames `(487,702)→(478,744)`, **215 px/s (5.77°/s)**, `rmsP 0.1 px` | Same |
| **5** | `20261231-001528-788` | Meteor (1 det, faint) | **Incomplete:** Brief (1 frame), contradicts meteor filter | Still 1 det patch | **Fixed:** **3 frames** (`196962`–`196964`), `(295,527)→(298,539)` (12.7 px), **189 px/s (5.08°/s)**, `rmsP 0.19 px` |
| **6** | `20261231-003414-950` | Meteor (8 patches) | Moving (8 frames) `(472,261)→(414,293)`, 283 px/s | All **8/8** frames, **285 px/s (7.66°/s)**, `rmsP 0.1 px` | Same |
| **7** | `20261231-010618-215` | Meteor (8 + 2 stars) | **Wrong:** Moving to `(1124,730)` at **884 px/s (23.75°/s)** | **Fixed:** **8/10** frames `(621,550)→(562,625)`, **417 px/s (11.19°/s)**, `rmsP 0.1 px` | Same |
| **8** | `20261231-014928-250` | Meteor (11 + 1 star) | **Wrong:** Moving to `(676,692)` at **740 px/s (19.87°/s)** | **Fixed:** **11/12** frames `(1189,767)→(1111,826)`, **292 px/s (7.85°/s)**, `rmsP 0.1 px` | Same |
| **9** | `20261231-020823-212` | Meteor (4 + 4 stars) | **Wrong:** Backwards `(828,486)→(1270,212)` at **740 px/s (19.88°/s)** | **Fixed:** **4/8** frames `(1275,194)→(1260,246)`, **541 px/s (14.52°/s)**, `rmsP 0.1 px` | Extended to **6 frames** (`399730`–`399735`), **519 px/s (13.95°/s)**, `rmsP 0.33 px` |
| **10** | `20261231-021539-504` | Blinking aircraft | Moving (17/20 trig) `20 px/s (0.54°/s)` | **Preserved:** **63 frames (64/68)** `(1080,306)→(1278,305)`, **20 px/s (0.55°/s)**, `rmsP 1.1 px` | Same |
| **11** | `20261231-022643-890` | Meteor (4 patches) | Moving `(1013,538)→(1001,592)`, 414 px/s | All **4/4** frames, **420 px/s (11.27°/s)**, `rmsP 0.0 px` | Same |
| **12** | `20261231-024739-467` | Meteor (3 patches) | Moving `(388,421)→(370,435)`, 343 px/s | All **3/3** frames, **345 px/s (9.26°/s)**, `rmsP 0.0 px` | Extended to **5 frames** (`470109`–`470113`), **376 px/s (10.09°/s)**, `rmsP 0.08 px` |
| **13** | `20261231-030214-776` | Meteor (7 + 7 stars) | **Wrong:** Backwards `(787,802)→(945,375)` at **78 px/s (2.09°/s)** | **Fixed:** **7/14** frames `(786,802)→(758,828)`, **197 px/s (5.28°/s)**, `rmsP 0.1 px` | Same |
| **14** | `20261231-030936-814` | Twinkling stars | **Wrong:** Moving `(963,796)→(1188,825)` at **61 px/s (1.63°/s)** | **Fixed:** Other (no 3-place steady track) | **0** false traced streaks (stays Other) |
| **15** | `20261231-031420-709` | Twinkling stars | **Wrong:** Moving `(985,773)→(1207,797)` at **38 px/s (1.02°/s)** | **Fixed:** Other | **0** false traced streaks (stays Other) |
| **16** | `20261231-031830-711` | Blinking aircraft | Moving (41/50 trig) `18 px/s (0.48°/s)` | **Preserved:** **151 frames (151/163)** `(292,381)→(686,367)`, **18 px/s (0.48°/s)**, `rmsP 0.7 px` | Same |
| **17** | `20261231-032351-546` | Twinkling stars | **Wrong:** Moving `(1220,733)→(1253,742)` at **1.8 px/s (0.05°/s)** | **Fixed:** Other | **0** false traced streaks (stays Other) |
| **18** | `20261231-032522-469` | Twinkling stars | **Wrong:** Moving `(1259,736)→(972,139)` at **72 px/s (1.94°/s)** | **Fixed:** Other (also no longer triggers *Fast motion on successive frames*) | **0** false traced streaks (stays Other) |
| **19** | `20261231-032639-853` | Twinkling stars | Other | Stays Other | **0** false traced streaks (stays Other) |

Summary across all 19 kept clips: **12/12 real meteors** receive accurate straight-line paths, directions and speeds (`189–541 px/s`, `5.08–14.52°/s`, `rmsP <= 0.33 px`), **2/2 real aircraft** remain `Moving` cleanly, and **5/5 stationary twinkling-star clips** become `Other` with zero false `Moving` tracks and zero false streak traces.

---

### Decisions needed before building

1. **Delivery order:** Build **Part 1** (`clip_groups` velocity-consistent track fitting & outlier rejection) first as a small self-contained change, then **Part 2** (shared faint-streak continuation tracer), or implement both together?
2. **Grouping of clips rescued only by faint-streak tracing (Events 2 and 5):** When the live detector saw 1 frame and Part 2 traces 2–12 additional frames along a straight line at lower threshold, should the clip group become **Moving** (explicitly noting *"1 detected, 12 traced at lower threshold"*), or stay **Brief** with the traced line reported beside it?
3. **Cross-clip linking (`clipsIntoEvents`) on Sky:** Should Sky clips also adopt the 3-place and steady-speed gap check across clip boundaries (keeping steady aircraft/satellites linked while preventing unrelated star clips from merging, and updating the legacy `horns` Sky assertion in [`tests/sky_extras_tests.cpp`](tests/sky_extras_tests.cpp))?
4. **Clip-only `ActivityRun` text in the report:** On Events 2 and 5, the clip-only overview check added confusing text (*"clip-only check saw activity on 30 frames over 3.2 s, moving 153 px"*). Should that line be omitted on Sky clips whenever `patch_records` or a streak trace already gives a cleaner measurement, keeping it only as fallback for older clips without `patch_records`?

---

### Checks before accepting it

1. **Unit tests (`tests/sky_extras_tests.cpp` and `meteor_filter` tests):**
   - Outlier star 500+ px away mixed with 2-, 4-, 7- and 11-frame meteors (both before and after the meteor, and even when outliers equal meteor frames in count) — exact meteor endpoints, direction and speed recovered, outliers excluded from `onMovingTrack`.
   - Two stationary twinkling stars firing in `A, B, B, B` order — classified `Other`, never `Moving` and never `Fast motion on successive frames`.
   - Blinking aircraft (steady slow motion with gaps and stray triggers) — stays `Moving` with accurate speed.
   - Split detector track IDs along one straight meteor path — unified into one track.
   - Two simultaneous moving objects in one clip — neither merges into the other's line.
   - Synthetic faint streaks (1-frame trigger + 2–10 sub-threshold continuation frames at `2.5–4.0 σ`, broken-bead streak, stationary twinkling star beside a single-frame cosmic ray, Mono8/Mono16/raw Bayer, clip edge with missing frames, clip without `event.ser`).
2. **Regression on real sessions:**
   - Re-run against all 19 kept clips from the 30–31 December 2026 session (`session-20261230-222544-843`) and verify every row of the table above, plus confirm `meteor_filter` loses zero real meteors on the 14 December 2026 sky replay and on this session.
   - Confirm Moon watches (`TrackRules::Moon`), `FlashDetector` live output, `candidates.txt` and existing unit suites remain unchanged.

### Review of Feature-145 (1 January 2027)

*By Claude Code. Both parts were rebuilt from the description above, outside the repository, and tried on three nights: all 1,112 clips of the night of 30–31 December, 129 clips of the evening before it, and 271 clips of 14–15 December. Nothing in the program was changed.*

**In short: worth building, Part 1 first. Six points need a change.** The description of the problem is right. The rebuilt Part 1 gives the same paths and speeds as the table above.

| | Today | Part 1, with the changes below |
| --- | ---: | ---: |
| Clips called **Moving**, 30–31 December | 222 of 1,112 | 61 |
| Joined events in that night | 153 | 27 |
| Of the 12 meteors, joined with an unrelated clip | 6 | 0 |

In none of the clips that are no longer **Moving** had the detector followed a light for 5 pixels or more. The proposal looked only at the 19 clips with a video, so the gain is much larger than it says.

**What to change**

1. **Do not use the steady fit to join clips.** Over a whole crossing, the speed of an aircraft in the picture changes. With the steady fit, 7 of 23 long crossings came apart, one of them with 186 of 188 triggers on one line over almost two minutes. The joining rule of the Moon, which exists already, kept all 23 whole. It gives up two slow lights of 14 December that were seen only now and then, in three and four clips; with point 3 one of them is back. It also parts two meteors of that night, 39 seconds apart, which the report joins into one event today.
   **The text of a joined event needs the same care.** `describeEvent` fits all triggers of the event again and does not get the detector's own record. With the steady fit, 12 of the 23 crossings would be described much too short: the one with 186 triggers would begin at x = 509 instead of 2. With the Moon's line rule none of them is. So the steady fit belongs inside one clip only.
2. **Keep the smallest length at 15 pixels, not 8.** With 8 pixels, one bright twinkling star stays **Moving** in three clips of 30–31 December, among them Event 18: its place wanders by 7 to 9 pixels. With 15 these are gone, and no track of a meteor is lost. A light seen three times along 12 pixels is then called **Other** too; what it was is not clear. A traced streak (Part 2) can keep its own limit.
3. **Make the rule of three places milder.** Today two places must be a third of the length apart. This loses a real meteor of 14 December (`20261215-033022-441`), which moved 8, 11 and 8 pixels on four successive frames, and two slow lights. With a quarter of the length all three are found, and no star clip comes back.
4. **Look for a second track.** "The track with the most frames" hides a meteor beside an aircraft. Take the points of the first track away and look again. In the three nights five clips have a second track. Three of these are fast: `20261214-202610-275` (209 px/s), `20261230-205832-481` (179 px/s) and `20261231-015248-821` (428 px/s). The last one is a clear meteor in its pictures. Its video was removed by the filter of that hour, and its report says 30 px/s, because the meteor and the aircraft were put on one line. For the same reason Part 2 must try every spot of a clip, not only the strongest: in the first of these clips the four strongest spots all belong to the aircraft.
5. **Part 2 must not replace the check of the neighbouring frames in Only keep meteors.** The tracing needs three frames. The check of today also keeps a meteor that shows on two, and the maintainer wants no stricter rule. The tracing may add a reason to keep a video, never take one away. After Part 1, the meteor of Event 1 is kept only by this check.
6. **Do not print more than was measured.** Event 1 has four faint frames. Its speed is 354, 429 or 501 px/s, depending on the frame the tracing starts from and on how the broken streak is measured. With so few frames give a rounded speed, and trace each object only once.

**Part 2 works, and for more meteors than the proposal says.** Event 2 was found on 13 frames and Event 5 on three. The table above says "Same" for Events 4, 7, 8, 11 and 13, but these too go on beyond what the detector saw: 9 frames instead of 7, 11 instead of 8, 15 instead of 11, 7 instead of 4, and 10 instead of 7. So the tracing should run for every short track, not only where the detector has too few frames. Otherwise the length and the duration of most meteors are given too small. In each of the 271 clips of 14–15 December it was tried on up to four spots that were seen on one frame only, 601 in all. It found nothing in any of the 219 clips that the filter rejects, and a streak in 42 of the 46 likely meteors with such a spot. Of the other four, three are long tracks that need no tracing, and the fourth is the first clip of point 4.

**Part 1 and Only keep meteors.** The filter uses the same fit, so its decisions were compared on the 291 clips that still have their video. No likely meteor is lost. Event 18, a star, is no longer kept.

**It can make the code smaller.** When the new fit decides within a clip and the Moon's rule joins clips and describes the joined event, nothing uses the old sky rule of `fitStraightLine` any more. It should then be removed, not kept as a third way.

**Proposed answers to the four questions**

1. Part 1 first, as a change of its own. Then Part 2.
2. **Moving**, with the text "1 detected, 12 traced". The group says what was measured, and a steady path over three frames or more is a measured movement.
3. Yes, with the joining rule of the Moon and not with the steady fit (point 1). This changes the decision of 14 December 2026 to leave the sky's rules as they are ([Feature-79](implemented%20features.md#current-state-14-december-2026)), so the maintainer has to confirm it.
4. Yes, leave it out on the sky when the detector's own record exists. With a noisy sky this check is active on most frames and says nothing about the spot.

**Correction.** Event 10 is an aircraft, as the proposal says: it moved steadily on 63 frames. So the 19 videos of that night are 12 meteors, 5 twinkling stars and 2 aircraft. [Feature-80](implemented%20features.md#only-likely-meteors-keep-their-video-31-december-2026) counted 6 stars and one aircraft.

**Limits.** All three nights were recorded at about 30 frames a second. Another lens, colour and 16 bits were not tried. What is a star, an aircraft or a meteor was judged from path and pictures, not confirmed from elsewhere.

### Second review of Feature-145 (1 January 2027)

*OpenAI Codex. I would build Part 1 first and include the retention test below in that change. I checked the current code and the 30–31 December records. I did not repeat the pixel tracing or change the program.*

#### Part 1 and the videos kept

**1. A fixed star can still cost a fast track its video, even with a perfect fit.**

- **When it happens.** Two patches share a frame in 87 of the 1,112 clips. The risk is a short, fast track that changes detector IDs while another light stays in view.
- **What happens.** [`fastTrack`](src/recording/meteor_filter.cpp#L49) tests neighbouring rows of the whole patch list. A row for the star between each pair of moving points hides every successive pair. If no other check saves the clip, [the writer removes its video](src/recording/event_writer.cpp#L53).
- **How to reproduce it.** Reproduced with synthetic metadata through `reviewMeteorClip`. At 33 ms intervals put a compact 20-pixel patch at x = 100, 115, 130 and y = 100, with a different track ID each time. Add a fixed 4-pixel patch at (800, 400) with one ID on all three frames, always listed second. Give both the same peak of 8 σ and elongation of 1. The fit found all three moving points at 455 px/s and the decision was **Reject**. Swapping the two rows on the middle frame alone gave **Likely meteor** at the same speed. Neither decision read pixels.
- **Fix.** For each fitted track, compare its own points in frame order. Keep the existing speed and step checks and require consecutive source indices. Test both row orders and a missing middle frame. A better `skyMotion` fit alone cannot fix this.

**2. The earlier comparison counts clips the observer never sees in the gallery.**

- **When it happens.** A report is rebuilt after **Only keep meteors** removed videos.
- **What happens.** The 222 moving clips and 153 joins above describe a fit on all metadata. They overstate the change to that night's report. In particular, rebuilding it cannot bring back the fast track in `20261231-015248-821`.
- **How to reproduce it.** I ran [`buildGallery`](src/recording/report_cards.cpp#L824) read-only on the saved session. It returned 19 clips in 19 events, 16 **Moving**, with 1,093 clips under **Filtered clips and reasons**. Of the 222 saved `group: moving` entries, 206 were in that filtered list.
- **Fix.** Keep the all-clip comparison as a test of the fitter. Test the actual gallery separately with the saved decisions intact. Test the mixed clip's fast track directly from its patches. Its missing video rules out a replay of Part 2.

#### Part 2 and the saved measurements

**3. Keep the same measurements when the observer leaves the video in the recording.**

- **When it happens.** The observer scans a recording with [`--no-clip-video`](MANUAL.md#evidence-without-videos) or the corresponding window setting.
- **What happens.** The proposal's **All clips** row skips tracing without `event.ser`. A one-trigger streak like Event 2 could then be **Brief** or **Moving** solely because of the storage choice. [Feature-106](PROJECT_DESCRIPTION.md#4-evidence-rules) promises the same measurements.
- **How to reproduce it.** Found by inspection. [The writer](src/recording/event_writer.cpp#L1531) skips writing the video and still has the frames for the overview. Scan the same faint streak with both settings and compare trace rows, group and speed.
- **Fix.** Trace once from the frames already in memory before writing the description and overview. When rebuilding a report, use only saved measurements. Older clips without a trace still get Part 1.

**4. Keep a trace in one coordinate system when stars drift.**

- **When it happens.** **Compensate for star drift** is following the field. [Patch centres](src/recording/clip_groups.h#L83) follow the stars. Boxes, peaks and the pixels read by [the neighbour check](src/recording/meteor_filter.cpp#L236) stay on the sensor.
- **What happens.** Using a fitted centre directly on the frame can miss the streak or mark the wrong place. Mixing the two sets of positions also changes the measured speed.
- **How to reproduce it.** Found by inspection. Test a horizontal streak with a 10 px vertical sensor offset. The correct sensor position already falls outside the proposed 3.5 px corridor if the offset is ignored. Repeat with the offset changing during the streak.
- **Fix.** Carry the detector's per-frame offset through the clip, including frames without triggers. Use it to locate pixels and draw marks, and transform measurements back for the fit. [Capture already records the offsets in its history](src/capture/event_capture.cpp#L122). A simpler first version could skip tracing during drift compensation and say why, at the cost of faint extensions on those watches.

**5. Give each traced path an identity and count each exposure once per path.**

- **When it happens.** Two objects share a clip, or one streak breaks into separate patches on one frame.
- **What happens.** The proposed `streak_trace:` rows have no path identifier. A rebuilt report cannot reliably assign the points to two overlapping paths. Counting patches as frames also inflates the duration in frames.
- **How to reproduce it.** Checked the saved rows. Event 13 has 14 patches on **13** frames. Frame 496301 has both the moving patch and a distant star. The mixed clip in point 2 has six patches on the first five frames, with two close together on frame 371667. Round-trip two paths sharing a frame through [`EventMetadata::inspect`](src/recording/event_metadata.cpp#L30) and rebuild the report from text alone.
- **Fix.** Give each path a clip-local number on its summary and points, independent of detector track IDs. Save the chosen position and its origin for each frame. Count distinct frame indices per path, count a detected frame only once even if remeasured, and leave the other object's patch available. Check that the overview and rebuilt report give the same endpoints and counts.

### What was built for Part 1 of Feature-145 (1 January 2027)

*By Claude Code. The maintainer approved Part 1 with the changes of the first review, including the Moon's rule for joining sky clips, and asked to take in what the second review adds.*

**What the observer sees.** A sky clip is **Moving** when something in it moves steadily through at least three separate places. What twinkles elsewhere no longer changes its path, direction or speed. A second moving light in the clip is named too.

| | Before | Now |
| --- | ---: | ---: |
| 30–31 December, all 1,112 clips: **Moving** | 222 | 61 |
| The same clips: joined events | 153 | 27 |
| The report of that night, 19 events: **Moving** | 16 | 11 |
| 30 December, evening, 129 clips: **Moving** / joined events | 24 / 6 | 24 / 4 |
| 14–15 December, 271 clips: **Moving** / joined events | 118 / 26 | 120 / 20 |

The 11 events are nine meteors and the two aircraft. The five star clips are **Other**. Events 1, 2 and 5 wait for Part 2. Every path and speed of Part 1 in the table of the proposal is reached, apart from the last digit.

**How it works.** `skyPaths` in [clip_groups.cpp](src/recording/clip_groups.cpp) tries the motion between each two of the strongest places, collects what follows it, and fits it again. It uses every patch the detector recorded, also when the track broke into several. Older clips without this record use their triggers. The Moon's line fit now joins all clips and describes all joined events, and the old sky rule is gone. The Moon's rules for a clip did not change: 240 saved clips of Moon watches and time-lapses give the same groups, texts and events as before.

**From the first review**

- Points 1 to 5 are built as written. The smallest length is 15 pixels, places lie at least a quarter of the length apart, and up to three paths are looked for. Point 6 concerns Part 2.
- The joining rule is exactly the Moon's. So both slow lights of 14 December that it gives up stay parted. The first review expected one of them back.
- The line *clip-only check saw activity on …* is left out in the sky when the detector's own record exists (question 4 of the proposal).

**From the second review**

- **Point 1 is built.** It was a real error. With the old code the decision in its example was Reject, Likely and Reject for three orders of the same rows. Now each path is judged by its own points, and the order has no influence. The clear meteor of `20261231-015248-821` is now recognized from its record alone.
- **Point 2 is right.** The table above therefore has a row for the real report.
- **Points 3, 4 and 5 concern Part 2** and should be part of it: trace from the frames in memory, so that `--no-clip-video` gives the same result; keep one coordinate system when the stars drift; and give each traced path a number of its own.

**What neither the proposal nor the reviews had seen**

1. **Chance.** Among many scattered spots, such as those of a lit cloud, three always lie on a steady path. With 50 random spots, 74% of drawn clips had one. So a path needs more frames than there are other places lit as strongly meanwhile. That leaves 9% with 50 spots and 3% with 30. It changed no clip of the three nights.
2. **Long exposures.** In **Slow sky** a blink can come at any moment of an exposure of up to 2 s, and a bright light breaks into pieces along its line. So half a frame is allowed along the path. Without this, a blinking aircraft was split into three paths.
3. **An aircraft slows down in the picture.** A fixed tolerance of 3 pixels split long crossings. A path seen all along may now stray more, up to 10 pixels to the side and a tenth of its length along it. A path with a long gap may not, because otherwise a single far star joins a meteor.
4. **Joined events hid a second light.** The event of `20261231-015248-821` has four clips and no common line. It now names the meteor.

**Only keep meteors.** Old and new decisions were compared on all 1,512 clips. No likely meteor is lost. Event 18, a star, is no longer kept. One clip that was rejected as a slow crossing would now have its frames checked as well.

**Checks.** New tests cover the meteor among stars, a broken track, two stars in turn, a wandering star, a meteor beside an aircraft in one clip and in an event, long exposures, random spots, and the example of the second review through `reviewMeteorClip`. The assertions of the old sky rule in `sky_extras_tests.cpp` were changed with the decision.

**Limits.** The three nights have about 30 frames a second and one camera. **Slow sky** was only checked with drawn frames. The group written into `event.txt` of older clips stays as it was; a report made again uses the new rules.

### The design of Part 2 (1 January 2027)

*By Claude Code. The maintainer approved Part 2 with the points of both reviews. This section replaces the design of Part 2 further up where they differ.*

**1. What the observer gets.** A meteor is shown with its whole path, also on the frames where it was too faint for the detector. A meteor that the detector saw on one frame only becomes **Moving**, with its path, its duration and its speed.

**2. Where it joins.**

- `recording/streak_trace` looks in the clip's frames in memory. It uses `skyPaths` of Part 1 for what the detector followed.
- `EventWriter` calls it once for a sky clip, before it describes the clip. So the result does not depend on whether the video is saved.
- `EventCapture` gives each clip the place of the picture on every frame (`EventClip::offsets`), as the detector knew it, for watches that compensate star drift.
- `event.txt` gets lines of its own, `streak_traces:` and `streak_trace:`. `EventMetadata` reads them, and `describeClip` describes the clip from them, in the writer and in a report made again.
- The overview shows the traced ends with dashed marks, and its strip follows the whole path.
- **Only keep meteors** reads the same lines. A fast traced path is one more reason to keep a video. It is never a reason to remove one, and the check of the neighbouring frames stays.

**3. The rows of the list that matter.**

| Row | Answer |
| --- | --- |
| Evidence | The detector's own lines stay as they are. Every traced frame says whether the detector had it too. The text says "1 detected, 13 traced". |
| Test flashes | The trace is part of a clip that is marked as a test as a whole. |
| Time | It needs the order and the distance of the frames only, so undated recordings work too. It stops at a gap. |
| Modes and watches | Both sky watches, live and in `SeleneWatchCli`. With more than 0.2 s between frames nothing is looked for, and `event.txt` says so. The Moon is not touched. |
| Place | One path has its places in the detector's reference coordinates, as the patches have. The place on the sensor is saved beside it, for the pictures. |
| All clips | Every way a sky clip can start, also without `event.ser`. Older clips have no trace and keep Part 1. |
| Colour | All formats, through `frameIntensity`. |
| Frame path, window | It runs on the writer's thread. |
| Memory and disk | It uses the frames of the clip and small pieces of a few kilobytes. It writes one line for each frame of a path. |
| More than one | Every path has a number. Each light of the detector is tried, at most 32 single spots, and the rest are counted. |
| Three flash checks, mask | The mask and **Ignore brighter than** with its margin apply here too. |
| Output | `event.txt`, overview, report, event page, MANUAL. |
| Simpler | One method for all: no separate rule for pairs of spots, and no new setting. |

Ending, group watch, settings and privacy are not affected.

**4. How a path is found.**

1. A light that the detector followed for at most 2 s is measured again on its own frames, and then followed beyond both ends.
2. A spot that the detector saw alone is looked for on the frames before and after, 3.5 to 35 pixels away. If it is a streak, only along its direction.
3. From there the path goes on frame by frame, in both directions. A light counts when it is where the steady motion puts it, has at least three pixels 2.5 σ above the sky of the frames around it, and reaches 7.5 σ for all its pixels together.
4. Where there already was light three frames earlier, it is a star or an aircraft lamp and not a path.
5. A path from single spots needs three frames and 10 pixels.

**5. What could be left out.** The place of the picture on every frame (`EventClip::offsets`). Without it, tracing would have to be off while SeleneWatch compensates star drift.

### What was built for Part 2 of Feature-145 (1 January 2027)

*By Claude Code, as designed above.*

**What the observer sees.** Event 2 of 30–31 December was **Brief: 1 trigger, followed on 1 frame**. It is now **Moving: 1 trigger, followed on 14 frames over 0.468 s (1 detected, 13 traced) along a straight line from (597, 362) to (364, 381) at 495 px/s**. The overview marks both ends of the path with a dashed blue mark named **traced**, and its row of small pictures follows the whole path.

**Measured on saved videos.** The detector's record and the frames of each clip were read again with the new code.

| | 30–31 December | 14–15 December |
| --- | ---: | ---: |
| Clips with a video | 19 | 271 |
| Likely meteors in them | 12 | 51 |
| Of these, with a traced path | 12 | 49 |
| Other clips with a traced path | 0 | 1 |
| Frames on all paths | 102 | 1,134 |
| Of these, seen by the detector | 63 | 597 |
| Longest time for one clip | 64 ms | 22 ms |

- **The one other clip is a meteor too.** It enters at the edge of the picture and is seen on five frames. **Only keep meteors** rejected it as *Single hit at the edge of the picture* and would now keep it.
- **The two likely meteors without a traced path are slow,** 2.5 pixels from frame to frame. The detector had already followed them on 43 and 14 frames.
- **Two clips hold a second meteor** that the detector saw on one frame. It now has its own path, on 14 and 9 frames.
- The five star clips and the two aircraft of 30–31 December got no path.

| Event of 30–31 December | Before | Now |
| --- | --- | --- |
| 1 | 2 frames, **Other** | 4 frames, about 390 px/s |
| 2 | 1 frame, **Brief** | 14 frames, 495 px/s |
| 5 | 1 frame, **Brief** | 3 frames, about 200 px/s |

**The points of the reviews**

- **Point 6 of the first review is built.** A traced path of fewer than five frames gets a rounded speed with *about*.
- **Point 5 of the first review is kept.** The check of the neighbouring frames in **Only keep meteors** is unchanged. It still decides for a light on two frames.
- **Point 3 of the second review is built.** Event 2, scanned with `--clip-video` and with `--no-clip-video`, gives the same 14 trace lines and the same group.
- **Point 4 is built.** A path has one coordinate system, and the place on the sensor beside it. A test sends a drifting sky through the detector and compares both on every frame.
- **Point 5 is built.** Every path has a number, each frame is in it once, and two spots of one streak give one path.

**What differs from the design**

- The overview of a sky clip no longer prints *Around the peak at K …*. In a noisy sky that line counts twinkling stars. The last line says what moved.
- When a light was traced and the detector saw it in two pieces on one frame, both pieces count as that light and not as something else beside it.

**Limits**

- A clip saved before this version has no trace lines. Its report is the one of Part 1, unless its video is scanned again.
- Nothing is looked for when the frames are more than 0.2 s apart. That is the case for most of **Slow sky**. `event.txt` then says why.
- A light that moves less than 3.5 pixels from frame to frame is not traced.
- It was measured with one camera and one lens.

**Checks.** Five new tests draw faint streaks in 8 and 16 bits and in colour, with holes and with drifting stars; lights that must not be traced, such as a particle hit beside a twinkling star, noise, light under the mask or beside glare, and a path across a gap; two meteors in one clip; the way from the frames to the report, with and without the video; and a damaged file. The groups, texts and joined events of 1,512 saved sky clips and 240 saved Moon clips are the same as after Part 1, because they have no trace lines.

**Not checked.** A live night with a camera, and star drift with a real telescope.

### After the night of 1–2 January 2027

*By Claude Code. The maintainer asked for a review of the night and agreed to the three changes on 2 January 2027.*

The watch ran for almost seven hours, for a large part under clouds: 739,671 frames, none lost, 596 clips. **Only keep meteors** kept six videos. Two of them are meteors, one is probably a slow meteor, and one is a particle hit that is too long to check. The other two, an aircraft and a clip of clouds and twinkling stars, were kept because of small faults. In the previews of the 590 clips without a video there is no sign of a lost meteor. They show stars that twinkle between clouds (70% of the checked triggers), and lights on a single frame.

| What was wrong | What is built |
| --- | --- |
| In one meteor's clip the pictures showed a particle hit. It came a second later and was almost seven times as strong. | **The pictures are about the light that moves.** This holds for the overview, `02_event_peak.png`, the difference and the animation of a sky clip that is **Moving**, and for the σ at the end of its text. `event.txt` says so under `peak_preview_role`. |
| The slow meteor is on 14 frames and was followed on four. It nearly went out for three frames. | **A path goes on over frames on which the light nearly goes out.** After three such frames in a row they are laid over each other along the path. If that shows no light, the path ends. |
| An aircraft's video was kept as *Trigger not found in video*: one of its blinks hardly stood out, because the light was already there three frames away. | The filter now gives the reason *Light that was there three frames away* and does not count it as a light that could not be checked. |
| A clip that goes on from the one before said `frames_before: -1`, and the filter took that for missing frames. | The frames are counted, and the overview says that the clip starts on the frame after the trigger. |

**How the limit was found.** On the 25 clips with a video of 30–31 December and 1–2 January, the three frames were also laid over each other 14 to 28 pixels beside the path, where nothing should be. Of 303 such places none reached 3.5 σ. On the paths themselves, faint light gave 4 to 10 σ. The limit is 4.

**Measured.** The old and the new code read all 296 saved videos: 271 of 14–15 December, 19 of 30–31 December and the six of this night.

- All 72 likely meteors stay. The aircraft is removed. The clip of clouds is removed too, once its count is right; this was tried with a corrected copy of its `event.txt`.
- There are 67 paths before and after. Four are longer: the slow meteor's now reaches its last frame, and three meteors of 14–15 December begin one faint frame earlier. None is lost and none is new.
- The meteor's clip was written again with the new code. All its pictures show the streak, and its text ends with *strongest 7.5 σ* instead of 50.5 σ.

**Kept as it is.** The filter is not stricter for meteors. The detector's own lines and the choice of what is saved do not change. In a clip of the Moon nothing changes.

**Limits.** In this clip of the meteor, SeleneWatch traces five of its eight frames: the first three are too faint on each single frame. The difference picture of such a clip is made from the clip's own frames before and after the light, because the detector keeps its difference only for the strongest light of a clip.

**Checks.** New tests draw a streak that nearly goes out for three frames, and one that ends there; a meteor with a brighter particle hit a second later, from the detector to the pictures and `event.txt`; and a light that is there on every frame. The test of clips that go on from one another now also counts their frames. All 62 Release suites passed.

**Not checked.** A live night with the new version.

## Feature-146 — Design review (1 January 2027)

**Decided and built on 1 January 2027,** except finding 1: see [the decisions](#second-review-and-decisions-of-the-maintainer-1-january-2027) and [what was built](#what-was-built-for-feature-146-1-january-2027). The review itself follows unchanged.

**Open for the maintainer's decision.** OpenAI Codex reviewed the C++ application at [`f114f15`](https://github.com/ppissias/SeleneWatch/tree/f114f150b34dcd343aee3d1be7d6ac529a228944). Five findings were reproduced in temporary tests. The sixth was found by inspection. No fixes have been made as part of this review.

### How it fits

**1. What the observer gets.** An interrupted recording should still tell the truth about its timing and completeness. Test material should stay recognisable after processing, and a slow disk should not cost the last faint candidate its clip.

**2. Where it joins.** Keep the shared `Session` for the window and CLI, read-only published frames, and separate capture and writer threads. Use the existing SER reader and writer, FITS metadata, faint search and clip handling, shared memory budget and watch settings. Each finding below identifies the point where a fact or a limit stops travelling with the work.

**3. Checks against the project rules**

| Row | Proposed behaviour |
| --- | --- |
| Evidence | Preserve original samples, indices, gaps and measured frame times. A missing frame log makes a recording incomplete. Keep every recoverable video frame. Never repair old evidence in place. |
| Test flashes | Use `isTestFrame` for saved test material, including marked replays. Preserve the narrower meaning of `hasTestFlash` for a drawn flash. Carry the mark through stacking and export. |
| Time | Keep live elapsed time separate from UTC. A missing or ambiguous SER trailer calls for estimated cadence. Preserve known start times and keep unknown UTC unknown, including across replay loops. |
| Modes and watches | Cover continuous recording in Preview and Monitoring, file playback and CLI scans, planetary and lunar time-lapses, the Flashes watch and both sky watches. |
| Three flash checks | Keep thresholds, exclusions and clip length unchanged. A late faint request can still belong to a standard or enhanced detection. Save the flash once. |
| Place | The sky mask stays on the sensor. Reuse the tracer's existing frame offsets during drift compensation. |
| All clips | Preserve the shared writer and all five ways of opening a clip. Optional tracing must be safe with the video in the clip or left in the original recording. |
| Colour | Repeat relevant checks on Mono8, Mono16, Bayer and supported RGB layouts. Keep the existing mono-only restriction for the faint lunar search. |
| Frame path and window | Keep disk I/O off the source and window threads. Drain pending decisions at end of file. A live camera must keep delivering frames while a watch closes. |
| Memory and disk | Charge trace buffers to the one RAM ceiling. Preserve Disk reserve and report write failures. Optional work gives way before capture. |
| Ending | Finish requests against their original ring and run before another watch can receive results. Exercise Stop, disconnect, end of file, loop and program close. |
| More than one | Check multiple last finds, a find already covered by a clip and a test signal in only one of several stacks. |
| Group watch | Keep the current notice rules. A test flash or a faint find with too few following frames must never be sent. A delay must not send a notice twice or to a later group. |
| Settings | Preserve the Flashes solver key and the local-only default. The separate Lunar Atlas preference stays independent. |
| Output | Check the recording summary and frame log, FITS, time-lapse log, exported SER, faint journal, clip metadata and nightly and batch reports. Update the manual with any approved output changes. |
| Privacy | Use temporary synthetic fixtures without observer details. Restoring a saved solver choice must not introduce a new online request. |

All checklist rows apply across the six findings. No mount commands, camera drivers or group protocol changes are proposed.

**4. What could be left out.** No new service, settings framework, recovery wizard or extra detector is needed. The simplest response to uncertain timing is to show it as estimated. If the sky tracer cannot get memory, skip it with a reason and keep the detector's measurements. Both choices lose an optional measurement while protecting the original evidence.

### Assessment and proposed order

The [design principles](DEVELOPER.md#1-principles-and-design-rules) are broadly reflected in the code. Sharing the frame path between desktop and batch work is a strength. A broad refactoring would add little here.

| Principle or rule | Assessment in the paths reviewed |
| --- | --- |
| Readable code | Good. Class responsibilities and thread ownership are generally clear from the headers. |
| Clear boundaries and ownership | Good overall. The core builds without Widgets. The last faint request and the Flashes solver preference need clearer ownership. |
| Avoid unnecessary abstractions | Good. The existing readers, writers and settings module are suitable places for the proposed changes. |
| Consistent design patterns | Good. Read-only published frames, worker queues and status snapshots are used throughout the capture path. |
| One implementation of each behaviour | Generally good. Desktop and CLI use the same session. Reuse the existing test-frame check and budgeted buffers in the paths that bypass them. |
| Evidence integrity | Needs attention. Findings 1–4 affect time, completeness, test provenance or the availability of original frames. |
| Bounded memory and non-blocking capture | Needs attention. Findings 4 and 5 concern the wait for the faint worker and the tracer's uncharged allocations. |

| Order | Priority | Finding | Check performed |
| --- | --- | --- | --- |
| 1 | High | Interrupted SER replay can read pixels as timestamps | Writer and reader round trip at three stages |
| 2 | High | A recording can say complete with an empty frame log | Injected ledger write failure |
| 3 | High | A processed time-lapse SER loses the test mark | Two marked bursts through stacking and export |
| 4 | High | The final faint find can lose its clip on a slow disk | Worker with and without a storage delay |
| 5 | Medium | Sky tracing bypasses the shared RAM ceiling | Masked clip with no budget left |
| 6 | Low | A Flashes setting is owned by a widget | Source and test inspection |

Address 1–4 first for unattended observing. Items 1 and 2 can be tested independently. Item 6 is a refactoring that should preserve behaviour. The changes below are proposals under the existing [evidence rules](PROJECT_DESCRIPTION.md#4-evidence-rules) and [time model](PROJECT_DESCRIPTION.md#5-time-model).

### Recording and replay

#### 1. High — Replay can treat pixels as measured time

- **When it happens.** The observer opens a continuous recording while it is growing, or a power cut or drive disconnect leaves it between two frame-count updates. [RecordingWriter](src/recording/recording_writer.cpp#L575) updates the count about once a second. The writer appends the trailer of frame times only [at the end](src/recording/ser_writer.cpp#L231).
- **What happens.** [SerReader::open](src/recording/ser_reader.cpp#L223) accepts any tail long enough to contain eight bytes for each declared frame. Another image can already occupy that space. [The reader](src/recording/ser_reader.cpp#L375) then treats the pixel bytes as measured times. [Replay](src/sources/recording_source.cpp#L300) and a batch scan can assign false times and cadence to candidates.
- **How to reproduce it.** Reproduced with `SerWriter` and a fresh `SerReader` for each row below. Use 640 × 480 Mono8 frames filled with value 32, starting at Unix second 1,790,000,000, 40 ms apart. Set the reader fallback to 25 fps. Flush before each reopen. The extra frame occupies 307,200 bytes. Only 200 bytes are needed to pass the length check for 25 timestamps.
- **Fix.** For SeleneWatch files, check the exact trailer length and compare the first timestamp with the writer's header anchor. A length check alone misses a tail that happens to match the trailer size. If the trailer cannot be distinguished from image data, read the complete declared frames using the existing fallback and label the intervals estimated. Preserve a valid header start and keep `;undated` sources undated. Avoid imposing SeleneWatch-specific assumptions on other writers.

| Point of reopening | Frames read | Trailer reported | First time in Unix seconds | First interval |
| --- | ---: | --- | ---: | ---: |
| 25 frames, immediately after `updateCount()` | 25 | No, nominal cadence | 1,790,000,000 | 40 ms |
| One more frame appended, before the next count update | 25 | Yes, actually image bytes | 169,352,956,281 | 0 ms |
| After `finish()` | 26 | Yes | 1,790,000,000 | 40 ms |

**Acceptance.** Extend [the SER checkpoint test](tests/ser_writer_tests.cpp#L251) and [the open recording test](tests/session_record_tests.cpp#L907) to check timing as well as readable frames. Cover a partial tail, an exact-size false trailer, a normally completed file, a dated source and an undated source. Verify the fallback flag and original pixels on replay.

#### 2. High — An empty frame log can accompany a successful recording

- **When it happens.** `frames.txt` fails while the video still writes, for example during the last second before Stop. [The periodic flush](src/recording/recording_writer.cpp#L575) may never run again.
- **What happens.** [The per-frame write](src/recording/recording_writer.cpp#L523) flushes the text stream without checking its status. [Finalization](src/recording/recording_writer.cpp#L301) closes the ledger and [publishes completion](src/recording/recording_writer.cpp#L340) based on the SER alone. The observer can lose the exact frame indices, gaps and per-frame test marks without a failure indication.
- **How to reproduce it.** Reproduced in a scratch copy of `RecordingWriter`. Replace only the ledger's `QFile` with a subclass whose `writeData` counts calls and returns −1. Start with frame 4, then submit frame 6 at +80 ms with `syntheticFlash = true`. Use 128 × 96 Mono8 and a 1,000,000-byte queue. Stop before the one-second update and wait for the writer. Two failed writes left **zero bytes** in `frames.txt`. The writer reported two frames, `Status.failed == false` and `complete: yes` in `recording.txt`.
- **Fix.** Check the stream status after each ledger write, the file's final flush, and the opening and closing summary writes. Name the failed file in the outcome. Withhold the completion marker if the ledger failed. Keep video and ledger success separate so the SER can still be finalized and read.

**Acceptance.** Exercise failed and short writes, a last-flush failure and a failed summary. The session must surface the failure even if the summary cannot be written. Reopen the video and verify the recoverable frames. With healthy storage, the same input must give both frame rows, the gap for frame 5, the test mark on frame 6 and a complete recording. Keep [the existing slow disk behaviour](tests/session_record_tests.cpp#L847) for frames already queued.

### Time-lapse provenance

#### 3. High — A derived SER loses the test-data flag

- **When it happens.** The observer stacks a marked replay or a simulated source and exports the processed time-lapse. The exported video may later be opened on its own.
- **What happens.** The [raw burst copy](src/timelapse/timelapse_session.cpp#L191) retains the flag. [Stack metadata](src/timelapse/timelapse_session.cpp#L977) drops it. [FITS conversion](src/timelapse/stack_processor.cpp#L3202) and [SER export](src/timelapse/video_exporter.cpp#L517) then produce a file that reopens without a test warning. This concerns a finished export, a different case from the [earlier review of unfinished SER files](implemented%20features.md#maintainer-feedback-and-updated-behavior).
- **How to reproduce it.** Reproduced with `TimelapseSession` using the fixed-camera defaults, raw SER saving on and a 32 MiB budget. Supply four 128 × 96 Mono8 frames at 0, 2, 5 and 7 s with `replayed` and `testSource` true. Allow the worker to finish each burst. Stop, wait for completion and run `resharpenTimelapseSession` with sharpening off, stretched SER on and MP4 off. Both one-frame raw SER files returned `isTestData() == true`. The two-frame processed SER returned false. The time-lapse log had no test indication.
- **Fix.** Carry [`isTestFrame`](src/core/frame.h#L154) from the frames actually retained for each stack into its FITS metadata and log entry. Read the mark back during reprocessing and pass it to the existing SER writer for each exported frame. The writer already knows how to mark the whole file when a later frame is test data. Keep the mark independent of whether the optional raw copies were saved.

**Acceptance.** Extend [the fixed-camera round trip](tests/timelapse_tests.cpp#L1324). Repeat with raw saving off, a test frame only in the second stack, and a wholly unmarked control. Check individual FITS files, the journal and the reopened SER. Preserve the mark when rebuilding from raw files and when processing saved stacks again. Keep older stacks readable and do not infer a test mark from a filename or camera name.

### Worker lifetime and memory

#### 4. High — A slow write can cost the final faint find its clip

- **When it happens.** The source ends with a find awaiting its last decision. Checking disk space, saving the strip or appending the journal takes the faint worker more than a second. A sleeping drive is one way this can occur.
- **What happens.** [Session::finishClips](src/session/session.cpp#L1346) ignores the result of its one-second wait and takes requests once. [The worker](src/session/faint_flash_watch.cpp#L315) publishes the request only after disk work. [Closing the watch](src/session/session.cpp#L437) queues the finish. From then on [requests are no longer returned](src/session/faint_flash_watch.cpp#L164), and [unanswered finds](src/session/faint_flash_watch.cpp#L386) are logged as `watch_ended`. A candidate can be listed without its original frames even when the ring still held them.
- **How to reproduce it.** Reproduced at the worker boundary using the [existing faint-search fixture](tests/faint_flash_tests.cpp#L1060). Generate 96 pictures numbered 0–95 with one spot at picture 80 (source frame 1080), at (201, 143), height 18 and width 5.5. Offer them in order and wait after each so none are skipped. In a scratch copy insert a delay immediately before the storage check in `FaintFlashWatch::write`. Follow the session's sequence of `interrupted()`, `waitIdle(1 s)`, `takeClipRequests()`, answering any requests, `finish("source ended")` and a final wait. This tested the worker and request sequence. It did not run a camera or write an actual event clip.
- **Fix.** At [end of file](src/session/session.cpp#L2193), drain the final decisions and take the requests before releasing the ring. For a live stop, separate publishing decisions from optional picture I/O and let closing work finish against the old run. Preserve the association between each find, its clip answer and its journal entry. Extending the camera thread's wait would still lose requests on a slower drive.

| Delay before storage check | One-second wait completed | Possible finds | Clip requests received | Logged as `watch_ended` |
| --- | --- | ---: | ---: | --- |
| None | Yes | 1 | 1 | No |
| 1.3 s | No | 1 | 0 | Yes |

**Acceptance.** Add a session test that holds the worker until after the previous timeout, then releases it. With frames and storage available, the final find must get exactly one clip outcome, including when a live detection already opened that clip. Preserve the remark and group suppression when too few frames follow a find. Repeat for two finds, source failure, loop boundary, Stop followed by a new watch and close. Check both the saved journal and the final report. No late result may enter another run or group.

#### 5. Medium — The sky tracer allocates image buffers outside the RAM ceiling

- **When it happens.** A sky clip is traced with a horizon mask while capture and writing have used the available budget. [Feature-145](#what-was-built-for-part-2-of-feature-145-1-january-2027) uses the frames already held by the writer, but the mask is a separate full-frame allocation.
- **What happens.** [Tracer](src/recording/streak_trace.cpp#L83) allocates one byte per sensor pixel for a mask and [additional numeric buffers](src/recording/streak_trace.cpp#L181) using ordinary vectors. The mask alone takes 2,073,600 bytes at 1920 × 1080. The optional work can exceed the observer's ceiling without an allocation refusal being counted.
- **How to reproduce it.** Reproduced with 40 shared-budget Mono8 frames of 1920 × 1080, 33 ms apart. Start with 100 MiB, then set the limit to the 82,944,000 bytes already held by the frames. Supply a patch on frame 20 at (960, 540) and a rectangular mask over the bottom of the picture from y = 900. Call `traceStreaks`. It tried one patch. Used, peak and limit all read 82,944,000 bytes. Refusals stayed at zero. These are the budget counter's readings, not process memory measurements.
- **Fix.** Use the frames' shared budget for the mask and numeric scratch buffers, following [the overview](src/recording/clip_overview.cpp#L106). [The writer](src/recording/event_writer.cpp#L577) can already record why tracing failed. If memory is refused, skip the optional measurement with that reason. Never work around the refusal by tracing without the mask.

**Acceptance.** With no headroom, verify a counted refusal, a readable reason and an intact clip, frame log and candidate journal. With sufficient headroom, rerun [the existing sky fixtures](tests/sky_extras_tests.cpp#L1589) and compare paths, masked areas, drift, reports and retention decisions. Check that the scratch allocation is released on both success and failure.

### Settings ownership

#### 6. Low — A watch-specific solver preference lives in a widget

- **When it happens.** The observer changes the solver used by the Flashes watch or restores a saved choice at startup.
- **What happens.** [DetectionPanel](src/ui/detection_panel.cpp#L549) reads and writes `flashes/lunarSolverMode` directly. This bypasses [the declared owner of watch settings](src/settings/watch_settings.h#L31). A choice that can permit online processing is outside the central settings tests. The review found no evidence of an unintended upload.
- **How to reproduce it.** Found by inspection. Search for `flashes/lunarSolverMode` in `src/` and `tests/`. The only production access is in the panel. [The UI test](tests/ui_tests.cpp#L8366) checks the stored value directly.
- **Fix.** Move key access and default handling to `settings/watch_settings` using the existing pattern for [the faint search](src/settings/watch_settings.h#L65). Keep the key, the existing values, the local-only fallback and the independent Atlas preference. Keep the widget responsible for presenting and changing the choice.

**Acceptance.** Exercise all three saved choices, a missing key and an invalid value with the registry and portable INI backends in [the watch settings suite](tests/watch_settings_tests.cpp). Keep the UI round trip. Switching watches or opening the Atlas must not change the Flashes solver selection.

### Verification and limits of the review

The existing Debug executables gave the following results, including setup and cleanup. The focused probes above exercised cases beyond those suites. The acceptance checks are for the proposed fixes and remain open.

| Suite | Passed | Failed | Skipped |
| --- | ---: | ---: | ---: |
| `dependency_rules` | 5 | 0 | 0 |
| `watch_settings` | 12 | 0 | 0 |
| `ser` | 19 | 0 | 0 |

The five probes used temporary output and the existing Debug core library. The ledger failure and the storage delay were injected in local source copies. No production files or observer output were changed by the probes. The review covered selected C++ paths. It did not cover every module, the Go server, the Python client, a fresh full build, the desktop regression suite, physical equipment, a real drive failure or a power interruption.

### Second review and decisions of the maintainer (1 January 2027)

Claude checked the six findings against the code, in tests and with finished recordings. All six are right. None needs a new class or a new way of doing things: each place had left a pattern that the project already uses. The maintainer decided:

| Finding | Seen in the second review | Decision |
| --- | --- | --- |
| 1. Interrupted recording | Reproduced with a picture of 1280 × 960: the times came from pixels. It needs an interruption or a replay during the recording, and `frames.txt` still has the exact times. | **Not now**, an edge case. It is in the list [Not now](implemented%20features.md#not-now), with a simpler fix. |
| 2. Empty frame log | Right. It also happened in the middle of a recording: the video then ended without its table of times. | Build it |
| 3. Lost test mark | Right. The files of a simulated camera show it only by the camera's name. | Build the simpler fix: mark the stacks, the log and the exported SER, and nothing more |
| 4. Last faint find | Right, and it can also happen during a watch. When a sleeping disk needs longer than the frames stay in memory, the clip is lost as `left_memory`. In the maintainer's watches so far, all 32 faint finds have their clip. | Build it: ask for the clip before writing, and wait for the search when a recording ends |
| 5. Memory of the sky tracer | Right: 1.2 MB for the mask at 1280 × 960 and 9.0 MB at 3008 × 3008. | Build it |
| 6. Flashes solver | Right. Nothing was sent that should not be. | Build it |

**One more place, left as it is.** The maps of the faint search are not counted towards the **RAM ceiling** either. By calculation they take 18 MB at 1280 × 960, 35 MB at 1936 × 1216, 97 MB at 3096 × 2080 and 136 MB at 3008 × 3008. If they were counted, the search could switch itself off with a small ceiling, and finds would be lost to keep a number exact. Count them only together with an answer to that.

### What was built for Feature-146 (1 January 2027)

**A recording says complete only when all its files are (finding 2).**

- `RecordingWriter` checks each line of `frames.txt`. At the first one that cannot be written, the recording ends by itself with "write error", as it does for the video. The frames already taken are still saved, and the video gets its table of times.
- `recording.txt` then has `frame_log: failed, lines are missing in frames.txt` and no `complete: yes`. The window and `session.txt` name the file that is incomplete, also when `recording.txt` itself cannot be written.

**Time-lapses made from test frames say so (finding 3).**

- `isTestFrame` travels with the frames that are kept for a stack. One such frame marks the stack: `TESTDATA = 'yes'` in the FITS file and `contains_test_signal=yes` in its line of `timelapse.txt`. This does not depend on the raw bursts being saved.
- The mark stays when stacks are rebuilt from raw SER, processed again or joined from two exposures. The exported `timelapse.ser` is marked as test data when one of its pictures is.
- Videos in MP4 and GIF, pictures and the report got nothing. Stacks saved before this have no mark, and none is guessed from a name.

**A faint find asks for its clip before anything is written (finding 4).**

- `FaintFlashWatch` counts its finds and asks for their clips first, and then writes the strip and `faint.txt`. A disk that sleeps or is busy no longer costs a find its clip during a watch.
- When a recording ends or starts again from the beginning, the session waits until the search is done. Nothing is lost by waiting there.
- **What remains.** With a live camera, **Stop** still waits at most one second, so that no frame and no click is held up. A flash in the last second or two can miss its clip if the disk hangs on an earlier find at that very moment. The list still has it, with `watch_ended`.

**The sky tracer counts towards the RAM ceiling (finding 5).** The mask and the working buffers of `traceStreaks` use the budget of the clip's frames. Without room, the clip is saved as always and `event.txt` says `streak_traces: not looked for; the RAM ceiling left no room for it`. The sky is never traced without the mask.

**The Flashes solver is saved through `settings/watch_settings` (finding 6),** under the same key and with the same values. Anything else reads as **Local only**. The type `LunarAtlasSolverMode` moved to `core/`, because `settings` may not use `display`. The Lunar Atlas keeps its own choice.

**How it was tested.** Each fix has its own test. The tests for findings 2 and 4 were also run with the old code, and failed there.

| Finding | Tests |
| --- | --- |
| 2 | `aRecordingWithoutItsLogsIsNotComplete`: a healthy disk, a locked `frames.txt`, a locked `recording.txt` |
| 3 | `aTestFrameMarksItsStackTheLogAndTheVideo`: real frames, a test source with and without raw bursts, and a flash drawn into one frame of the second stack, each also processed, and rebuilt where there are raw bursts; and the two exposures of the simulated camera, joined |
| 4 | `aFindAsksForItsClipBeforeItIsWritten`, and three new rows of `aFlashJustBeforeTheEndHasItsClip` with a slow disk |
| 5 | `tracingStaysWithinTheRamCeiling`: with room, without room, and nothing left behind |
| 6 | `theFlashesSolverStaysLocalUnlessChosen`, in the registry and in an `.ini` |

**Result.** All 60 suites ran in Release. 58 passed at once. Two stopped at the tests, not at the program: the new settings test lacked its rows, and an older time-lapse test expected a log line without the new mark, although its frames are test frames. Both were corrected, and both suites then passed in full. In Debug, the six suites that cover the changed code passed: `faint_flashes`, `session_record`, `sky_extras`, `timelapse`, `watch_settings` and `dependency_rules`. The slow and the failing disk were simulated. A real sleeping disk, and a night with a camera, have not been tried.

## Feature-147 — Focus a wide lens with a star

**Proposed and built on 1 January 2027.** [What was built](#what-was-built-for-feature-147-1-january-2027) is at the end, after [the design](#the-design-to-build-1-january-2027), and after it [what the first evening changed](#after-the-first-evening-with-a-real-lens-2-january-2027). The sections before them are the proposal, and the review of it. The idea is the maintainer's: a small wide lens, as for a meteor watch, is focused by turning it a little back and forth by hand. SeleneWatch should show live how close to the best focus it is.

### How it fits

**1. What the observer gets.** You click a star in Preview and turn the lens. A large bar shows how wide the star is now and the smallest width so far, and a few words say whether to go on, turn back, or stop.

**The maintainer's clarification, 1 January 2027.** Focus the lens at any exposure that gives a clear reading. Afterwards choose the exposure and gain for the meteor watch and measure the background separately. A suggestion for a temporary focusing exposure would be useful. The tab need not work out the settings for the night.

**2. Where it joins.** [Measure](MANUAL.md#17-measure) gets a third tab, **Focus**, beside **Area** and **Seeing**. It reads the newest preview frame in a worker, as **Area** does (`src/ui/mainwindow_measure.cpp`). Stars are found with [`findStars` and `starNear`](src/sky/star_finder.h) of Feature-144. New are two things: the width of one star, next to the width from the Moon's limb in [`point_spread`](src/sky/point_spread.h), and a small class without a window that decides from the readings what to say.

**3. Checks against the project rules**

| Row | Answer |
| --- | --- |
| Evidence | Nothing is saved, and no frame is changed. The width is shown in the window only and does not enter a report. |
| Time | Only the time between frames counts, so it works with a live camera and with a recording. |
| Modes and watches | Preview, in the two sky watches. Not in Monitoring, in a time-lapse or in `SeleneWatchCli`. |
| Place | The star is followed through the picture. The mask stays with the camera, so it is drawn after focusing. |
| Colour | Mono, RGB and raw Bayer with 8 to 16 bits. Raw Bayer is read in blocks of 2 × 2 pixels, as `star_finder` does, so a star cannot look narrower than about two pixels there. |
| Frame path, window | The camera never waits. Reading and searching are done in a worker that takes only the newest frame. |
| Memory and disk | One preview frame that exists anyway. Nothing is written. |
| Ending | When Preview ends, the camera changes, Monitoring starts or the tab closes, the readings are forgotten. A late reading is dropped. |
| Settings | None are saved. **Follow the sky's brightness** pauses while the tab measures, as it does for a plate solve. |
| Output | Nothing in reports. MANUAL: a part in 1.7 and a step in chapter 2. |
| Privacy | Nothing leaves the computer. |

The other rows do not apply: there are no flashes, test flashes, clips or partners here.

**4. What could be left out.** The first version has no sound, no phone page, no graph of the last minute, no check of the corners and no search for a star by itself. It is offered for the sky watches only, because it is being designed and tried for wide lenses.

### One evening

1. Put the camera on the tripod, choose the sky watch and start Preview.
2. Open **Measure → Focus** before changing the exposure. It remembers the exposure and gain you came in with.
3. If you can already see a clear star near the middle, click it. Otherwise try a longer exposure by hand, for example 200 ms with the 8 mm lens. Choose an isolated star that is bright enough to follow without clipping.
4. Turn the lens **a little, let go, and wait about a second**. Go on while the star gets smaller. When it gets larger again, turn back. Try a little on both sides.
5. Return to the smallest steady reading and tighten the ring. Let go and check again at the same exposure. If the star has widened, loosen the ring and adjust a little.
6. Once the star stays small with the ring tight, you are done focusing. Use **Put back** if you want the earlier exposure and gain as a starting point. The star may be too faint to measure at the shorter exposure. Leave the lens where it is.
7. Leave Focus, frame the picture and draw the mask. Focusing moves the camera a little, so a mask drawn earlier may no longer fit.
8. Choose the exposure and gain for the watch. For [fast sky events](MANUAL.md#2-watching-the-sky) use up to 40 ms. Draw around clear sky in [Measure → Area](MANUAL.md#17-measure) to check the background brightness (median guide 8–30%). Adjust as needed.
9. For the noise, let the detector learn the background at those settings. Run [Measure noise level](MANUAL.md#setting-k-close-to-the-noise) in Preview for about 20 seconds. In the sky watches it offers a K for the chosen minimum patch. The observer decides whether to use it. If exposure or gain changes, measure again.

### What the tab shows

| Words | When |
| --- | --- |
| **Click a star near the middle** | No star is chosen. |
| **Moving: let go and wait** | The star moved too far during the exposure. The reading is grey and does not count. |
| **Getting sharper: go on** | The star is smaller than before. |
| **Getting larger: turn back** | The star is larger than before. |
| **At the best focus** | The best point was passed once, and the star is as small as it was there. |
| **As sharp as this camera can show** | The star is about one pixel wide. The width cannot get smaller, even if the focus does. |
| **Too bright: shorter exposure, less gain or a fainter star** | The star is overexposed. |
| **Star lost: click it again** | It was not found, or two stars could be it. |

Beside the bar there is an enlarged picture of the star. The words are large, because the observer stands at the tripod and not at the screen.

**What it cannot know.** A star looks the same on both sides of the best focus. So the best point is known only after the lens was turned through it once, and the distance is shown as the width of the star, never as degrees of turn.

### The camera moves while the lens is turned

The camera stands on a tripod, so a hand on the lens moves it. This has two consequences, and each needs its own answer.

**A moving star looks out of focus.** Its light is smeared during the exposure. Three stars of a real clip, moved during 180 ms:

| Star, width at rest | 1 px | 2 px | 3 px | 5 px | 10 px |
| --- | --- | --- | --- | --- | --- |
| 2.2 px | 2.8 | 3.3 | 3.8 | 4.9 | 7.3 |
| 2.9 px | 3.0 | 3.2 | 3.6 | 4.4 | 5.6 |
| 1.9 px | 2.3 | 2.9 | 3.4 | 4.6 | 6.5 |

So a reading counts only while the star stands still. Each reading gives a width and a place. From two places and their times follows how far the star moved during one exposure. Above half a pixel the tab says **Moving**, and the reading changes neither the best width nor the advice. That is why the observer turns a little and lets go: SeleneWatch notices by itself when the camera is quiet again, and no button is needed.

**The star is somewhere else afterwards.** With the 8 mm lens, 1° is 37 pixels. So the star is looked for near its last place first, and then in the wider surroundings. It is recognised by its **total light**: a star out of focus is larger, but it sends the same light. When two stars could be it, the tab asks for a click instead of guessing.

**Another star starts anew.** In one and the same picture, real stars were between 1 and 3 pixels wide, depending on where they stand. The best width of one star says nothing about another, so a new click forgets it.

### The exposure

**Suggested help on the screen.** Start with the exposure already in use. If a star is too faint for a steady reading at 30 ms with this wide lens, show **For focusing, try 200 ms**. If the star clips at 200 ms, show **Try 100 ms or a fainter star**. A steady, unclipped star needs no change. These are examples to try by hand, subject to the camera's range. No automatic search for an exposure. On replay there is no exposure to change.

**A longer exposure helps.** Real frames of the 8 mm lens, one reading after the other. The 180 ms are six frames of 30 ms added up:

| Star | 30 ms | 180 ms |
| --- | --- | --- |
| The brightest | 2.1 px, ± 0.2 | **Overexposed, and reads 3.6 px** |
| The second | 2.3 px, ± 0.6 | **Overexposed, and reads 3.0 px** |
| A fainter one | 3.0 px, ± 0.5 | 2.9 px, ± 0.2 |

- The fainter star is measured about twice as steadily with the longer exposure. A real exposure of 180 ms should be a little better still, because the camera is read once instead of six times.
- The brightest stars become overexposed and then look wider than they are. So the tab must refuse an overexposed star and not just warn. A lower gain helps too.
- On a tripod the sky turns by 15″ a second. With this lens that is 0.03 pixels in 200 ms, which does not matter.

**The exposure must not stay long by mistake.** **Fast sky events** is meant for exposures up to 40 ms, and SeleneWatch does not warn about a longer one. So the tab remembers exposure and gain from when it was opened and offers **Put back** while they differ. When the tab is closed or Monitoring starts with other values, one line says so. SeleneWatch changes the camera only when the button is pressed.

### What was measured first

Clip `20261231-024739-467` of the Fast sky session of 30–31 December 2026: ZWO camera, 1280 × 960, Mono8, 30 ms, 8 mm lens, 96.69″ per pixel. Nobody turned the lens in it, so the blur was added.

- **Few stars, many hot pixels.** Of the 22 clearest small spots in the sky, about 12 are stars and 10 are hot pixels; they stand at the same place in clips hours apart. Lit roofs pass as stars too. So taking the middle value of everything that looks like a star would measure mostly other things. The observer clicks instead.
- **A hot pixel is not always a single one.** Single hot pixels are easy to refuse. At least one has a warm neighbour and looks like a very sharp star. It gives itself away because it does not change when the lens is turned.
- **The reading follows the focus.** Real stars, blurred by a disk of up to 16 pixels and with the camera's noise added, gave a width that grew with the blur all the way.
- **Close to the best focus**, drawn stars at changing places on the pixels, half a second of frames added up:

| Blur by the focus | 0 | 1 px | 2 px | 3 px | 4 px | 6 px |
| --- | --- | --- | --- | --- | --- | --- |
| Width shown | 1.9 | 2.0 | 2.3 | 2.7 | 3.3 | 4.6 |
| Light in the brightest pixel | 100% | 90% | 74% | 52% | 35% | 17% |

- **What it is worth.** Two pixels of blur take about a quarter of the light from the brightest pixel, three pixels about half. Faint meteors are lost first.
- **How fine the turn is.** Calculated, not measured: one pixel of blur is 2° to 3.4° of turn with a C or CS thread and 3.2° to 5.4° with an M12 thread, for lenses of f/1.2 to f/2.
- **Where it ends.** When a star is narrower than about 1.5 pixels, its width jumps by about 0.3 pixels, depending on where it falls on the pixels. With this lens a star crosses a pixel in about 6 seconds. So the readings near the best focus are averaged, and a difference below about 0.35 pixels counts as equal.

The limits above (half a pixel of movement, 0.35 pixels of difference, one second of readings) are starting values. They are checked again when it is built.

### Work plan

1. **The width of a star** in `src/sky/point_spread`, for mono, RGB and raw Bayer, with "overexposed" and "single pixel" as answers of their own.
2. **The decision**, a class without a window in `src/sky/`: readings in, words and best width out. It holds the movement rule, the search for the star after a nudge, and the best width.
3. **The tab** in `MeasurePanel` and `src/ui/mainwindow_measure.cpp`: click, bar, enlarged star, **Put back**, and the pause of **Follow the sky's brightness**.
4. **Practice without a night.** A test writes a recording in which the focus runs through the best point and the picture is nudged. It opens in Preview like any other. The simulated camera cannot do this: its shortest focal length is 50 mm.
5. **MANUAL** 1.7 and the steps of chapter 2, a line in README, and a line in AGENTS.md. Section 1.7 says today that **Measure** leaves exposure and gain alone; **Put back** becomes the one exception.

### Acceptance

- Drawn stars with a known blur, from 0 to 16 pixels, give a width that grows with the blur, for mono, RGB and raw Bayer with 8 and 16 bits.
- A run through the focus ends with **At the best focus** within 2 pixels of blur, from either side, and never says it before the best point was passed.
- A nudge during the exposure never changes the best width. After a nudge of 3° the same star is found again, or the tab asks. It never goes on with another star silently.
- An overexposed star and a single hot pixel give no width.
- Try a star too faint at 30 ms, steady at a longer exposure and too bright at a still longer one. Check the hints in both directions. After focusing, return to 30 ms and measure noise there. Neither the star's width nor the temporary exposure supplies a K.
- The camera's settings change only when **Put back** is pressed, and **Follow the sky's brightness** goes on when the tab closes.
- At the camera's full rate no frame is lost because of the tab.
- **At night, by the maintainer:** the 8 mm lens on the tripod, turned by hand through the best focus, tightened, and checked.

### Review of Feature-147 (1 January 2027)

*OpenAI Codex reviewed the design and tried the existing star finder on drawn pictures and the 8 mm clip above. These are proposals for the maintainer. The Focus tab and its width measurement do not exist yet.*

**Keep it simple at the tripod.** I would keep the one star, the enlarged picture and the large bar. The useful question after tightening the lens is “Is this star still as small as I could get it?” A good answer to that is enough to start a meteor watch. One star near the middle says little about the corners.

#### 1. Show when it is good enough to stop

**When it happens.** On an ordinary evening the lens may already be close to focus. The observer tries a small turn, turns back and tightens the ring.

**What happens.** The observer knows which way the ring turned. The program sees only widths. Turning back early can give the same readings as passing through focus. A single unusually small reading can also leave a best mark that the observer can never reach again.

**How to reproduce it.** From the design. Feed the decision class settled widths of 3.0, 2.2, 2.8 and 2.2 pixels. The third reading could be a turn past the minimum or a return towards the starting place. Also try a minute without touching the lens, with one unusually narrow reading, and a run that starts in focus.

**Fix.** Keep the enlargement and bar at a fixed scale as the star shrinks. Show **Now** and a distinct tick for **Best seen**, readable from the tripod without relying on colour. Compare each settled reading with the previous settled one for **Sharper** or **Wider**. Take the best from repeated good readings, for example the median of several fresh frames at rest. Leave it alone while the camera shakes. Keep the enlarged patch visible even when the star is too blurred to measure.

On the first steady reading say **Try a small turn**. Ask the observer to try a little on both sides. Once the star has sharpened, widened and come back within the measured scatter of the smallest width, say **Close to best seen — tighten and check again**. If it widens on tightening, show that immediately after it settles. This drops the promise to know when the ring crossed the best point. Keep the test of finishing within two pixels of known blur on a drawn run in either direction.

#### 2. Make Put back remember the meteor settings

**When it happens.** Whenever the observer lengthens the exposure before opening the tab, as in the original order of **One evening**.

**What happens.** Starting at 30 ms, the observer sets 200 ms and then opens Focus. The tab remembers 200 ms. **Put back** and the warning can both be absent when the observer starts the watch.

**How to reproduce it.** Walk through the steps with those values. By inspection, [`checkSkyExposure`](src/ui/mainwindow.cpp) can also adjust the camera in Preview before the first click.

**Fix.** The steps above now open **Measure → Focus** first. Pause **Follow the sky's brightness** on entry and remember the current exposure and gain. Show the original values on **Put back**. Check the focus after tightening while the star is still easy to see. Warn on leaving with changed settings and resume the follower if enabled. No automatic restore.

Keep that original pair for this camera while the tab is open. An exposure or gain change starts fresh measurements once the change takes effect. Discard old worker results. A different camera must never inherit the pair. Respect [`cameraSettingsEditable()`](src/session/session.cpp), including a recording about to start, and omit **Put back** on replay. Test 30 → 200 → 30 ms with a gain change, with the follower on and off.

#### 3. A steady centre can hide a shake

**When it happens.** A finger shakes the tripod during a long exposure, or the observer lets go and a faint star wanders a little in the noise.

**What happens.** Two positions tell us the movement between readings. A star can spread out and return to the same centre during one exposure. Conversely the proposed half-pixel check can reject readings with the lens untouched.

**How to reproduce it.** Reproduced with [`starNear`](src/sky/star_finder.cpp). On a Mono8 background of 20, draw a Gaussian star of peak 120 above sky and σ of 1 pixel. Average five copies shifted horizontally by −2, −1, 0, 1 and 2 pixels in one exposure. Both centres were (64.5, 64.5) and both light sums were 752. The root mean square radius grew from 1.40 to 1.97 pixels. This measures the spread in the test picture, independently of the proposed width.

In the first 60 frames of clip `20261231-024739-467`, search within 5 pixels of the spot found in frame 0 near (953.8, 306.2). All 60 searches found a spot. Using successive centres, the SER frame times and 30 ms exposure, 18 of 59 pairs exceeded the half-pixel limit for **Moving**. The cause of the movement is unknown.

**Fix.** Use movement as a warning. Wait for several new frames with consistent positions and widths before updating the advice. Ignore an isolated broad frame in the middle of otherwise steady readings. Grey the live advice while waiting, including when frames stop arriving. Count each frame once as [Area](src/ui/mainwindow_measure.cpp) does. Use [`intervalTime()`](src/core/frame.h) for intervals. A recording may lack the exposure, so do not equate it with the frame interval. Test the shake above, a real change of focus that persists, a paused replay and a loop.

#### 4. Keep measuring the star the observer chose

**When it happens.** After a nudge a second star enters the search area. A pair of hot pixels can also look attractive when choosing a star in a wide field.

**What happens.** The bar can improve simply because another spot took over. An unchanging defect can appear to be **As sharp as this camera can show**.

**How to reproduce it.** Reproduced with the same drawn star. Add a second star 10 pixels to the right, 10% brighter. [`findStars`](src/sky/star_finder.cpp) found both. `starNear` centred exactly on the first with a radius of 14 pixels returned the second. In a separate picture two adjacent pixels 120 and 95 above the same sky passed both searches. In the 60 real frames above the spot's measured light ranged from 233 to 536 between the 10th and 90th percentiles. One light reading is a poor way to identify it.

**Fix.** Mark the chosen spot in Preview. Use the local search for small steps. On a wider search check for competing matches before accepting one. The simpler first version could ask for a new click whenever the local search loses the star. That costs the best mark after a large nudge and avoids guessing. For a tiny spot that never responds to a turn, say **Too small to judge — try another star**. Keep the native sample clipping check in `Light::highest` even when measuring Bayer blocks. Test one clipped sample in a block and one clipped RGB channel. [Frame](src/core/frame.h) supports RGB888 and 8- or 16-bit mono and Bayer storage.

**Order of work.** Try the width and decision tests first, then the tab and the settings round trip. Finally stand at the tripod with the 8 mm lens. Turn a little either side of focus, return, tighten and check again without walking up to the screen. Finish with a star visible at 200 ms that fades at 30 ms. It should be possible to go straight on to checking the sky and measuring the noise at 30 ms without touching the lens again.

### The design to build (1 January 2027)

**This section is what counts.** It puts together the proposal, [the review](#review-of-feature-147-1-january-2027) and what the maintainer decided afterwards. Where the text above or the review differs from it, this section is newer.

**What the maintainer decided**

- SeleneWatch looks for a star and a fitting exposure **by itself**, with exposures up to about 200 ms. This replaces "no automatic search for an exposure" and "the observer clicks instead" above.
- The observer can always choose another star.
- Then the lens is turned, with a live indication of how good the focus is.
- After that the observer chooses the exposure and gain for the watch. The tool does not work them out.

**What is taken from the review.** All four points: the tool says **Close to best seen** and never claims the best focus; it knows the settings from before; it waits until several readings agree instead of trusting the movement between two; and it never goes on with another star silently.

#### The three steps

| Step | What the observer does | What SeleneWatch does |
| --- | --- | --- |
| **1. Find a star** | Opens **Measure → Focus** in a sky watch during Preview, and presses **Find a star** | Tries a few exposures from short to 200 ms, picks the star and the exposure that give the steadiest reading, marks the star and shows it enlarged |
| **2. Turn the lens** | Turns a little, lets go, looks at the bar, and tries both sides | Shows **Now** and **Best seen** on a large bar, with one or two words of advice. Shortens the exposure by itself when the star gets too bright |
| **3. Done** | Tightens the lens, checks once more, and leaves the tab | Puts the exposure from before back |

Then the observer frames the picture, draws the mask, chooses the exposure and gain for the watch, and measures the background and the noise, as in steps 7 to 9 of [One evening](#one-evening).

#### Finding the star and the exposure

- **Nothing happens before the button is pressed.** Opening the tab does not change the camera.
- **The exposures** are about 30, 100 and 200 ms, within the camera's range. The gain stays as it is. Longer than 200 ms is not tried: one piece of advice needs about five frames, which is one second at 200 ms and already 2.5 seconds at 500 ms.
- **A usable star** is at least 1.5 pixels wide, not overexposed, alone within 40 pixels, on clear sky, and outside the mask when there is one. Among stars that are about equally steady, the one nearer to the middle is taken.
- **No star found.** Far out of focus there may be none. Then the tab says **No star found: turn the lens until points of light appear, then try again**.
- **Another star:** a click on it, at any time. The best width starts anew, because stars in one picture differ.
- **On a recording** the exposure cannot change. The star is looked for in the frames as they are.

#### While the lens is turned

- **Advice comes from about five fresh readings that agree**, in width and in place. Until then the words are grey. How far readings have to differ to count as **Sharper** or **Wider** follows from the scatter of this star, not from a fixed number.
- **A shake cannot spoil the best width.** It only makes a star look larger, never smaller. It only delays the advice.
- **The exposure follows the star.** Its light gathers in fewer pixels as it gets sharper. Before the brightest pixel is full, SeleneWatch takes the next shorter exposure and starts the best width anew. Nothing is lost by that, because the star is at its sharpest so far at this moment.
- **The star is followed** within 40 pixels, about 1° with the 8 mm lens. When it is not there, or two could be it, the tab asks: **Star lost: click the same star again**. This click keeps the best width, because a nudge is most likely while the lens is being tightened.

| Words | When |
| --- | --- |
| **Wait** | The readings do not agree yet, or no new frames arrive. |
| **Try a small turn** | The first steady reading. |
| **Sharper: go on** / **Wider: turn back** | Against the steady reading before. |
| **Close to best seen: tighten and check again** | The star got sharper, then wider, and is now as small as the best one. |
| **Too bright: click a fainter star** | Overexposed also with the shortest exposure. |
| **Too faint: click a brighter star** | No steady reading, also with the longest exposure. |
| **Very small: if it does not change when you turn, click another** | Below 1.5 pixels. It is a very sharp star or a hot pixel. |
| **Star lost: click the same star again** | See above. |

#### The camera's settings

- SeleneWatch changes **only the exposure**, with the request that [plate solving](MANUAL.md#plate-solve-a-star-field) uses for its trials (`CameraFamilyPanel::requestExposure`). The exposure in the camera's form and the saved settings stay those of the observer.
- **When the tab closes, the exposure from before is put back**, and the tab says when the camera has not confirmed it. So no **Put back** button is needed.
- **When the observer changes the exposure or gain by hand** while the tab is open, this value stays, and nothing is put back.
- **Follow the sky's brightness** pauses while the tab is open.
- **When the tab closes in Fast sky events with more than 40 ms**, one line says so, whoever set it.
- It works only where the camera's settings may be changed: in Preview, without a recording or a planned start.

#### What was tried

Six clips of the night of 30–31 December 2026, one lens, one camera. Nobody turned the lens, so the blur was added. The longer exposures were made from the mean of 60 frames, with the noise of one frame. Clips hours apart tell stars from hot pixels, and later frames of the same clip tell them from noise.

- **Simple rules fail.** The brightest small spot that is not overexposed was mostly a **hot pixel** at 200 ms. This camera shows dozens of them there.
- **With the rules above, the first choice was a real star in all 24 cases**: six clips, each with 0, 3, 6 and 12 pixels of blur. At 100 and 200 ms a star was found every time, at 30 ms in 20 of 24. Exposures of 500 ms could not be judged fairly this way.
- **The exposure has to change on the way.** Of 12 stars chosen while they were blurred, 11 became overexposed at the chosen exposure when they were sharp. With 30 ms none of them was.
- **The width hardly depends on the exposure** as long as the star is not overexposed. For the star chosen in clip `20261231-024739-467`:

| Blur | 200 ms | 100 ms | 30 ms |
| --- | --- | --- | --- |
| 12 px | 10.9 | 10.5 | 10.2 |
| 6 px | 5.9 | 5.7 | 6.8 |
| 3 px | 4.0 | 4.0 | 4.1 |
| 0 | overexposed | 2.4 | 2.3 |

- **A fixed limit for movement fails.** With the camera untouched, the centre of a fainter star jumped by more than half a pixel in half of the 30 ms readings. The middle of five readings varied between 2.0 and 3.6 pixels at 30 ms, and between 2.7 and 3.2 at 180 ms.
- **40 pixels are safe.** None of the 20 clearest spots of this clip had another one that close.

#### How it is built

1. **The width of a star** in `src/sky/point_spread`: overexposed and single bright pixels give no width. Mono, RGB and raw Bayer.
2. **Finding a star** in `src/sky/star_finder`, beside `findStars`: the rules above, as a function of one frame and the mask.
3. **The decisions**, a class without a window in `src/sky/`: readings in; words, best width and the next exposure out. It holds the trials, the steps to a shorter exposure and the advice, so that tests run them without a camera.
4. **The tab** in `MeasurePanel`, and a file of its own for the window's part, `src/ui/mainwindow_focus.cpp`. One worker takes the newest frame, as **Area** does.
5. **A practice recording**, written by a test: the focus runs through its best point and the camera is nudged.
6. **MANUAL** 1.7 and the steps of chapter 2, README, and the line in AGENTS.md.

#### Acceptance

These replace the points of the same kind in the list above; the others stay.

- On drawn skies with hot pixels, a lit roof and stars of several brightnesses, **Find a star** picks a star or says that there is none. It never picks a hot pixel or the roof.
- On saved clips, read only and when they are present, the choice is a star that moves with the sky.
- On a run from 12 pixels of blur through the focus and back, the exposure gets shorter in time, no overexposed reading counts, and the run ends within 2 pixels of blur, from both sides.
- Turning back early never makes the tab claim more than **Close to best seen**.
- After closing the tab, after an error, and after Preview ends, the camera's form and the saved settings are those of the observer. A value set by hand during the work stays.
- A star 10 pixels away that is 10% brighter never takes over silently. After a nudge beyond 40 pixels the tab asks, and the click keeps the best width.

**Left out of the first version:** the gain, sounds, the phone page, a graph, a check of the corners, and any advice on settings for the watch.

### What was built for Feature-147 (1 January 2027)

The three steps, the words and the rules of [the design](#the-design-to-build-1-january-2027), for the two sky watches. How the parts fit is in [DEVELOPER.md](DEVELOPER.md#sampling-and-frame-measurements) under "Focusing a wide lens", and for the observer in [the manual](MANUAL.md#focus).

**Where it differs from the design, and why**

- **The best width stays when SeleneWatch changes the exposure.** The design let it start anew. The widths hardly depend on the exposure, and a star that gets brighter when a thin cloud leaves would otherwise cost the observer the best value.
- **The exposure can also get longer.** When a star is too faint to agree, SeleneWatch takes 2.5 times the exposure, up to 200 ms, before it says **Too faint**.
- **After a turn that began at the best place, two tries are needed.** When the star was sharp from the start, "wider, then back" shows one side only. **Close to best seen** then comes after the second time.
- **Another star is never taken silently, and this needed a rule more.** After a nudge of more than 40 pixels, a neighbour can stand near the old place. So SeleneWatch remembers the stars within 80 pixels, and accepts a jump only when at least one of them has made it too. A click on two stars that stand closer than 40 pixels is refused with **Another star is too close**.
- **A recording that is started while the tab is open waits for the observer's exposure.** So does a planned one. Monitoring opens the camera again with the settings of the form, as always.
- **Names of files:** the width and the search are in `star_focus`, not in `point_spread` and `star_finder`, which serve the Moon's limb and the occultations. The reading of a frame as starlight, which both need, moved to `star_light`.

**What was tried**

- **Drawn skies** with a lit roof, 42 hot pixels and five stars, blurred by 0 to 11 pixels, in mono, RGB and raw Bayer: every star found was one of the five. With raw Bayer and no blur there may be none, because a star in perfect focus is as small as a hot pixel there.
- **Runs through the focus and back**, from 9 and 12 pixels of blur, with steps of 1.2 and 2 pixels, in mono, RGB and raw Bayer: **Wider** came on the other side, and **Close to best seen** within 2 pixels of blur of the best place.
- **Six real clips, only read,** with 0, 6 and 12 pixels of blur added and the brightness of 100 and 200 ms: a star in 34 of 36 cases, and each was a real star. The two others say **No star found**. At first only about 21 of 36 worked: black ground shows no noise, and every speck on it stood out more than the stars. Now no part of the picture counts as quieter than the usual one.
- **All 19 clips of that night:** the first star found never stood at the same place in another clip. A search takes less than a tenth of a second for 1.2 megapixels.
- **The window with a pretended camera:** a whole run through the focus and back with a click after a nudge, a value set by hand, a recording, Monitoring and Stop in the middle of it. Each time the camera had the observer's exposure afterwards, and the form never changed.

**Test runs.** All 62 suites passed in Release, and so did the test on the real desktop. In Debug, nine of the eleven suites that cover the changed code passed. In `flash_ready` and `simulated_camera` two tests each missed their time limits. The same four miss them without this change too, because the Debug build is too slow for them on this computer.

**Not tried:** a real lens that is turned at night, a real camera that changes its exposure for this tab, and how far the camera moves when the lens is tightened. See [Field validation](#field-validation).

### After the first evening with a real lens (2 January 2027)

The maintainer used **Focus** with the 8 mm lens on the evening of 1 January 2027, found it good, and believes the focus is better than the night before. Two things were not good:

1. **The exposure changed in the middle of turning.** The star got sharper, so it got too bright, and SeleneWatch shortened the exposure. This was distracting. The maintainer asked whether the exposure could be held, and used as well as possible with an overexposed star.
2. **Find a star found none.** A click then worked.

**Decided:** both are changed. The exposure is set once, before the lens is turned, and stays. There is no button for it.

**The exposure**

- **How often it changed:** by calculation three or four times on the way from 9 pixels of blur to the best focus. Each time the tab said "Wait: let go of the lens", which was not the reason.
- **What an overexposed star still shows** was calculated from the profiles of six real stars of the saved clips, with the even disc of a lens out of focus:

| Brightest point in focus | In focus | 2 px of blur | 4 px of blur |
| --- | ---: | ---: | ---: |
| 0.7 of the range | 2.5 px | 3.1 px | 4.3 px |
| 3 times the range | 4.0 px | 4.2 px | 4.6 px |
| 10 times the range | 6.5 px | 6.5 px | 6.8 px |

- **So holding any exposure is not enough.** The smallest width stays at the best focus, but the more a star is overexposed, the less its width shows. SeleneWatch therefore chooses the exposure with room: short enough that the star would just fill the range when it is 2 pixels wide, but not so short that the wide star is lost in the noise. After that it changes nothing.
- **From far out both cannot be had.** The star is then overexposed in focus. The tab says so, and that **Find a star**, pressed again near the focus, gives a finer comparison.
- **The best width now belongs to one exposure.** This replaces the first point of the differences above. Only the observer can change the exposure later, and then **Best seen** starts again.
- **How sure a width is** now follows from how clearly the star stands out: noise scatters the width by 0.65 divided by this number, measured on drawn stars of 2 to 13 pixels. Before, a few readings that agreed by chance could bring a wrong "Wider".
- **Too bright** is gone from the words, and **Setting the exposure** is new.

**The search**

- **Why it failed** cannot be proved, because nothing is saved while focusing. The likely reason was found by trying the search on clips of 30 December with the brighter sky of 1 January added to them. Near the focus the search worked. Far out of focus it found the stars, but refused them, because the sky around them was not even: it got brighter towards one side.
- **Now the slope of the sky is taken away first,** and only the sky outside the star is judged. A lit roof is still refused. In the search, a star may be at most 16 pixels wide, because wider spots were pieces of the roof.
- **Overexposed stars are accepted,** because the exposure is set for them afterwards. So are very sharp ones that light the pixels beside them in both directions, which a hot pixel does not. The tab then says **Very small** and how to check it.
- **Adding up frames was considered and left out.** A star that is found only in a sum could not be followed in single frames.

| Star found, of 13 clips, with the sky of 1 January | Before | Now |
| --- | ---: | ---: |
| As the clips are | 12 | 13 |
| 3 px of blur added | 13 | 13 |
| 6 px | 10 | 12 |
| 10 px | 2 | 7 |

All stars found in these trials were real. With eight frames added, which makes about the longest exposure of the search, the old rules accepted a star in 2 of 19 clips, because nearly all were too bright for them. Now it is all 19, and none of the first ones stands at the same place in another clip.

**What was tried:** 24 runs through the focus with drawn stars of four brightnesses, from 4, 9 and 14 pixels of blur, with a soft and with an even blur. The exposure never changed, the smallest width was always at the best focus, **Wider** came within 3 pixels of blur, and **Close to best seen** within 2. The window with a pretended camera holds its exposure too.

**Test runs.** All 62 suites passed in Release. After that one variable was renamed, and the suites for focusing, for finding stars and for the dependency rules passed again. In Debug the window tests of this tab and the tests of the guide and the search that cover the changes passed. The test on the real desktop was not run, because a watch was running on the same computer.

**Not tried:** the new exposure and the new search with a real lens at night.

## Feature-148 — A live search for faint meteors

**Designed, reviewed and agreed on 2 January 2027. [Step 1](#what-was-built-and-measured-in-step-1-2-january-2027), the search and a tool that counts its finds, and [step 3](#what-was-built-in-step-3-2-january-2027), the live search, are built. A first night is still to come.** Where the design and [what was decided after the review](#what-was-decided-after-the-review-of-feature-148-2-january-2027) differ, the decisions hold. The maintainer wants this search, and it should fit itself to the computer, so that no frames are lost, also with larger and faster cameras. A way to limit the frame rate was to be considered. This design replaces the first proposal of the same day. Its numbers come from a trial version in C++, which is not part of the program.

**In short:** every frame takes part, also with fast cameras. These have their frames added together, so that 25 to 50 pictures a second are searched. The computer's speed decides only how finely the picture is searched. Fewer frames a second do not help the search, and under 25 they cost meteors. They help the rest of the program with very large and fast cameras, and a longer exposure is the best way to get them.

### How it fits

**1. What the observer gets.** In **Fast sky events**, SeleneWatch also catches fast, faint meteors that the detector does not see. Each gets a clip like every other event, with its path, speed and pictures.

**2. Where it joins.** It is a search of its own beside the detector, as the faint search is in the **Flashes** watch. `Session` offers it every published frame while Monitoring. It works on its own thread, and a find asks `EventCapture` for a clip, which has the frames of the last three seconds.

| Part | New or existing |
| --- | --- |
| The search: frames in, finds out. No thread and no window, so it is tested with drawn and saved frames alone. | New: `FaintStreakSearch` in `src/detection/` |
| How many frames are added together, and how fine the picture is. Numbers in, numbers out. | New: a small `SearchPace` beside it |
| A thread of low priority, waiting frames, skipped frames, requests for clips and their answers | Taken out of [`FaintFlashWatch`](src/session/faint_flash_watch.h). Both searches then use the same class. |
| Several processor cores for one picture | [`forEachRowBand`](src/core/row_bands.h), with the quarter of the cores that the faint search has in the **Flashes** watch |
| A clip for a find, or joining the one that is open, so that one meteor gets one clip | `EventCapture::saveFaint` and its answers. A find of this search becomes a trigger of its own kind, with its three places. |
| Brightness of a pixel for mono, RGB and 16 bits | [`frameIntensity`](src/core/frame_intensity.h) |
| The path through the clip, the group, the pictures and **Only keep meteors** | [`streak_trace`](src/recording/streak_trace.h), `clip_groups`, `EventWriter` and `meteor_filter` of [Feature-145](#feature-145--velocity-consistent-sky-track-fitting-and-faint-streak-continuation) |

**3. Checks against the project rules**

| Row | Answer |
| --- | --- |
| Evidence | No frame is changed, and none is left out of a clip. The detector, its triggers and its `patch:` lines stay as they are. `event.txt` says that this search asked for the clip, with the three places, their σ, the frames added together and the cell size. |
| Test flashes | Frames with a test flash are searched, and the clip is marked as always. |
| Time | Only the time between frames counts. A gap, a lost frame or the start of a loop begins the search anew. |
| Modes and watches | Only **Fast sky events**, only while Monitoring. `SeleneWatchCli` searches too. There the recording waits for the search, and the picture is always searched as finely as possible, so a scan gives the same result on every computer. Not in Preview, a time-lapse or the other watches. |
| Three flash checks | They watch the Moon and do not change. In the sky, a meteor that both the detector and this search see is saved once. |
| Place | The mask stays with the camera. With **Compensate for star drift**, the measured shift is taken off, as the detector does. |
| All clips | This is a sixth way a clip can start. It ends in `EventWriter` like the others, and the video can stay in the recording. |
| Colour | Neighbouring pixels are added to cells first. So raw Bayer pictures need nothing special, and there is no message that colour is not supported. |
| Frame path | The source thread only hands over a frame that is shared already, and never waits. See [fitting the search to the computer](#fitting-the-search-to-the-computer). |
| Window | One box, **Faint meteors (experimental)**, in the settings of the watch, and [one line](#what-the-observer-sees) that says how it is going. |
| Memory and disk | 8 MB for 1.2 megapixels and 59 MB for 9, charged to the **RAM ceiling**. The waiting frames are in the history of the clips anyway. Every find costs a clip, so their number is limited. See [false finds](#false-finds). |
| Ending | As the faint search: when Monitoring ends, the last few frames are searched, and a late find cannot land in another watch. |
| More than one | Each find has its own path. Two meteors in one clip already get two paths. |
| Settings | One choice, saved with the watch through `settings/watch_settings`. Off for older settings. |
| Output | Report, event page, batch report and MANUAL: how many clips this search asked for, and how much of the night it searched. |
| Simpler | See below. |

The rows **Group watch** and **Privacy** do not apply: the sky has no group watch, and nothing leaves the computer.

**4. What could be left out to keep it simpler**

- **Limiting the frame rate** as a new control. See [fewer frames a second](#fewer-frames-a-second).
- **The coarser search for slow computers.** Nothing measured so far needs it. It is small, and it is the answer to a computer that is much slower than this one.
- **Settings for the observer.** One box is enough, with no K of its own.
- **The graphics card, and special processor instructions.** The trial in plain C++ was even faster than one with such instructions, with the same finds.
- **Anything more for slow meteors.** For them the detector is good already.

### What the detector misses

The detector asks for at least four touching pixels that are each above K. A fast meteor spreads its light over a line of 10 to 20 pixels during one exposure, and then no single pixel may reach K, although the line as a whole is far above the noise. In the clip of 2 January, 02:42 UTC, the meteor was on eight frames. The detector had two of them, with four and five pixels.

**Five meteors that nobody had noticed** turned up in saved clips, which had been saved for something else:

| Time (UTC) | Clip | Frames in the viewer | Speed |
| --- | --- | --- | ---: |
| 14 December, 20:41:48 | `20261214-204142-562` | 269–274 | 4.1 pixels per frame |
| 14 December, 20:50:46 | `20261214-205041-729` | 217–223 | 5.1 |
| 14 December, 23:19:46 | `20261214-231946-733` | 67–71 | 7.6 |
| 15 December, 00:17:56 | `20261215-001754-229` | 149–156 | 6.9 |
| 31 December, 01:49:33 | `20261231-014928-250` | 239–242 | 7 |

The four of December are almost certainly Geminids. That night, 46 of 51 known tracks point back to one place in the sky. The directions of the four agree with it within 0.5 to 2.8 degrees, and their speeds are within 0.4 pixels per frame of what the other meteors give for that place and time. That night ran with K 15.3. At K 4.3 the detector's rule would have seen three of them, one of these on a single frame, and never the fourth. The fifth light is too short to say more than "probably a meteor".

### How the search works

1. **Add neighbouring pixels to cells** of 2 × 2, and frames together if the camera is fast. Compare each cell with the sky of the last two seconds: brightness and noise, learned for every cell.
2. **Add up the light along short lines,** seven cells long, in twelve directions. The light of a streak adds up and the noise averages out. A single bright cell is capped, so a particle hit cannot make a line.
3. **Keep the places above 4 σ,** at most the strongest 200 for each 1.2 megapixels.
4. **Ask for three searched pictures in a row** on which the light moves on by the same step, at 120 to 1,080 pixels a second, in the direction of its own line.
5. **Ask for 12 σ together,** and for places that were dark shortly before. This rule is the one of the [path through a clip](#the-design-of-part-2-1-january-2027). It leaves out lamps, blinking lights that stay in place, and twinkling stars.

A find then asks for a clip. `streak_trace` starts from its three places and follows the light to both ends, as it does today from what the detector saw.

### Fitting the search to the computer

The camera decides one number and the computer another. They do not depend on each other, and the observer sets neither.

**The frame rate decides how many frames are added together:** frames per second divided by 25, rounded down, at least one. So with 25 frames a second or more, 25 to 50 pictures a second are searched, and there are at least 20 ms for each.

| Frames a second | Added together | Searched pictures a second | Time for each |
| ---: | ---: | ---: | ---: |
| 30 | 1 | 30 | 33 ms |
| 47 | 1 | 47 | 21 ms |
| 60 | 2 | 30 | 33 ms |
| 128 | 5 | 26 | 39 ms |

*Why 25.* A short meteor lasts 0.15 seconds, and three pictures in a row are needed. With drawn meteors, and in the saved clips:

| Searched pictures a second | Short drawn meteors found | The four of December | Clips with a known path | False finds in 23 minutes |
| ---: | ---: | ---: | ---: | ---: |
| 30 | 86% | 3, the fourth at 11.9 σ | 28 of 30 | 2 |
| 25 | 86% | not tried | not tried | not tried |
| 20 | 61% | not tried | not tried | not tried |
| 15 | 28% | 1 | 24 of 30 | 18 |

*Why adding is right.* It loses no frame, and adding costs little. Drawn meteors at 60 frames a second were found about equally well with every frame searched alone and with pairs: pairs are better for slow ones, single frames for short ones. At 120 frames a second, slow meteors were hardly found without adding, because they move too little from one frame to the next.

**The computer's speed decides the size of the cells.** The search begins with 2 × 2. While it learns the sky, for its first two seconds, it does all its work and measures the time. If that takes more than 60% of the time there is, it goes on with cells of 3 × 3, which need less than half the time. It does the same later if one picture in fifty is missed for ten seconds. It does not go back during a watch. The choice and every change are written to `session.txt`. With 3 × 3, fast meteors are found as well as before, and the slow ones, which the detector sees better anyway, less often.

**The camera never waits.** Frames wait for the search for at most 0.2 seconds. One that finds no room is skipped and counted, and the three in a row begin anew. If even 3 × 3 is too slow, the search goes on, and the window says how much is not searched and what helps.

**What was measured on this computer** (16 cores), as milliseconds for one picture. The detector works on the camera's thread, the search beside it.

| Picture | Detector | Search, 1 core | Search, several cores | 3 × 3, 1 core |
| --- | ---: | ---: | ---: | ---: |
| 1.2 megapixels | 2.1 | 1.5 | 0.6 | 0.7 |
| 2.4 | 4.4 | 3.0 | 1.4 | 1.4 |
| 6.4 | 9.8 | 8.6 | 3.5 | 4.0 |
| 8.3 | not measured | 11 | 4.5 | 5.0 |
| 9.0 | 15 | 12 | 5.2 | 5.6 |

- **The search is the smaller part.** The first trial in Python had needed 12 ms for 1.2 megapixels.
- **Both at once:** simulated cameras with 9 megapixels at 20 frames a second, 6.4 at 31 and 2.4 at 128 lost no frame, and the search was never late. The detector became about 5% slower.
- **With only 2 of the 16 cores** there were no lost and no late frames either, with 1.2 megapixels at 30, 6.4 at 31 and 9 at 20 frames a second. The detector then needed 24 ms for 9 megapixels, and the search 22.
- **Not tried:** a slower processor, a real camera larger than 1.2 megapixels, and the detector and the search in one program.

Below 25 frames a second every frame is searched alone, and the window says that short meteors are missed. Under 15 the search does not run. The largest cameras at their full size, such as 26 megapixels at 3.5 frames a second, are too slow for it.

### Fewer frames a second

The question was whether an observer could limit the frame rate, so that the search takes place on every frame.

- **For the search it is not needed.** Every frame takes part already.
- **It helps the detector, the memory and the disk.** These reach their limit first. 8.3 megapixels at 47 frames a second are 390 MB a second: 1.2 GB for the three seconds before an event and 3 GB for a clip of eight seconds. At 25 frames a second it is about half.
- **Under 25 it costs meteors,** as the table above shows.
- **A longer exposure is the best way.** With 33 ms the camera gives 30 frames a second by itself, whatever its make, and no light is lost between the frames. Drawn meteors could then be 9 to 14% fainter than at 60 frames a second with pairs. **Longest** in the settings of the sky watch is 40 ms already, for the same reason.
- **Leaving out frames that the camera has delivered** is not proposed. It throws away light and makes gaps in the clips.
- **The cameras themselves:** the SDKs of Player One (`POA_FRAME_LIMIT`) and ToupTek (`TOUPCAM_OPTION_FRAMERATE`) can limit the rate. Those of ZWO and QHY have no such function in the versions used here.

**Proposal:** no new control at first. When frames are added together, the line of the search names the exposure with which the camera would give about 30 frames a second, and the observer decides. SeleneWatch changes nothing by itself. If a limit is wanted later, **At most … frames a second** could come to the panels of Player One and ToupTek cameras, for all watches.

### What the observer sees

The box **Faint meteors (experimental)**, off at first, and one line below it while Monitoring:

- *Faint meteors: every frame searched, 2 of 33 ms used. 3 found.*
- *Faint meteors: every frame searched, 2 added together at 60 frames a second. With an exposure of 33 ms the camera gives 30, with less noise and half the data.*
- *Faint meteors: searched less finely, because this computer needs 24 of 21 ms.*
- *Faint meteors: 12% of the frames are not searched. Use a smaller camera area or a longer exposure.*
- *Faint meteors: paused since 03:12, too many finds. Clouds or an aircraft.*

The list `faint_meteors.txt` in the folder of the watch has one line for each find, as `faint.txt` has for flashes: time, frames, places, σ, step, and what became of its clip. The nightly report says how many clips this search asked for, for how long it searched, how much was skipped, and how long it paused.

### How faint

The light of the three meteors of 2 January was made fainter and put in 108 to 162 places of quiet frames. "Detector" is its rule of four pixels at K 4.3, in the same night.

| Meteor | Brightness | Detector | Search, clear sky | Search, clouds |
| --- | ---: | ---: | ---: | ---: |
| Fast, 15 pixels per frame | 70% | 10% | 89% | 81% |
| | 50% | 0% | 74% | 62% |
| | 40% | 0% | 50% | 34% |
| Slow, 4.4 pixels per frame | 50% | 68% | 12% | 15% |
| Brighter, 11 pixels per frame | 30% | 100% | 99% | 96% |

So a fast meteor may be about half as bright, which is 0.7 to 0.8 magnitudes fainter. For slow ones the detector is better, and it stays. The first trial in Python, which needs eight times as long, found 85% at half brightness instead of 74%, because its lines are a little wider. There is time for wider lines, so this is tried in step 1.

**Known limits.** The trial does not search the outermost 14 pixels of the picture, and the two clips of the 30 that it missed have a short path along the edge. The detector has both. Step 1 takes the cells outside the picture as dark sky, so that the edge is searched too. With a longer lens or smaller pixels, a fast meteor may move more than 1,080 pixels a second. Then only the detector sees it.

### False finds

Every find saves a clip, and a clip of eight seconds is about 300 MB with 1.2 megapixels. **Only keep meteors** keeps a light with a path. So false finds are the real cost of this search, and not the time it needs.

| 116 saved clips, 23 minutes | 12 σ | 11 σ |
| --- | ---: | ---: |
| Without the rule of the dark place | 9 | not counted |
| With it | 2 | 5 |
| Of the four of December | 3 | 4 |

The two at 12 σ are a light at the edge of a roof and a slow light that the detector had followed already. The five at 11 σ are these, two blinking aircraft, and the unnoticed meteor of 31 December. **Nothing came from noise or clouds.** But these clips were saved because something lit up in them, and 23 minutes are not a night. So the work plan begins with counting.

**When clouds come, the search pauses.** More than three finds in a minute are clouds or an aircraft with its lights, not meteors. Then it asks for no more clips until a minute was quiet, and the detector goes on as always.

### Work plan

1. **Count.** Build `FaintStreakSearch` and `SearchPace`, and let `SeleneWatchCli` write the list without saving clips. Run it over the saved clips and over a night recorded without a break. Try wider lines. `SeleneWatchProbe` measures the time.
2. **Choose the limit,** 11 or 12 σ, with that list: how many real meteors more, and how many false finds in an hour under a clear sky and under clouds.
3. **Live.** The shared waiting part, the request for a clip, fitting to the computer, the pause, the box and its line, report, event page and MANUAL. The detector and the search are measured together in the program, with the simulated large cameras.
4. **A night with the real camera,** before the word *experimental* goes.

### Tests and acceptance

- **Finds:** a drawn streak at half the brightness that the detector needs is found in mono, raw Bayer, RGB and 16 bits, at 30, 60 and 120 frames a second.
- **No finds:** noise, a particle hit, a twinkling star, a lamp that is switched on, a slow satellite, light under the mask and a drifting cloud edge.
- **The same result** with one, two and eight cores.
- **The pace:** the numbers of the table above for given frame rates and times. One slow moment changes nothing, and a computer that is always too slow ends with 3 × 3 and the message.
- **A slow search** (a test makes it wait) costs no camera frame, and what it skipped is counted.
- **The faint search of the Flashes watch** gives the same finds as before with the shared waiting part.
- **Saved nights:** no meteor of today is lost, each is saved once, and the five of the table are found or named as missed.
- **False finds:** at most one in an hour under a clear sky and five under clouds. This is a proposal; step 1 shows what is possible.
- **In the program:** 1.2 megapixels at 30 frames a second, 6.4 at 30 and 9 at 20 lose no camera frame and skip none, also while a clip is being saved.

### To decide

1. **Frames added together** at high frame rates, instead of a limit. Recommended.
2. **The frame rate:** only the line that names the exposure at first, or also the limit for Player One and ToupTek cameras. Recommended: only the line.
3. **Off at first,** and named experimental. Recommended.
4. **The order:** count first, then live. Recommended, because nobody knows the false finds of a whole night yet.
5. **A recording for step 1:** one or two hours without a break, best in the night of 3–4 January, the maximum of the Quadrantids. At 1280 × 960 and 30 frames a second that is about 130 GB per hour.

### Review of Feature-148 (2 January 2027)

*OpenAI Codex reviewed the design against the program at `66d584d`. The filter test below used the existing C++ code. The proposed search and the trial measurements have not been independently tested.*

**Go ahead with counting first.** I would keep the search experimental and off by default, add frames at high rates and leave the camera controls alone. Define what counts as one find and how much time was actually searched before choosing 11 or 12 σ. The biggest risk before going live is losing the very video the new search was meant to save.

#### 1. Keep a path seen only in added frames

**When it happens.** At 60 or 120 frames a second a faint streak stands out in pairs or groups of four. The ordinary detector sees only an unrelated light in the same clip. This is just the sort of clip in which the five examples above turned up.

**What happens.** [`fastPair`](src/recording/meteor_filter.cpp) requires consecutive **source** frames. Three places on consecutive **sums** can fail that test. If the only record of the find is an ordinary trace in a clip that otherwise passes the checks, **Only keep meteors** can remove the video. A clip with no detector patches takes a different route. The filter currently returns **Review** and keeps it, but [`traceStreaks`](src/recording/streak_trace.cpp) returns without looking for a path.

**How to reproduce it.** Reproduced the filter decision with temporary 30-frame Mono8 SER files and constructed event records. One stationary automatic trigger had three compact patches at (800, 400). A separate trace went from (100, 100) to (115, 100) to (130, 100) at 1/30 s intervals. Only the source rate and hence the source frame spacing of the same motion changed.

| Source rate | Trace frame indices | [`reviewMeteorClip`](src/recording/meteor_filter.cpp) |
| ---: | --- | --- |
| 30 fps | 10, 11, 12 | Likely meteor |
| 60 fps | 10, 12, 14 | Reject — No fast motion found |
| 120 fps | 10, 14, 18 | Reject — No fast motion found |

All three decisions used metadata alone. [The writer](src/recording/event_writer.cpp) removes the video on **Reject**. The test stopped at the decision. A new trigger kind may instead cause **Review**. This test shows why relying on the old trace alone is unsafe.

**Fix.** Save each place with its first and last source frame, measured time interval, position and score. Pass those measurements to the writer independently of detector patches. A validated fast path across three contiguous groups is a reason to keep the video even if no individual frame can be traced. Keep the existing consecutive-frame rule for ordinary detections. If the new path cannot be checked, keep the video for review. Test both a find alone and a mixed clip through writing, filtering and reopening the report. Never attribute a sum's σ to one frame.

#### 2. Count one moving light once before applying the pause

**When it happens.** A meteor is visible for six or more searched pictures. Several examples above last that long.

**What happens.** Four overlapping triples can trip the proposed pause on a single meteor. Joining their requests to one clip would still leave the count wrong. Four genuinely distinct finds also do not identify clouds or an aircraft.

**How to reproduce it.** From the design. Move a bright line 15 pixels per picture for six pictures. Pictures 1–3, 2–4, 3–5 and 4–6 all qualify. [`saveFaint`](src/capture/event_capture.cpp) compares a lunar find with automatic triggers near one position. It does not merge successive moving triples. Repeat with a second parallel line and with the ordinary detector firing halfway along the first.

**Fix.** Request the clip on the first qualifying triple. Extend the same find when the next triple shares its measurements and follows its motion. Count distinct paths, clip requests and extra videos separately. The test should yield one find, then two with the parallel line, even when both share one video. While requests are paused keep counting distinct paths so the quiet minute can be measured. Say **Too many finds** and record the time and requests withheld. Leave the cause open.

#### 3. Check how much of the clip survives at full rate

**When it happens.** Two of the proposed live acceptance runs already exceed the normal 2048 MiB setting for a full eight-second clip, even with Mono8.

**What happens.** Camera and search counters can both show zero losses while the saved clip starts late and ends early. Adding frames in the search leaves the original video just as large. A delayed request can lose still more history.

**How to reproduce it.** Calculated from [`Session::prepareCaptureBudget`](src/session/session.cpp), [`FrameRingBuffer::push`](src/capture/frame_ring_buffer.cpp) and [`EventCapture::fullReason`](src/capture/event_capture.cpp). With exactly 6,400,000 bytes per frame at 30 fps the ring fits 67 frames (2.20 s between first and last). The clip reaches its byte limit at 130 frames (4.30 s total). At 9,000,000 bytes and 20 fps the figures are 47 frames (2.30 s) and 91 frames (4.50 s). These are budget calculations before any new allocation or delay, not camera measurements.

**Fix.** Include grouping, decision and queue delay in the ring's look-back allowance. Check the actual first and last saved frames around the find, the end reason and writer result. Run once at default memory and once with room for the full clip. Warn when the requested history cannot fit, report a find whose frames have gone and let the extra search give way before normal capture. Repeat with a slow writer and a find across a clip boundary.

#### 4. Count time when a meteor could have been found

**When it happens.** A busy computer skips an occasional frame, or the camera loses one. The design says both that a loss starts the search anew and that a queue skip restarts the three pictures.

**What happens.** If every skip restarts two seconds of sky learning, the search can be unavailable all night while reporting that almost every frame was processed. A low false-find count in that time proves little.

**How to reproduce it.** From the design. At 30 fps omit every 60th frame for a minute. Only 1.67% are missing, below the proposed 2% threshold, yet no uninterrupted run contains 60 frames. Try a queue skip and a source gap separately.

**Fix.** Define which interruptions discard the background. Always break the partial sum and the three-picture sequence at a gap. Preserve a usable background across an isolated queue skip if the measurements support it. Record time spent learning, paused and able to decide separately, using source intervals on replay. In the counting trial report false finds per hour actually searched and how much of the recording that covered. Test a known streak just after recovery and one spanning the gap.

### What was decided after the review of Feature-148 (2 January 2027)

*Written with the AI assistant Claude Code. The four findings were checked against the program and the saved clips. All four are right. The maintainer agreed to take each in its simplest form.*

| Finding | Decision |
| --- | --- |
| 1. A path seen only in added frames | **Taken.** `event.txt` gets the places of each find, each with its first and last frame. One rule is added to `meteor_filter`: a clip with such a find keeps its video. The rule about consecutive frames stays as it is for what the detector saw. The σ of frames added together is never given to one frame. Built with step 3. |
| 2. One moving light counted several times | **Taken, in step 1.** Hits that go on with the same motion are one find. Two lights beside each other are two. In the saved clips, 27 of 37 real lights gave more than three hits, so the pause as it was designed would have begun with most meteors. |
| 3. Short clips with large cameras | **A small part is taken, with step 3.** The history of the frames gets room for the time until the search has decided, as the faint search asks for it today (`setLookBack`). The numbers of the review are right, but they hold for every clip: 6.4 and 9 megapixels leave about two seconds on each side of a meteor with the normal **RAM ceiling**. That is enough for one. Further warnings and tests for slow disks would belong to all clips and not to this search. |
| 4. What a lost frame does | **Taken, in step 1.** After a lost or skipped frame, only the frames added together and the three pictures in a row begin anew. What was learned about the sky stays. Three of the December meteors were found with every sixtieth frame taken away, wherever the gaps were. One number says how long a meteor could have been found, and false finds are counted for each hour of that time. |

**Also decided**

- **The frame rate is not limited.** When frames are added together, the line of the search names the exposure with which the camera would give about 30 frames a second. SeleneWatch changes nothing by itself.
- **The pause is built only if the counted night shows that it is needed.** No saved clip had more than two different finds. If it comes, it says **Too many finds** and does not guess the reason.
- **A test tool counts, not `SeleneWatchCli`.** Step 1 is `FaintStreakSearch` and a mode of `SeleneWatchProbe` that prints the finds of a recording. Nothing in the program changes for the observer.
- **`SearchPace` waits for step 3.** Counting needs only the number of frames that are added together, which is one line.

### What was built and measured in step 1 (2 January 2027)

*Written with the AI assistant Claude Code. Nothing in the program changes for the observer yet.*

**Built:** `FaintStreakSearch` in `src/detection/`, the mode `streak-search` of `SeleneWatchProbe`, and the tests `faint_streaks`. The search follows the design. The saved nights and drawn meteors led to these changes:

| Change | Why |
| --- | --- |
| **Each cell first gets a part of its neighbours** (weights 1 2 1 in both directions). These are the wider lines that the design wanted to try. | The light of a streak is wider than one cell and seldom in the middle of it. Drawn meteors of 20 pixels per frame at 70% of the light were found in two cases of three, instead of one. |
| **The place of a streak is the middle of its lit stretch,** not its highest point. | Along a streak the noise decides where the highest point is. Places jumped, and the step was no longer even. |
| **Of three places, the middle one must lie in the middle,** with more room along the way (up to 2 cells) than across it (0.8). | The place is less exact along the way. The faintest of the December meteors was lost without this. |
| **The sky's light is remembered while it is learned too.** | Right after learning, the search did not know which places had been dark, and a drawn cloud edge passed as a find. |
| **The edge of the picture is searched,** with dark cells outside it. | The two known paths that the trial had missed run along the edge. |
| **The limit is 11 σ.** | See below. |

**All saved clips:** 296 clips, 271 of them from the night of 14–15 December and 25 from 30 December to 2 January. The roof was masked. In 50.9 minutes a meteor could have been found.

| Limit | Known paths | The five unnoticed meteors | Other finds | Of these, false |
| ---: | ---: | ---: | ---: | ---: |
| 10 σ | 65 of 65 | 5 of 5 | 19 | 5, and one that is uncertain |
| **11 σ** | **65 of 65** | **5 of 5** | **14** | **1** |
| 12 σ | 65 of 65 | 5 of 5 | 14 | 1 |
| 13 σ | 65 of 65 | 4 of 5 | 12 | 1 |

**Thirteen more meteors that nobody had noticed** are among these finds, all from the night of the Geminids. Each shows a track in its frames, the detector had none of them on any frame, and none is in another clip.

| Time (UTC) | Clip | Pictures | Pixels per frame | Off the Geminids' direction | Frames that the detector's rule would have at K 4.3 |
| --- | --- | ---: | ---: | ---: | ---: |
| 14 December, 18:36:38 | `20261214-183627-567` | 7 | 4.3 | 0° | 4 |
| 20:38:39 | `20261214-203830-782` | 3 | 10.6 | 3° | 0 |
| 20:39:56 | `20261214-203957-095` | 5 | 9.0 | 5° | 0 |
| 20:40:08 | `20261214-203957-095` | 4 | 4.3 | 5° | 0 |
| 20:53:46 | `20261214-205344-583` | 6 | 5.9 | 3° | 1 |
| 21:47:30 | `20261214-214730-168` | 7 | 7.5 | 2° | 2 |
| 22:29:27 | `20261214-222928-406` | 8 | 5.8 | 0° | 0 |
| 22:34:41 | `20261214-223438-087` | 13 | 9.6 | 1° | 6 |
| 23:48:10 | `20261214-234810-885` | 10 | 11.7 | 23° | 0 |
| 23:58:55 | `20261214-235852-411` | 7 | 6.0 | 2° | 4 |
| 15 December, 00:33:40 | `20261215-003341-793` | 12 | 13.9 | 2° | 8 |
| 00:50:48 | `20261215-005041-996` | 6 | 13.3 | 66° | 0 |
| 03:30:23 | `20261215-033022-441` | 3 | 16.6 | 40° | 0 |

Ten of them are almost certainly Geminids. The other three came from somewhere else, and the last one is the least certain, with three pictures. That night ran with K 15.3. With K 4.3 the detector would have had six of the thirteen, one of them on a single frame, and never the other seven.

**The false find** at 11 σ is flickering light at the edge of a roof. Between 10 and 11 σ there are five more finds: one at the same edge, one in a glow beside the mask, two of which nothing can be seen, and one with a short faint track at the edge of the picture, which may be a meteor. In 17 minutes of pure drawn noise the strongest find had 8.0 σ. So lights near the ground decide the limit, not the noise, and 11 σ costs nothing against 12.

**How faint,** with the same three meteors of 2 January as in the design:

| Meteor | Brightness | Trial at 12 σ, clear sky and clouds | Now at 11 σ |
| --- | ---: | ---: | ---: |
| Fast, 15 pixels per frame | 50% | 74% and 62% | 99% and 85% |
| | 40% | 50% and 34% | 84% and 57% |
| Slow, 4.4 pixels per frame | 50% | 12% and 15% | 55% and 52% |
| Brighter, 11 pixels per frame | 30% | 99% and 96% | 100% and 100% |

**The time is that of the design:** for 1.2 megapixels 1.5 ms on one core and 0.7 on several, for 6.4 megapixels 8.5 and 2.9, for 9 megapixels 12 and 4.3. Cells of 3 × 3 need about half of it. On these clips they missed four of the 65 known paths.

**Is a recording of one or two hours still needed?** Not before step 3. A clip is saved because of one light, and everything else in it happened at a time that nobody chose. So its other finds are as frequent as on any part of the night. One false find in 51 minutes is few, but it is only one: by chance alone, the true number could be as high as about five or six in an hour. Long hours under clouds are missing as well. An experimental search that is off at first may begin with that, and its first nights count the rest. A long recording stays welcome, because every later change could be tried on it again.

**How to count with it:** `SeleneWatchProbe streak-search --mask "x,y,w,h;..." RECORDING...` prints each find with its time, frames, places, speed and σ, and the finds for each hour that was searched.

### What was built in step 3 (2 January 2027)

*Written with the AI assistant Claude Code.*

**What the observer gets.** **Fast sky events** has the box **Faint meteors (experimental)**. It is off at first. With it, every frame is also searched for a light that is too faint for the detector and moves on evenly. Each find gets a clip, is an event in the group **Moving** and has its path, speed and pictures. The report has a section **Faint meteors**, and `faint_meteors.txt` lists all finds. `SeleneWatchCli scan --watch sky --faint-search` does the same with recordings. How to use it is in the [MANUAL](MANUAL.md#faint-meteors-experimental).

| Part | How it is built |
| --- | --- |
| A thread that never makes the camera wait | [`SearchThread`](src/session/search_thread.h). The faint search of the Flashes watch uses it now too, so there is one such part and not two. |
| Fitting to the camera | `StreakPace` in [`faint_meteor_watch`](src/session/faint_meteor_watch.h), called `SearchPace` in the design. It measures the frame rate over half a second and then every ten seconds, and chooses how many frames are added together. It chooses again only when the number of searched pictures leaves 24 to 52 a second. With fewer than 15 frames a second nothing is searched, and the line says so. |
| Fitting to the computer | When the search needs more than 80% of the time, its cells grow from 2 × 2 to 3 × 3 pixels for the rest of the watch. Frames that still do not fit are left out by this search only, and counted. |
| A clip for each find | A trigger of its own kind, `streak`, placed on the first frame of the light. It is asked for at the third picture and brought up to date while the light goes on. If a clip is open, the find joins it. |
| The history of the frames | `setLookBack` gets the longer time of the two searches, as decided for finding 3. |
| **Only keep meteors** | A clip with such a find keeps its video, as decided for finding 1. |
| `event.txt` | `streak_place:` lines: each picture with its first and last frame, its place and its σ. The σ is that of the whole picture. It is never given to one of its frames. |
| Pictures | The overview marks where the light was first and last seen. Where the detector's own path of the same light is marked already, no second mark is drawn. The difference picture shows the brightest that each pixel was while the light passed, less the frames around it, and is scaled to the light and not to a hot pixel elsewhere. |
| Memory | The **RAM ceiling** reserves 41 bytes a pixel for the sky instead of 34. |

**What the tests changed.** A flash of lightning, or a longer exposure, brightens the whole picture within one frame, and the search took the edges in it for moving lights of 33 to 50 σ. Now a picture that is much brighter as a whole is not searched, and the three pictures in a row begin anew. What was learned about the sky stays.

**What was checked**

- **The finds are the same as in step 1.** The changed search gave the same 94 finds on the 296 saved clips, with the same places and σ.
- **The whole path of a frame, with real clips.** The scanner went through 25 clips of the nights of 30 December and 1 January. All 16 finds above 11 σ that the counting tool had seen came out. Thirteen belong to events that the detector had as well. Three events were found by this search only.
- **Large cameras, measured in the program** while a clip was being saved, with drawn pictures in 8 bits:

| Picture | Frames a second | Lost by the camera | Left out by the search | Time of the frame path |
| --- | --- | --- | --- | --- |
| 1.2 megapixels | 30 | 0 of 303 | 0 | 1.6 ms |
| 6.4 megapixels | 30 | 0 of 300 | 0 | 7.3 ms |
| 9 megapixels | 20 | 0 of 200 | 0 | 10 ms |

  This is ten seconds each on one fast computer. It is repeated with `SeleneWatchProbe camera-load OUTPUT ASI178 --sky --monitoring`. A slower laptop may have to leave frames out, and then the line says how many.
- **Drawn meteors** at 30, 60 and 120 frames a second, a light that the detector sees too, two meteors in one clip, a long light, missing frames, a busy computer, and a slow sky watch that must not search.

**What was left out**

- **The pause after many finds.** As decided, it waits for a counted night.
- **A limit for the frame rate.** As decided, there is only the line that names an exposure.
- **The star drift.** The search does not take it off when **Compensate for star drift** is on. With a wide lens, a star moves far less in three frames than the smallest step of the search.
- **More warnings about a short history** with very large cameras. They would belong to all clips.

**What is not known yet:** how many false finds a whole night brings, and what clouds, insects and dawn do to it. No night was watched with the live search so far. That is [step 4](#work-plan-2), and the word *experimental* stays until then. See [Field validation](#field-validation).

---

## Feature-149 — A focus meter for the telescope

**Designed and [built on 2 January 2027](#what-was-built-for-feature-149-2-january-2027).** The idea and [the decisions](#decisions-of-the-maintainer-on-feature-149) are the maintainer's. The numbers were [measured on the maintainer's recordings](#what-was-measured-for-feature-149-2-january-2027).

**In short:** in the watches of the Moon and in **Time-lapse**, **Measure** gets a **Focus** tab that only reports. It shows how wide the Moon's edge or a star is now, the smallest width so far, and a graph. The observer turns the focuser and judges. The **Focus** tab of the sky watches (Feature-147) stays exactly as it is.

### How it fits

**1. What the observer gets.** You open **Measure → Focus** in Preview and turn the focuser. Without any choice of yours, SeleneWatch measures the Moon's edge or a star and draws the width as a graph, so that you see where it was smallest.

**2. Where it joins.** In the window only. It reads the newest preview frame in a worker, as **Area** does. `Session`, the detector and the camera know nothing about it.

| Part | New or existing |
| --- | --- |
| Width of the edge of the Moon or a planet | Existing: [`measureLimbWidth`](src/sky/point_spread.h), for the whole picture |
| Finding stars, and the width of one | Existing: [`starsToFocus` and `starsNear`](src/sky/star_focus.h) |
| Is a star on plain sky? | New: one small function in `star_focus` |
| What to measure next, median, best, graph, gaps and marks | New: `FocusMeter` in `src/sky/`, without thread, window or camera |
| The tab with the graph | New: `FocusMeterTab` in `src/ui/` |
| Circles on the edge, mark on the star, clicks in the preview | Existing: `setLimbMarks`, `setStarMark`, `setPointEditing` and `pointClicked` of [`PreviewWidget`](src/ui/preview_widget.h) |

**3. Checks against the project rules**

| Row | Answer |
| --- | --- |
| Evidence | Nothing is saved and no frame is changed. The width is shown in this tab only. It does not enter a report and does not change the width chosen under **Seeing**. |
| Test flashes | A frame with `hasTestFlash` is left out. |
| Time | Only the computer's clock at which a reading came counts. So it works with a live camera, with dated and undated recordings and in a loop. |
| Modes and watches | Preview, in **Flashes**, **Shadows / crossings** and **Time-lapse**. Not in the sky watches, which have their own tab, and not in **Lunar Atlas**, where a click has another meaning. Not in Monitoring, in a running time-lapse or in `SeleneWatchCli`. An ordinary recording and guiding may go on. |
| Place | Places are on the camera. Another part of the Moon's edge can read differently, so a large move of the picture is marked in the graph. |
| Colour | Stars: mono, RGB and raw Bayer, 8 to 16 bits. The edge: mono only, and the tab says so. |
| Frame path, window | The camera never waits. One worker takes the newest frame, and the window never waits for the worker. |
| Memory and disk | One preview frame that exists anyway, and at most three minutes of numbers. Nothing is written. |
| Ending | When Preview ends, the source or the size of the frame changes, Monitoring starts or the tab is left, the readings are forgotten. A late reading is dropped. |
| Settings | None are saved. Exposure, gain and everything else in the camera stay as they are. |
| Output | Nothing in reports. MANUAL: a part in [1.7](MANUAL.md#17-measure). |

The other rows do not apply: there are no flashes, clips, partners or personal data here.

**4. What is left out to keep it simple.** No advice such as "sharper" or "turn back", no exposure set by the program, no enlarged picture of the star, no sound, no width in arcseconds, no box around a part of the edge (the one under **Seeing** is not used), no measurement of the dim earthlit edge, and no motor focuser. The last one could use the same number [later](#later-ideas-for-feature-149).

### Decisions of the maintainer on Feature-149

2 January 2027:

- The **Focus** tab of the sky watches is not changed in any way.
- The new tab reports the present width, the best one and the history. The observer judges.
- It never changes the exposure or any other setting.
- It starts by itself when the tab is opened. It looks for the Moon's edge first, then for a star. The observer can click another star.
- Touching the focuser of a telescope shakes the picture much more than turning a small lens. So a lost star is looked for in the whole picture, and it is enough to report when it may be another one.

### One evening with the focus meter

1. Start Preview in **Flashes**, **Shadows / crossings** or **Time-lapse**, and bring the Moon's edge or a star into the picture.
2. Open **Measure → Focus**. It begins by itself. Green circles show where the edge is measured, or a mark shows the star.
3. Turn the focuser a little, let go, and watch the graph. The line falls while the picture gets sharper.
4. Go on until the line rises again, then turn back to the smallest width.
5. To measure a star instead of the edge, click it. **Moon's edge** goes back.
6. Close **Measure** or choose another tab. Nothing has to be put back.

### What the tab shows

From top to bottom: a headline, a line of details, **Now** and **Best** in large figures, the graph, and the buttons **Moon's edge** and **Start again**. It must be readable from two steps away, like the sky's tab, and in the red night theme too.

| Headline | When | Details |
| --- | --- | --- |
| **Not now** | It cannot be used. | The reason, for example "Start Preview first." |
| **Looking…** | Neither edge nor star is chosen yet. | "For the Moon's edge, then for a star." |
| **Nothing to measure** | A whole round found neither. It goes on trying. | "Click a star, or move the Moon's edge into the picture." If the edge is overexposed: "The Moon's edge is overexposed. Shorten the exposure, or click a star." With a colour camera: "The Moon's edge needs a mono camera. Click a star." |
| **Measuring the edge** | The edge gives readings. | "Of the Moon or a planet. Keep the same part of it in the picture." |
| **Measuring a star** | The star gives readings. | If it is overexposed: "The star is overexposed and looks wider than it is. Shorten the exposure." If it is `tiny()`: "Very small: a very sharp star, or a hot pixel." |
| **No reading** | There was none for more than a second. | Edge: overexposed, or "The edge is out of the picture, or too far out of focus." Star: "The star is gone, or too far out of focus. Looking for it…" |
| **No star here** | The observer clicked where there is none. | "Click the middle of a star. Far out of focus it cannot be measured." What was measured before goes on. |

**The graph** shows the last three minutes:

- a small dot for each reading, and a line for the median of the last 2.5 seconds;
- a thin line at **Best**, and a shaded band from there to 20% above it, explained in one line below: "Inside the band, a difference means little: the air alone does that.";
- a gap where there was no reading;
- a thin upright line with a short word where the comparison changes: **other star**, **picture moved** or **camera changed**.

The scale begins at 0.7 times the best width and ends at the largest reading shown, at least at twice the best. Numbers stand at the ends and at the best line. "px" means pixels of the frame.

### How the focus meter measures

Constants have a name and a comment in the code. The reasons for the numbers are in [the measurements](#what-was-measured-for-feature-149-2-january-2027). Those marked "chosen" were not measured and may be changed if a test shows a better one.

**1. Choosing by itself.** It happens when the tab opens, and after **Start again**.

1. Mono frames only: measure the edge in up to five frames. Three widths are enough (chosen): the edge is taken.
2. Otherwise search one frame with `starsToFocus` and an empty mask. Leave out those that are `tiny()` first: they may be hot pixels and say nothing about the sky. If more than half of the others are on plain sky (see 2.), take the clearest of these. It is chosen when it is found again at its place in the next frame.
3. Otherwise show **Nothing to measure**, wait a second (chosen) and begin again.

What was chosen stays. The meter never goes from the edge to a star or back by itself, because the two widths cannot be compared. Only a click, **Moon's edge** and **Start again** do that.

**2. Plain sky.** Small bright craters look like stars to the search, so the ground around a star must show nothing but noise. Take the ring from 22 to 44 pixels around it, in means of 4 × 4 pixels, at least 20 of them. Their spread is half the distance from the 16th to the 84th percentile. The noise of one pixel is 0.886 times the mean difference of neighbours, at least 0.3 units. Plain sky has a spread of at most twice a quarter of this noise. For raw Bayer frames take neighbours of the same colour, two pixels apart. A star that the observer clicks needs no such check.

**3. The edge.** Each reading is `measureLimbWidth(frame)` for the whole picture. It looks for the edge anew each time, so nothing has to be followed. The places it used are the green circles.

**4. The star.**

- Each reading takes `starsNear(frame, place, kFocusReach)`. It is the nearest one whose light is 0.35 to 3 times the star's usual light, as in `FocusGuide`. An overexposed star may have any light. A `tiny()` one is taken only if the star was `tiny()` before, because a hot pixel stays where it is when the picture shakes.
- **A star wider than 16 blocks gives no reading.** Far out of focus a star becomes a ring, and the measured width is then wrong and can be too small.
- After three frames without it (chosen), every further frame is searched as a whole with `starsToFocus`. A star of like light is taken at once. After three seconds without one (chosen), the star that step 1 would choose is taken, and the graph gets the mark **other star**.
- A click takes the nearest star within the reach that `pointClicked` gives, at least 6 pixels. If a star was measured before, the graph goes on, with the mark **other star** when it is another one.

**5. Now and Best.**

- **Now** is the median of the readings of the last 2.5 seconds: at least three, over at least two seconds.
- **Best** is the smallest **Now** since the start.
- After more than a second without a reading, the median begins anew.
- From the edge to a star or back, everything begins anew. So it does after **Start again** and when the size of the frame changes.

**6. Marks.**

- **picture moved**, for the edge only: the middle of the places used, as a median over the same 2.5 seconds, is more than an eighth of the picture's short side away from where it was at the last mark or at the start.
- **camera changed**: frames were `settling`, and there were readings before. Those frames are left out. The star's usual light is learned anew.
- A mark changes nothing else. **Best** stays, and the observer judges.

**7. Pace.** One worker, always with the newest frame. A reading begins at least 100 ms after the one before (chosen).

### Where the code of the focus meter goes

| File | What |
| --- | --- |
| `src/sky/star_focus.h/.cpp` | Add `onPlainSky(frame, star)`. Nothing else changes there. |
| `src/sky/focus_meter.h/.cpp` | New: class `FocusMeter`. The owner asks `work()` (nothing, edge, star search, star near a place), does it in the worker and brings the answer with its time. `view()` gives all that the tab shows. Built like [`FocusGuide`](src/sky/focus_guide.h), so that every rule is tested without a window. |
| `src/ui/focus_meter_tab.h/.cpp` | New: the tab and its graph. It only shows a state and says which button was pressed, like `FocusTab`. |
| `src/ui/measure_panel.h/.cpp` | A fourth tab, also named **Focus**. At most one of the two is visible. |
| `src/ui/mainwindow_focus.cpp` | When it may be used, the worker, the marks in the preview, the clicks. If this file gets hard to read, put the new part into `mainwindow_focus_meter.cpp`. |
| `CMakeLists.txt`, `tests/` | The files, and a new test `focus_meter`. |

**Not to be changed:** `focus_guide`, `focus_run`, `focus_tab`, `measureLimbWidth`, `starsNear` and `starsToFocus`, and the behaviour of the sky's tab. The existing tests in `tests/focus_ui_tests.cpp` and `tests/star_focus_tests.cpp` must pass as they are.

**Traps**

- **The window must not wait.** A future of `std::async` waits in its destructor. With 26 megapixels a search takes more than a second. Keep the job until it is ready and mark it as stale, as `FocusRun` does.
- **The two places count differently.** `StarWidth::place` has the middle of the first pixel at 0.5, `FrameWidth::places` at 0. `PreviewWidget` draws each correctly. Do not mix them.
- **Shared marks.** `updateLimbMarks` clears the circles on every tab except **Seeing**, and `showStarMark` serves the sky's tab and the occultation too. Each needs one owner at a time, and no mark may stay behind when the tab is left.
- **Shared clicks.** `updateLensFocus` sets `setPointEditing`. Both tabs must go through one place that decides it, and the sky's handler of `pointClicked` must not answer for the new tab.
- **When it cannot be used:** no Preview or no frame yet, the recording has ended, another mode than Preview or a change of mode under way, the preview shows a saved time-lapse or an atlas picture, a star-field setup or mount window is open, the helper for the planet's exposures is open, or the window of the occultation is open. `lensFocusProblem` has the texts for most of these. An ordinary recording, a planned one and **Measure noise level** are no reasons here.
- **Seeing may measure at the same time.** Its run goes on when the tab is changed. Neither may take the other's result.
- **Headers and structs need a comment,** and folders depend on each other in one direction only: the test `dependency_rules` checks both.

### Tests for the focus meter

**`focus_meter`, without a window:**

1. Three widths in five frames choose the edge. Two do not, and a star search follows. Colour frames go to the star search at once.
2. Half of the stars, or fewer, on plain sky: none is taken. More than half: the clearest of these. Hot pixels among them change nothing.
3. A star that is not there in the second frame is not chosen.
4. It never changes between edge and star by itself, also when the edge is gone for a minute.
5. A star 30 pixels away is followed. One 300 pixels away is found in the whole picture. One of like light comes without a mark, another one only after three seconds and with a mark.
6. A star wider than 16 blocks gives no reading and no **Best**.
7. One wrong, very small reading does not become **Best**. Neither do the first two seconds.
8. A gap of more than a second begins the median anew, and the graph has a gap.
9. Each of the three marks comes once, and **Best** stays. A small wander of the edge's places gives none.
10. Three minutes of readings stay, older ones go.

**`star_focus`:** `onPlainSky` on drawn sky with noise, with 8 and 16 bits, on a black background without noise, in raw Bayer, near the border of the picture, and on drawn uneven ground.

**`focus_ui`, in the real window:**

1. The new tab is there in **Flashes**, **Shadows / crossings** and **Time-lapse**, and not in the sky watches or **Lunar Atlas**. Never are both there.
2. It starts by itself when it is opened, with a drawn disk and with drawn stars.
3. The camera gets no request at all while it is open. Compare the controls and the requests of the pretended camera before and after.
4. A click takes another star, **Moon's edge** goes back, and **Start again** clears the graph.
5. After closing **Measure**, after another tab, after another watch and after the start of Monitoring: no mark is left in the preview, and a click there does what it did before.
6. Changing the size of the frame begins anew.
7. Closing the window during a slow search does not wait for it.

Then run the whole `ctest` in the main folder, and say in the commit what was skipped.

**By hand,** if the local files are there (`test_data/` is not in the repository): open `copernicus.ser` in **Flashes** and start Preview. The edge gives about 5.5 px. `Mars_222831.avi` gives about 11 px. Save a picture of the tab for the MANUAL with the environment variable that `focus_ui` has for the sky's tab.

### Documents for the focus meter

- **MANUAL 1.7:** a part **Focusing a telescope** after [Focus](MANUAL.md#focus), with the steps above, the table of words, a labelled picture and what was measured. Say that differences under about 20% mean little, that the same part of the edge must stay in view, and that **Best** is the best of the places tried. Correct the first paragraph of 1.7, which says that only the sky watches have a third tab.
- **DEVELOPER.md:** a paragraph after "Focusing a wide lens", and the new test.
- **AGENTS.md:** the row "Focusing a wide lens" of the table under **What to read** names the new files. The decision is already there.
- **README.md** only if it names the sky's **Focus** tab in a list of functions, and `ReleaseNotes.md` in the draft for 2027.01-01.
- **This section:** add "What was built", with every place where the code differs from the design, and why. Change the row in the table at the top.

Commit in steps that each build and pass: first `onPlainSky` and `FocusMeter` with their tests, then the tab and the window, then the documents.

### What was measured for Feature-149 (2 January 2027)

Small programs outside the repository called the existing functions on the maintainer's recordings, which were only read. "Added blur" was calculated, a Gaussian of 1, 2 or 3 pixels. **Nobody turned a focuser in any of them,** and none shows a real star through a telescope.

**The edge**

| Question | Result |
| --- | --- |
| How often is there a width? | In 99 of 229 old recordings, 88 of them of the Moon. Nearly all others show too little clean edge. |
| Saved clips of flash watches | None in those looked at: the bright edge is overexposed, or not in the picture. |
| Added blur, restless air | 7.41 px became 7.99, 9.29 with 1 and 2 pixels of blur. |
| Added blur, calm air | 4.93 px became 5.74, 7.23. |
| Largest width with a reading | About 12 to 16 px. |
| Medians of 2.5 s at the same focus, 44 in four recordings | 64% are within 10% of the smallest, 77% within 15% and 98% within 20%. The largest was 26% above it. |
| How far the middle of the places wanders meanwhile | At most 0.042 of the short side. |
| Another part of the same picture | 7.4 to 10.6 px in one recording, 4.1 to 6.7 px in another. |
| Planets | Mars 10.8 px, and 12.9 with 3 pixels of blur. Saturn 9.6 to 12.6. Jupiter mostly gives no reading. |
| Time for one frame, one thread | 25 to 170 ms for 1.2 to 1.3 megapixels, 270 ms for 9 and 680 ms for 26. |

So the band is 20% wide. An earlier estimate in the discussion was 10%. It did not take into account that **Best** is the smallest of many readings.

**Stars**

| Question | Result |
| --- | --- |
| Moons of Jupiter as stand-ins | Medians of 2.5 s of 4.97 to 5.34 px in one recording, 5.47 to 6.30 and 7.60 to 10.73 px in two others. |
| Drawn stars out of focus, with a width of at most 16 px as the limit | The width follows the blur up to a disk of 15 to 20 pixels. Beyond it there was no reading, except for one faint star whose ring of 30 pixels read as 14.6 px. |
| The same without this limit | Rings of 45 to 60 pixels read as 15 to 21 px. |
| Small craters taken for stars by the search | 59 spots in 13 of 40 recordings of the Moon, where no edge could be measured. |
| Which of them lie on plain sky? | 2 of the 59, one of them a sunlit peak in the dark. They are never more than half of the spots in their picture, so no crater is chosen. |
| Real stars on plain sky | All 26 in 7 clips of the night sky, and all 6 moons of Jupiter in 4 recordings. In two of these clips a hot pixel would have spoiled the count. That is why `tiny()` spots are left out first. |
| Time for the whole picture | 17 to 79 ms up to 1.2 megapixels, 0.4 s for 9 and 1.1 s for 26. Near a known place: 1 ms. |

### What was built for Feature-149 (2 January 2027)

In Preview, **Measure → Focus** starts by itself in **Flashes**, **Shadows / crossings** and **Time-lapse**. It reports the widths in native pixels. The two Focus tabs share the preview and only one is offered at a time. The camera, Session, evidence, CLI and saved settings are unchanged. The sky's guide, run, tab and measurement functions are unchanged. [Focusing a telescope](MANUAL.md#focusing-a-telescope) shows the window.

1. [`onPlainSky`](src/sky/star_focus.cpp) checks the scatter of the 4 × 4 means against the noise between neighbours of the same colour. [`FocusMeter`](src/sky/focus_meter.cpp) chooses the edge or a confirmed star, handles a shake or a click, and keeps the readings, medians, Best, gaps and three kinds of marks. Its tests use a clock supplied by the test.
2. [`FocusMeterTab`](src/ui/focus_meter_tab.cpp) shows the readings. The window gives one worker the newest eligible frame and drops stale answers. Test flashes and settling frames never supply a width. **Seeing** can finish its own measurement while the meter runs. An ordinary recording can go on.
3. The manual, developer guide, working instructions, README and draft release notes describe the separate jobs of the two Focus tabs.

**Implementation choices and differences from the design**

- The window code uses the separate [`mainwindow_focus_meter.cpp`](src/ui/mainwindow_focus_meter.cpp) allowed in the plan to keep camera control out of the meter. Small changes in `mainwindow.h/.cpp`, `mainwindow_measure.cpp` and `mainwindow_occultation.cpp` put the run, frame changes and the shared marks where the window already handles them. A change of watch leaves the telescope tab for **Area** so that even a switch between the two Moon watches releases preview clicks.
- A packaged task on the Qt thread pool owns the frame and no window object. The window polls its future, retains a stale job until it is ready, and can itself close without joining it. This also covers closing the whole window during a slow search. A 100 ms timer keeps time when frames stop coming. The minimum interval applies to starts, so a busy computer or a large frame can give fewer than ten readings a second.
- The first three good edge widths enter the graph together once the edge is chosen. This keeps the original times without showing a width for an edge that may be rejected. For a star the confirming frame supplies the first reading. The confirmation radius is five pixels, as in the lens guide. A click within that distance counts as the same star to allow for small shifts. A missed click shows **No star here** for two seconds while measurements continue.
- On a colour frame **Moon's edge** is disabled. The detail line explains the mono requirement even during the first search. On a normal mono star the detail invites a click on another star. These lines fill cases with no separate wording in the design. Overexposure and very small stars take priority.
- The graph initially spans ten seconds and expands up to the three-minute limit so that the first turns are legible. Before **Best** exists the first dot sets the provisional scale. When labels would overlap, all the upright lines remain and the more recent words take priority. There are no changes to the chosen cutoffs or the 20% band.

**Checks on recordings.** The optional `focus_ui` picture run drove the real window in **Flashes** with isolated settings, using looped Preview so each short recording gave a longer graph. This made the check repeatable without touching the observer's settings. Six samples of **Now** at 4.5-second intervals after the first median gave 6.21–7.23 px on `copernicus.ser` (**Best** 6.05 px), and 10.04–11.36 px on `Mars_222831.avi` (**Best** 10.04 px). The example in the manual is the Mars run. The lunar result was above the approximate 5.5 px in the design.

**Checking the lunar difference.** A separate read-only check called the unchanged `measureLimbWidth` directly on all 153 frames of the same file. All 153 gave widths. The median was 6.53 px, the lower quartile 6.05 px, the 10th percentile 5.60 px and the minimum 5.05 px. The design estimate is near the narrow end of this recording. The tab compares medians over time, so individual narrow frames need not set **Best**. No adjustment was made to the widths or the time window.

**Validation.** `focus_meter` covers the selection rules, lost and replacement stars, the width limit, the median and its gaps, marks and history. `star_focus` checks the plain-sky test. `focus_ui` exercises both tabs in the real window with a pretended camera, including a change of frame size, clicks, a simultaneous Seeing run, ordinary recording, Monitoring and closing with a worker held busy. The telescope tests compare the camera's calls and control values before and after focusing. The previous lens tests still pass. The dark and red night views were checked from pictures of the tab.

The first full regression found missing help on the two buttons. After adding it, the Release build and all 65 CTest suites passed. The visible desktop test and all five group watches passed in the first run. All 16 desktop screenshots were inspected. No suite was left out. The 37 conditional cases skipped within suites are listed by reason in the window commit `0b9364e`. The real focuser and colour checks below remain open.

### Review of the implementation of Feature-149 (2 January 2027)

*Claude Code reviewed commits `13d8170` to `25d2864` against the design above, which it had written itself. Findings 3 and 4 are errors of the design, not of the implementation. Nothing in the program was changed.*

**The implementation follows the design and is well made.** The sky's tab, its guide and the measuring functions are untouched, the camera gets no request, the window never waits for the worker, and no mark stays behind in the preview. The differences named above are sensible. Before the first evening at the telescope, five small changes are worth making. All five were tried together on a copy outside the repository, and they work.

#### What the observer reads

**1. The headline changes every second when there is nothing to measure**

- **When it happens.** With a mono camera, whenever neither edge nor star is found: the edge is overexposed, out of the picture or far out of focus. This is common at the start.
- **What happens.** **Nothing to measure**, with the advice what to do, gives way to **Looking…** about a second later, then comes back, and so on. The advice is there only half of the time.
- **How to reproduce it.** Reproduced with the real `FocusMeter` on recordings. In all 21 without an edge or a star the headline changed 17 to 21 times in 16 to 20 seconds. The cause is `view_.nothing = false` after each look for the edge ([focus_meter.cpp](src/sky/focus_meter.cpp)).
- **Fix.** Keep **Nothing to measure** until an edge or a star is chosen. Begin anew with "overexposed" at the first look of each round, which today depends on the same flag. On the copy the headline changed once in a minute.

**2. "picture moved" appears although the telescope stands still**

- **When it happens.** In the first seconds and after every gap, most often when little of the edge can be measured.
- **What happens.** The design compares the middle of the places as a median over 2.5 seconds. The program compares from the first reading on, when the median is only one or two readings. One unusual frame then sets the mark, and the next ones set a second. The observer believes that the comparison has changed.
- **How to reproduce it.** 24 recordings of the edge: 12 marks in 7 of them. With complete windows only, 7 marks in 3. In the smallest test, one reading elsewhere and then 20 at the same place give two marks.
- **Fix.** Set and compare the place only when **Now** exists. The marks that remain come from circles that really jump to another part of the edge, as the MANUAL says.

**3. The band of 20% is too narrow for medians of 2.5 seconds** (error of the design)

- **When it happens.** In restless air, without touching the focuser.
- **What happens.** The line leaves the band often, and the observer takes this for a change of focus. The design measured 44 separate medians in four recordings. The meter makes a new median with every reading, so **Best** gets lower.
- **How to reproduce it.** Medians as the meter makes them, in 23 recordings with the focus unchanged, compared with the best of their recording:

  | Median over | Within 10% | Within 20% | Within 30% |
  | --- | ---: | ---: | ---: |
  | 2.5 s, as built | 53% | 84% | 96% |
  | 4 s | 62% | 93% | 99% |
  | 5 s | 68% | 96% | 100% |

- **Fix.** Take the median over 5 seconds, of readings that span at least four. The band stays at 20%, so that a real error of focus still leaves it. The dots show a turn at once as before, the line follows about two seconds later than now. Put these numbers into the tooltip, the MANUAL and the design. The other way, a band of 30%, would hide focus errors that the recordings show clearly.
- **It also solves another case.** When a reading takes between 0.83 and 1 second, **Now** and **Best** never appear today: three readings span less than two seconds, and four do not fit into 2.5. One frame of 26 megapixels takes 0.7 s on the maintainer's computer, so a slower one gets there. Reproduced with readings every 850, 900 and 990 ms: no value in 100 readings. With 5 seconds there is one.

#### Finding a star

**4. The limit for plain sky is too strict beside a bright planet** (error of the design)

- **When it happens.** A star or a moon near Jupiter or another bright light.
- **What happens.** The meter says **Nothing to measure** although the moon is clearly there, and takes it only after several tries. In one recording this took 8 seconds.
- **How to reproduce it.** The design had looked at one frame of each recording. In 40 frames of each, moons of Jupiter of 30 December 2013 had a spread of 1.5 to 2.1 times the noise. The limit is 2.
- **Fix.** A limit of 2.5 in `onPlainSky`. Real moons were then chosen in 118 of 280 frames instead of 45. In the others there is none or it stands too close to the planet. In 1040 frames of 26 recordings of the Moon and Mars without a measurable edge, a crater would be chosen in 4, with both limits.

**5. A lost star can be exchanged for a brighter one without a mark**

- **When it happens.** You measure a faint star, touch the focuser, and the star is lost. A bright, overexposed star is in the picture too.
- **What happens.** The meter goes on with the bright star at once, without waiting three seconds and without **other star**. Its width is too large, because it is overexposed.
- **How to reproduce it.** Reproduced with `FocusMeter`: a star of light 1 is lost, then it and an overexposed one of light 50 are in the picture. The meter takes the second. `alike` accepts every overexposed star.
- **Fix.** An overexposed star shows at least as much light as is measured. So it may be fainter than expected by any amount, but not more than three times as bright. On the copy the right star was found again.

#### Could be simpler

**6. A change between Flashes and Shadows / crossings closes the tab.** The window goes to **Area**, while a change to **Time-lapse** keeps the meter and begins anew. The meter begins anew at every change of the workspace anyway. Without the extra lines in `onWatchRequested` all three would behave alike. Nothing is wrong today, so this is only a proposal.

#### Not worth a change

- **A star that was very wide for more than three seconds** and then disappears is replaced after less than a second, not after three. The graph marks it, and so far out of focus there is hardly another star to take.
- **No memory left** for a search reads as **Nothing to measure**. The program keeps a reserve for such work, so this should not happen.
- **A crater chosen by mistake:** in 21 recordings of up to 20 seconds without an edge the meter itself never took one.

#### What was checked, and what not

Read: all changes of the three commits. Run: the Release build and all 65 test suites, passed. The real `FocusMeter` ran over about 50 of the maintainer's recordings with the pace of the window. They were only read. The tab was looked at in the dark and the red theme. Not repeated: the desktop test and the group watches, which the implementation reports as passed. Not possible here: a real focuser, a real star through a telescope, and a live camera under load.

**Order of work:** all in one step, with a test for each of 1, 2, 4 and 5 and new expected times for 3. Then the MANUAL.

### Still open for Feature-149

- **Real focusing.** One or two minutes of recording while the focuser is turned slowly through the focus and back, once on the Moon's edge and once on a star. Does the smallest width lie where the picture looks best, is the star found again after a touch, and is the graph fast enough?
- **Raw Bayer and RGB** were not measured on real stars through a telescope.

### Later ideas for Feature-149

Not part of this work: a motor focuser through ASCOM that uses the same number, the width in arcseconds, and a box around a part of the edge.

## Ideas not yet proposed

Work that earlier features set aside. None is designed yet; each would become a numbered feature when the observer asks for it or the data shows the need.

| Idea | Raised in | Waiting for |
| --- | --- | --- |
| Watch the Moon's flashes and shadows at the same time | Feature-31 | The observer's decision ("not yet") |
| Start a session by itself: at dusk, or when the Moon rises above an altitude | Feature-32 (**Watch from dusk to dawn** removed) | The observer's interest; it would extend **Ends** |
| Binning above 1 for colour cameras (ZWO, Player One) and for QHY | Feature-10, Feature-16 | Hardware checks of the Bayer cell and the binned data |
| A GPS time reference | Feature-10, Feature-14, [Feature-144](#how-the-time-is-made-accurate) | A camera or receiver with GPS |
| One machine-readable clip record beside `event.txt` | [Project description](PROJECT_DESCRIPTION.md), open decisions | A decision on the format |
| Predicted ISS and satellite transits, and a transit tracker | Feature-13, Feature-5 | Review of a recorded transit before designing tracking |
| Leave out a fresh detector's first seconds when Monitoring starts without a Preview before it (on a recording, Feature-48's runs saved a clip in the first second) | Feature-48 | Whether it happens at the telescope, where Monitoring follows Preview |
| Time-lapse: automatic PNG copies of stacks (local de-warping is now Feature-96) | Feature-18 | — |
| More camera families | Project description, stage 12 | An observer with the hardware |
| Sounds or Windows notifications for a highlight of Watch together, and the tasks of the station on the phone's status page | [Feature-98](implemented%20features.md#feature-98--what-this-station-is-doing) | The observer's interest |
| The Python client on PyPI, and a search for faint spots in Python | [Feature-101](implemented%20features.md#feature-101--a-python-client-for-group-watches) | A first user |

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
| Mount outdoors | Features 129 and 143 | **Go to…** with a real mount, a hand on the switch: first **Test plate solving…** with 3, 5 and 10 seconds, then a short run, then the Moon and a planet. Does the mount take the Sync, does **STOP** stop it at once, is the warning about the side of the pier right, and is Jupiter's glare a problem for the solver? Until then the button is switched off in releases. |
| Mount indoors | Feature-124, Feature-125 | Practise an alignment by hand in the window, also with the EQMOD simulator and with an error above 5°. |
| Mount, outdoors | Feature-78, Feature-82 | A live EQMOD run: check the driver's flip prediction against a planned view, the home check with the pole hidden on the obstruction map, the drift-aware home reading after waiting several minutes at home, and the new diagnostics for a site mismatch or a mount away from home. |
| Indoors | Feature-94 | Open an exported AVI in the flash programs observers use (ALFI, LunarScan): size, orientation, frame count, and which **Grey format** each needs. Export a raw colour recording from a real camera and check its colours. |
| Moon, earthshine (multi-site) | Feature-93, Feature-98, Feature-101 | Run a real multi-site **Watch lunar flashes together (experimental)** session across separate telescopes: check host/invite/approval flow (over LAN, VPN, tunnel or forwarded port), instant solved reports with **Determine Lunar Coordinates** locked, collab_cache/ scratch holds and 4-guard recovery checks on real earthshine, and Host/Client offline reports. Compare **My Station** with what each station really did. If somebody takes part with the Python client, note what they missed. |
| Moon, earthshine | Feature-93 (pre-solve) | Test **Determine Lunar Coordinates** (live **Overlay** + **Local only** / **Local -> SkySolver fallback**) on live earthshine in Preview and Monitoring, confirming drift/libration tracking and clean fallback to post-clip solving if stabilization breaks. |
| Laptop | Feature-23, Feature-28 | Check the main window and Measure at 125% scaling on the observing laptop. Verify that box labels are readable. |
| Moon, earthshine | Feature-73 | Measure the unsaturated lit limb, then trace the earthshine at observing exposure. Compare the readings with the recorded frames and check the width in the flash report. |
| Moon, earthshine | Feature-5 | Auto-stretch shows earthshine detail on a 16-bit recording. |
| Moon, earthshine | Feature-8, Feature-50 | Check guiding drift against `guiding.txt` and the mount's actual movement. If the lock score decays, check whether the template refresh preserves the measured drift. |
| Moon, any phase | Feature-10 | An hour on the Moon with each camera: frame rate, drops, detector cost, candidates and write rate. |
| Moon, dark side lit by the Earth | Feature-100, Feature-104, Feature-112, Feature-113, Feature-114, Feature-115, Feature-126 | A whole Flashes watch with **Faint search (experimental)** and **Stabilize detection against drift/shake** on: how many false finds in an hour, how many frames were skipped, how many clips were saved, and whether the camera lost frames (all are in the report). Also how much disk the clips took, now that their number has no limit, and in a group how many false finds the partners had to check. |
| Moon, sunlit | Feature-99 | The report of a Moon time-lapse from another night and telescope, best with the whole disk in the picture and the Moon low at one end: does the measured change fit the calculated one, and does the scale fit the optics? |
| Moon, sunlit | Feature-85 | A whole **Shadows / crossings** watch with **Enhanced shadow detection** and **Filter out lunar edge artifacts** on: how many false triggers in an hour, and whether a predicted ISS or satellite crossing is found. |
| Moon, sunlit | Feature-96 | A Moon time-lapse with **Multi-point alignment in each burst** on and, if the disk allows, **Also save raw SER bursts**: rebuild it with one shift per frame and compare. Then decide whether tiles are on by default for the Moon. Try exclusion zones and points placed by hand on a creeping shadow. |
| Moon, any phase | Feature-40 | Guided lunar run with rough polar alignment and real Dec backlash: verify drift compensation, backlash take-up, and no false fruitless stops. |
| Night sky | Feature-148 | A whole night with **Faint meteors (experimental)** on, best with many meteors. From the section **Faint meteors** of the report and `faint_meteors.txt`: how many false finds in an hour, under a clear sky, under clouds and at dawn, and how many frames were left out? Is there a meteor in **Moving** that only this search found? If clouds or insects bring many finds, build the pause. |
| Night sky | Feature-147 | Used once, on 1 January 2027. Again with the fixed exposure and the new search: focus the 8 mm lens with **Measure → Focus**, from well out of focus. Does **Find a star** take a real star, does the exposure stay, do the words follow the hand fast enough, does the camera move less than 40 pixels when the lens is turned and tightened, and is the exposure back afterwards? Then look at the stars in the corners. Also once with a raw colour camera. |
| Moon / star | Feature-149 | A recording of one or two minutes while the focuser is turned slowly through the focus and back, on the Moon's edge and on a star. [What to look at](#still-open-for-feature-149). |
| Night sky | Feature-80 | Use **Only keep meteors** on independent nights with different lenses, frame rates and image scales. Since 31 December 2026 only likely meteors keep their video, so look for lost ones. In each report, inspect **Filtered clips and reasons** and the kept previews of removed clips for faint continuations, edge crossings and simultaneous meteors. |
| Night sky, fixed tripod | Feature-54 | Record a raw sequence at 400–800 mm on a tripod, with a mono and a raw colour camera. Replay the same span with **Compensate for star drift** off and on (`SeleneWatchProbe star-drift INPUT OUTPUT.json` counts both), count candidates and known trails, and check lock recovery through clouds and at slow-watch exposures. Include a bright masked foreground and compare the saved frame pixels to the source. Synthetic stars on capped-camera dark frames from both cameras already gave 0 false candidates with compensation on. |
| Moon, any phase | Feature-119 | Two evenings with your own agent at the telescope: does it set up **Flashes** and a **Time-lapse** as well as you do, does guiding hold afterwards, and where did it guess or ask? Feature-118 on the same evenings: compare the simulated picture with the real one at another phase than those of 13 and 16 December. |
| Moon / planets | Feature-50 | Live telescope check of **Stabilize detection against drift/shake** on earthshine, sunlit Moon, and planetary targets (with and without guiding Feature Lock), plus Release build and desktop GUI E2E check once live observing finishes. |
