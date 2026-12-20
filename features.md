# SeleneWatch features

Open proposals, ideas not yet proposed, and what remains to check in the field. What is already in the program, with its full design and review history, is in [implemented features.md](implemented%20features.md). When moving completed features to `implemented features.md`, append them in full detail without removing or condensing specifications, review notes, or design decisions.

On 21 November 2026 every feature whose software was complete moved there: Features 5, 8, 9, 10, 12, 13, 14, 16, 17, 18, 22 to 26 and 28 to 31, and Feature-32 once it was built the same day. Feature-33 to Feature-44 followed on 22 November 2026, Feature-45 to Feature-49 on 23 November 2026, Feature-50 on 24 November 2026, and Feature-51 on 25 November 2026. Feature-83 and Feature-82 followed on 17 December 2026, and Feature-86 on 18 December 2026. Their remaining checks at the telescope or on hardware are listed under [Field validation](#field-validation) at the end of this file.

## Contents

| Feature | Focus | Status |
| --- | --- | --- |
| [Feature-27 — Detector tuning, capture status and nightly review](#feature-27--detector-tuning-capture-status-and-nightly-review) | Explain detector feedback, show what is being saved, review a night's coverage and candidates, and validate tuning on earthshine | Item 3 (nightly review) implemented; items 1 and 2 proposed |
| [Feature-66 — Evidence integrity and unambiguous observing state](#feature-66--evidence-integrity-and-unambiguous-observing-state) | Preserve correct times and provenance, keep capture and guiding bounded, and make the window describe the state that is actually running | Approved items implemented |
| [Feature-69 — Earthshine guiding, stabilisation, and glare-edge protection with an overexposed sunlit limb](#feature-69--earthshine-guiding-stabilisation-and-glare-edge-protection-with-an-overexposed-sunlit-limb) | Reliable guiding lock, automatic frame stabilisation, and false-trigger-free glare-boundary masking when the sunlit lunar crescent is heavily overexposed | Proposed |
| [Feature-71 — Guiding on alt-azimuth mounts](#feature-71--guiding-on-alt-azimuth-mounts) | Keep lunar and planetary targets centred on tracking alt-azimuth mounts despite field rotation and changing axis geometry | Draft |
| [Feature-73 — Measure an area: a histogram for a box you draw, and the Moon's phase](#feature-73--measure-an-area-a-histogram-for-a-box-you-draw-and-the-moons-phase) | Read the earthshine, sunlit terrain or sky level on the area that matters, in every mode, without changing what the camera records | Proposed |
| [Feature-76 — Detector follow-up](#feature-76--detector-follow-up) | Validate flashes, test moving shadows and investigate both Sky watches | Flash and shadow comparisons recorded, field checks and Sky work open |
| [Feature-78 — Polar alignment and pointing to the Moon](#feature-78--polar-alignment-and-pointing-to-the-moon) | Solve star fields with ASTAP or Watney, guide physical polar adjustments and find the Moon within the site's limits | Phase 4 in progress. Tracking-aware feedback and the automatic planner and live assistant (Feature-82) available. Physical movement, field trials and Moon pointing open |
| [Feature-85 — Moon / Sun shadows watch: frame-edge artifacts, the weak motion pass and two report fixes](#feature-85--moon--sun-shadows-watch-frame-edge-artifacts-the-weak-motion-pass-and-two-report-fixes) | Stop frame-border and newly exposed strip false triggers, rein in the experimental weak motion pass, and fix the guiding lock statistics in nightly reports | Proposed |
| [Feature-93 — Watch lunar flashes together](#feature-93--watch-lunar-flashes-together) | Share solved candidates, flag independent matches and recover faint signals from other stations' recent frames | Draft |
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

## Feature-66 — Evidence integrity and unambiguous observing state

*Proposed on 8 December 2026 following a full-repository code review of `main` at `4dff118`.*

This feature collects correctness gaps found across the observing pipeline. It does not add a new observing algorithm or a new evidence format. It closes places where a saved file, detector, mount action or control can contradict the frames that were captured or the state shown to the observer.

The review covered source acquisition, frame ownership, capture and recording, detection, auto-tune, guiding, time-lapse, Lunar Atlas, the desktop window, settings, the remote page and the offline CLI. The checks included a clean Debug build and the full CTest suite: 27 of 28 suites completed successfully. `unfilteredLargeDarkeningSkipsPatchesAndKeepsLimbLabels()` exceeded Qt Test's 300-second Debug timeout and exceeded a separate 90-second targeted timeout. That test was in the unfiltered labeling path; the independently reviewed risk below is the uncapped filtered lunar-limb path. Physical cameras, a real ASCOM mount, a real observing night and real Windows GUI E2E were not run. [Evidence rules](PROJECT_DESCRIPTION.md#4-evidence-rules) · [Time model](PROJECT_DESCRIPTION.md#5-time-model) · [Frame ownership](PROJECT_DESCRIPTION.md#frame-ownership)

### 1. Use the correct clock for each job

Live capture and replay currently share code that needs two different time meanings. A live camera frame has host arrival UTC in `timestamp` and a monotonic interval clock in `steadyTimestamp`. A replayed frame has its stored source cadence in `timestamp`; its `steadyTimestamp` measures playback, not source time. A wall-clock correction during live capture can therefore alter ring retention, clip duration, detector learning and stabilization. On replay, a missing absolute capture time can be formatted as if it were a real UTC value.

**Required behaviour**

- Name and preserve an explicit interval-clock choice for each source. Live-camera intervals, ring expiry, clip post-roll and detector persistence use the monotonic time. Replay intervals use the recording's stored times or its documented fallback frame rate.
- No change to the host wall clock may extend or shorten a live ring interval, clip or detector-history interval. A forward or backward system-clock correction must remain only a UTC-quality event in the record.
- Carry `timestampKnown` through triggers, candidates, manual captures and every event summary. Where capture UTC is unknown, journals, reports and UI readouts say **unknown** and use an explicit relative offset when useful.
- An undated SER or AVI must never acquire a plausible but false absolute capture UTC merely because a folder, export or playback began at a particular host time. The host time may be stored separately as `recorded_at_utc`, `written_at_utc` or `exported_at_utc`.
- The same source-frame time feeds a time-lapse SER export, Lunar Atlas solve sidecars and flash-report geometry. A later display or UI action does not replace the frame's source time.
- An exported stack whose FITS input has no `DATE-OBS` remains undated. The SER reader must read back `timestampKnown=false` and preserve the `;undated` meaning.

The affected paths include `FrameRingBuffer`, `EventCapture`, `FlashDetector`, stabilization, `TimelapseSession`, `StackProcessor`, `EventWriter`, `MainWindow`'s Atlas snapshots and `RecordingWriter`. [Core frame](src/core/frame.h) · [Time model](PROJECT_DESCRIPTION.md#5-time-model)

### 2. One authoritative owner for capture-time configuration

A camera's exposure, gain, offset, binning, ROI and sample format describe the evidence in the file. During Preview continuous recording, direct camera edits and the sky exposure follower can currently remain active. A file whose `recording.txt` records the starting configuration can then contain frames from a different configuration. A ROI Apply can also stop and restart an active recording without a new file boundary.

**Required behaviour**

- Monitoring, continuous recording, time-lapse and a pending start all own the camera configuration for their active interval. Their camera controls and automatic followers are either disabled visibly or require an explicit stop/restart acknowledgement.
- One rule decides whether a requested setting is allowed, deferred or rejected. The window does not implement a second rule beside `Session` or a camera panel.
- If an observer intentionally starts a new configuration, the old evidence file is closed first and the new output has a new, complete stream description and session boundary. A single file is never described by one configuration while containing another.
- The status strip says which activity owns the camera, for example **Camera locked by recording** or **Camera available in Preview**. Disabled settings explain which running activity owns them.

`camera_panel` may still offer readbacks while recording; readbacks are not live edits. The rule must cover direct controls, sky follower changes, ROI changes and camera adapter apply paths. [Camera settings](src/ui/cameras/camera_panel.cpp) · [Continuous recording](src/ui/mainwindow.cpp) · [Recording metadata](src/recording/recording_writer.cpp)

### 3. Give asynchronous work a run identity

`Session` source callbacks, clip-writer results and end-of-run reports cross thread boundaries at different times. A new observing run currently has no identity separating a late result from the previous run. A delayed result can update the new run's counters, last clip, failure state or end condition.

**Required behaviour**

- Every observing run has an identity allocated before acquisition starts and retained until all jobs belonging to that run have finished.
- Queued source, candidate, writer, storage and report notifications carry that identity.
- The window applies notifications to the matching run. A late result from an older run remains visible in that run's record, but it cannot reset, end or mark the active run as failed.
- A deliberate Stop and an immediate Start have the same safe separation as a source failure followed by Start.
- The window can identify the active run in its status readout and in the session's plain-text record. A run identity is not a replacement for the clip folder's unique identity.

Tests must hold a writer callback or disk-reserve result until after a second run starts, then prove that only the old run's counters and history receive it.

### 4. Never guide from a stale measurement

Mount pulses are bounded and self-ending, but calibration can continue stepping an old lock observation while the image stream is stalled. The guide thread needs a frame-age rule at the same level as the existing measurement-confidence rule.

**Required behaviour**

- Calibration and normal guiding accept a lock observation only while it is fresh. A camera stall, a too-old sequence number or a missing frame pauses further mount commands.
- The visible guide state changes to a named stale-data state and records the last frame age. The mount is not pulsed again until fresh lock measurements arrive and the observer or the configured recovery rule permits continuation.
- Calibration does not complete a leg or issue its return pulse from reused observations. A lost calibration is reported and may be restarted explicitly.
- Ending a session does not start a new pulse. An already dispatched self-ending pulse is recorded as in-flight and its completion is awaited or explicitly reported before session finalization claims that guiding is stopped.

The test uses the real `Guider` thread with a sequence that stays valid but stops receiving new frames. It verifies that no second calibration pulse is sent from that stale observation.

### 5. Re-arm every detector state

Starting Monitoring or an auto-tune watch must clear or deliberately reconfirm state from the previous run. A continuing wide brightening or darkening currently remains active across re-arm, preventing its first Monitoring frame from becoming a candidate.

**Required behaviour**

- `FlashDetector::rearm()` has one complete reset/reconfirmation contract for compact patches, wide changes, limb motion and detector working history.
- A wide change already active in Preview is either deliberately emitted/reconfirmed as one candidate at Monitoring entry or included in a fresh baseline before a later event. The chosen behaviour is documented and tested.
- Auto-tune watches use the same contract as the live detector. Tuning feedback must not inherit a hidden active state from the Preview detector.
- Resetting a watch, entering Monitoring and changing the reference all produce the same state contract rather than separate partial resets.

### 6. Bound lunar-limb work on the source path

Lunar-edge filtering is useful only if it does not stop acquisition. The unfiltered labeling path has a 32-patch limit; the filtered path can run a full limb fit for every passing patch. The Debug timeout seen during the review is not by itself proof of a Release hang, but the uncapped work is a separate, source-thread risk.

**Required behaviour**

- Give lunar-limb filtering an explicit per-frame work budget in time, pixel count or patch count, including the filtered and unfiltered paths.
- Work beyond the budget is counted as overload or an incomplete filter decision. It is not silently accepted, rejected or left to block the next frame.
- A missed filter decision is recorded with the candidate it can affect. Evidence frames remain unchanged and acquisition continues.
- The budget and measured cost appear in detector diagnostics so an observer can distinguish an overloaded filter from a quiet stream.
- The work-limit tests run a frame with thousands of plausible small patches and prove a finite processing bound. A Release-scale test verifies the target frame rate does not fall merely because the number of patches grows.

The implementation may use bounded batching, early conservative exits or worker handoff. Moving work off the source thread is acceptable only if its result cannot arrive after the frame has disappeared from the bounded ring without an explicit overload record.

### 7. Publish one meaning of a solved lunar geometry

`LocalLunarSolver` can mark a result solved, weak or failed. Acceptance code must not turn a local result that the solver rejected into a solved result for the UI or a saved report.

**Required behaviour**

- Use one shared decision for accepting geometry in Lunar Atlas, flash photometry, flash review pages and any other consumer.
- A result rejected for insufficient confidence or inlier quality is not displayed, saved or exported as **solved**. A clearly labelled tentative result may be shown only if this is an explicit product decision and the same label is saved with its coordinates.
- Saved coordinates include the solver's accepted/weak/failed state, score and inlier information needed to reproduce the decision.
- A test constructs the low-confidence, unambiguous local result currently accepted by one layer and verifies that every consumer gives it the same outcome.

### 8. Complete an evidence record independently of optional review aids

Native event evidence is finalised before baseline, peak and difference images. Failure to make an optional PNG currently can leave a complete SER without a completion marker and without its normal report entry.

**Required behaviour**

- Define the minimum required completion boundary: the raw SER (and other primary evidence), required per-frame sidecar, dropped-frame record and clip metadata.
- Once that boundary is durable, the clip remains saved even if a PNG, GIF, comparison, light-curve page or other derived review aid fails.
- Derived-output failures become explicit warnings on the clip and nightly report. The observer can see what is missing and what can be rebuilt.
- The completion marker records the primary evidence outcome and a list of failed optional outputs; it does not turn optional display work into a failure of the raw observation.
- Disk-full and image-allocation failure tests cover a PNG or GIF failure after the SER has been written.

### 9. Mark test data at the first modified frame

A frame changed by an injected test signal must remain identifiable even if the process terminates before orderly recording finalization. The late test mark cannot exist only in a writer's in-memory observer flag.

**Required behaviour**

- Before or at the first persisted test-marked frame, update the SER header's durable test marker and flush it far enough to survive the same failures that leave a readable partial SER.
- Every partial-recording path preserves both the coarse **TEST DATA** mark and the per-frame test mark.
- The SER reader trusts neither a raw clip nor a continuous recording merely because its final `finish()` did not run.
- A test injects a late blip, calls the same periodic count update used during recording, closes the file without `finish()`, and verifies that a reader still identifies it as test data.

### 10. Do not save a frame without its index record

Sky time-lapse writing can save a PNG and advance the frame count even if `frames.txt` cannot record the frame's index, source UTC, unknown-time state or test mark.

**Required behaviour**

- A time-lapse frame and its minimum index record are one completion decision. A frame that cannot be indexed is not presented as a completed saved frame.
- On sidecar failure, the writer stops or removes the incomplete image according to the same recoverable-output rule. It must not silently keep an unindexed PNG while continuing the session.
- Final `timelapse.txt` accurately counts only frames whose metadata was committed.
- A disk-I/O test fails after PNG creation and proves that the image, index and reported count cannot disagree.

Apply the same rule to other direct-to-disk frame sequences that depend on a sidecar for source time, loss, or test provenance.

### 11. Traverse CLI input trees safely

Recursive batch discovery currently follows directory symlinks and junctions without tracking the canonical directories it has entered. A link to an ancestor can repeat traversal until path or stack limits are reached.

**Required behaviour**

- Resolve and record each canonical directory visited, not only each recording file.
- A cycle is reported as a skipped input with the link and target; traversal continues for the other roots.
- Symlinked recordings are either followed once or reported as unsupported by an explicit option. The behaviour is identical in `inspect`, `scan` and desktop-started batch scans.
- A Windows test uses a directory junction, or an equivalent directory-link fixture when privileges permit, and proves bounded discovery.
- The CLI does not silently scan an output folder through a directory link that would otherwise be excluded.

### 12. Replace silent time-lapse fallbacks with readiness

**Crop around locked feature** can remain checked while no lock region is available. Start then writes full-frame stacks without changing the visible selection.

**Required behaviour**

- A time-lapse start checks output space, end condition, source, lock requirement, crop availability and raw-SER disk estimate together.
- If crop is selected without a valid lock region, Start is blocked with a direct explanation or the observer explicitly selects **Full frame** after seeing the consequence.
- If the lock is lost after the session starts, the running policy is explicit: pause, skip that burst, fall back with a recorded decision, or stop. It never changes crop mode without a session record.
- The start summary remains visible while work is running, including whether crop-to-lock is active.

### 13. Show actual service state, not saved intent

Saved settings can say that the phone page should be enabled while the listener failed to bind. Reopening the status dialog can then show an answering state and QR code for a server that is not running.

**Required behaviour**

- Keep desired remote configuration separate from actual listener state.
- **On** and the QR code appear only while the status server is successfully listening on the advertised local address.
- A bind failure is shown as **Failed**, with retry and the reason. Reopening the dialog preserves that honest state instead of reconstructing success from the saved checkbox.
- Startup, port changes and retries have tests against `RemoteStatusDialog`, not only against the server API.
- Use the same desired/actual distinction for active batch scans and other background jobs shown during close or shutdown.

### 14. Organize the window around workflow and safety

The source controls, workflow choice, Preview/Monitoring state, capture actions, test injection, session end and live diagnostics currently compete in a dense command area. A tidy appearance is not enough; the organization should reduce the chance of starting the wrong activity or missing failed evidence.

**Required behaviour**

- Separate **source**, **watching workflow**, **execution actions**, **session end** and **diagnostics** into labelled groups.
- Keep Preview, Monitoring, continuous recording and time-lapse as distinct concurrent facts. Never reduce them to a single mode label where doing so says that capture is off while a SER is being written.
- Add a persistent safety strip with priority for recording/capture state, storage and writer failures, unsaved candidates, dropped frames, camera lock ownership and mount state. Detailed frame rate and format readouts are secondary.
- Give a camera, storage or writer failure a persistent acknowledgement and the affected run identity. Do not clear it merely because the observer starts another source or run.
- Put a concise readiness checklist beside the Start action for Monitoring and Time-lapse, while retaining the detailed settings in their existing panels.
- At supported small laptop sizes and Windows display scaling, the safety state and Start/Stop actions remain visible without inspecting another dock or dialog.

The existing workspaces remain. This proposal reorganizes the controls around what they do, rather than adding more modes or duplicating settings.

### Acceptance and verification

1. Automated clock-step tests move wall time forward and backward during a live source. Ring occupancy, clip duration, detector intervals and stabilization intervals remain based on the expected monotonic span, while the UTC-quality record shows the disagreement.
2. Undated SER and AVI tests trigger automatic and manual clips, a time-lapse export and a Lunar Atlas sidecar. No field described as source capture UTC contains export, playback or folder-creation time.
3. Continuous recording tests attempt direct exposure/gain edits, follower updates and ROI apply. They are rejected or create a deliberate closed-boundary/new-recording sequence with matching metadata.
4. A delayed result from the previous session is delivered after a new Start. It cannot change the active run's counters, failure state, image or end condition.
5. A camera-stall guide test proves that calibration and normal guidance issue no pulse from a reused frame observation.
6. Detector re-arm tests cover an already active wide brightening and darkening in Preview, Monitoring and auto-tune.
7. A lunar-edge stress frame with many candidate patches finishes within a measured work budget and records any omitted filter decisions.
8. Lunar solve consumers agree on the low-confidence case and never label a rejected geometry as solved.
9. Raw evidence remains completed and reported when an optional PNG/GIF/report aid fails. Missing derivatives are listed for rebuild.
10. A late test blip survives unfinalized SER reopening as test data. A sky time-lapse sidecar failure cannot leave an indexed count and on-disk image that disagree.
11. CLI traversal terminates on a directory-link cycle and reports the skipped cycle.
12. Time-lapse Start cannot silently ignore a selected crop, and a running crop policy is recorded if the lock is lost.
13. A failed remote bind remains visibly failed after closing and reopening the dialog. No listener means no QR code and no **On** state.
14. Offscreen UI tests cover the safety strip and control ownership. The real Windows GUI E2E checks the main observing workflows on the supported laptop layout, including a recording while camera edits are attempted and a failed remote bind.

The final validation follows [DEVELOPER.md](DEVELOPER.md#9-running-tests-and-manual-probes): full Release build and CTest, package checks, and the real Windows GUI E2E after confirming that no observing run is using the Release directory or desktop. Camera, clock and mount changes also need one controlled real-camera or ASCOM session because the current automated adapters cannot prove all vendor and hardware timing behaviour.

### Implementation recommendation · Codex review, 8 December 2026

See the [maintainer feedback and updated behavior](#maintainer-feedback-and-updated-behavior) for the latest decisions on the critical findings.

**Implement Feature-66 as a series of fixes.** Start with mount freshness, evidence time and provenance, and writer completion. Then protect capture settings and isolate runs before expanding what the window reports. The full window redesign can wait for field feedback on the smaller status changes. The recommendations below refer to the numbered sections of the proposal.

#### Implement first

- **§4 · Fresh guide measurements.** The guide thread wakes every 100 ms and can step calibration using the last lock observation even when no new frame arrived. Use monotonic age with an allowance that accounts for long exposures, and require a new measurement taken after the previous pulse settled before advancing a calibration leg or issuing a further correction. Let mount polling continue during a stall. A stale calibration should fail visibly and require an explicit restart. For normal guiding, use the existing lock-loss grace policy. When stopping, prevent new dispatch and record an already-sent pulse as in flight until it finishes or its outcome is reported as unknown. Keep that wait off the GUI thread. Test both a stalled stream and slow, healthy exposures. [Guide loop](src/guiding/guider.cpp#L657) · [Calibration and guide dispatch](src/guiding/guider.cpp#L609)
- **§1 · Interval clocks and unknown capture UTC.** Split this into two changes. First, give elapsed-time consumers a single source-specific interval clock. Live acquisition uses monotonic deltas. Replay uses file cadence or the documented fallback independent of playback speed, including in the offline CLI. Keep actual UTC for calendar triggers and store observed wall-clock corrections as clock-quality events. Second, carry time validity through automatic and manual triggers, candidate logs, nightly and phone summaries, Atlas sidecars and exports. The phone status currently gets a clip date from its folder name. FITS-to-SER export currently substitutes the export time for a stack with no date. Preserve the existing `;undated` convention and label any synthetic cadence as relative. Keep stacks without `DATE-OBS` undated for this fix. If a valid `DATE-AVG` is supported later, label it as a source midpoint. Initially refuse mixed dated/undated SER exports with a clear explanation because the current reader's undated mark applies to the whole file. Test the files by reopening them, including older undated SERs. [Ring expiry](src/capture/frame_ring_buffer.cpp#L26) · [Clip post-roll](src/capture/event_capture.cpp#L97) · [Detector intervals](src/detection/flash_detector.cpp#L372) · [Stabilization](src/session/session.cpp#L1253) · [Candidate log](src/recording/event_writer.cpp#L1466) · [Phone clip time](src/ui/mainwindow.cpp#L4261) · [Atlas snapshot](src/ui/mainwindow_atlas.cpp#L918) · [FITS export](src/timelapse/stack_processor.cpp#L2174) · [SER date flag](src/recording/ser_reader.cpp#L391)
- **§8 · Complete primary evidence before rendering review aids.** The writer closes the raw SER and then returns a clip failure if the baseline or peak PNG fails. Commit the existing completion marker after the required evidence and metadata have been written and checked. Store later render warnings beside the clip and show them in the nightly report. This keeps the completed evidence record stable and lets an observer find a saved clip even if the review folder runs out of space. Test one required write failure and one derivative failure after primary completion. [SER write](src/recording/event_writer.cpp#L1185) · [PNG failure](src/recording/event_writer.cpp#L1268) · [Completion marker](src/recording/event_writer.cpp#L1377) · [Evidence rule 7](PROJECT_DESCRIPTION.md#4-evidence-rules)
- **§§9–10 · Commit provenance before counting frames as saved.** The SER writer currently updates the test marker at finalization, although it publishes an updated frame count during recording. Persist the coarse mark before exposing the first affected frame as readable. Check the continuous writer's per-frame index write too, since the stream status after flushing is currently unchecked. For sky time-lapse, check the index write before counting the PNG or feeding it to the review video. Stop on failure, preserve earlier indexed frames, and leave any unmatched image explicitly partial for recovery. Test a late blip in an unfinalized SER, a partial index write and an index failure after a PNG write. Keep storage work on the writer and define the recovery guarantee for each failure the tests cover. [SER append and count](src/recording/ser_writer.cpp#L177) · [Continuous frame index](src/recording/recording_writer.cpp#L475) · [Sky time-lapse index](src/timelapse/sky_timelapse.cpp#L196)

#### Implement with these scope decisions

- **§2 · Capture settings.** Start by refusing live edits, ROI changes and automatic camera changes during an active or pending continuous recording. Use one session-owned admission decision for the controls and actual application of settings. Account for requests already queued when capture starts and take the evidence configuration from settled readback. Preserve the opted-in sky follower during Monitoring when it can close the active evidence cleanly and restart with a fresh configuration. That restart is an existing observing behavior. Defer automatic file rollover for arbitrary edits. [Camera control enablement](src/ui/mainwindow.cpp#L3399) · [Live apply](src/ui/mainwindow.cpp#L4125) · [Follower's Monitoring restart](src/ui/mainwindow.cpp#L1246) · [Feature-15 history](implemented%20features.md#part-b--exposure-that-follows-the-sky)
- **§3 · Run identity.** A delayed disk-reserve result can end the run that happens to be active when it arrives. Tag the work when it is queued. Use a source generation for callbacks from replaced streams and an observing-run ID for clips and reports that may finish later. An internal camera restart can belong to the same observing run. Reuse the time-lapse ID and writer generation where they already serve that purpose. Keep old results with their originating run and scope the first change to callbacks that mutate active state or provide a run-specific result. Test an old disk-reserve notification and an old source failure after Stop/Start. [Clip result handler](src/ui/mainwindow.cpp#L4256) · [Queued source notifications](src/session/session.cpp#L1500) · [Time-lapse ID](src/session/session.cpp#L992) · [Writer generation](src/recording/recording_writer.cpp#L508)
- **§5 · Detector re-arm.** Reconfirm a continuing wide change once at Monitoring entry. Keep the learned reference and clear the active event state. Use the same re-arm contract in auto-tune, retaining the detector's existing one-frame wide-change rule and the selected compact-patch confirmation rule. Use a full reference reset when the baseline itself is invalid. Test both directions of wide change and compact two-frame confirmation. [Re-arm and reset](src/detection/flash_detector.cpp#L287) · [Wide-change decision](src/detection/flash_detector.cpp#L799) · [Monitoring entry](src/capture/event_capture.cpp#L38) · [Auto-tune re-arm](src/autotune/auto_tune_watch.cpp#L214)
- **§6 · Lunar-limb work.** Budget the expensive fits deterministically on both paths and record which candidates went unclassified. Preserve the candidates through the existing bounded capture and journal rules, with the filter outcome explicitly unknown. Measure total detector cost and drops in Release at stated frame sizes and rates. A cap on fits alone cannot guarantee an unchanged frame rate, and the reported Debug timeout was on the other path. Defer worker handoff unless Release measurements show the bounded source path still misses the required cadence. [Filtered fit](src/detection/flash_detector.cpp#L682) · [Unfiltered cap](src/detection/flash_detector.cpp#L718) · [Overload policy](PROJECT_DESCRIPTION.md#overload-policy)
- **§7 · Lunar geometry.** Make the solver's solved verdict authoritative for local results and preserve the confidence, runner-up, inlier count and reason. A local match can pass the shared helper's confidence test even when the solver rejected its inlier count. Withhold published coordinates for weak matches in the first fix. Run the existing dated and undated fixtures because some assert acceptance through the permissive helper. Defer a tentative-coordinate mode until there is an observer use for it. [Solver verdict](src/display/local_lunar_solver.cpp#L1194) · [Shared acceptance](src/display/lunar_atlas.cpp#L253) · [Flash worksheet consumer](src/recording/flash_photometry.cpp#L190) · [Undated fixture](tests/lunar_atlas_tests.cpp#L1160)
- **§11 · CLI traversal.** Track canonical directories, distinguish a cycle from an already-visited alias, and retain the existing canonical output-folder exclusion. Follow a linked recording once under the current file deduplication rule. The desktop already launches the CLI for discovery, so this needs one fix and a directory-link regression on Windows. Skip a new command-line option. [Directory traversal](src/cli/cli_options.cpp#L218) · [Desktop discovery](src/ui/batch_scan_dialog.cpp#L521)
- **§12 · Time-lapse readiness.** Reject a selected lock crop with no usable region at the session's start boundary and display the effective crop. The current session takes a fixed ROI from the lock at start and gives an explicit region precedence. Keep that fixed geometry after a lock loss, report the loss through existing guiding state, and say which crop applies. A pause, skip or moving-crop policy would make sense only for a future mode that needs live lock updates. Surface the existing start checks alongside the crop result. [Time-lapse start](src/session/session.cpp#L967) · [Crop selection](src/timelapse/timelapse_session.cpp#L95)
- **§13 · Phone page state.** Derive the answering state and QR code from the actual listener and retain the latest bind error for the dialog. Test the first dialog open after a failed startup, reopening it, and retrying an occupied port. Keep shutdown changes for unrelated jobs outside this fix. The batch dialog already has dedicated process completion and startup-failure handlers. [Remote setup and bind](src/ui/mainwindow_remote.cpp#L63) · [Dialog status](src/ui/remote_status_dialog.cpp#L127) · [Batch process handling](src/ui/batch_scan_dialog.cpp#L164)
- **§14 · Status before layout.** The existing status already appends continuous recording to the Preview label. Change “Capture OFF” to “Event capture OFF” so the tooltip describes the detector's capture state. Add actual camera ownership and keep an evidence failure visible until acknowledged, tied to the affected run. Check the existing layout at laptop size and Windows scaling, then review it with observers before moving controls or adding a larger checklist. [Recording readout](src/ui/mainwindow.cpp#L2745) · [Preview status](src/ui/mainwindow.cpp#L3637)

Validate each fix where it can fail. Inject wall-clock steps in tests without changing the workstation clock, delay old-run callbacks, and force failures at the primary and optional write boundaries. Use a controlled camera or mount session for the corresponding hardware behavior and a real Windows GUI pass for operator-facing changes.

The initial recommendation was based on source review at `40b47a8`. The follow-up below adds regression recipes and reports the checks run for this review.

### Reproductions and desktop usability follow-up · 8 December 2026

#### Reproduction and expected behavior for each recommended fix

The steps below are regression recipes. Use test copies, a temporary output root, isolated settings, and simulated hardware or an instrumented test where indicated. The measured Windows junction result is identified in §11. Other current behaviors come from tracing the cited code.

##### §1a · Use elapsed time for live intervals

- **Reproduce.** Feed a live-source fixture at a steady 30 fps. Build a five-second ring and trigger a clip with a two-second quiet tail. Step frame UTC forward five minutes during one clip and backward five minutes during another while keeping the monotonic timestamps 33 ms apart. Include a persistent detector patch, stabilization, and the sky time-lapse sampler. Run a second fixture using the same recording at normal speed and Fast playback.
- **Problem.** The ring, clip collection, detector, stabilization and sky time-lapse sampling use frame UTC for elapsed work. A forward jump can expire the ring or finish a clip early. A backward jump can retain old history until a byte cap or postpone the tail. The same jump distorts persistence and cadence.
- **Fix.** Supply the interval clock at the source boundary. Use monotonic capture time for live intervals and recorded cadence or the documented fallback for replay. Keep the UTC stamp and report a clock step in timing diagnostics. Apply the same rule to elapsed recording readouts. Keep calendar-based schedule decisions tied to source UTC.
- **After.** Both live clock-step cases have the same ring span, clip tail, detector history, and sampling cadence as the no-step control, within a frame interval. Replay yields the same analysis intervals in both playback speeds. The saved frame UTC and the clock-quality record still show what the host clock did. [Ring expiry](src/capture/frame_ring_buffer.cpp#L21) · [Clip tail](src/capture/event_capture.cpp#L97) · [Detector interval](src/detection/flash_detector.cpp#L372) · [Stabilization](src/session/session.cpp#L1253) · [Sky sampling](src/timelapse/sky_timelapse.cpp#L88) · [Recording elapsed display](src/recording/recording_writer.cpp#L509)

##### §1b · Keep unknown capture UTC unknown

- **Reproduce.** Replay a short undated SER and an AVI without a capture-time sidecar. In Monitoring create one automatic candidate and one **Save now** clip. Compare their candidate rows, event metadata, nightly report, phone status and any Atlas snapshot with the source frame index. In Re-sharpen, build a SER from undated FITS stacks and reopen it. Repeat with a dated fixture as a control.
- **Problem.** Some event paths format relative time as UTC. The phone reconstructs a capture date from the output folder, and the Atlas snapshot stamps the time of the UI action. The FITS converter uses the export time when both input dates are absent. An observer can mistake any of these values for when the samples were captured.
- **Fix.** Carry UTC validity and a relative source offset alongside each trigger, manual capture and reference frame. Use distinct fields for capture time and file or snapshot creation time. Write the existing `;undated` marker on undated output and reject a mixed dated/undated stack export with an explanation in the first version.
- **After.** An undated trigger is identifiable by frame and relative offset in each view. An undated exported SER reopens with `timestampKnown=false` and usable cadence. Dated output preserves the input stamp, and an Atlas sidecar records the source reference's time independently of when it was saved. [Manual request fields](src/recording/event_writer.cpp#L132) · [Candidate journal](src/recording/event_writer.cpp#L1466) · [Phone clip status](src/ui/mainwindow.cpp#L4259) · [Atlas snapshot](src/ui/mainwindow_atlas.cpp#L918) · [FITS conversion](src/timelapse/stack_processor.cpp#L2174) · [Undated SER regression](tests/ser_writer_tests.cpp#L51)

##### §2 · Lock settings at the evidence boundary

- **Reproduce.** Start a fake or bench camera in Preview, set known exposure and gain, and start continuous recording. While the recording is visibly active, change exposure, gain and ROI. In a separate Sky run, let the exposure follower request an adjustment. Include a case where a debounced edit has been submitted just before Record. Compare the adapter's control calls with `recording.txt`, the delivered frames and file boundaries.
- **Problem.** Preview keeps its live controls and ROI paths while the writer is active. The live path can change capture conditions after the recorded readback. A geometry edit can stop and restart Preview, ending the recording unexpectedly. A queued edit can cross the start boundary even if the UI disables controls after the click.
- **Fix.** Have the session decide whether settings can be applied and make the UI show that decision. Admit capture with settled readbacks and handle pending edits before the first saved frame. Pause the follower while a continuous file is open. Keep the opted-in Monitoring follower on its existing logged close-and-restart path when the evidence boundary can be completed.
- **After.** Record visibly owns the camera from the pending start through capture. Attempts during that interval leave the saved configuration and recording intact, with a reason visible beside the controls. An allowed Monitoring follower change begins a new capture boundary with the new readbacks. [Camera enablement](src/ui/mainwindow.cpp#L3399) · [Live and ROI apply](src/ui/mainwindow.cpp#L4104) · [Pending recording state](src/session/session.cpp#L395) · [Follower restart](src/ui/mainwindow.cpp#L1246)

##### §3 · Keep late source and writer results with their runs

- **Reproduce.** In an offscreen window test, hold the delivery of run A's clip completion or disk-reserve result at the notification boundary. Stop A, start Monitoring run B, and release A's result. Repeat with an old source-failure notification queued before restart, including a case where B has already reached its own source end.
- **Problem.** The clip callback updates window counters and can call `endSession` using whichever run is current. The source callback's check for a finished source does not establish whose failure arrived. A can end B or supply B's reason, counters or last clip.
- **Fix.** Attach source generation to source callbacks and originating run identity to accepted clip, storage and report work. Check identity before mutating live state or applying an end condition. Save late outcomes under the originating run's record.
- **After.** A's late reserve warning and clip outcome still reach A's audit trail. B's status, counters, last clip and scheduled end reflect B's own events. A camera restart used by the sky follower can retain a single observing-run identity across its source generations. [Clip callback](src/ui/mainwindow.cpp#L4256) · [Source callback](src/ui/mainwindow.cpp#L4303) · [Writer result registration](src/session/session.cpp#L53)

##### §4 · Withhold mount commands when the lock observation is stale

- **Reproduce.** Run the real guide thread against the simulated mount. Provide enough valid frames to obtain a lock and start calibration. Stop supplying frames immediately after the first pulse with the last result still marked locked. Let the pulse and settle period elapse. Repeat while guiding and with a slow but healthy exposure cadence. Request Stop while a bounded pulse is in progress.
- **Problem.** The guide thread wakes without new frames and still passes the last lock observation to the calibrator or controller. The retained values can advance a calibration leg or inform a further command during a stall. A stop request and a pulse completion are different events in the mount driver.
- **Fix.** Carry measurement sequence and monotonic arrival through the guide decision. Require a fresh post-settle measurement for new motion, with an age limit appropriate for the exposure cadence. Fail stalled calibration visibly, use the existing grace policy for guiding, and track a dispatched pulse until completion or a recorded unknown outcome.
- **After.** The simulated stall produces a stale state with last-frame age and zero subsequent pulses based on the old reading. Healthy long exposures can still guide. Stop is responsive and any in-flight pulse has an explicit completion outcome. [Guide-thread wake](src/guiding/guider.cpp#L657) · [Calibration and guide decisions](src/guiding/guider.cpp#L609) · [Simulated-mount tests](tests/guiding_tests.cpp#L432)

##### §5 · Re-arm detector event state consistently

- **Reproduce.** Using replay or a detector fixture that can re-arm without reopening a camera, learn a steady reference in Preview. Apply a sustained brightening above the configured wide-change share. Keep it present while entering Monitoring. Repeat for a darkening and when auto-tune clones a prepared detector. Include an unrelated compact patch in two-frame mode and a genuine reference reset as controls.
- **Problem.** `rearm()` clears compact patches and candidates while the active wide-change flag survives. The sustained change can stay visible in Preview yet never produce the first Monitoring candidate or be represented in auto-tune.
- **Fix.** Clear the active compact and wide event state through one re-arm contract while preserving a valid learned reference. Use the existing one-frame rule for wide changes and the chosen confirmation rule for compact patches. A full reference reset remains the path when the reference is invalid.
- **After.** A qualifying continuing wide change is recorded once at entry. Later frames in the same sustained change produce no duplicates. Compact two-frame confirmation and a fresh baseline behave as before. [Re-arm](src/detection/flash_detector.cpp#L287) · [Wide-change state](src/detection/flash_detector.cpp#L799) · [Auto-tune detector copy](src/autotune/auto_tune_watch.cpp#L214)

##### §6 · Bound lunar-limb filtering in the acquisition path

- **Reproduce.** Use consecutive lunar frames at the intended Release size and cadence. Generate many separated small dark patches that pass the shape and sigma checks, with valid adjacent samples near a limb. Keep the total threshold-pixel density below the existing sparse-search cutoff so the fixture actually enters the patch loop. Run filtered and unfiltered, and compare each with a small-patch-count control. Count calls into limb analysis and measure processing time and dropped frames.
- **Problem.** The filtered path can call the costly limb matcher for every passing patch. The unfiltered annotation path caps calls, but omitted labels have no explicit classification state. Under load it becomes unclear what was genuinely tested.
- **Fix.** Give each frame a deterministic analysis budget on both paths. Record the unclassified remainder with its candidates and allow the existing bounded capture/journal policy to account for them. Report budget use and compare Release measurements before considering a worker.
- **After.** The stress fixture cannot exceed the fit budget. Confirmed limb artifacts and filter-incomplete candidates remain distinguishable in the record. The benchmark reports achieved frame rates and drops for the stated fixture, including the cost of the general patch search. [Sparse limit](src/detection/flash_detector.cpp#L548) · [Filtered loop](src/detection/flash_detector.cpp#L682) · [Unfiltered cap](src/detection/flash_detector.cpp#L718) · [Limb matcher](src/detection/lunar_limb.cpp#L227)

##### §7 · Use one authoritative solved verdict

- **Reproduce.** Supply a local-result fixture with valid geometry, `solved=false`, confidence `0.50`, runner-up `0.20`, and the equivalent of eight inliers. Feed it through the Atlas decision and both flash worksheet paths. Use a stronger solved result and a weak ambiguous result as controls.
- **Problem.** The local solver requires sufficient inliers, but the acceptance helper can promote a locally rejected result using confidence and runner-up alone. A flash worksheet can publish coordinates as solved for a result that failed the solver's test.
- **Fix.** Treat the solver's local verdict as authoritative and preserve its score, runner-up, inlier count and failure reason. Use the same publication rule in the Atlas, flash overlays and saved sidecars.
- **After.** The eight-inlier fixture is consistently weak, with the reason available and no published coordinates. The accepted fixture still publishes its geometry. Replay the dated and undated fixtures that currently assert acceptance through the helper. [Inlier threshold](src/display/local_lunar_solver.cpp#L866) · [Acceptance helper](src/display/lunar_atlas.cpp#L253) · [Flash worksheet consumer](src/recording/flash_photometry.cpp#L190)

##### §8 · Commit primary evidence before optional renders

- **Reproduce.** Write a synthetic clip into a temporary directory. Inject a PNG failure after `event.ser` is closed, for example by making the optional `01_baseline.png` destination unwritable for that fixture. Repeat with a failure in a required metadata write. Inspect `event.txt`, the candidate result and the generated nightly report.
- **Problem.** The optional PNG branch returns failure before the completion marker. The observer sees a failed or partial clip even though the primary SER was written. A missing required record is a different failure and also needs to stay visible.
- **Fix.** Make the existing marker depend on the verified primary SER and metadata, including per-frame index, time, test flags and reported gaps. Finish that decision before rendering. Add derivative warnings beside the evidence and surface them in the report.
- **After.** A PNG failure leaves a complete, discoverable raw clip with a named missing derivative. A primary failure remains visibly partial. The observer can still open the SER when the derived view is missing. [SER finalization](src/recording/event_writer.cpp#L1185) · [PNG failure](src/recording/event_writer.cpp#L1268) · [Completion marker](src/recording/event_writer.cpp#L1377)

##### §9 · Persist test marks before publishing modified frames

- **Reproduce.** Extend the unfinalized SER fixture: write ordinary frames, append a later frame carrying `blip`, and execute the same periodic frame-count update as continuous recording. Close the device without calling `finish()`, then open the partial SER with `SerReader`. At the continuous-writer boundary, also inject a per-frame index write failure and reopen the readable prefix.
- **Problem.** The periodic update can expose the new frame count before `finish()` writes the coarse test mark. A partial file can be readable and appear to contain observing data. The continuous writer also advances visible counts without checking its index stream after the write.
- **Fix.** Persist the first test flag in the header before the affected frame becomes readable and check the per-frame index before publishing that frame as committed. On write failure, expose the last verified prefix and record a partial outcome where possible.
- **After.** Every readable partial SER that includes the injected frame carries the coarse test flag. Its available index identifies the modified frame. An index failure leaves an explicit partial recording with the last verified frame count. [SER append and periodic count](src/recording/ser_writer.cpp#L177) · [Continuous index](src/recording/recording_writer.cpp#L475) · [Existing SER tests](tests/ser_writer_tests.cpp#L43)

##### §10 · Treat the sky time-lapse PNG and index entry as one completion

- **Reproduce.** Start a `SkyTimelapse` with a temporary watch folder and inject an index failure after a PNG saves. For an open-failure fixture, place a directory named `frames.txt` inside the generated `timelapse` folder before offering a frame. Also simulate a partial index append after one successfully indexed frame. Check the directory, optional review video and final `timelapse.txt`.
- **Problem.** The return from the index append is ignored. The PNG and review video can advance and the final text can count the image while its capture time, index and test flags are missing.
- **Fix.** Check the complete index row before incrementing saved counts or passing the image to the review encoder. On failure stop this time-lapse output, distinguish the unmatched PNG as partial, and preserve the earlier verified entries.
- **After.** Every counted frame has a readable matching index entry. The partial image has a visible recovery status and the final summary names the failure and last committed count. [Index append](src/timelapse/sky_timelapse.cpp#L49) · [PNG-to-index path](src/timelapse/sky_timelapse.cpp#L196) · [Saved counter](src/timelapse/sky_timelapse.cpp#L255)

##### §11 · Bound directory-link traversal and honor the output exclusion

- **Reproduce.** Under an isolated root `in`, put one readable SER and a directory junction `ancestor` pointing back to `in`. Put a second readable SER in a sibling folder `excluded`, and make `in/output-alias` a junction to that folder. Run `SeleneWatchCli inspect "<in>" --recursive --output "<excluded>"`. Repeat the discovery through the desktop batch dialog and verify the corresponding scan uses the same discovered inputs.
- **Problem.** The Windows Debug probe exited successfully with **127 result rows** for these two three-frame fixture files. Of those rows, **63** referred to the excluded file. The result contained **zero discovery notes**. The longest relative path was 589 characters. File-path deduplication and the current canonical comparison did not identify these junction aliases.
- **Fix.** Compare verified target identities for directories and for output exclusion, including Windows junctions. Keep both the active ancestry and the visited identities so a cycle receives a useful note and an already-scanned alias is skipped. Use a Windows target resolution that the junction test proves, or explicitly skip an unresolved reparse directory and report its path. Keep file aliases deduplicated.
- **After.** Inspection reports the intended readable SER once, reports the cycle, and excludes the file reached through the output alias. An independent input root still completes. Desktop discovery can show the same notes. [Canonical path helper](src/cli/cli_options.cpp#L25) · [Recursive traversal](src/cli/cli_options.cpp#L218) · [Desktop inspect call](src/ui/batch_scan_dialog.cpp#L521)

##### §12 · Validate the selected time-lapse crop at Start

- **Reproduce.** Start Moon Preview, take a lock, select **Crop around locked feature**, then release the lock. With the crop box still checked, try both Start time-lapse buttons. Repeat with a valid lock and lose it after the first burst. Also test a writable output drive whose free space is below the configured reserve.
- **Problem.** The checkbox can stay selected while disabled. Session construction silently omits the lock crop when the region is absent and can save full-frame stacks. The start controls do not explain all of their prerequisites.
- **Fix.** Resolve one effective crop in start admission and refuse a requested lock crop with no usable region. Both Start actions should display the same readiness result and actual output plan. Once running, keep the resolved fixed frame rectangle and apply existing guiding-loss rules in guided sessions.
- **After.** With no valid lock or explicit region the selected lock crop blocks Start and explains how to recover. With a valid crop, its effective bounds are visible and recorded. A subsequent lock loss cannot silently change the crop. A low-space result appears before capture as part of the output check. [Crop control](src/ui/timelapse_panel.cpp#L458) · [Session start checks](src/session/session.cpp#L967) · [Effective crop](src/timelapse/timelapse_session.cpp#L95)

##### §13 · Show actual phone listener state

- **Reproduce.** In an isolated settings namespace, save the phone page as enabled and reserve the chosen port with a second local `QTcpServer` before creating the main window. Open the dialog for the first time, then close and reopen it. Release the port and retry. Also change a working listener to a port that is already occupied.
- **Problem.** The initial dialog is reconstructed from saved settings, with a fresh error string. After a startup bind failure it can present an answering state and QR code even though the listener never started.
- **Fix.** Pass the actual listener state and the last bind result to the dialog whenever it opens. Render the connection address and QR from a successfully bound listener, and give the observer a retry action with the failure reason.
- **After.** An occupied port yields a persistent **Failed** state and no QR code. A successful retry updates the listening address and enables copy. The same cases work on first open, reopen and port change. [Startup and dialog creation](src/ui/mainwindow_remote.cpp#L63) · [Dialog rendering](src/ui/remote_status_dialog.cpp#L127)

##### §14 · Make the safety information visible before restructuring the window

- **Reproduce.** Start a continuous SER from Preview and inspect the capture label and tooltip. With a simulated write or source failure, let another routine status message arrive, then start a new source. Repeat with Camera settings and a dock open, a long source name, and a 1366×768 laptop at 125% and 150% scaling.
- **Problem.** Preview appends the recording readout but still says **Capture OFF** in the tooltip. Many events share a single message label, and starting clears the failure flags, counters and message. A previous evidence failure can disappear before acknowledgement. The command toolbar shares one horizontal row with detailed readouts.
- **Fix.** Use the existing status area for concise independent facts: observing mode, live recording, camera owner, unsaved candidates, source/writer errors and mount state. Keep the affected run and reason available until acknowledged. Give critical actions priority under width pressure and put long paths and performance detail in the existing diagnostics surface.
- **After.** Preview clearly says **Event capture off** while the SER state independently says **Recording**. Starting again shows the new run while the old warning remains attributable. The operator can reach the relevant Stop action and read the highest-priority warning without opening a dock. [Preview tooltip and recording details](src/ui/mainwindow.cpp#L3637) · [Message replacement](src/ui/mainwindow.cpp#L3199) · [Start resets](src/ui/mainwindow.cpp#L3852) · [Toolbar row](src/ui/mainwindow.cpp#L526)

#### Desktop usability and GUI code review

Fix unintended Starts, pending mount actions and misleading capture outcomes first. The following changes fit into the current window and can be verified independently.

##### A pending replay Start can start a different source

- **Reproduce and problem.** Hold an AVI index read open in a test. Click **Start Preview** for file A, then select file B or select Synthetic while the read is pending. The pending Start stores only a mode. The eventual callback starts whatever source is currently selected, so an input can start even though Start was pressed for a different one. The window also offers no direct cancel action while indexing.
- **Fix and expected behavior.** Bind pending Start to the source selection, file and reader generation. Show **Reading index for A…** with **Cancel start**. Changing the source or file cancels the queued Start and may continue index preparation independently. Test A-to-B and A-to-Synthetic. In both cases the observer explicitly starts the new source. [Pending Start](src/ui/mainwindow.cpp#L3797) · [Reader completion](src/ui/mainwindow.cpp#L3987) · [Selection change](src/ui/mainwindow.cpp#L4016)

##### A new observing run can start while the previous mount command is pending

- **Reproduce and problem.** With a simulated mount, end a Monitoring run automatically with **Stops tracking** selected. Hold the guide-thread response, then try **Start Preview** and **Start monitoring**. The first run's mount request is still in flight while Start availability is calculated from source and time-lapse state. Its late acknowledgement also uses the current mount-end setting to write the old record. The mount can stop tracking during setup of the next run and the record can show the wrong selected action if the setting changes.
- **Fix and expected behavior.** Snapshot the requested mount action, originating run and destination when it is sent. Show **Waiting for mount to stop tracking** and gate a new mount-dependent observing run until the outcome is known or the operator has explicitly resolved the pending command. Keep live Preview available for inspection when safe to do so and show the outstanding state there. The delayed reply belongs to the old run. Use the existing simulated mount to verify success, refused stop, and delayed acknowledgement. [Request and acknowledgement](src/ui/mainwindow_session_end.cpp#L265) · [Actions enabled by stream state](src/ui/mainwindow.cpp#L3273) · [Guide-thread tracking stop](src/guiding/guider.cpp#L391)

##### Make pending capture and the three Stop actions explicit

- **Reproduce and problem.** Use a fake camera with a long exposure. In Monitoring click **Record** between delivered frames. Until the request is consumed, the button can still read **Record**. Once recording starts, **Stop**, **Stop monitoring** and **Stop 0:…** appear together, although they have different effects. A scheduled recording can also remain labelled scheduled on undated replay, where its UTC condition is never evaluated.
- **Fix and expected behavior.** Derive labels and actions from the session's pending and active states. Expose **Starting recording…** and a cancellation path while the request is pending. Use **Stop recording**, **Stop monitoring**, and **Stop source** with the elapsed value in status. Show **Schedule waiting for Monitoring** or **Schedule needs source capture UTC** as applicable, and keep a clear-schedule action close to that status. Repeated clicks cannot silently replace a pending capture request. [Record button](src/ui/mainwindow.cpp#L2731) · [Request consumed on a frame](src/session/session.cpp#L344) · [Scheduled start guard](src/session/session.cpp#L514) · [Schedule readout](src/ui/mainwindow.cpp#L2746)

##### Explain storage readiness and report how capture actually ended

- **Reproduce and problem.** Set a reserve higher than the free space in a writable test output folder and Start time-lapse. Also let the reserve stop a run after it has saved stacks and allow export to succeed. The common output check posts a warning and returns success. The completion toast can say **Time-lapse complete** because `ok` reflects export success, while the actual capture stop reason is in the dock. An observer in Focus view can miss the stop reason.
- **Fix and expected behavior.** Put the destination, free space, reserve and raw-burst estimate beside the Start action using the same output admission check. Present a failed hard reserve check as a readiness blocker for evidence-producing work. Treat estimates as estimates and retain the runtime reserve check. At completion show the capture stop reason, saved stack count, export outcome, and an **Open folder** action together. Use consistent GiB units for the current binary-size estimate. A successful export after a reserve stop can say **Stopped at disk reserve · 8 stacks saved · MP4 ready**. [Writable-folder check](src/ui/mainwindow.cpp#L2578) · [Storage estimate](src/ui/timelapse_panel.cpp#L545) · [Capture and export outcomes](src/timelapse/timelapse_session.cpp#L1110) · [Completion toast](src/ui/mainwindow.cpp#L2038)

##### Preserve batch selection when refreshing the list

- **Reproduce and problem.** List several readable files and uncheck all but one. Change **Fallback frame rate** and follow the prompt to list them again. The old tree is cleared and each readable row is checked on rebuild. An ordinary refresh expands the next batch from one file to every readable file. Inspect also receives discovery notes in JSON while the dialog displays only the recording rows.
- **Fix and expected behavior.** Restore checks by file identity when re-listing the same root. Make new files visible for explicit inclusion, retain the selection count and show the changes before Start. Display discovery notes near the list so a skipped directory is explainable. Test a fallback-rate refresh followed by Start against the manifest and verify the one selected file is still the only input. [Fallback rate change](src/ui/batch_scan_dialog.cpp#L401) · [List rebuild](src/ui/batch_scan_dialog.cpp#L521) · [Selection defaults](src/ui/batch_scan_dialog.cpp#L570) · [CLI discovery notes](src/cli/cli_runner.cpp#L663)

##### Offer a direct Cancel calibration and explain lock readiness

- **Reproduce and problem.** With a simulated mount, lock a feature, start calibration, and look for a calibration stop action. Then test **Searching** and **Lost**. The panel considers every lock state except **Off** sufficient for enabling some start controls, while the guider requires a valid lock. During calibration the Calibrate button is disabled and the guide toggle cannot cancel that activity directly.
- **Fix and expected behavior.** Drive start availability and its explanation from valid lock and mount state. Separate **Unlock** from **Cancel calibration**, and keep **Stop guiding** specific to guiding. Use the guide-thread cancel path and the in-flight pulse handling in §4. From **Searching** the panel explains what is needed before starting. During calibration the observer can cancel without stopping the source or disconnecting the mount. [Panel state](src/ui/guiding_panel.cpp#L672) · [Mount control enablement](src/ui/guiding_panel.cpp#L748) · [Guide observation and admission](src/guiding/guider.cpp#L471)

##### Show which run and image the phone is displaying

- **Reproduce and problem.** Open the phone page on a time-lapse with one completed stack. Start another time-lapse whose first stack has different content. The page keys the stack image only on stack count, so stack 1 can retain the image from the previous run. The server preview also reads the desktop preview widget, which can be showing a reviewed stack, and reuses the JPEG for five seconds. The phone can show older pixels alongside the new live state.
- **Fix and expected behavior.** Key thumbnails by run plus output identity and invalidate a cached image at source/run changes or when its view changes. Give the preview a clear label and frame age, or feed a live-only snapshot when it says **Live camera**. Validate with two runs at equal stack counts and a switch between **Live camera** and stack review. [Browser image refresh keys](src/remote/status_page.cpp#L75) · [Preview JPEG source and cache](src/ui/mainwindow_remote.cpp#L199)

##### Describe the selected Atlas solver and the effect of Auto-tune cancellation

- **Reproduce and problem.** Open Lunar Atlas with the default **Local (offline)** solver and inspect **Identify Moon** on the toolbar. Its tooltip always says online via SkySolver. In a separate fake-camera run cancel Auto-tune after it has applied another exposure or gain. The cancel message says the measurement changed nothing although the camera may already be using a different setting.
- **Fix and expected behavior.** Make the Atlas action describe the selected offline, online or fallback behavior, and use the panel to say when a solve will send a stacked image to SkySolver. Keep solver provenance alongside the result in §7. For Auto-tune, say **Stopped tuning** and show the applied readback with the existing **Restore previous settings** action when available. Passive measurement can continue to report that it left settings alone. Verify the three solver choices and cancellation before and after the first applied camera change. [Atlas toolbar tooltip](src/ui/mainwindow.cpp#L554) · [Solver choices](src/ui/lunar_atlas_panel.cpp#L514) · [Auto-tune cancellation](src/ui/mainwindow_autotune.cpp#L126) · [Auto-tune applied settings](src/ui/mainwindow_autotune.cpp#L533) · [Restore action](src/ui/mainwindow_autotune.cpp#L575)

##### Consolidate the visible workflow around the operator's next action

- **Reproduce and problem.** Walk through these cases at laptop width with the keyboard and at 125% and 150% Windows scaling: choose a recording and start Preview, start Monitoring, record while watching, start and stop a time-lapse, enter Focus view, and recover from a source or writer failure. The first row calls the workspaces **Mode** and the command row packs source selection, monitoring, recording, test injection, session end and a long status label together. Long paths and readouts compete with the action needed next. The existing laptop Qt test checks selected widget size hints at two logical sizes, so it leaves room for a focused Windows pass on priority and keyboard use.
- **Fix and expected behavior.** Label the workspace group **Workspace** and keep source choice and start/stop actions together. Keep the active workload's control and a concise readiness reason visible. Place end conditions and optional frame limits with their own activity and use the existing lower status area for operational detail. Let secondary actions wrap or move into an accessible menu at narrow widths. Test a tab order that reaches Start, the relevant Stop and failure details without mouse hover, and keep text labels for recording and failures in either theme. Ship these changes incrementally and use field feedback before moving docks or adding a larger checklist. [Workspace label](src/ui/mainwindow.cpp#L445) · [Command toolbar](src/ui/mainwindow.cpp#L526) · [Existing status area](src/ui/mainwindow.cpp#L2876) · [Laptop layout test](tests/ui_tests.cpp#L1230)

#### Verification of this follow-up

Source review covered acquisition and replay, detector and mount state, output completion, desktop session and source controls, camera settings, storage, time-lapse and Re-sharpen, Lunar Atlas, Auto-tune, batch scanning, and the phone status flow. The Windows junction case in §11 was reproduced in a temporary directory. The existing Debug `ser`, `preview`, and `remote` suites passed, as did six selected offscreen UI cases covering laptop layout, batch selection, phone defaults, status messages, immediate capture-state changes, and raw SER confirmation. The new regression recipes other than the junction case are based on source inspection. Real Windows GUI E2E and physical camera/mount checks remain open for implementation.

#### When the critical findings can occur in practice

These are plausible observing workflows and triggering conditions. See the verification above for the cases exercised.

- **Stale guide measurement (§4).** The observer locks onto the Moon and starts calibration. After the first pulse, a delayed camera read leaves the guider with a previously valid lock and no newer frame. The camera may eventually recover, and the source failure handler may have received nothing yet. The same gap can occur during unattended guiding. Disabling **Calibrate** and **Start guiding** while the lock is stale helps prevent a new start. The guide thread still needs to withhold commands during an activity already in progress. Keep **Cancel calibration** and **Stop guiding** available.
- **Late disk or writer result (§3).** The observer stops an unsatisfactory watch and starts another, perhaps after changing the output destination. The first run's clip is still being processed when its disk-reserve result or save outcome reaches the window. A busy writer or a delayed UI notification is enough after that ordinary Stop/Start. Keep Start available. Bind each result to the original run so the old warning can be shown there without changing the new watch.
- **Pending mount command (GUI review).** An unattended watch reaches its scheduled end with **Stops tracking** selected. The observer returns and starts setting up another watch while the guider or mount driver is slow to execute or confirm the stop. A delayed command can stop tracking during the next setup. Disable the actions that start mount-dependent work while the stop is unresolved, show the pending command, and allow Preview for inspection when safe. The mount request and reply still need the old run identity.
- **Live clock step (§1a).** The observer leaves a lunar watch running overnight. The host clock is corrected abruptly while the camera continues delivering frames and a clip is collecting its tail. A manual time correction during capture can produce the same condition. The necessary trigger is a wall-clock step relative to the frame cadence. Control disabling cannot correct interval calculations. Use the monotonic clock for capture intervals and surface the recorded timing warning.
- **Undated replay or export (§1b).** The observer opens an archived AVI whose capture-time sidecar was lost, reviews a candidate, and saves a clip. The same provenance issue can appear when rebuilding a SER from FITS stacks that carry no capture date. Ordinary review or export is enough once the input lacks that metadata. Keep relative-time review and saving available. Explain why actions that require absolute source UTC, such as starting a UTC-scheduled recording on that replay, are unavailable.
- **Camera settings change during recording (§2).** The observer starts a continuous SER in Preview, then raises gain as the scene dims or changes the ROI to reframe. On a sky watch the enabled exposure follower can request a change automatically. An edit made just before Record can also reach the camera late. Disable acquisition-setting controls as soon as recording is pending, keep readbacks visible, and pause the follower while a continuous file is open. Enforce the same rule at the session and adapter-application boundary so a queued request cannot bypass it.
- **Optional render masks a saved clip (§8).** A candidate fires during an unattended watch. The raw SER still fits on the output drive, but the review PNG fails because free space is exhausted or image allocation fails. The observer may only see the apparent clip failure in the morning. An up-front storage check can catch an already full drive. The writer must still commit required evidence independently of later rendering and report the derivative failure.
- **Late test data loses its mark (§9).** During a bench test, the observer starts a clean recording and injects a test flash partway through. The process then terminates unexpectedly after the periodic count update and before normal finalization. In the affected case the partial file reopens with the injected frame visible. Keep test injection explicit and visible, and disable it wherever the product already forbids testing. For supported tests, the writer needs to persist the test mark before making the altered frame readable.
- **Sky time-lapse image loses its index (§10).** The observer leaves a sky time-lapse keeping occasional PNGs overnight. A PNG saves, then the index append fails, for example because the drive fills or another process has the index locked. Nobody has to interact with SeleneWatch. A Start check can catch an index that is already inaccessible. Runtime failure handling still needs to stop that output, display why, and show the last verified count.
- **Delayed Start uses a new source (GUI review).** The observer opens a large recording on a slow drive, presses **Start Preview** while the index is still loading, then selects another file or a different input because the window still permits it. The original Start can be reused when indexing completes. Hide or disable repeat Start while indexing and offer **Cancel start**. Changing the source should cancel the pending intent so the observer can keep navigating and start the new input explicitly.
- **Directory cycle or output alias (§11).** The observer runs a recursive batch through an archive someone organized with Windows junctions. A folder points back to an ancestor or into the output tree. The observer needs only to choose the archive and run discovery. Turning recursion off avoids descent but also skips the intended subfolders. Guard traversal in the shared CLI discovery path and show skipped links and their targets in the batch dialog.

#### Maintainer feedback and updated behavior

The numbers below follow the eleven scenarios above. This update supersedes earlier implementation recommendations for these items. The proposed details in items 1, 4, 5 and 6 answer the maintainer's questions.

1. **Live camera frame stops arriving (§4).** The guider should wait for a new valid lock measurement before sending each additional pulse. A frame delivered during the previous pulse or its settling period cannot justify the next pulse. Check frame age on the guide thread with a monotonic timer that keeps running between frames. Start with a proposed stale threshold of the larger of 2 seconds and three normal frame intervals, using the exposure cadence or recent healthy arrivals. Check this threshold on slow exposures and keep it fixed while the stream is stalled. Show **Waiting for fresh camera frames** with the last-frame age once the threshold is crossed. An already sent pulse can finish. Abort stale calibration and require an explicit restart. During normal guiding, wait for a fresh valid lock within the existing recovery grace period and resume only if the mount still permits guiding. If the grace expires, end the guided watch with the camera-stall reason through the existing session-end policy. With no active guiding, leave Preview available and show that frames have stopped. [Guide loop](src/guiding/guider.cpp#L657) · [Existing guide-loss session end](src/ui/mainwindow.cpp#L2824)
2. **Wait for the current session to finish (§3).** After Stop or an automatic end, enter **Finishing previous session…**. Disable starting a new source, Monitoring, recording or time-lapse until all work owned by the current session has reached an outcome, including clip and recording writes, queued review or solve jobs, exports and report generation. Show what is still running and keep the window responsive. A job that finishes with an error has reached an outcome, so retain its warning and release the controls when the remaining jobs are done. The session should own this state so each start action checks the same readiness result. Retain the origin on callbacks and messages so delayed delivery is still attributed correctly. [Watch finalization](src/session/session.cpp#L197) · [Time-lapse completion](src/ui/mainwindow.cpp#L2036)
3. **Pending mount stop (GUI review).** Agreed. Display **Waiting for mount to stop tracking** and disable actions that start mount-dependent activity until the pending command is resolved. If the driver reports failure or uncertainty, show the outcome and require the observer to resolve it before starting related work. The session-finishing guard in item 2 also applies while output work remains. Record the original command and its result with the ending session. [Tracking-stop request and result](src/ui/mainwindow_session_end.cpp#L265)
4. **Monotonic elapsed time for live capture (§1a).** A monotonic clock is a stopwatch that measures intervals across corrections to the system's calendar clock. Keep each frame's source UTC as evidence. Run elapsed calculations such as the ring window, clip tail, detector persistence, stabilization and sampling cadence on the live source's monotonic clock. For example, a trigger happens at wall-clock 22:00:00 with a two-second quiet tail. If the host clock jumps five minutes forward or backward one second into the tail, the remaining tail is still about one second of real elapsed time, assuming frames keep arriving at the same cadence. The saved UTC stamps show the jump and the record flags the affected timing. An explicitly scheduled UTC start still evaluates source UTC. Replay intervals come from the file or its fallback cadence, independently of playback speed. [Time model](PROJECT_DESCRIPTION.md#5-time-model) · [Clip tail today](src/capture/event_capture.cpp#L97)
5. **Recordings with no capture UTC (§1b).** Keep processing the recording. Use valid source-relative timestamps when available, then a reliable recorded frame rate, then the configured fallback rate. Label fallback timing as estimated. For example, frame index 90 is about 3 seconds after index 0 with a 30 fps fallback. Saved clips, reports and readouts should include the frame index and offset and say **Capture UTC unknown**. Keep host save/export time in its own field and retain the existing `;undated` SER convention so the exported cadence survives reopening. Disable UTC-scheduled capture for that source and explain why. Use timestamp-independent Atlas methods where available and carry the unknown time into the result. [Time model and existing SER convention](PROJECT_DESCRIPTION.md#5-time-model) · [Replay flag](src/sources/recording_source.cpp#L295)
6. **Camera settings are locked during live recording (§2).** This applies when a physical camera is the selected source and a continuous SER is starting or being saved, for example after pressing **Record** in live Preview. During normal live Preview the observer can still tune the camera. Once recording is pending, lock capture settings such as exposure, gain, offset, ROI, binning and sample format. Keep readbacks and display-only controls such as zoom and stretch available. Pause the sky exposure follower while that file is open and handle camera changes already queued when Record was pressed. To change capture settings deliberately, stop the recording, let it finish, apply the new settings and start a fresh file with matching readbacks. Preserve the existing logged restart behavior of the opted-in Monitoring follower at a clean evidence boundary. Playing a SER or AVI reads already captured frames from disk, with no camera settings to lock for that source. [Camera enablement](src/ui/mainwindow.cpp#L3399) · [Recording admission](src/session/session.cpp#L344) · [Sky follower restart](src/ui/mainwindow.cpp#L1246)
7. **Optional render failure after the raw clip is saved (§8).** Deferred.
8. **Missing test mark on an unfinalized SER (§9).** Deferred.
9. **Sky time-lapse PNG saved when its index fails (§10).** Deferred.
10. **Pending replay Start (GUI review).** Agreed. Bind Start to the selected source and file. While the request is pending, show **Reading index for A…**, disable repeat Start and offer **Cancel start**. Changing the source or file cancels the queued Start. The new source starts only after its own explicit Start request. [Pending start and index completion](src/ui/mainwindow.cpp#L3987)
11. **Recursive directory links (§11).** Deferred. The reproduced case included repeated rows and files reached through an excluded folder.

#### Implementation of the approved items

Items 1–6 and 10 are implemented. The window shows when it is finishing a session, waiting for the mount, waiting for fresh guide frames, or reading a recording index. The test suite checks a camera stall during calibration, a live clock correction during capture, an undated replay and export, evidence writing after Stop, mount completion, the live camera control lock, and cancellation of a pending playback Start. The guide threshold starts at the larger of 2 seconds and three normal frame intervals. Long exposures and mount driver delays still need a check on physical hardware.

---

## Feature-69 — Earthshine guiding, stabilisation, and glare-edge protection with an overexposed sunlit limb

*Proposed on 10 December 2026 following a workflow and code review of lunar impact-flash observing on an overexposed crescent Moon.*

When watching the Earthlit (dark) side of a crescent or quarter Moon for lunar impact flashes, the observer intentionally exposes Earthshine to roughly `3–10%` of full scale so faint flashes stand out cleanly. At that exposure, the sunlit lunar crescent is heavily saturated (`100%` ADU) with an adjacent blooming/scattered-light glare gradient.

The flash detector itself and **Auto-tune** already account for this exposure regime: **Auto-tune** measures only the selected Earthshine area (`3–10%`), and **Flashes** mode enables **Ignore brighter than `30%`** by default, leaving the sunlit side out of detection and the global MAD noise floor. However, the **guiding lock**, **automatic frame stabilisation**, and **glare boundary** have three concrete weak points in this scenario:

1. **Automatic stabilisation (`FrameStabilizer`) locks onto the glare edge or fails on faint Earthshine.** [Frame stabilizer](src/session/frame_stabilizer.cpp#L104-L158) caps automatic patches at `128×128 px` (often too small to clear the `3×` noise contrast floor on quiet Earthshine maria) and ranks candidates with `≤ 15%` saturated pixels by raw variance—which steers selection directly onto the seeing-sensitive blooming glare edge next to the overexposed crescent rather than stable Earthshine terrain.
2. **Guiding and manual lock boxes (`FeatureLock`) are dominated by saturated edges.** [Feature lock](src/guiding/feature_lock.cpp#L311-L463) refuses any box with `> 50%` saturated pixels (`kMaxSaturatedFraction = 0.50`) and computes both the gradient structure tensor (`kMinStructureRatio = 0.10`) and zero-mean normalised cross-correlation on raw linear ADU. A `100% → 5%` saturated boundary carries ~400× more squared gradient energy than `5% → 9%` Earthshine craters, so a box straddling a smooth overexposed limb or terminator is either refused as one-dimensional or slides along the edge as seeing/blooming varies.
3. **Residual seeing wobble right outside the `Ignore brighter than` cutoff.** Because the glare gradient drops steeply from `100%` to `5%`, a 1–2 px atmospheric shift or slight stabilisation lag right along the `30%` exclusion edge can push adjacent unmasked pixels over `Kσ` and create false triggers along the terminator or glare halo.

### Proposed work

1. **Glare-aware automatic stabilisation with larger Earthshine fallback patches** ([src/session/frame_stabilizer.cpp](src/session/frame_stabilizer.cpp)):
   - Rank **zero-saturation** (`0%` clipped) candidates ahead of partially saturated candidates instead of sorting all `≤ 15%`-saturated boxes purely by raw variance, so automatic stabilisation prefers true Earthshine features (maria/highlands or the curved dark limb) over a blooming glare rim.
   - When `128×128 px` zero-saturation candidates lack contrast (`< kMinContrast`), retry with larger patches (`256×256` / `384×384 px`, bounded by frame size) so `FeatureLock`'s built-in `3×3` / `4×4` binning lowers pixel noise and extracts reliable lock contrast from faint Earthshine automatically.
2. **Highlight-safe locking on mixed overexposed/Earthshine boxes** ([src/guiding/feature_lock.cpp](src/guiding/feature_lock.cpp), [src/guiding/lock_tracker.cpp](src/guiding/lock_tracker.cpp)):
   - Evaluate a soft highlight clamp or saturated-pixel exclusion (for example, capping/masking clipped pixels and their immediate blooming fringe in the structure check and ZNCC template when a region mixes saturated sunlit crust with faint Earthshine) so faint Earthshine detail and dark-limb geometry remain usable without degrading normal sunlit-Moon or planetary `DiskCentroid` tracking.
   - Verify template-refresh behaviour (`LockTracker`) on long Earthshine runs where the sunlit terminator slowly advances across craters.
3. **Optional glare-halo margin on `Ignore brighter than`** ([src/detection/flash_detector.cpp](src/detection/flash_detector.cpp)). Taken over by [Feature-79](implemented%20features.md#feature-79--fewer-false-flash-candidates-on-an-earthlit-crescent) item 1 (13 December 2026):
   - Add a small spatial dilation (margin of a few pixels, configurable or automatic) around pixels excluded by `mean_[i] > ignoreAboveShare` so seeing-induced glare flicker at the `30%` boundary cannot trigger false flash candidates while keeping interior Earthshine sensitivity unchanged.
   - Reflect the dilated exclusion margin in the **Excluded mask** preview overlay so the observer sees the exact protected band around the sunlit limb and terminator.

### Validation and acceptance

- **Synthetic overexposed crescent test:** Generate a high-dynamic-range lunar sequence with Earthshine at `4–8%` (maria, highlands, faint craters, curved dark limb), a `100%`-saturated sunlit crescent with a realistic seeing-wobbling glare halo, mount drift, and injected faint Earthshine test flashes. Verify that:
  - Automatic stabilisation locks onto stable zero-saturation Earthshine / dark-limb structure instead of the blooming glare edge.
  - Guiding lock holds sub-pixel accuracy without sliding along the terminator.
  - Flash detection produces zero false triggers along the `30%` glare boundary while recovering the injected Earthshine flashes.
- **Real Earthshine field check:** Replay a real overexposed-crescent Earthshine SER recording (once captured) and confirm steady guiding/stabilisation lock, quiet glare rim, and recovered test flashes without sacrificing interior Earthshine sensitivity.

---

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

## Feature-73 — Measure an area: a histogram for a box you draw, and the Moon's phase

*Proposed on 10 December 2026, after the maintainer asked how an observer measures the earthshine level the documentation asks for.*

### The gap

The MANUAL (chapter 5, step 2) and the [camera settings guide](CAMERA_SETTINGS_GUIDE.md) tell the observer to set the earthshine at 3–10% of full scale "with the histogram". The Histogram panel shows only the whole frame ([src/ui/histogram_panel.h](src/ui/histogram_panel.h)). On a lunar flash field the whole frame mixes four populations: the dark sky, the earthshine, the glare and the saturated crescent. Finding the earthshine's hump among them takes experience, and its position cannot be read as a number.

An area measurement already exists, but only inside the Auto-tune window and only for Flashes. **Draw earthshine box** reports "the box is at X% of full scale, the sky beyond the Moon's edge at Y%" ([src/ui/mainwindow_autotune.cpp](src/ui/mainwindow_autotune.cpp#L272), `findEarthshine` and `measureBrightness` in [src/autotune/auto_tune.h](src/autotune/auto_tune.h)). The other aims have no area readout outside Auto-tune:
- Shadows: the brightest sunlit areas at 60–80%;
- Sky: the sky at 8–30%;
- time-lapses: nothing saturated on the planet or the Moon.

Setting an ROI on the camera works as a workaround, but it changes what is recorded.

Since Feature-74 (2026.12-02) the Auto-tune window shows a histogram of the earthshine area for impact flashes, from `areaHistogram` in [src/autotune/auto_tune.h](src/autotune/auto_tune.h), and the plot it uses is shared ([src/ui/histogram_plot.h](src/ui/histogram_plot.h)). The Measure box would reuse both.

Observers also choose their nights by the Moon's phase, from about 10% lit to 50% or more depending on the telescope. SeleneWatch computes the illuminated fraction for Lunar Atlas solves (`computeLunarEphemeris`, `phaseFraction` in [src/display/local_lunar_solver.h](src/display/local_lunar_solver.h)) but shows it nowhere while watching.

### Proposal

1. **A Measure box on the preview bar**, beside **Lock box**, **Mask** and **ROI**.
   - The observer drags a box in camera pixels.
   - It is for display only. It does not change detection, the camera, clips, recordings or any saved evidence.
   - **Clear** removes it.
   - SeleneWatch keeps one box per workspace and remembers it as a display preference, not as a detection setting.
2. **The Histogram panel switches between Whole frame and Box.** For the box it shows:
   - the histogram of the box's samples, with the same rules as the whole frame (native ADU, Bayer samples as delivered, the existing fit-range and log options);
   - the level, as a share of full scale;
   - the share of samples at 0 and the share at the maximum code.
3. **The level is Auto-tune's measurement, not a new one.** The box readout calls `measureBrightness`:
   - the median, or the 99.9th percentile where the aim is "the brightest areas";
   - the share at 0.
   The same box therefore gives the same number in the Histogram panel and in Auto-tune. One implementation of each behaviour ([DEVELOPER.md](DEVELOPER.md), principles).
4. **The aim for the current mode is shaded on the plot**, from the same place that defines Auto-tune's aims:

   | Mode | What to measure | Aim |
   | --- | --- | --- |
   | Flashes | The earthshine | 3–10% |
   | Shadows | The brightest sunlit areas | 60–80% |
   | Sky (both watches) | The sky | 8–30% |
   | Time-lapse, Lunar Atlas | The target | None saturated (no band) |

   The readout says in plain words whether the box is below, inside or above the aim. It does not change any setting.
5. **The Moon's phase in the Moon panels.**
   - Flashes, Shadows and Lunar Atlas show the illuminated fraction and whether the Moon is waxing or waning, for example *Moon 42% lit, waxing*.
   - The time is the frame's capture UTC: the current time live, and the recording's time on replay.
   - An undated recording shows no phase.
   - The value is also written to the session journal at Start.
   - It is information only. There is no warning past 50%, because the limit depends on the telescope and the sky.

### Open questions for the maintainer

- Should the Measure box follow the Moon when **Stabilize detection** or the feature lock tracks a drift? Camera-fixed is simpler, and matches the mask (Feature-72). The earthshine drifts slowly, so a camera-fixed box may need redrawing during a long run.
- Should the box's level be recorded in the session journal when Monitoring starts? It is a measurement of the evidence's exposure, but it describes only the observer's box.
- Should **Draw earthshine box** in Auto-tune and the Measure box become one box, so that drawing one fills in the other?

### Validation

- **Core tests:**
  - On a synthetic frame with known populations, the box histogram equals the histogram of the same pixels cropped out.
  - Its level and share at 0 equal `measureBrightness` on the same area, for mono, 16-bit and Bayer frames.
  - A box partly outside the frame is clipped.
- **Phase test:** the illuminated fraction matches published JPL Horizons values (quantity 10) within 1% at several dates, waxing and waning.
- **UI tests:**
  - the Measure tool draws, clears, and is remembered per workspace;
  - the Histogram panel switches scope;
  - the aim band follows the mode;
  - every new control has help and fits a small laptop screen.
- **Desktop end-to-end test:** a screenshot of a box on the synthetic Moon's earthshine with its readout.
- **At the telescope:** compare the box level with Auto-tune's on a real earthshine field.

---

---
## Feature-76 — Detector follow-up

**Status on 12 December 2026.** The [baseline and alignment work](docs/detector-baseline.md#phase-2-comparison-12-december-2026) and [experimental flash option](docs/matched-flashes.md#feature-76-integrated-test) are complete. A second alignment patch recovered the missed candidate at frame 81 of `FDS_moon_2.avi` with warm-up enabled. Enhanced detection at score 20 recovered 149 of 304 injected spots against 121 with the switch off. The score was chosen after looking at controls. The number of independent observing hours is still too small to establish the false alarm rate.

The work below is proposed. Start with independent flash validation. Keep the production defaults until the evidence for each watch has been reviewed separately.

### 1. Flashes — validate the existing option

- Freeze K, the area limits, score 20, alignment and confirmation before opening a held-out set of whole nights. Replay identical frames with the option off and on. Include different cameras, image scales, lunar phases, seeing, drift, hot pixels and glare. Keep the known positives as regression checks. Count independent events, group repeat triggers, and review additional and missed clips without showing which method found them. Keep unresolved events separate.
- Compare false events per searched hour with uncertainty, the fraction of time actually searched, known events recovered, and injected recovery by brightness, width and duration. Record warm-up, lock losses, limited patch searches, fit limits and unsupported Bayer input. Repeated or ping-pong clips can exercise timing and injections but add no independent hours.
- Run a live camera at representative frame rates and regions of interest with alignment and clip writing active. Compare Feature-77 load, frame time, delivered FPS, gaps, SDK drops and unsaved clips with the option off and on. Check pixels and timestamps. Require a reproducible recovery gain, no lost standard events and enough independent controls to rule out an unacceptable increase in false alarms before considering a default change. Agree the tolerable rate and required observing time before evaluating those controls.

### 2. Flashes — investigate remaining misses offline

**First comparison complete, 12 December 2026.** The [below-K experiments](docs/faint-flashes.md) found 92 of 155 missed injections stayed below K. A second search at score 20 recovered none of those 92. A known-location check found no gain from increasing the search budget. Keep the current defaults. The [two-exposure follow-up](docs/faint-flashes.md#combining-exposures-before-the-shape-checks) traced the rejection reasons and tested combining the signal before fitting. At score 20 it recovered one extra injection on repeated NASA footage with no extra control peaks. At 16 it recovered three and produced 12 extra control peaks. No live change is proposed. Independent validation remains open.

- Separate misses with no pixel above K from those rejected by the fit, mask, ceiling, alignment or learning. The present fit requires an above-K seed. Compare a bounded search for fainter peaks against the current option at a matched false-event rate. Test different spot widths, subpixel centres and signals split across consecutive exposures. Keep one-frame flashes in the tests.
- Measure false responses near the glare boundary, sharp lunar detail, single-pixel defects and imperfect registration. Check residuals around lock loss and reacquisition, including newly exposed terrain. Try local noise or alignment uncertainty estimates only where the measurements identify a failure. Keep the standard detector available when additional work reaches its limit.

### 3. Shadows — measure moving silhouettes

**First comparison complete, 12 December 2026.** The [motion experiment](docs/shadow-motion.md) raised recovery from 77 to 121 of 180 injected crossings. It added no trigger frames in about 171 seconds of usable controls. The rule was adjusted after inspecting two recordings. It skipped the crowded NASA crossing, and the second detector roughly doubled processing time. Retain the single-frame path and current defaults.

**Shared search tested offline, 12 December 2026.** [Reusing the standard measurements](docs/shadow-motion.md#sharing-the-standard-measurements) retained all 121 recoveries. The original motion rule added eight trigger frames on 20 more recordings. Requiring stable alignment and a middle position within eight pixels of the prediction added none in 626.56 eligible seconds. Some of these clips informed the rule. On a new background the tighter check recovered 16 of 80 injections against 9 with standard detection. Mean processing time on the 1080p ISS replay rose from 14.07 to 14.76 ms. The maintainer approved an opt-in **Enhanced shadow detection (experimental)** control with the eight-pixel rule and no new sensitivity setting.

**Integrated on 13 December 2026.** The [integrated replays](docs/shadow-motion.md#integrated-detector-checks) reproduced both recovery comparisons. Standard peaks were preserved on 27 controls. The GUI, profiles, batch scanner and CLI offer the option, off by default. Longer independent replays, real faint crossings and a live performance check remain open.

- Replace the [historical probe](docs/detector-baseline.md#shadows) comparison with paired controls using production alignment and injections into native frames before registration. Vary contrast, size, velocity, exposure blur and distance to the limb. Repeat the marginal frame 60 case and the [real ISS crossing](docs/detector-baseline.md#shadows-and-sensitivity-to-the-noise-estimate) at frames 583–594.
- Compare the current dark-patch and limb tests with motion along a short path. Check real ingress and egress, seeing, guide corrections and exposed strips. Score whole transits recovered, first detection delay, missed single-frame crossings and false events per searched hour. Review unchecked limb cases separately.

### 4. Fast and Slow Sky — validate each exposure regime

- Extend the [synthetic drift comparison](docs/detector-baseline.md#fast-and-slow-sky) to real star fields with changing sky brightness, clouds, rotation, hot pixels and interrupted drift lock. Pair drift compensation off and on. Inject trails before alignment with realistic exposure blur, including trails crossing stars and frame boundaries.
- For Fast Sky compare sensitivity to short faint streaks and isolated flashes. For Slow Sky test longer trails, slow changes, reference learning and rearming. Measure recovery by speed and brightness, duplicate triggers, lost coverage and false events per searched hour separately for each watch. Evaluate a line or motion test offline if the controls show a benefit.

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

## Feature-84 — Time-lapse sharpening: preview fixes, better wavelets and deconvolution

*Proposed on 17 December 2026 after the observer compared **Process time-lapse** with AstroSurface's wavelets and deconvolution, which gave clearly better results on the same target. This is an analysis of the source. No code has been changed.*

### Observer report

1. At **100%**, the preview already looks enlarged and individual pixels are visible.
2. When the wavelet sliders move, the **Before** image changes brightness as well as the **After** image.
3. The sharpening is much weaker than AstroSurface's wavelets with deconvolution.

### Bug 1 — 100% is not one screen pixel per image pixel

[PreviewWidget::imageRect](src/ui/preview_widget.cpp) scales the image by `zoom_` in Qt's device-independent pixels. Nothing divides by `devicePixelRatioF()`. This workstation runs Windows at 125% (AppliedDPI 120; the screens report 1536×960 and 2048×1152 logical pixels). **100%** therefore draws each stack pixel on 1.25 physical pixels. When the image is not reduced, [paintEvent](src/ui/preview_widget.cpp) turns smoothing off, so nearest-neighbour scaling repeats every fourth row and column. That is the blocky look. At 150% and 175% it gets worse. The same widget is used by the main preview and the time-lapse view, so their 1:1 is also wrong on a scaled display.

- **Fix:** zoom in device pixels (`effective = zoom / devicePixelRatioF()`). Keep the readout, the zoom buttons, the synchronised pan and `framePosition` consistent with that. Fit mode is unaffected.

### Bug 2 — Before follows the After stretch

[ResharpenDialog's preview update](src/ui/resharpen_dialog.cpp) calls `resolveStretchLevels(*refFits, ...)` with `refFits` = the sharpened stack (or the sharpened best stack). It then tone-maps both **Before** and **After** with those levels. With Auto stretch, [computeAutoStretchLevels](src/timelapse/stack_processor.cpp) takes the white point from the maximum of a 3×3 median and the black point from the 0.1% quantile. Sharpening adds bright overshoot at the limb and the craters' edges and clips dark undershoot to 0. Both levels therefore move with every slider, and the unchanged Before is redrawn brighter or darker.

There is a second consequence. In the After image and in the exported video, a stronger setting raises the white point, so the whole Moon gets darker. This hides part of the gain from the sharpening.

- **Fix (recommended):** take the stretch levels from the *unsharpened* stack (the current stack or the best stack, whichever is used today). Apply the same levels to Before and After so that only the sharpening differs. Let sharpened overshoot clip in the display. Use the same rule in [the exporter](src/timelapse/video_exporter.cpp) so a stronger sharpening does not dim the video. *Maintainer decision:* the exporter change alters existing videos' brightness for the same profile.

### Bug 3 — The cropped GIF is not the size seen on screen

[setExportCropFromPreview](src/ui/resharpen_dialog.cpp) stores the crop with `frameRegionDisplaySize` from [PreviewWidget](src/ui/preview_widget.cpp). This is the box's size on screen in Qt's device-independent pixels. [croppedVideoFraming](src/timelapse/video_exporter.cpp) then resizes the crop to that size with Lanczos. The cropped GIF keeps that size through FFmpeg (`preserveGifSize`). Two things go wrong:

1. **The size is in scaled pixels, not screen pixels.** At 125%, the GIF is 80% of the size seen on screen. The observer's exports of 17 December 2026 show this. `realigned_Custom_20261217-152600-204`: a 986 × 426 px crop was drawn one wheel notch below 100% (wheel steps are ×1.25), at 80%. At 125% scaling this shows exactly one stack pixel per screen pixel, so the screen showed full resolution. The GIF, however, was written at 789 × 341 (774 × 341 after the overlap trim), resampled to 80% and smaller than on screen. `sharpened_Custom_20261216-210152-456` is the same: 838 × 454 → 670 × 363, also ×0.80. `realigned_Custom_20261217-152428-696` was drawn at 51% (three notches out): 859 × 422 → 440 × 216.
2. **The magnification is fixed when the box is drawn.** Zooming afterwards to inspect the area does not change the export. The only sign is the status line under **Apply crop to** (`… px crop → GIF … px`).

- **Fix:** record the magnification in device pixels (multiply by `devicePixelRatioF()`). Together with Bug 1, a box drawn at **100%** then exports one stack pixel per GIF pixel, and a box drawn at 200% doubles it. *Maintainer decision:* either keep the magnification from when the box was drawn and show it in the status (e.g. *GIF at 80% — smaller than the stack; zoom to 100% and redraw for full resolution*), or follow the zoom shown at export time. Warn when the GIF would be smaller than the stack's pixels, because that discards resolution.
- **Test:** at device pixel ratios 1.0, 1.25 and 1.5, a box drawn at 100% and 200% gives a GIF of exactly 1× and 2× the crop. A box drawn at Fit reports its reduction before export.

### Why the sharpening is weak

The sharpening runs in [applyLinearSharpening](src/timelapse/stack_processor.cpp) on linear [0, 1] data: optional bilateral denoise, then 4 à trous B3-spline layers, then unsharp mask, then a clip to [0, 1]. Here are the causes, most important first:

1. **An absolute threshold removes the finest detail.** Every wavelet layer uses `tau = threshold + 4·denoise·σ`, and `threshold` is the shared **Noise threshold** (default 0.004). Detail smaller than 0.004 of full scale is kept but not boosted, even with denoise at 0. On a lunar stack the fine-scale (1–2 px) contrast of craterlets and rilles is often of that order, so it is precisely the detail left unsharpened. The same constant is used on every layer. For white noise, however, the B3 à trous layers' noise falls roughly as 0.89, 0.20, 0.086 and 0.041 σ (Starck & Murtagh), so one constant is far too strict for the fine layer and meaningless for the coarse ones. It also does not change with the target's brightness or the stack's noise.
2. **No deconvolution.** A lucky-imaging stack is blurred by residual seeing and the optics. That blur is close to a Gaussian or Moffat profile. AstroSurface, ImPPG, Astra Image, Siril and PixInsight all restore it by deconvolving with a PSF. Lucy–Richardson with a Gaussian PSF is what ImPPG uses, and what the Astra Image author recommends for the Moon. Boosting wavelet layers only raises the contrast of existing detail; it does not undo the blur. Wiener deconvolution with a measured PSF is the AstroSurface lunar workflow described by Marco Lorenzi and on Webastro.
3. **Few fixed layers.** There are four dyadic layers (about 1, 2, 4 and 8 px). RegiStax offers six, dyadic or linear with adjustable sizes, plus linked layers. Whether the blur falls between 1 and 2 px depends on the image scale, and nothing can be tuned there. The gain is capped at ×6 (strength 5). This may be enough once the threshold problem is fixed, but it should be measured.
4. **The stretch eats the gain.** See Bug 2: the white point follows the sharpened overshoot.
5. **Colour is sharpened per channel.** R, G and B are sharpened separately, which amplifies colour noise and makes the edges fringe. The usual practice is to sharpen luminance only.
6. **Nothing controls ringing.** Large gains and unsharp mask produce dark rings at the limb and the terminator. The final clip to [0, 1] hides some of the undershoot but not the halos. PixInsight and ImPPG both offer a deringing option.
7. **Possibly the stack itself.** Stacks use one global shift per frame ([stackBurst](src/timelapse/stack_processor.cpp), Lanczos warp). AutoStakkert and AstroSurface use many alignment points, which follow the local seeing distortion across a large lunar field. Sharpening cannot fully recover detail that was blurred by misregistration. This is already on the list of ideas below. **The observer gave AstroSurface SeleneWatch's FITS stack** (17 December 2026), and it produced much better results. On that comparison the gap is in sharpening, not stacking. Multi-point stacking remains a separate improvement.

### What other tools do

| Tool | Licence | Sharpening |
| --- | --- | --- |
| AstroSurface | Freeware, closed | Wavelets–deconvolution tool; Wiener deconvolution with a star image as the PSF; denoise; for the Moon usually deconvolution first, then light wavelets |
| RegiStax 6 | Freeware, closed | Six wavelet layers, dyadic or linear with adjustable sizes, default or Gaussian filter, a denoise per layer, linked layers |
| waveSharp | Open source (check licence before reading code) | Successor to RegiStax wavelets by the same author |
| ImPPG | GPL-3 (do not copy code) | Brightness normalisation → Lucy–Richardson with a Gaussian PSF (σ, 30–70 iterations, optional ringing prevention) → unsharp mask |
| Siril | GPL-3 (do not copy code) | Richardson–Lucy (multiplicative or gradient), Wiener, blind PSF estimate (ℓ₀ descent, multiscale), early stopping against ringing |
| PixInsight | Commercial | Regularised deconvolution with deringing; à trous multiscale linear and median transforms; the median version sharpens without ringing |
| Astra Image | Commercial | Wavelets and several deconvolution methods; Lucy–Richardson recommended for the Moon |

All the algorithms are published (à trous wavelets by Starck & Murtagh; Richardson 1972, Lucy 1974; Wiener). SeleneWatch can implement them with OpenCV (Apache-2.0) and keep BSD-2-Clause. No new dependency is needed.

### Proposal

**Step 0 — Reference case.** The observer has already processed a SeleneWatch `stacks/*.fits` in AstroSurface, with much better results. Keep that stack, AstroSurface's settings and its output as the reference case for the steps below.

**Step 1 — The three preview and export bugs** as described above, plus a test for each. On a display at 125% the 100% button must draw one image pixel per device pixel. Before must not change when only sharpening settings change. A GIF crop drawn at 100% must export at the stack's resolution.

**Step 2 — Wavelets that behave like the familiar tools.**
- Use a noise-relative threshold per layer: `k · σ_layer`, where σ comes from a robust MAD of the finest layer and the known ratios for the other layers. Separate it from the unsharp mask's threshold. Default to no threshold when denoise is 0.
- Offer six layers, with a choice of dyadic or custom (linear) scales.
- Sharpen luminance only for colour stacks, keeping the colour ratios.
- Widen the gain range, or use a RegiStax-like scale, only once Step 0 shows it is needed.
- Add a halo guard that limits the overshoot to a fraction of the local range of the unsharpened image.

**Step 3 — Deconvolution.**
- Lucy–Richardson with a Gaussian PSF (σ in pixels) and an optional Moffat PSF. Settings: iterations (0–100), damping or regularisation against amplified noise, and a deringing option near the limb and the glare edge.
- A Gaussian kernel is separable and symmetric, so each iteration is two OpenCV blurs. This should be fast enough for an interactive preview on the visible area plus a margin; measure it.
- **Measure the PSF:** estimate σ from the edge-spread profile across the sunlit limb, or from a star stack when one exists. This follows the observer's preference for measured values over guesses.
- Optional Wiener deconvolution with a loaded PSF image, as in AstroSurface.

**Step 4 — Order and presentation.** Denoise lightly, then deconvolve, then apply wavelets, then the optional unsharp mask, all on linear data. Add a split or blink comparison at 100%. Add a few named starting points (Moon, Planet) that are measured on the reference case, not invented. Record every setting in `sharpening_profile.json` and the FITS header, as now. `stacks/` stays untouched.

### Acceptance

- A test at device pixel ratio 1.25 and 1.5 shows that 100% maps one image pixel to one device pixel and that the zoom readout matches. Before's levels are identical while only sharpening settings change.
- Synthetic tests: a known lunar-like image blurred by a Gaussian of known σ, with Poisson and read noise. Deconvolution with that σ lowers the error against the original and does not create rings beyond a set limit at a step edge. The PSF estimate from the limb recovers the σ within a stated tolerance. Noise-relative wavelets boost sub-threshold detail that the current version leaves untouched, without boosting a flat noise field beyond a stated ratio.
- Colour stacks keep their colour ratios after sharpening, within tolerance.
- The reference case from Step 0 is processed with the new tools and compared side by side with AstroSurface. The observer judges the result. The comparison images are labelled with the settings used.
- Preview time for deconvolution on a 2 MP and a 12 MP stack is measured and reported, with a bounded interactive preview.
- Existing profiles load and produce the same output until the observer changes a setting, or the change is stated in the release notes.

### Implementation status, 17 December 2026

Steps 1 to 4 are implemented, except the named starting points, which wait for the reference case. The observer still has to judge the reference-case comparison with AstroSurface.

- **Bug 1:** `PreviewWidget` zoom counts device pixels. `zoomCountsScreenPixels` renders at the screen's ratio and checks that each image column and row appears exactly once at 100%. CTest also runs it under `QT_SCALE_FACTOR` 1.25 and 1.5. The zoom readout, the wheel steps and Fit all count device pixels.
- **Bug 2:** the preview and the exporter take stretch levels from the unsharpened reference stack: the raw stack, or its re-aligned copy when re-aligning. The window test checks that Before's image stays identical while the USM amount and deconvolution change. `exportStretchLevelsComeFromTheUnsharpenedStack` checks the export: a 0.9 overshoot in the sharpened stack no longer sets white, and the unsharpened maximum maps to 65535 instead of about 32768.
- **Bug 3:** the crop keeps Feature-70's rule that its size is captured when it is drawn. The size is now taken in device pixels, so a crop drawn at 100% exports at the stack's resolution. The readout states the magnification ("at N% of the stack's pixels") and warns below 100%. When the view's zoom later differs, the readout says so and suggests drawing the crop again. The observer may still choose to have the crop follow the current zoom.
- **Wavelets:** there are six layers, with doubling (1–32 px) or linear (1–6 px) steps. Each layer's white-noise ratio is computed from the B3 kernels; the doubling ratios match Starck & Murtagh's 0.889, 0.200, 0.086, 0.041, 0.020, 0.010. The noise floor is 3 · denoise · σ_layer, with σ from the MAD of layer 1. Measured on a synthetic test with fine detail of 0.002 on noise of 0.0003:
  - The earlier shared threshold (0.004) left the detail unchanged (gain 1.00).
  - The measured floor boosted it 3.00×.
  - On flat noise, full suppression reduced the noise to 0.13 of its level, and no suppression amplified it 2.96×.
- **Colour, halo guard:** brightness-only sharpening uses Rec.709 luminance and keeps colour ratios. On the test, the spread of the G/R ratio was 0.0055 before sharpening and 0.0054 after, against 0.0150 with per-channel sharpening. A halo guard of 1 leaves no overshoot beyond the 5 × 5 input range.
- **Deconvolution:** Lucy–Richardson (with Dey et al.'s total-variation regularisation) or Wiener, using a Gaussian, Moffat or star-image blur, with deringing at strong edges. On a lunar-like test scene blurred with σ 1.6 plus noise, the RMS error inside the disc was:
  - 0.0271 blurred
  - 0.0207 after Lucy–Richardson
  - 0.0216 after Wiener
  - 0.0208 with a Moffat blur
  - 0.0207 with a star image

  On a 0.58 step edge, the ring was 0.0725 without deringing and 0.0041 with it.
- **Limb measurement:** this is an erf fit across the lit limb. Expected values are √(σ² + 1/12) because of pixel sampling:
  - σ 1.0 measured 1.108 (expected 1.041).
  - σ 1.5 measured 1.560 (expected 1.528).
  - σ 2.2 measured 2.233 (expected 2.219).

  On stack 61 of the 16 December run it measured 2.21 px (quartiles 1.94–2.42, 26 profiles). The limb is not a perfect edge, so the dialog calls the value an upper bound.
- **Timing:** measured in the Debug build on the 1280 × 960 (1.2 MP) stack and a tiled 12 MP copy. A Release build is faster. The preview runs on the visible area.

  | Step | 1.2 MP | 12 MP |
  |---|---|---|
  | Lucy–Richardson, 30 iterations | 0.97 s | 2.2 s |
  | Lucy–Richardson, 30 iterations, with regularisation | 1.4 s | 6.5 s |
  | Wiener | 0.24 s | 1.8 s |
  | Wavelets, 6 layers | 0.10 s | 1.05 s |

  2 MP was not measured separately.
- **Order:** pre-denoise, then deconvolution, wavelets, unsharp mask, halo guard. A **Blink** button swaps After with Before twice a second.
- **Profiles:** a profile without the new keys loads with the shared threshold, per-channel colour, no halo guard and no deconvolution, so it reproduces its earlier output. New profiles default to the measured noise floor and brightness-only sharpening, so the same slider values give a different result there. The first release notes must say so.
- **Still open:**
  - The reference-case comparison with AstroSurface, labelled with its settings.
  - Measured Moon and Planet starting points.
  - A preview-time check in the Release build.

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

## Feature-93 — Watch lunar flashes together

**Draft for discussion, 20 December 2026.** An optional collaboration mode for the live **Flashes** watch. All controls, defaults and targets below are proposals.

**Agreed direction, 20 December 2026.** Recovering evidence below a station's normal trigger threshold is a core goal. Give observers time to save the original frames even when solving the earthlit Moon takes longer than the available history. Keep independent detections and measurements prompted by a partner separate throughout.

### The moment we want at the telescope

You see one bright frame. Before you have decided whether it looks like a sensor hit, a quiet chime sounds. The Moon in the group panel shows two small overlapping circles. Select them and you see the two observations side by side.

> **Possible match · 2 stations · 1 frame at each**
>
> North Ridge and Olive Grove · 21:14:08 UTC · estimated times 18 ms apart · positions 6 km apart
>
> **Compare observations** · **Open my frames** · **Mark for morning review**

Illustrative numbers only. The comparison shows how uncertain each measurement is and why the pair qualified. A second telescope can give a faint, single-frame signal a reason to be investigated. Even a close match can have another explanation, such as a satellite glint. [NASA's lunar impact monitoring programme](https://www.nasa.gov/meteoroid-environment-office/about-lunar-impact-monitoring/) describes why it uses simultaneous observations.

**Keep every local candidate.** A match raises its priority for review. Silence from the group never rejects it. A smaller telescope may have missed it, the other camera may have been between exposures, or the other observer may simply have lost the network. No automatic impact verdict, change to detector thresholds, or deletion of evidence.

### Start a private watch

1. In Preview, choose **Watch together → Create group**. Give the night a name and a closing time in UTC. Send each observer a separate invitation through a channel you already use. No public directory or permanent account needed for the pilot.
2. **Join group** accepts a pasted invitation or QR code. Show the service operator and address, group, expiry, who can see and retain reports, and a sample of exactly what leaves the PC. Choose a nickname and a station label. Before granting access, the host verifies the pending join with the intended observer over the original channel using a short matching code. Allow a member to follow along without publishing.
3. **Check my station** tests the clock, lunar solve and relay with the present camera settings. Offer **Share solved reports** and, separately, permission for automatic SkySolver uploads for this watch. Both start off. Show how to fix each failed check and let the observer retry or continue locally.
4. Start Monitoring as usual. Recheck readiness after the camera reopens. Only a station that has opted in and passed the checks can publish. **Pause sharing** and **Leave group** remain available without stopping capture. Show outstanding work and allow a deliberate finish after Monitoring stops. Never carry consent or pending uploads into another night.

### Choose how much work to take on

Each observer chooses how to respond for this watch. The host cannot increase another station's workload. Show the choice beside each station so the group knows who can look for faint signals. Keep publishing one's own reports, sending early notices and returning check results as separate permissions.

| Participation | On an early notice | On a complete solved report |
| --- | --- | --- |
| **Follow only** | Skip | Display the report |
| **Compare my detections** (suggested starting choice for observers) | Skip, with no extra history or temporary holds | Compare against my own independent detections. No new search, solve or recording. **No matching trigger** says only what the detector recorded. |
| **Recover supporting evidence** (opt in) | Hold a short interval if local limits allow | Compare my detections first. If needed, look for a fainter signal in the available frames and return the outcome with permission. |

Deliver early notices only to stations accepting them. A complete report means the solved comparison record with time, coordinates, uncertainties and measurement details described below. Nobody has to download another station's raw video to perform a check. Allow a station to switch back to comparison only immediately. Release outstanding temporary holds and stop accepting new recovery work.

### Know when a station can report

| Check | Before observing | During the watch |
| --- | --- | --- |
| UTC | Use the existing [clock comparison](src/session/clock_check.h). Show Windows sync status, measured server minus PC offset, round trip and check time. Require a recent successful comparison for host-timed cameras. Offer guidance on enabling OS synchronisation. SeleneWatch never sets the clock. | Repeat at a conservative interval appropriate to the time service. Record each result against the run. Detect clock steps against monotonic time. Pause publication when the comparison is stale, inconsistent or outside the agreed limits. Recheck before resuming. Never apply a later reading across a clock step. |
| Lunar position | Try the same stack, stretch, scale checks and solver policy as for a real candidate on fresh Preview frames. Show the fitted limb and landmarks for inspection, which solver succeeded and how long it took. Offer a separate test of the online path with permission. | Show the last success, failure and age. Recheck after a change of field, scale or orientation and after a loss of lock. A successful Preview solve cannot supply coordinates for a later flash. Keep trying on fresh data after clouds pass. |
| Connection | Check membership and a round trip to the private group without creating a candidate. | Distinguish connected, catching up, offline and expired. Show the last successful exchange, queued reports and any that could not be sent. |

Use the [time model](PROJECT_DESCRIPTION.md#5-time-model). The existing 100 ms clock warning is no measure of exposure accuracy. A well-synchronised PC can still timestamp a frame after readout and transfer. Keep the original frame UTC and its meaning. Derive a separate comparison interval using exposure duration, clock offset, drift, measurement uncertainty and any measured camera delay for this configuration. Record the assumptions. Unknown delay stays unknown. Allow a solved report with a good clock but poorly known camera timing to appear as **Timing uncertain**, ineligible for a match alert.

### Keep the right frames while the other station solves

Suppose North Ridge detects a flash at 21:14:08. Olive Grove receives an early notice three seconds later. Its own detector saw nothing strong enough to trigger. It holds a short interval around 21:14:08. When the solved report arrives 40 seconds later, those frames are still available even though ordinary history has moved on. These times illustrate the intended behaviour.

1. **Prepare the local history.** Offer **Recover supporting evidence** for this watch. Explain that it can save local clips automatically. Request 30 seconds if memory permits. Show requested and actual seconds, memory use and any shortfall. Retain references to original frames under the shared RAM ceiling. Keep the ordinary pre-event duration unchanged. Today [EventCapture](src/capture/event_capture.cpp) takes the whole ring when starting a clip, so simply increasing that setting would also lengthen every normal clip.
2. **Send an early notice.** Ask separately whether to share provisional times before a solve succeeds. For an eligible live trigger with reliable timing, send only the group-scoped station and run IDs, random report ID, capture UTC, time uncertainty and expiry. Send asynchronously before clip completion. Suppress test activity, including runs with injection enabled. A notice never appears as a candidate, increments a report count or sounds an alert.
3. **Hold a short interval.** Use the receiving station's own clock record to select frames around the reported time, including baseline and follow-up frames. Keep only the relevant references, adding arriving frames if needed. Bind each hold to its sender, group, run and report ID. Limit time uncertainty, age, bytes, concurrent holds and request rates per sender and overall. Merge overlaps. Duplicates cannot extend a deadline. Use monotonic time for expiry.
4. **Resolve or release.** Only a valid solved report from the same sender can complete its notice. Cancel on failed capture or solve where possible. Expire unfulfilled holds locally even if disconnected. Release them on leaving, revocation or a change of run. A solved report arriving first or alone can still use available history or existing recordings. Never substitute nearby frames for missing coverage.

Protect local acquisition, detection and ordinary recording first. Reserve headroom for incoming frames and the writer. Shorten extra history or decline new holds before risking normal capture. Bound the analysis queue, disk use and write rate too. Show what could not be recovered and why. At 1920 × 1080, 30 fps and two bytes per pixel, 30 seconds of pixels alone require about 3.48 GiB. Measure the actual cost from the camera's buffers.

### Keep a busy group within local limits

The history duration and the time allowed for a reply serve different purposes. Try **30 seconds of rolling history** and **up to two minutes from first receipt** for the selected frames. These are pilot settings. A two-minute wait retains only the short interval around a trigger. Keep provisional data in memory only. If the full report never arrives, release the references automatically, even offline. Frames still needed by the ordinary ring, another hold or the writer remain available to their owners. No temporary SER files accumulate.

- Set hard local limits before accepting work. As a starting experiment with five observers, allow one pending interval per partner and four in total, subject to a stricter shared byte limit. Count the bytes that will remain held as the ring advances, including any follow-up still to arrive. Reject an interval that cannot fit. Never silently raise the RAM ceiling.
- Enforce per-station and group rates at the relay and again locally. Combine overlapping frame ranges while keeping each request's own deadline. Bound the total span so repeated near-duplicates cannot keep an interval alive indefinitely. Discard expired notices on reconnect. A noisy station can be muted without leaving the group.
- Apply limits to solved reports too. Bound queued measurements, simultaneous solves, saved supporting bytes per night and disk write rate. Honour **Disk reserve**. Reuse an existing clip or one shared interval for several reports. Once a check finishes, release temporary references. By default save new raw clips only for qualifying support. Keep compact check results for negatives. Never evict saved evidence to admit new work.
- If overloaded, continue comparing independent detections. Show, for example, **Recovery paused · 3 holds · 640 MiB · 7 skipped**. Count skips by reason. Answer a full report at most once per station with a consolidated result, subject to permission and rate limits. A skipped check is never a negative. Avoid broadcasting a reply to every provisional notice.

### Solve the earthlit Moon

The observer reports that local solving can fail on earthshine. Collect representative failures and successes across glare, partial fields, blur and changing illumination. Compare local solver improvements and the automatic SkySolver fallback on the same stacks with permission. Check against identifiable landmarks. Measure wrong solutions as well as missed solutions, position error and time to a usable result.

### Could one good solve last the night?

**For discussion.** Try a guided start to **Watch together**. Frame the Moon at the intended exposure, settle the guide lock, check UTC and solve a fresh stack. Inspect the fitted limb and landmarks. When Monitoring reopens the camera, verify the readback and register fresh frames to the solved reference before declaring the map ready. Keep the solved stack, its geometry, time, camera configuration and uncertainty. Stations following the group or comparing individually solved clips need no guide connection.

The [guide lock](src/guiding/lock_tracker.h) measures displacement at the chosen feature. A crater can stay centred while the field turns around it. For example, 0.1° of rotation moves a point 1,000 pixels from that crater by about 1.75 pixels. The [live Atlas](src/display/lunar_atlas.h) also tracks shifts. Test whether the [time-lapse alignment](src/timelapse/stack_processor.h) can measure shift and rotation cheaply on occasional small stacks of earthshine. Check several well-separated landmarks against the original reference, including points away from the guide feature. A good fit near one crater alone cannot certify the field edge.

Keep the measured transform, residual errors and validity interval with the recent frame indices. Use the guide offset as a starting estimate. Verify the registration on the actual frames of interest. For an incoming report, project the lunar position back to the camera at the **reported time**. For a local trigger, map the measured pixel in the opposite direction. A current view after the telescope moved cannot locate an earlier flash.

Distinguish **Ready to search** from **Ready to report**. An approximate map may narrow the search and help preserve frames. A measured negative or a published location requires a verified fit at the position in question. Initially keep the saved-stack solve for publication. Test whether registration to a verified reference can eventually replace repeated full solves within a measured error limit. Label the method and reference age. Keep **Check with both** available for independent solver checks.

On lost tracking, stale measurements, inconsistent landmarks, unexpected scale or orientation changes, or a new camera crop, suspend use of the map and reacquire it. Follow the existing guiding safety rules. A mapping failure alone must leave ordinary capture available. Compare one initial solve plus checks against repeated full solves on multi-hour runs. Measure error at the centre, edges and limb, missed coverage, solver calls, CPU cost and time to a usable position. Include a stationary guide point with deliberate rotation elsewhere. Use these results to decide how long a reference can be trusted.

### From a saved trigger to a shared report

- Start with automatic, localised rises in completed live camera clips. Exclude Preview, manual saves without a position, replays, synthetic sources and clips containing injected data. Keep the existing journal for every trigger, including unwritten clips. Give each withheld report a local reason such as **No trigger frame**, **Clock check expired** or **No lunar solution**.
- Reuse the [flash worksheet measurements and stack](src/recording/flash_photometry.cpp). Solve once per stack and register each exact trigger frame to it separately. Use [the same solution checks and pixel projection as Lunar Atlas](src/display/lunar_atlas.h). Check optics scale where known. Withhold an ambiguous fit, failed registration, missing trigger frame or off-disk point. Never substitute the clip centre or a previous position.
- **Local only** is the default. **Local → SkySolver fallback** automatically tries SkySolver if local solving fails. **Check with both** requests both for each eligible stack and shows the separation of the two answers. A disagreement outside the error allowance holds the report for inspection. In this mode a missing second answer leaves it pending until timeout, then unsent. Two solvers on one camera still count as one observation.
- Send only the required derived image directly to [SkySolver](https://skysolver.app/) with separate consent, including for a test. Keep the group relay out of that exchange. Share the [Atlas client's](src/ui/lunar_atlas_client.h) request budget across automatic work, including retries and alternate stretches (currently eight requests per minute in the client). Respect throttling and timeouts. Confirm unattended use and service limits with the provider before enabling it. An online outage must leave local-only observing available.
- Send a **complete comparison record** using a versioned list of allowed fields. Keep a stable random report ID per trigger across retries, linked locally to its worksheet. Include station and run aliases, software version, onset, trigger and peak UTC and frame indices where known, exposure and cadence, time source and uncertainty, clock measurements, gaps, lunar latitude and longitude (north and east positive, degrees), position uncertainty, solver and fit quality. Include frame count, channel, peak excess above background, noise, saturation, motion and other quality flags. Mark missing values explicitly. Keep native counts in their own units.
- Keep raw SER, images, full light curves, exact Earth location, serial numbers, file names, paths and free-text logs local. Never upload the worksheet or its CSV wholesale. For follow-up, offer a separately approved export of selected measurements with a preview of every field. Keep group annotations beside the evidence, out of the original clip and out of public reports by default.

### Look for a signal below the local threshold

Project the partner's lunar coordinates into the local frames. Set the search region and exposure intervals from both stations' uncertainties before examining brightness. Measure the light curve at the predicted position against local background and earlier frames. Check adjacent frames, image motion, saturation and whether the bright patch follows the lunar surface or stays on one sensor pixel. Record the area, frames and number of positions tested. Calibrate on quiet intervals and deliberately displaced times and positions before choosing any significance threshold.

Save a short lossless supporting clip locally when the measurement qualifies, including the surrounding frames, original sample values, timestamps, indices, gaps and test marks. Follow the [evidence rules](PROJECT_DESCRIPTION.md#4-evidence-rules) for completion and immutable clips. Link existing evidence when it already covers the interval. Keep the partner's report ID, method, measured excess, noise, uncertainty and outcome in a separate record. Record valid non-detections too. Report a save failure explicitly.

With permission, return a measurement summary linked to the original report. Distinguish **Supporting signal**, **No significant signal**, **Outside field**, **Frames unavailable** and **Inconclusive**. Only use **No significant signal** with adequate coverage and a valid measurement. Show the observer the local frames and time-aligned light curves where available. Keep the group tally explicit, for example **1 independent detection · 2 supporting observations**. A prompted result can never generate a new notice, trigger another search, or supply an independent vote. If the normal detector also fired, link the records and count that station once.

### Tell the group when a station checked and found nothing

Show **Checked · no significant signal** only after a station has measured the requested place and time. Require usable frames covering the position and timing uncertainty, a reliable projection, a sound background measurement and sufficient sensitivity to state a local detection limit. Account for gaps between exposures as well as dropped frames. Glare, masking, missing frames, an uncertain clock or an unreliable solve can leave the result **Inconclusive**. A silent station stays **No reply**.

Attach the station, original report ID, interval and area actually examined, valid exposure count, coverage, measured excess, noise, detection limit in stated units and method version. The result confirms that a check took place. It cannot establish that the flash was absent. Avoid comparing raw counts between different cameras. Keep a station's result linked to its own evidence and count it once across retries.

> **Five stations · one independent detection**
>
> Two checked and found no significant signal. One compared triggers only and had no match. One could not check because the target was outside its field.

**Disk space and later review.** Offer a morning filter for candidates with checked negatives and show the size of the associated SER files, counting each file once. Flag other triggers, manual saves, supporting observations and bookmarks in the same clip. One weak trigger may share a file with the best observation of the night. Let the observer inspect the local frames and record a classification beside the clip. No number of negative replies authorises deletion or a false-positive classification. The [Feature-80 retention decision](PROJECT_DESCRIPTION.md#4-evidence-rules) applies to Fast sky only. Any future option to remove selected lunar recordings after local review needs a separate retention decision.

### Decide what deserves a chime

Each client compares the same group reports locally using a common, versioned rule. A client that cannot interpret the rule may display reports but must withhold match alerts. Compare capture times even if one solve arrives minutes later. Compare positions on the lunar sphere using surface distance in kilometres. Allow for registration error, scale, viewing geometry and the greater uncertainty near the limb. A solver confidence score alone gives no distance error. Use local site information for the viewing geometry without broadcasting the site.

1. Require two different stations observing independently. At join, identify shared cameras or feeds and distinguish two instruments at one site from two sites. A reconnect, a second login or several triggers from the same feed add no votes. Display that independence is declared by the group. Credentials cannot establish what a telescope saw.
2. Require at least one pair of overlapping estimated exposure intervals and overlapping position error regions. For a multi-frame signal include each contributing interval in the report. Never bridge a dropped frame. Set upper limits on both uncertainties and on the allowed separations so that poor measurements cannot match most of the night or most of the Moon. With unknown or excessive uncertainty, show the reports for inspection without a chime. Show the measured differences, limits and rule version for each decision.
3. Keep all contributing trigger IDs. Group repeats from the same flash for display. If A matches B and B matches C but A disagrees with C, show the two pairs. Only show a three-station match when all three agree pairwise. Alert once, then update the card as more reports arrive. Mark late matches with their original UTC.

Calibrate the limits before enabling alerts. Replay known pairs with varied frame rates, offsets, drift, image scales and lunar positions. Then shift one station's times by several unrelated intervals and count accidental matches per hour of shared coverage. Publish both recovery and accidental-match measurements with the conditions tested. Start with a review-only feed until those measurements support a rule.

### Make the shared night enjoyable

- Keep a compact strip visible while observing, for example **5 online · 3 reporting · 12 reports · 1 possible match**. An expiring heartbeat tells us who is online. Reporting means Monitoring with sharing ready, even on a quiet night. For each member show status, time reporting, distinct reports accepted, matches and last contact. A lost heartbeat turns stale and then offline. Avoid a leaderboard that rewards noisy settings.
- Plot recent reports on a common north-up Moon with an uncertainty outline and a short timeline. Let observers mute sounds, jump to a match and bookmark it. Keep the group display clear of the detector image and its controls. In the morning, open a saved match offline from the nightly review with a link to the local worksheet and original frames.
- **Was I looking there?** With opt-in coverage sharing, show the intersection of usable lunar fields and time spent watching together. Account for masks, glare, gaps and stale solves. Open the local recovery result from the corresponding point on the timeline.

### Could other detection programs join?

**For discussion.** Give the relay a documented, versioned interface that another program can implement. Start with lunar flashes. A useful first interoperability test is a small independent client that publishes one solved observation and reads its replies without SeleneWatch, Qt, camera access or the SeleneWatch folder layout.

- **Shared messages.** Specify the JSON fields and examples for presence and capabilities, provisional notice, cancellation, solved report and check result. Define IDs, expiry, time semantics, lunar coordinate conventions, units, uncertainty, missing values and reply relationships. A program that only publishes final reports is welcome. Require no support for early notices or frame recovery.
- **Relay.** Handle group access, author identity, delivery, expiry, quotas and reconnects. Validate messages at the boundary. Keep camera controls, solving, matching, frame retention and scientific judgements in the observing programs. Keep network work outside the SeleneWatch capture core.
- **First implementation.** Use the existing [Qt Network client](https://doc.qt.io/qt-6/qnetworkaccessmanager.html) for HTTPS. If polling delays early notices, try a waiting read that returns as soon as an entry arrives, with the same sequence number for catch-up. Publish example exchanges and test duplicate delivery, unknown versions and a client that never subscribes to notices.
- **Alternative to evaluate.** [Eclipse Mosquitto](https://mosquitto.org/) offers MQTT publish/subscribe delivery with configurable [TLS and access controls](https://mosquitto.org/man/mosquitto-conf-5.html). A broker would still need group enrolment, report validation and the observing rules above. Compare delivery time, offline recovery, operator effort and client licensing before adding a dependency. Defer a general-purpose middleware product or a second transport until another client or measured bottleneck warrants it.

### Security and delivery

Use a small private relay. Each PC publishes to its group over outbound HTTPS and reads new entries every few seconds from its last acknowledged sequence number. This fits intermittent connections, allows catch-up and needs no inbound ports or exposure of the phone status page. Start with one trusted club-operated service. The relay can read reports and see connection addresses. Disclose that before joining. If the operator must also be excluded, require a separate design for end-to-end encryption and membership changes before deployment.

- Replace a common password with a random, short-lived, single-use invitation per member. Redeem it once, then issue a separate revocable credential scoped to that group and role. Keep it in memory for the night. Keep secrets out of URLs, logs, settings and reports. Require certificate validation and a trusted relay address. An invitation cannot silently select a new server, solver or clock source.
- Check membership and role on every read, write and administrative action. Bind authorship on the server. Members can submit only their own observations. Hosts can revoke a member without disrupting the rest. Stop further access on removal or expiry. Show the retention deadline before joining and automatically purge relay data after the agreed review window. Explain that others may already have saved copies. See OWASP guidance on [single-use tokens](https://cheatsheetseries.owasp.org/cheatsheets/Forgot_Password_Cheat_Sheet.html) and [REST access controls](https://cheatsheetseries.owasp.org/cheatsheets/REST_Security_Cheat_Sheet.html).
- Treat all incoming data as untrusted. Limit sizes, rates, ranges and queue depth. Render names as plain text. No remote links, file requests, scripts or commands to the camera, mount or detector. Only the local observer's recovery settings can authorise holding frames, measuring them or saving evidence. A partner cannot request an upload.
- Run network and optional solve work outside acquisition, detection and evidence writing. Use bounded queues, deadlines and backoff. Retry with the same ID, deduplicate on the relay and client, and resume reads in relay order. Report overflow and missed history explicitly. Recheck run, group and consent before sending. On pause or leave cancel pending sends and ignore late replies. Already delivered data may remain until expiry.

### Delivery and acceptance

1. **Offline rehearsal.** With isolated settings, two simulated stations and a fake relay, exercise the entire workflow. A known one-frame pair appears once. Wrong time, wrong place, duplicate feed, lost frame, clock step, limb ambiguity and conflicting solves give the expected reasons. Test traffic can never enter a live group.
2. **Private pilot.** Test expired and reused invitations, revocation during a session, cross-group reads and writes, a bad certificate, a forged station ID, oversized input and a flooding member. Inspect outbound fields and logs. With collaboration off there is no collaboration traffic. Without online consent there is no automatic image upload. Verify group expiry and offline review.
3. **At two telescopes.** Test under actual earthshine, drift, passing clouds and network loss. Include a spell with one station unable to solve. Check recovery, late delivery and counts after reconnect. Compare capture rate, detector throughput, memory, gaps and writer backlog with sharing off and on. Verify unchanged raw samples, source times, drop records and candidate journal on controlled runs. Measure trigger-to-solve and solve-to-display separately. Aim for display within five seconds of relay acceptance on a healthy connection.

4. **Recovery under load.** In an isolated rehearsal, give one station a clear single-frame trigger and another a known weaker signal below its normal threshold. Delay the solve beyond 30 seconds. Verify the early notice preserves the correct frames, the original pixels and timing survive, and only one independent detection is counted. Repeat with no signal, a dropped frame, a moved field, no final report, duplicate and reordered notices, scarce memory, a slow disk and a flood of requests. Check that holds expire, ordinary clip lengths stay unchanged and no response starts a loop. Measure trigger-to-notice latency, recovery rate and false supporting signals per search.
5. **Five busy stations.** Mix roles, flood one receiver from four peers and disconnect before any full reports arrive. Check peak bytes and deadlines, zero provisional files, release of all holds and intact local capture. Repeat with a burst of solved reports, a full support quota and a switch to comparison only. Verify a measured negative, a missing trigger, a skipped check and silence have distinct counts. Even unanimous negatives must leave a shared multi-trigger SER and its journal untouched.

**Decisions before a live pilot.** Who operates the relay and handles abuse? Is deletion 24 hours after group close enough for morning review? Which clock, camera-delay and position bounds do the trials support? Set hold deadlines and resource caps from measured delays and capture headroom. Pilot recovery privately with invited observers, then enable automatic online solving and audible matches as each is validated.

## Ideas not yet proposed

Work that earlier features set aside. None is designed yet; each would become a numbered feature when the observer asks for it or the data shows the need.

| Idea | Raised in | Waiting for |
| --- | --- | --- |
| Measure the flash width from the blur of the Moon's limb, instead of the typical seeing | Feature-30 | — |
| Watch the Moon's flashes and shadows at the same time | Feature-31 | The observer's decision ("not yet") |
| Start a session by itself: at dusk, or when the Moon rises above an altitude | Feature-32 (**Watch from dusk to dawn** removed) | The observer's interest; it would extend **Ends** |
| Binning above 1 for colour cameras (ZWO, Player One) and for QHY | Feature-10, Feature-16 | Hardware checks of the Bayer cell and the binned data |
| A GPS time reference | Feature-10, Feature-14 | A camera or receiver with GPS |
| One machine-readable clip record beside `event.txt` | [Project description](PROJECT_DESCRIPTION.md), open decisions | A decision on the format |
| Predicted ISS and satellite transits, and a transit tracker | Feature-13, Feature-5 | A real transit recorded first (see below) |
| Leave out a fresh detector's first seconds when Monitoring starts without a Preview before it (on a recording, Feature-48's runs saved a clip in the first second) | Feature-48 | Whether it happens at the telescope, where Monitoring follows Preview |
| Time-lapse: local de-warping with multiple lunar alignment points, wavelet sharpening, automatic PNG copies of stacks | Feature-18 | — |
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
| Mount, outdoors | Feature-78, Feature-82 | A live EQMOD run: check the driver's flip prediction against a planned view, the home check with the pole hidden behind a visibility-only map, the drift-aware home reading after waiting several minutes at home, and the new diagnostics for a site mismatch or a mount away from home. |
| Laptop | Feature-23, Feature-28 | The main window and the auto-tune window at 125 % scaling: nothing cut off, box labels readable. |
| Moon, earthshine | Feature-27 | A representative earthshine recording: the next lunar validation milestone, which the rows below share. |
| Moon, earthshine | Feature-9 | Faint limit and false-candidate rate on earthshine, the sunlit limb and the terminator; whether one K serves both halves of the Moon. |
| Moon, earthshine | Feature-5 | Auto-stretch shows earthshine detail on a 16-bit recording. |
| Moon, earthshine | Feature-26 | On a replay: the suggested K stays quiet over a known span, and marked test flashes are recovered (Done-when 3). |
| Moon, earthshine | Feature-30 | The suggested minimum patch and the footprint on real earthshine. |
| Moon, earthshine | Feature-72 | A camera with a real flickering pixel cluster or dust shadow: a small mask over it stops its candidates in **Flashes** and **Shadows**, with **Stabilize detection** on while the Moon drifts, and a flash or shadow beside it is still caught. |
| Moon, earthshine | Feature-31 | The flashes watch with **Ignore brighter than** leaves out the sunlit side and keeps the earthshine. |
| Moon, earthshine | Feature-8, Feature-50 | Check guiding drift against `guiding.txt` and the mount's actual movement. If the lock score decays, check whether the template refresh preserves the measured drift. |
| Moon, earthshine | Feature-34 | **Tune camera** on a real camera: the rounds it takes, the dark rounds, and the gain chosen by noise; ideally with a camera that has a high-conversion-gain mode. |
| Moon, any phase | Feature-10 | An hour on the Moon with each camera: frame rate, drops, detector cost, candidates and write rate. |
| Moon, any phase | Feature-12 | The observer reviews the overviews of real lunar clips. |
| Moon, any phase | Feature-40 | Guided lunar run with rough polar alignment and real Dec backlash: verify drift compensation, backlash take-up, and no false fruitless stops. |
| Moon, sunlit | Feature-13, Feature-31 | A real transit (plane or ISS) caught by the shadows watch with its defaults (K 12, 20 px). |
| Moon, sunlit | Feature-45 | The shadows watch on a live sunlit stream: no candidate from a brightening, the readouts, trace and sigma map follow the deepest fall, and Maximum patch / Maximum box / patch change the shadow limits. |
| Moon, sunlit | Feature-14 | A predicted ISS transit recorded with a schedule. |
| Moon, sunlit | Feature-49 | A night on the sunlit Moon with the shadows watch's one-frame default: how often seeing, a flicker or a bird makes a one-frame dark candidate, and a real ISS or satellite crossing caught. |
| Moon, sunlit | Feature-37 | A Moon time-lapse with **Also watch for transits** on a real sunlit lunar stream: gap coverage, throughput, burst grace, and saved clips. |
| Night sky | Feature-26 | Auto-tune in full darkness: the follower's limits and gain ceiling. |
| Night sky | Feature-34 | **Tune camera** in full darkness: exposure to the watch's longest, then gain, then the comparison by noise. |
| Night sky | Feature-35 | A night with each sky watch: the fast one at 40 ms on meteors, the slow one's detection defaults (background over 10 s, release after 60 s) on real frames. |
| Night sky | Feature-36 | The slow sky's time-lapse from dusk with the follower on: the frames, the video's stretch through the night, and the disk use. |
| Night sky | Feature-46 | **Open SER** and **Show in folder** from a real report in Edge or Chrome after a Release start: the browser's prompt, the SER player opening the clip, Explorer selecting it. |
| Night sky | Feature-46 | The groups over more nights: brief events kept apart from aircraft crossings, a long crossing shown as one event, a meteor on three frames or more (moving), and the Moon's watches. |
| Night sky | Feature-80 | Use **Only keep meteors** on independent nights with different lenses, frame rates and image scales. In each report, inspect **Filtered clips and reasons** and the kept previews of removed clips for faint continuations, edge crossings and simultaneous meteors. |
| Night sky, fixed tripod | Feature-54 | Record a raw sequence at 400–800 mm on a tripod, with a mono and a raw colour camera. Replay the same span with **Compensate for star drift** off and on (`SeleneWatchProbe star-drift INPUT OUTPUT.json` counts both), count candidates and known trails, and check lock recovery through clouds and at slow-watch exposures. Include a bright masked foreground and compare the saved frame pixels to the source. Synthetic stars on capped-camera dark frames from both cameras already gave 0 false candidates with compensation on. |
| Any session | Feature-47 | **Status on your phone** at the telescope: the Windows firewall's question, the QR code read by the phone's camera, the page over Wi-Fi through a night (lock lost, clips, the session's end), `<name>.local` on the observer's phones, and Tailscale away from home. |
| Overnight | Feature-18 | A Moon and a planet time-lapse at the telescope. |
| Moon / planets | Feature-50 | Live telescope check of **Stabilize detection against drift/shake** on earthshine, sunlit Moon, and planetary targets (with and without guiding Feature Lock), plus Release build and desktop GUI E2E check once live observing finishes. |
