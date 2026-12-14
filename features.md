# SeleneWatch features

Open proposals, ideas not yet proposed, and what remains to check in the field. What is already in the program, with its full design and review history, is in [implemented features.md](implemented%20features.md). When moving completed features to `implemented features.md`, append them in full detail without removing or condensing specifications, review notes, or design decisions.

On 21 November 2026 every feature whose software was complete moved there: Features 5, 8, 9, 10, 12, 13, 14, 16, 17, 18, 22 to 26 and 28 to 31, and Feature-32 once it was built the same day. Feature-33 to Feature-44 followed on 22 November 2026, Feature-45 to Feature-49 on 23 November 2026, Feature-50 on 24 November 2026, and Feature-51 on 25 November 2026. Their remaining checks at the telescope or on hardware are listed under [Field validation](#field-validation) at the end of this file.

## Contents

| Feature | Focus | Status |
| --- | --- | --- |
| [Feature-27 — Detector tuning, capture status and nightly review](#feature-27--detector-tuning-capture-status-and-nightly-review) | Explain detector feedback, show what is being saved, review a night's coverage and candidates, and validate tuning on earthshine | Item 3 (nightly review) implemented; items 1 and 2 proposed |
| [Feature-66 — Evidence integrity and unambiguous observing state](#feature-66--evidence-integrity-and-unambiguous-observing-state) | Preserve correct times and provenance, keep capture and guiding bounded, and make the window describe the state that is actually running | Approved items implemented |
| [Feature-69 — Earthshine guiding, stabilisation, and glare-edge protection with an overexposed sunlit limb](#feature-69--earthshine-guiding-stabilisation-and-glare-edge-protection-with-an-overexposed-sunlit-limb) | Reliable guiding lock, automatic frame stabilisation, and false-trigger-free glare-boundary masking when the sunlit lunar crescent is heavily overexposed | Proposed |
| [Feature-71 — Guiding on alt-azimuth mounts](#feature-71--guiding-on-alt-azimuth-mounts) | Keep lunar and planetary targets centred on tracking alt-azimuth mounts despite field rotation and changing axis geometry | Draft |
| [Feature-73 — Measure an area: a histogram for a box you draw, and the Moon's phase](#feature-73--measure-an-area-a-histogram-for-a-box-you-draw-and-the-moons-phase) | Read the earthshine, sunlit terrain or sky level on the area that matters, in every mode, without changing what the camera records | Proposed |
| [Feature-75 — The clip overview reads the detector's own patches](#feature-75--the-clip-overview-reads-the-detectors-own-patches) | Take a clip's duration, motion and group from what the detector measured on each frame, instead of a second model learned from the clip alone | Proposed for the next release |
| [Feature-76 — Detector follow-up](#feature-76--detector-follow-up) | Validate flashes, test moving shadows and investigate both Sky watches | Flash and shadow comparisons recorded, field checks and Sky work open |
| [Feature-78 — Polar alignment and pointing to the Moon](#feature-78--polar-alignment-and-pointing-to-the-moon) | Solve star fields with ASTAP or Watney, guide physical polar adjustments and find the Moon within the site's limits | Phase 4 in progress. Tracking-aware feedback available. Automatic simulator assistant available. Physical movement, field trials and Moon pointing open |
| [Feature-79 — Fewer false flash candidates on an earthlit crescent](#feature-79--fewer-false-flash-candidates-on-an-earthlit-crescent) | A margin around the area Ignore brighter than leaves out, a measured label for single-frame spots that look like sensor hits, a measured spot width, real tracks for Moving, a clock warning, and a mark for flashes lasting more than one frame at one place | Proposed; scope decided 13 December 2026, spot-width method open |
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
3. **Optional glare-halo margin on `Ignore brighter than`** ([src/detection/flash_detector.cpp](src/detection/flash_detector.cpp)). Taken over by [Feature-79](#feature-79--fewer-false-flash-candidates-on-an-earthlit-crescent) item 1 (13 December 2026):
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

## Feature-75 — The clip overview reads the detector's own patches

*Proposed on 11 December 2026, after a test-blip session on an earthshine replay, for the release after 2026.12-02.*

### What happened

The maintainer injected three test blips into a replay of the DMI earthshine frames (see [DEVELOPER.md](DEVELOPER.md#earthshine-crescent-with-glare-feature-74)), with **Stabilize detection** on. The detector caught all three, at 8.1–8.7 σ on the blip's pixel (232, 173), and the frame comparisons were right. The overview picture and the report were not:
- the first clip in the report (**Brief**) showed before/after frames 0.43–0.50 s after the trigger;
- the other two were grouped **Moving** ("moved 91 px over 2.0 s", "moved 60 px over 0.833 s"), with crops 165–170 px wide showing the Moon's edge instead of the blip.

The cause: the overview re-measures every clip with its own per-pixel model (Feature-12), learned from the clip alone. That model learns for one second, does not follow the drift the detector's stabilization follows, and does not apply **Ignore brighter than**. It put each blip at or under K (5.6–7.4 σ, one pixel, against K 5.8 and a two-pixel minimum). The run around the peak was then seeded from the nearest active frame anywhere in the frame: noise in the dark sky 140 px and more away, where the test file's stretch had left most pixels at 0.

Commit `b79bbfd` (on `main`, not in 2026.12-02) keeps the run on the detector's peak frame and pixel, so these clips now come out **Brief** with the strip on the blip. That stops a faint flash from being replaced by other activity. It does not remove the cause: two models still judge one clip, and the weaker one decides how long an event lasted and whether it moved.

### Why the overview has its own model

Feature-12 decided that the overview is "made from the clip's own frames … it does not depend on what the detector held in memory", because:
1. the detector records triggers, not events: a meteor gives one trigger, and the frames after it continue the same patch, so its duration and path are not kept;
2. some clips have no trigger: **Save now**, a clip that continues a long event, and the history before a trigger, which the detector analysed live but did not keep;
3. the picture can be remade from the saved clip.

Reasons 1 and 2 are about what is recorded, not about needing a second model. The detector analyses every frame, including the history before a trigger and the frames of a manual save during Monitoring or Preview.

### Proposal

1. **The detector's patches, frame by frame.** For each analysed frame, the detector reports its passing patches: box, peak pixel, pixel count, peak σ, and the patch it continues from the previous frame. It already computes these (`FlashDetector::active_`), in its stabilized frame, with its mask, ceiling and long-learned noise. The record is small: a few patches a frame.
2. **Kept with the frames.** The capture keeps each frame's record beside the frame in its history ring, and the clip carries the records of all its frames (`EventClip`), within the memory budget.
3. **The overview reads them.** Duration, motion, speed, the strip's frames and crop centres, and the group (Brief, Moving, Wide) come from the chain of patches linked to the detector's peak patch. The overview's own model remains only for what the detector does not provide:
   - the colour overlay of everything that changed in the clip;
   - a clip with no detector records (an imported or older clip).
4. **One rule for linking.** The chain follows the detector's own patch continuation, so "moved" means the detector followed one patch, not that two models agreed by chance.
5. **The caption says where each value came from:** "detector" for the run, or "overview, learned from the clip" when there were no records.

### Open questions for the maintainer

- **Evidence or display?** Should the per-frame patch records also be written to `event.txt` beside each frame line? They are measurements made at capture and would let the command-line tools and a later report rebuild the run without the live detector. That makes them part of the clip's record ([Evidence Rules](PROJECT_DESCRIPTION.md#4-evidence-rules)).
- **Frames before the first trigger.** The history ring holds frames from before the detector found anything. Their records exist (the detector analysed them), but a patch there may have been below the minimum size. Keep only passing patches, or also the strongest sub-threshold change near the later trigger?
- **Manual saves in Preview.** The detector runs in Preview, so records exist there too. Should a Save now clip use them, or keep the overview's own model to show everything that changed?

### Validation

- **Overview tests:** the existing `overview` suite passes unchanged where it has no detector records. New cases:
  - a faint flash under the overview model's K, with activity elsewhere: one frame, Brief, strip on the flash (`aFaintFlashKeepsItsPlaceBesideOtherActivity` already covers the stopgap);
  - a moving point that the detector follows as one patch: Moving, with its speed within 10 %;
  - a drifting scene with **Stabilize detection** on: the crescent edge's apparent motion is not reported as movement.
- **Capture tests:** records are kept for the history frames and every clip frame, are charged to the memory budget, and are dropped with the frames.
- **On real data:** the three clips of the 11 December session (`session-20261211-061527-733`) give Brief, at the blip, with the detector's σ in the caption. A real meteor or satellite clip from the archive keeps its Moving group and speed.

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

**4D.5 validation, 14 December 2026.** Debug build only, because a Geminids observing run was using the Release build. `setup_turn` passed with three new cases on the scripted mount: separate live and simulator capabilities, a stale or zero connection number refused, a reconnect at unchanged coordinates refused, home departure without an hour angle refused before any command, and a polar mount completing three views from view 1 with two approved slews. `polar_alignment` passed, including a new off-screen check of the live checklist in both hemispheres. **Not yet run on a physical mount.** Release regression and desktop end-to-end tests remain to be run after observing.

**14 December 2026 · Phase 4D is in progress.** SeleneWatch can measure polar error and update the corrections automatically. The live assistant can slew an ASCOM equatorial mount through the views after the observer approves each move. Manual alignment remains available. Hardware validation (4E) is next.

- **Live alignment today (4A–4C).** Plan three views or add two check views. Point to the first field and make the RA turns with the mount controller. SeleneWatch can watch each turn through the shared Guiding connection and start a solve after the mount settles. After the last planned solve, it repeats exposures and solves while the observer adjusts the base knobs. It shows tracking-aware corrections, projected star movement and confirmed overshoot. Repeat on the same or different fields to verify. On-sky accuracy remains unverified.
- **Practice today (4D).** **Rehearse moves…** runs an accelerated virtual sequence without equipment. **EQMOD simulator…** runs in real time through the installed simulator. Both use synthetic solves. Neither result measures the physical polar axis.
- **Planned transition.** Once supervised movement is approved and validated, remove the manual pointing and RA-turn steps from the main assistant. The observer starts with the mount at home and stars in focus. SeleneWatch will perform the approved slews, settle, capture and solve. The observer will still adjust the physical altitude and azimuth knobs. Keep **Rehearse moves…** as an optional way to practise without equipment. A live run will never require a rehearsal.
- **Next (4E).** Keep the manual live workflow beside the live assistant. Retire manual movement from the main flow only once the live assistant has been validated on hardware. Complete the [motion and stopping checks](#supervised-motion-and-stopping), including independent limits, stopping, clearance and accuracy under supervision on physical equipment (4E). Automatic Moon acquisition follows (5).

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

---

## Feature-79 — Fewer false flash candidates on an earthlit crescent

*Proposed on 13 December 2026, after a review of the impact-flash session of that evening (`session-20261213-162140-411`).*

### What happened

The observer watched the earthlit side of a four-day crescent for impact flashes: ZWO ASI120MM Mini, 33 ms, gain 82, RAW8, 30 fps, the whole Moon in the 1280 × 960 frame (about 1.4″ per pixel, estimated from the Moon's size), guiding with Feature Lock. The watch ran 16:21–17:30 UTC (69 minutes, 123,569 frames, no gaps or drops) with K 11.4–12.9, a 2-pixel minimum patch, one-frame triggers, enhanced flashes on and **Ignore brighter than** at 20% and then 15%. No detection mask was active (the session record has no `mask_shapes`). Two short watches before it (16:17–16:21 UTC) are included in the counts below where stated.

The night produced 161 trigger records: 96 Brief, 33 Moving and 32 Other. Each trigger was measured again from the saved `event.ser` frames: the trigger frame against the median of the 10 frames before it, the share of the spot's light in its brightest pixel, its second-moment width and elongation, and the light at the same place one frame before and two frames after. The review found no credible impact flash:

| What | Count | What was measured |
|---|---|---|
| Triggers at the two horns of the crescent | 82 of 161 records; 40 of the 96 Brief | Background 50–130 ADU, light before and after the trigger frame, the same two places all night. Nearly every trigger of the two short watches was there too. |
| Single spots on the earthshine (Brief) | 56 | Every one on one frame only, with nothing one frame before or two after. 33 put 30–80% of their light in one pixel, while a point blurred to about 2 px puts about 20% there. 8 are elongated (2.1–2.9). About 12 frames held two separate spots at once, against about 0.01 expected by chance. Pixels (821,861) and (904,472) fired two and three times, at the same place on the sensor while guiding had moved the Moon. |
| Real crossings | 2 | 16:34:39 and 16:47:15 UTC: bright, straight, steady (526 and 615 px/s), continuous over about 50 frames, each frame a trail as long as the motion in one exposure: a point of light, most likely a sunlit satellite. |
| Moving events that are not crossings | 10 of 12 | Triggers linked over 0.4–52 s, mostly at the two opposite horns, for example "5 triggers on 3 frames over 37.3 s, along a straight line from (1148, 932) to (80, 46)". |

A glare-edge margin and the labels below would have left 5 single-frame spots and the 2 crossings to inspect, instead of 161 records. Mount corrections did not separate real from false here: guiding sent 1,198 pulses in 69 minutes, and about half of all triggers, at the horns and on the disc alike, fell inside one. Raising the minimum patch from 2 to 3 px would have removed only 13 of the 79 triggers on the earthshine.

### Decisions (made, 13 December 2026)

The maintainer's words: "I think the most promising ideas are the dilation of the excluded areas by a configurable number of pixels that we can visually see using the mask overlay. We do not need that on the custom drawn mask. Only on the exclude brighter than." "We should label the single high energy frames that look like cosmic rays." "We should indeed also fix the moving grouping." "Also I agree with the clock."

This resolves:
- The margin applies to **Ignore brighter than** only, not to drawn mask shapes, and it is shown in the mask overlay. It takes over [Feature-69](#feature-69--earthshine-guiding-stabilisation-and-glare-edge-protection-with-an-overexposed-sunlit-limb) proposed work item 3.
- Single-frame spots that look like sensor hits are **labelled**, not discarded: many faint real flashes last one frame at 30 fps, and the clip stays as evidence.

### Current state (14 December 2026)

- **Item 1 · implemented.** `ignoreMarginPixels` (0–30, default 0, which keeps the old behaviour) grows the area above the ceiling into a square of side 2r+1 around each pixel, in the Moon-fixed reference, every frame. It is shown by **Excluded mask** and **Show mask**, saved per watch, recorded as `ignore_margin_px` in `detector_config`, `detector_change` and `event.txt`, and available as `--ignore-margin` in the CLI and in batch scans. Drawn mask shapes are not grown. The `detection` suite checks growth along rows, columns and the diagonal, a flash just beyond the margin, and an ungrown drawn mask. On `test_data/earthshine_crescent_glare.ser` the one interior candidate stays found at margins 0, 4 and 8 px. The default and the 13 December replay of all clips wait for the end of the current observing run (the clips are 30 GB).
- **Item 4 · implemented.** A track needs three separate places along the line (10 px apart, or a third of a shorter track) and must advance steadily: position against time within 20% of the track's length of a straight fit. A clip that was not cut joins only an event that is a track by itself, and only when the light crosses the gap at between half and twice the track's speed. Triggers inside the margin need no rule: the detector no longer records them. Regrouping the 13 December session from its `event.txt` files: Moving fell from 12 to 6 events, and both real crossings (16:34:39 and 16:47:15 UTC) stay Moving. The other four are all at a horn, the margin's case; three of them are grouped by the overview's measured activity rather than by a track. Brief went from 73 to 79 and Other from 10 to 15, because the false joins came apart.
  - **On the Moon only (14 December 2026).** The maintainer: "I think the other grouping for moving objects was done specifically for sky monitoring to link objects there. Maybe we can preserve that." The rules are now chosen by the clip's target (`TrackRules`): the sky keeps Feature-46's rules unchanged, and the Moon adds these. The report reads the target from each clip's `mode:` line, and the writer from the capture settings. Measured on the sky watch of 13–14 December 2026 (293 clips), regrouped from copies of its `event.txt` files: Brief 230, Other 11, Moving 34, the same as the report written at the end of that watch. With the Moon's rules forced on, the result would have been Brief 237, Other 15, Moving 30, and 7 more events. The 13 December Moon watch still gives Brief 79, Other 15, Moving 6.
- **Item 5 · implemented.** At Start of a flash watch (not a time-lapse), once the clock check has finished (it is polled for up to 15 s), the status bar says what is wrong with the clock and how to fix it: the Windows Time service not running, the NTP comparison off or unanswered, or the PC more than 100 ms from the server. Start is never blocked. The nightly report says the same at the top, or "Clock: checked at Start, no problem found." The warning is built from the recorded `clock_check` line, in either quote style (`recording/metadata_text`, because `recording` may not include `session`). Regenerating the 13 December report gives the service and NTP warning. `session_record` checks each case.
- **Items 2 and 6 · implemented together**, because both read the same measurement ([spot_checks.cpp](src/recording/spot_checks.cpp)). On the writer thread, for each automatic rising flash trigger, the clip's own frames are measured at the trigger's brightest pixel, on the sensor: a background from the median of up to ten frames that end two frames before the trigger, the noise from their spread, and the excess light in a 5 × 5 box. A frame is lit when that sum is five times its noise; the run of lit frames goes back and forward from the trigger frame and stops at a frame gap. On the trigger frame it also measures the brightest pixel's share of the light and the elongation (long over short axis, from pixels 2σ above the background). Spots on the same frame count once within 20 px of each other: the NASA 2013 flash split into four patches within 15 px. Sensor pixels that fired are kept for the session; a pixel within 1 px of an earlier one counts as fired before.
  - `event.txt` gives each flash trigger `spot_label` (`strong`, `sensor_hit` or `none`), `spot_frames`, `spot_before`, `spot_after`, `spot_peak_share`, `spot_elongation`, `spots_on_frame`, `pixel_fired_before` and `spot_facts`, the sentence the report shows.
  - **looks like a sensor hit**: one frame, and a streak (elongation ≥ 2), another spot on the frame, or a pixel that fired before. Sharpness is left out until item 3 gives a width; the facts say "sharpness not tested: no seeing width". The report folds an event away only when every labelled trigger in it has this mark.
  - **strong candidate**: two or more lit frames in a row, alone on the frame, no streak, a fresh pixel. Shown first in its group. The facts give the light frame by frame and say "fading from frame to frame" when it falls.
  - Differences from the proposal: the place is fixed on the sensor, not on the Moon; the 5 × 5 box holds guiding steps of a pixel or two, and a track would leave it. "Outside the glare margin" needs no test, because the detector no longer records triggers inside it. Colour frames are not measured.
  - Measured: the NASA 17 March 2013 recording (K 8, the baseline plan) gives four triggers on frame 125, each `strong`, with light on 11–25 frames in a row and 8–10% of the light in one pixel. Flash170201 (K 5) gives two triggers, both `strong`, on 3 frames. The one interior spot of `earthshine_crescent_glare.ser` is one frame with 28% in one pixel, and stays unlabelled: no streak, no second spot, and no width to test its sharpness. `session_record` checks a fading three-frame flash, a single-frame point, a single hot pixel, a streak, and spots too close to the edge or with too few frames before them.
  - **The 13 December clips, measured after the run ended** (frames read around each trigger only, nothing written): as first built, 15 of 161 triggers were marked strong, 1 a sensor hit, 145 nothing. All but one of the 15 were at the two horns, around (1140, 920) and (80, 40), each two to eight frames lit and 0–6 px from pixels above the 20% ceiling; each fired at a slightly different pixel, so "fired before" did not catch them. The 15th was on the real crossing at 16:47:16, lit two frames as the object passed through the box. The proposal had excluded both cases ("outside the glare margin", "not advancing like a track"), but with no margin set that night the glare reached the triggers. So the check now measures both itself: `spot_glare_px`, the nearest background pixel above the trigger's ceiling within 8 px (no test without a ceiling); and `spot_drift_px`, how far the light's centre moves across the lit frames with at least half the peak light. A strong candidate needs no glare within 8 px and a drift of at most 1.5 px. Drift on all lit frames cost the NASA flash three of its four marks (its 21–25-frame faint tail wanders about 2 px in the noise); on the bright frames only it is 0.0–0.8 px, and all four are strong again. Flash170201: 0.3 and 0.5 px, strong. Measured again on the 13 December clips, the horn marks were gone, but the 16:47:16 crossing (132 then 706 ADU) kept its mark: only one frame had half the peak light, so there was no drift to measure. The drift now uses the two brightest frames at least: that crossing moved 2.6 px and is not marked. **Result on 13 December: no strong candidate**, as the proposal required; one sensor hit (17:15:58, a streak 2.3 times longer than wide, at a pixel that fired before); 160 unlabelled. NASA: 4 of 4 strong (drift 0.4–0.8 px); Flash170201: 2 of 2 (0.3, 0.5 px).
- **Item 3 · typed and limb widths implemented; the star mode was dropped by the maintainer.**
  - **The width a clip uses** ([point_width.h](src/core/point_width.h)) travels with each clip like the clock record. `event.txt` gives a `point_width:` line for Moon clips: `fwhm_px`, `source` (`typed`, `limb`), `detail`, and the limit used (`limit_fwhm_px`, `limit_peak_share`, `limit=diffraction`), or "not known, sharpness not tested".
  - **Typed:** auto-tune's **Typical seeing** over the image scale, but only once the observer has changed the value (the 2.5″ default is neither typed nor measured) and with an image scale. Typing the seeing replaces a measured width.
  - **The limit:** the largest share of its light a centred Gaussian of half the width can put in one pixel of the 5 × 5 box, or of the diffraction width (1.03 λ/D at 500 nm, with the aperture, focal length and pixel size) if that is wider. A one-frame spot above it is a sensor hit; a multi-frame spot above it is not marked strong. The half was chosen after the NASA recording: its earthlit limb gave 5.2 px (lower quartile of 20 frames; median 5.5), while the flash had 8–10% of its light in one pixel, as a point about 3.6 px wide has. With 0.7 the best-known real flash would have lost its strong mark. A single hot pixel (60% or more in one pixel) is still caught for any width of 2 px or more, not for a narrower one.
  - **The limb** ([point_spread.cpp](src/sky/point_spread.cpp)): edges near the middle level with a steep slope, whose dark side is sky (within a tenth of the contrast of the darkest level and joined to the area's border, checked 6 and 9 px out) and whose bright side is lit 10 px in. The pixels of an 11 × 17 px strip across each edge are fitted with the integral of a Gaussian against their distance from the edge (the slanted-edge method), and the pixel's 1/12 px² is taken out. Edges that reach full scale, are faint (contrast under 10 noise), fit badly, or have a width at the grid's ends are left out. A frame's width is the median of its edges (at least 5); the night's is the lower quartile of the frames (at least 5), because a flash can fall on a sharp frame. A frame where more edges are saturated than used gives no width and says the limb is saturated.
  - **The limb mode:** **Measure on the limb** in auto-tune's step 3 reads up to 60 live frames (30 with a width, at most 30 s), one at a time on a worker so at most one frame is held, in Preview or during a watch. It changes nothing on the camera or the mount. It reports the width, or the reason most frames gave none; logs `point_width source=limb` to `autotune.txt`; and uses the width for auto-tune's flash width and the clips' sharpness test. The whole frame is searched, and only the limb passes.
  - Measured: drawn limbs of sigma 0.7, 1.2 and 2 px come out within 3% (1.69/1.65, 2.86/2.83, 4.69/4.71 px); drawn stars, 2.56/2.59 px. `earthshine_crescent_glare.ser`: saturated, and says so. `Moon_203806.avi`: before the sky test, crater walls inside the limb passed and gave 4–7 px; with it, nothing passes, because that limb fades over tens of pixels; correctly no width. `Moon_171311.ser` has no limb in view. The NASA recording's earthlit limb gives 5.2 px (above). No recording here has a sharp sunlit limb below full scale, so the sunlit-limb case is measured only on drawn frames.
  - Not done: the observer's own box (the whole frame is searched instead), a picture of where it measured, an automatic short exposure for a saturated limb, and the star mode.
  - **Box and picture done (14 December 2026).** **Box**, beside **Measure on the limb**, draws a box over a stretch of limb on the preview; it is saved (`autotune/limbBox`) and used by every measurement until **Whole frame** forgets it. While auto-tune is open, the box is drawn in green and green circles mark the stretches of limb the last measured frame used. The result, the width's description in `event.txt` and the `point_width` line in `autotune.txt` (`region=x,y,w,h` or `region=frame`) say where it was measured. Tested in `preview` (drawn at the right pixels and cleared) and `ui` (drawn, kept, measured in, forgotten). The result also gives the width in arcseconds, for information, when the image scale is known (the maintainer asked for it on 14 December 2026): in the result, the flash width line, the width's description in `event.txt`, and `fwhm_arcsec` and `arcsec_per_px` in `autotune.txt`. Tested in `ui` (`theLimbWidthIsAlsoShownInArcseconds`: a recorded limb drawn at 2.35 px FWHM is measured within 0.2 px, and shown at 0.50″ per pixel). Still not done: the automatic short exposure, which changes the camera's settings and is left for the maintainer to decide. The star mode was dropped (see below).

### Proposed work

1. **A margin around the area that Ignore brighter than leaves out** ([flash_detector.cpp](src/detection/flash_detector.cpp)).
   - A setting beside **Ignore brighter than**: margin in pixels, 0 to a small maximum. 0 keeps today's behaviour.
   - Grow the excluded area (learned brightness above the ceiling) by that many pixels before patches are tested. The area follows the Moon, because it comes from the learned reference, which a drawn mask would not.
   - Show the grown area in the **Excluded mask** overlay, so the observer sees the band along the sunlit limb and the horns.
   - Record the margin with the other detector settings (`detector_config`, `detector_change`, `event.txt`).
   - Open: the default for Flashes, and whether auto-tune suggests one from the glare it measures.

   **Replay for the default (14 December 2026).** The 100 clips of 13 December were scanned again with that night's settings (their own K, two pixels minimum, ceiling 0.2, stabilization, enhanced flashes at score 20, no warm-up) at margins 0, 4, 8, 12 and 16 px. Each of the night's 161 live triggers was then looked for among the replayed candidates, within 6 px and 0.1 s. Its distance from the glare was measured on the clip's first 20 frames, as the distance to the nearest pixel above the ceiling.

   | Margin | Live triggers found, 0–4 px from the glare (69) | 5–8 px (10) | 13–16 px (1) | 17 px or more (81) | Replayed candidates in all | Area lost |
   | --- | --- | --- | --- | --- | --- | --- |
   | 0 | 25 | 4 | 1 | 70 | 678 | — |
   | 4 | 6 | 2 | 1 | 70 | 108 | about 5–6 % |
   | 8 | 0 | 0 | 1 | 71 | 88 | about 9 % |
   | 12 | 0 | 0 | 1 | 71 | 88 | about 12–13 % |
   | 16 | 0 | 0 | 1 | 70 | 84 | about 16 % |

   No live trigger lay 9–12 px from the glare. The replay finds fewer live triggers than the night did, because each clip learns from only its own few seconds. The candidate totals include triggers from that learning, which happen in every row. "Area lost" is the share of pixels brighter than the sky but below the ceiling that the margin removes, on three frames of the night (1280 × 960, ceiling 51 ADU). Part of that area is the glare's halo rather than earthshine, so the figures are upper bounds. Result: 8 px removes every trigger within 8 px of the glare and keeps those further away. Wider margins gain nothing on this night and cost more of the disk.

   **Decided (14 December 2026).** The maintainer approved 8 px as the Flashes default, for new settings and in the command-line scanner. A watch or profile saved before the margin existed keeps no margin, the behaviour it was saved with, until the observer sets one. Whether auto-tune suggests a margin from the glare it measures stays open.

   **Decided (14 December 2026): no suggestion.** The maintainer: "not for now, this can be manual because the user will have a good visual of the effect when visualizing the mask. I feel this is good enough for now." The observer sets the margin by hand and checks it with **Show mask**.
2. **A label for single-frame spots that look like sensor hits.** The label states what was measured, never a guess about what it was. Measured on the trigger frame and its neighbours:
   - one frame, with nothing at that place on the frames before and after;
   - a streak: elongated, although a flash does not move;
   - two or more separate compact spots on the same frame;
   - a pixel on the sensor that fired earlier in the night (in sensor coordinates, so a Moon that moved does not hide it);
   - sharper than a point of light can be on this night (item 3). Until item 3 gives a width, this test is left out and the label says so.

   The report lists unlabelled single-frame spots as candidates first and folds the labelled ones away. Nothing is removed from the clip folder, `candidates.txt` or `event.txt`. Open: the label's name (for example "Looks like a sensor hit"), and the thresholds, which tonight's one night cannot fix alone.
3. **The width of a point of light, measured rather than assumed.** Today auto-tune does not measure the seeing: it takes the seeing typed in its panel (2.5″ by default) and divides it by the image scale from **Settings → Site and instrument**. Without a focal length, as on 13 December, it uses the **Test flash FWHM** setting and says the width is assumed ([mainwindow_autotune.cpp](src/ui/mainwindow_autotune.cpp#L934)). The enhanced flash fit uses fixed spot widths of 2, 3 and 4 px ([flash_match.cpp](src/detection/flash_match.cpp)), so it cannot show a spot narrower than 2 px. Ways to measure the width a flash would have (seeing, optics and focus together):
   - **a. The edge of the Moon in the frames.** Fit the edge profile across the limb against the sky, along the arc and over many frames. The earthlit limb is always available during the watch, but its contrast is low: on 13 December (earthshine about 17–22 ADU, sky 10–12, noise about 3.7) single frames gave widths of 3.4–7.4 px for the 10–90% edge, and 30 frames together gave about 2 px for the PSF, with large scatter. Averaging over frames also adds image motion, so it overstates the width of one frame. The sunlit limb is saturated during the watch.
   - **b. The sunlit limb at a short exposure, during auto-tune.** A few seconds with the crescent below saturation give a sharp, bright edge, and its width on single frames. It is measured before the watch, not during it, and it needs the exposure changed and restored, as auto-tune already does.
   - **c. The optics' own limit.** With the aperture, focal length and pixel size entered, the diffraction width (about 1.03 λ/D) is a firm floor: nothing from the sky can be sharper. It needs no measurement and no change of settings, but it is a weak test when the seeing is much wider.
   - **d. A star of similar height.** The most direct, but it means slewing away from the Moon.

   **Decided (14 December 2026).** The maintainer's words: "Leave the seeing measurement for last. Lets try to implement both measurement options on top of us writing it down. If it is not written down or measured this test can be skipped. We can do it on the limb, or a star. For the star, [SeleneWatch] could offer to point to a nearby star, automatically, by slewing there (it can slew and solve as many times needed). Then it would change the exposure, do the measurements and report and offer to go back to the moon. I think for this we would need the conditions: calibrated/ready for guiding and plate solve available. This way [SeleneWatch] can slew, settle, guide and solve as many times needed. For the limb there should be a mode, enabling the user or the software automatically to lock, measure and report."

   This resolves:
   - Three sources of the width, built last: **typed** (the seeing the observer writes down, as today), **the limb** and **a star**. With none of them, the sharpness test of item 2 is skipped and the label says so.
   - **The limb mode** (a, b): the observer, or SeleneWatch automatically, locks on the limb, measures its edge profile and reports the width.
   - **The star mode** (d): SeleneWatch offers to slew to a nearby star, plate-solving and correcting as often as needed, changes the exposure, measures the star, reports, and offers to slew back to the Moon. It requires guiding calibrated or ready and a working plate solver. It is a new slew to an arbitrary target, beyond the polar-alignment approval of Feature-78; it follows the same rules there (approval of each slew, STOP, no Sync, never while a watch runs) and its safety review is part of this item.

     **Dropped (14 December 2026).** The maintainer: "Lets keep this out for now... lets drop it. I think the limb measurement would be better." The width comes from the limb, or from the seeing typed. `measureStarWidth` stays in [point_spread.cpp](src/sky/point_spread.cpp), tested on drawn stars, but nothing in the program calls it for this.
   - c (the diffraction floor) remains a check on whatever is measured or typed.
4. **Moving groups that are real tracks** ([clip_groups.cpp](src/recording/clip_groups.cpp)).
   - A straight track needs triggers on three frames, but not three separate places: two spots at the horns over three frames already make a line ([`fitStraightLine`](src/recording/clip_groups.cpp#L116)). Require at least three positions more than `kOnePlacePixels` apart, advancing along the line.
   - Separate clips up to 60 s apart (`kMaxTrackGapSeconds`) join one event when one line fits both. Require the joined triggers to keep a consistent speed, with the gap no longer than the track's own spacing allows, instead of any line through both.
   - Leave out of tracks the triggers that fall inside the glare margin of item 1.
   - Both real crossings of 13 December were continuous over about 50 frames and must stay Moving. The relation to [Feature-75](#feature-75--the-clip-overview-reads-the-detectors-own-patches), which concerns one clip's own grouping, is to be checked.

   **Checked (14 December 2026).** The two touch different inputs. This item decides when the detector's triggers form a track, within a clip and across clips. Feature-75 concerns the overview's activity run (`ActivityRun`), which `describeClip` uses when a clip has fewer than three triggers: such a clip is Moving when the overview saw its activity move. Three of the four false Moving events left on 13 December are of that kind. The overview's model learns from the clip alone and applies neither **Ignore brighter than** nor the margin, so it follows shimmer at the horns that the detector leaves out. Feature-75's proposal, to take the run from the detector's own patches, would remove them; nothing in this item does. So the two do not conflict, and this item leaves those three to Feature-75.
5. **The clock before a flash watch.** The clock check is recorded but not shown: on 13 December every clip says `windows_time="unavailable: … The service has not been started"` and `ntp=off`. A flash candidate is confirmed only by another observer at the same time, so:
   - at Start of a flash watch, show a warning when the Windows Time service is not running, or when the NTP comparison is off or failed, with the way to fix it;
   - show the clock state at the top of the nightly report;
   - the warning never blocks Start.
6. **A mark for the strongest candidates.** The maintainer's words (13 December 2026): "We can also mark high confidence candidates, where we have a flash more than 1 frame at the same spot for example." A sensor hit is read once and lasts one frame, so light at the same place on two or more consecutive frames is the strongest sign one camera can give. Marked when every condition is measured:
   - light on two or more consecutive frames, at the same place on the Moon (in the detector's stabilized frame, within about one spot width), not advancing like a track;
   - outside the glare margin of item 1. On 13 December the only Brief events on 2–6 frames were the three at the horns, all limb shimmer;
   - not at a pixel on the sensor that fired before (a noisy pixel can also stay lit for several frames), and no second spot on the same frames;
   - where item 3 gives a width, not sharper than a point of light can be.

   Shown with the frames it lasted and its brightness frame by frame; a fall from frame to frame, as a cooling impact gives, is stated as measured, not required. The mark means that the camera checks passed, not that an impact is confirmed: a glint from a slowly moving satellite, for example a geostationary one, can also stay in one place for a few frames, so the report still names a second observer as the confirmation. On 13 December nothing would have been marked; the NASA 17 March 2013 flash (12 frames) must be.

### Validation

- **Replay 13 December.** Replay the session's clips with the margin and the labels, and compare the counts with the table above: the horn triggers and the false Moving events gone, the two crossings still Moving, and the labels on the same spots that the review found.
- **No real flash labelled or hidden.** Injected test flashes on the earthshine near the glare edge and in the interior, at different widths, including the narrowest the measured width allows, and the NASA 17 March 2013 recording. None may fall in the margin unless it is inside the drawn band, and none may be labelled as a sensor hit.

  **Done (14 December 2026), on synthetic frames** (`session_record`, `injectedFlashesByTheGlareAreNeverSensorHits`). A crescent at 220 ADU with its glare falling off into earthshine at 20 ADU (noise 2 ADU); a point of 400 ADU in all, spread to 1.5, 2.5 or 4 px FWHM; lit on one frame, or on three frames fading by a third; placed 3, 6, 12 and 20 px from the last pixel above the ceiling (0.2); margins 0 and 8; K 8, two pixels minimum. All 48 cases behave as required: every flash beyond the margin triggered, on its own frame and within a pixel of its place, and none inside the margin did. None was labelled a sensor hit when judged with its own width as tonight's width. Three-frame flashes 12 and 20 px from the glare were marked strong. Those 3 and 6 px away were not, because they are within 8 px of the glare. One-frame flashes carried no label. The NASA 2013 flash was checked on the recording itself (see item 2).
- **The strong-candidate mark.** Marked on the NASA 2013 recording and on injected test flashes lasting two frames or more, in the interior of the earthshine. Not marked on the three horn events of 13 December, on a single-frame spot, or on a noisy pixel that stays lit.
- ~~**A capped-camera recording.**~~ Not needed: the maintainer decided on 14 December 2026 that no cap-on recording will be made. (It was: 30–60 minutes with the cap on, at the night's gain and exposure: the single-frame spots it gives are the camera's own rate, and the noisy pixels it finds. The labels should cover most of them.)
- **Settings and report.** The margin is saved, recorded on every trigger, and shown in the overlay. The clock warning appears without the Windows Time service, and not with it.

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
| Night sky, fixed tripod | Feature-54 | Record a raw sequence at 400–800 mm on a tripod, with a mono and a raw colour camera. Replay the same span with **Compensate for star drift** off and on (`SeleneWatchProbe star-drift INPUT OUTPUT.json` counts both), count candidates and known trails, and check lock recovery through clouds and at slow-watch exposures. Include a bright masked foreground and compare the saved frame pixels to the source. Synthetic stars on capped-camera dark frames from both cameras already gave 0 false candidates with compensation on. |
| Any session | Feature-47 | **Status on your phone** at the telescope: the Windows firewall's question, the QR code read by the phone's camera, the page over Wi-Fi through a night (lock lost, clips, the session's end), `<name>.local` on the observer's phones, and Tailscale away from home. |
| Overnight | Feature-18 | A Moon and a planet time-lapse at the telescope. |
| Moon / planets | Feature-50 | Live telescope check of **Stabilize detection against drift/shake** on earthshine, sunlit Moon, and planetary targets (with and without guiding Feature Lock), plus Release build and desktop GUI E2E check once live observing finishes. |
