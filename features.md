# SeleneWatch features

Open proposals, ideas not yet proposed, and what remains to check in the field. What is already in the program, with its full design and review history, is in [implemented features.md](implemented%20features.md). When moving completed features to `implemented features.md`, append them in full detail without removing or condensing specifications, review notes, or design decisions.

On 21 November 2026 every feature whose software was complete moved there: Features 5, 8, 9, 10, 12, 13, 14, 16, 17, 18, 22 to 26 and 28 to 31, and Feature-32 once it was built the same day. Feature-33 to Feature-44 followed on 22 November 2026, Feature-45 to Feature-49 on 23 November 2026, Feature-50 on 24 November 2026, and Feature-51 on 25 November 2026. Their remaining checks at the telescope or on hardware are listed under [Field validation](#field-validation) at the end of this file.

## Contents

| Feature | Focus | Status |
| --- | --- | --- |
| [Feature-27 — Detector tuning, capture status and nightly review](#feature-27--detector-tuning-capture-status-and-nightly-review) | Explain detector feedback, show what is being saved, review a night's coverage and candidates, and validate tuning on earthshine | Item 3 (nightly review) implemented; items 1 and 2 proposed |
| [Feature-66 — Evidence integrity and unambiguous observing state](#feature-66--evidence-integrity-and-unambiguous-observing-state) | Preserve correct times and provenance, keep capture and guiding bounded, and make the window describe the state that is actually running | Proposed |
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

This assessment is based on source and proposal review at `40b47a8`. The build, timeout and hardware-test details above belong to the original review. These recommendations were verified against the source, with no new runtime, camera, mount or desktop tests.

---

## Ideas not yet proposed

Work that earlier features set aside. None is designed yet; each would become a numbered feature when the observer asks for it or the data shows the need.

| Idea | Raised in | Waiting for |
| --- | --- | --- |
| Measure the flash width from the blur of the Moon's limb, instead of the typical seeing | Feature-30 | — |
| Watch the Moon's flashes and shadows at the same time | Feature-31 | The observer's decision ("not yet") |
| Start a session by itself: at dusk, or when the Moon rises above an altitude | Feature-32 (**Watch from dusk to dawn** removed) | The observer's interest; it would extend **Ends** |
| Guiding on alt-azimuth mounts | Feature-8 (open decisions) | An observer with an alt-azimuth mount |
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
