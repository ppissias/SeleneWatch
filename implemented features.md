# Implemented features

Historical record of completed features in the program. Open proposals stay in [features.md](features.md). When moving completed features from `features.md`, append them here in full detail without removing or condensing specifications, review notes, or design decisions. This file is an append-only history.

Features 5, 8 to 10, 12 to 14, 16 to 18, 22 to 26 and 28 to 32 were moved here on 21 November 2026, when their software was complete. Some of their texts say they stayed in `features.md` until a field check was done; those checks are now listed under [Field validation](features.md#field-validation) in `features.md`.

## Contents

- [Feature-2 — Preview and synthetic source (Stage 2)](#feature-2--preview-and-synthetic-source-stage-2)
- [Feature-3 — RAM ring buffer (Stage 3)](#feature-3--ram-ring-buffer-stage-3)
- [Feature-4 — First detector and event capture (Stage 4)](#feature-4--first-detector-and-event-capture-stage-4)
- [Code review — November 2026](#code-review--november-2026)
- [Feature-7 — Evidence safety: shared frames, no blind detector, and a lossless file path](#feature-7--evidence-safety-shared-frames-no-blind-detector-and-a-lossless-file-path)
- [Feature-6 — Recordings in, SER out](#feature-6--recordings-in-ser-out)
- [Feature-11 — Sky watch](#feature-11--sky-watch)
- [Feature-15 — Sky extras](#feature-15--sky-extras)
- [Feature-19 — Event clip animated GIF preview](#feature-19--event-clip-animated-gif-preview)
- [Feature-20 — GitHub release notification](#feature-20--github-release-notification)
- [Feature-21 — Lunar and planetary time-lapse wording](#feature-21--lunar-and-planetary-time-lapse-wording)
- [Feature-9 — A measured trigger](#feature-9--a-measured-trigger)
- [Feature-5 — Display stretch and a ring sized in seconds](#feature-5--display-stretch-and-a-ring-sized-in-seconds)
- [Feature-10 — First light: camera adapters (ZWO, then QHY) and manual save](#feature-10--first-light-camera-adapters-zwo-then-qhy-and-manual-save)
- [Feature-8 — Feature lock and mount guiding](#feature-8--feature-lock-and-mount-guiding)
- [Feature-12 — An overview of every clip](#feature-12--an-overview-of-every-clip)
- [Feature-13 — A trigger for darkening](#feature-13--a-trigger-for-darkening)
- [Feature-14 — The full session record](#feature-14--the-full-session-record)
- [Feature-16 — A third camera family](#feature-16--a-third-camera-family)
- [Feature-17 — One remembered output folder and Preview manual recording](#feature-17--one-remembered-output-folder-and-preview-manual-recording)
- [Feature-18 — Time-lapse mode](#feature-18--time-lapse-mode)
- [Feature-22 — Separate Moon and Sky controls](#feature-22--separate-moon-and-sky-controls)
- [Feature-23 — A window that fits a small laptop screen](#feature-23--a-window-that-fits-a-small-laptop-screen)
- [Feature-24 — Help on every control](#feature-24--help-on-every-control)
- [Feature-25 — Sliders for camera settings](#feature-25--sliders-for-camera-settings)
- [Feature-26 — Auto-tune and suggested camera settings](#feature-26--auto-tune-and-suggested-camera-settings)
- [Feature-28 — Auto-tune's own window and explicit preview drawing](#feature-28--auto-tunes-own-window-and-explicit-preview-drawing)
- [Feature-29 — Site and instrument presets](#feature-29--site-and-instrument-presets)
- [Feature-30 — Minimum patch from auto-tune](#feature-30--minimum-patch-from-auto-tune)
- [Feature-31 — The Moon's flashes and shadows watched apart](#feature-31--the-moons-flashes-and-shadows-watched-apart)
- [Feature-32 — The end of a session](#feature-32--the-end-of-a-session)
- [Feature-33 — A Record button that becomes Stop](#feature-33--a-record-button-that-becomes-stop)
- [Feature-34 — Auto-tune sets the camera itself](#feature-34--auto-tune-sets-the-camera-itself)
- [Feature-35 — Two ways to watch the sky](#feature-35--two-ways-to-watch-the-sky)
- [Feature-36 — A time-lapse beside the slow sky watch](#feature-36--a-time-lapse-beside-the-slow-sky-watch)
- [Feature-37 — Transit watch between lunar time-lapse bursts](#feature-37--transit-watch-between-lunar-time-lapse-bursts)
- [Feature-38 — Switch observing watches during Preview](#feature-38--switch-observing-watches-during-preview)
- [Feature-39 — Exposure range presets for the camera slider](#feature-39--exposure-range-presets-for-the-camera-slider)
- [Feature-40 — Drift-aware guiding for imperfect polar alignment](#feature-40--drift-aware-guiding-for-imperfect-polar-alignment)
- [Feature-41 — Live drift speed readout and drift-rate guiding feed-forward](#feature-41--live-drift-speed-readout-and-drift-rate-guiding-feed-forward)
- [Feature-42 — Separate guiding correction tolerance and give-up drift limit](#feature-42--separate-guiding-correction-tolerance-and-give-up-drift-limit)
- [Feature-43 — Pre-calibration drift measurement and persistent drift speed readout](#feature-43--pre-calibration-drift-measurement-and-persistent-drift-speed-readout)
- [Feature-44 — Lock Detection controls and show active shadow monitoring during Time-lapse](#feature-44--lock-detection-controls-and-show-active-shadow-monitoring-during-time-lapse)
- [Feature-45 — The shadows watch looks only for shadows](#feature-45--the-shadows-watch-looks-only-for-shadows)
- [Feature-46 — A nightly report that shows what was measured](#feature-46--a-nightly-report-that-shows-what-was-measured)
- [Feature-47 — Checking on SeleneWatch from a phone](#feature-47--checking-on-selenewatch-from-a-phone)
- [Feature-48 — An ISS silhouette test signal, and documentation that shows each feature](#feature-48--an-iss-silhouette-test-signal-and-documentation-that-shows-each-feature)
- [Feature-49 — The shadows watch and the ISS](#feature-49--the-shadows-watch-and-the-iss)
- [Feature-50 — Optional runtime sub-pixel registration for stabilized detection](#feature-50--optional-runtime-sub-pixel-registration-for-stabilized-detection)
- [Feature-51 — Observation Workspaces & Instrument UI Redesign (Phases 1–4)](#feature-51--observation-workspaces--instrument-ui-redesign-phases-14)
- [Feature-52 — Detector Learning Period & Preview-First Session Consistency](#feature-52--detector-learning-period--preview-first-session-consistency)
- [Feature-53 — Continuous Recording Loop Modes (Ping-Pong & Forward Wrap)](#feature-53--continuous-recording-loop-modes-ping-pong--forward-wrap)
- [Feature-54 — Star drift compensation for Sky](#feature-54--star-drift-compensation-for-sky)
- [Feature-55 — Lunar flash candidate records and light curves](#feature-55--lunar-flash-candidate-records-and-light-curves)
- [Feature-86 — Reports: one top-level report, every finding one click from its evidence](#feature-86--reports-one-top-level-report-every-finding-one-click-from-its-evidence)
- [Feature-87 — Time-lapse quality graph, absolute quality filter, automatic blur size and alignment exclusion zone](#feature-87--time-lapse-quality-graph-absolute-quality-filter-automatic-blur-size-and-alignment-exclusion-zone)
- [Feature-89 — In-app SER recording viewer and animated GIF export from reports](#feature-89--in-app-ser-recording-viewer-and-animated-gif-export-from-reports)
- [Feature-90 — Flash evidence: aligned background-removed and lunar-surface rows with shared stretches](#feature-90--flash-evidence-aligned-background-removed-and-lunar-surface-rows-with-shared-stretches)
- [Feature-91 — Time-lapse processing: adjustable automatic alignment points, After histogram and removal of automatic blur matching](#feature-91--time-lapse-processing-adjustable-automatic-alignment-points-after-histogram-and-removal-of-automatic-blur-matching)
- [Feature-92 — Flash classification: sensor hits by shape, sharpness without a width, light-curve shape, one trigger per clip cut, per-trigger counts and lines across the watch](#feature-92--flash-classification-sensor-hits-by-shape-sharpness-without-a-width-light-curve-shape-one-trigger-per-clip-cut-per-trigger-counts-and-lines-across-the-watch)
- [Feature-93 — Watch lunar flashes together](#feature-93--watch-lunar-flashes-together)
- [Feature-27 — Sensitivity trace and capture status](#feature-27--sensitivity-trace-and-capture-status)
- [Feature-94 — Export a SER recording to uncompressed AVI](#feature-94--export-a-ser-recording-to-uncompressed-avi)
- [Feature-85 — Moon / Sun shadows watch: frame-edge artifacts, the weak motion pass and two report fixes](#feature-85--moon--sun-shadows-watch-frame-edge-artifacts-the-weak-motion-pass-and-two-report-fixes)
- [Feature-99 — Lunar distance, apparent size and atmospheric flattening in reports](#feature-99--lunar-distance-apparent-size-and-atmospheric-flattening-in-reports)

## Feature-2 — Preview and synthetic source (Stage 2)

A `Frame` and a threaded `SyntheticFrameSource` draw a lunar disk with a slow moving marker. The window starts and stops the stream, shows the latest frame, and can drop preview frames when it falls behind.

The status line shows the stream state, the acquisition frame rate, the acquired frame count, and the resolution. The rate counts frames the source produces, including frames the preview drops. A one-second timer publishes it.

While the source is running it asks Windows for a 1 ms timer, so `sleep_until` can keep 80 and 120 fps. The request is released when the source stops.

## Feature-3 — RAM ring buffer (Stage 3)

The source thread pushes every acquired frame into a `FrameRingBuffer` of 150 frames. The buffer is independent of the window. When it is full, the oldest frame is discarded. `push` swaps pixel buffers with the caller, so a warm ring does not allocate a new buffer per frame.

The window reads the stored count and the memory use once a second. The text is `Buffer: 150/150 frames (46.1 MB)` at 640×480 Mono8. The same 150 frames are about 311 MB at 1920×1080 Mono8.

There is no frame-source interface and no `snapshot()`. One source does not justify the interface. A full copy of the stored frames waits for a trigger, which is the open work in [features.md](features.md).

### Decisions kept from the review

- `FrameRingBuffer` exposes `push`, `clear`, `size`, `capacity`, and `memoryUsageBytes`.
- A `std::mutex` guards the slots. A lock-free queue was not needed.
- The readout is not updated from the preview path. A timer samples it even when preview frames are dropped.

## Feature-4 — First detector and event capture (Stage 4)

Stage 3 is in place: the synthetic source fills a 150-frame ring, and the window previews the latest frame. Stage 4 of the roadmap in [PROJECT_DESCRIPTION.md](PROJECT_DESCRIPTION.md) is a simple flash detector and a saved copy of the frames before and after it fires.

The proof is one button. While the stream is running, **Inject flash** paints a short bright spot on the lunar disk. The detector notices that spot, and the program writes the surrounding frames to a folder. No camera, no video file, and no frame-source interface. One source still does not justify that interface.

### Synthetic flash

`SyntheticFrameSource` gains a `requestFlash()` method. It asks the worker to add a bright disk, for a fixed few frames, at a fixed place on the lunar disk. The spot is larger and much brighter than the frame-to-frame change of the slow moving marker, so the two are easy to tell apart. The button is enabled only while streaming.

The moving marker stays as it is. It is the thing the detector must not save.

### Detector

One small type, not a detector interface. It keeps the previous frame's pixels in a reused buffer and compares them with the new frame before that frame is pushed.

A pixel counts only when its gray value rises by more than a fixed threshold. A frame counts only when enough of those pixels lie on the lunar disk. A candidate starts only after that happens on two consecutive frames. The threshold, the pixel count, and the two-frame rule are named constants. A thin edge from the moving marker stays under the count. The injected spot does not.

The source thread runs this check. It does not allocate a new pixel buffer per frame.

### Saving the event

On the frame that starts a candidate, after that frame has been pushed:

- Copy the frames currently stored in the ring into a clip. That copy is the pre-event history plus the triggering frame. It is the one moment a full copy is justified. The window never calls it, and nothing calls it on a timer.
- Remember a fixed number of frames still to come. As each of those arrives, append a copy of that one frame. Do not copy the whole ring again.
- Ignore new candidates until this clip is finished, so one flash does not write a stack of folders.
- Hand the finished clip to another thread for writing. The source thread must not wait on disk.

`FrameRingBuffer` grows two copy methods for this, and nothing else. One copies every stored frame. One copies only the newest stored frame. Both may hold the mutex while they copy. That stall is acceptable once per event, not once per frame.

Write the clip as a directory of PNG files plus one text file, under `events/<timestamp>/` in the current working directory. The text file records the trigger frame index, the trigger time, the threshold, the bright-pixel count, and how many frames were kept before and after the trigger. PNG is enough to open the flash and confirm it. SER, FITS, and a video encoder wait.

The status bar says when a candidate starts and shows the folder path when the write finishes.

### Done when

Start the stream, let the buffer fill, and press **Inject flash**. A folder appears. The images show the disk before the spot, the spot itself, and the disk after it. A run with no injected flash does not create a folder.

### Out of this step

- A camera SDK, and a frame-source interface.
- Video or image-sequence playback.
- A second detector, registration, or a false-positive catalogue.
- An event browser. The folder is the review tool for now.
- Telescope guiding or mount control.

---

### Review notes

1. **Circular buffer unrolling (`copyAll`):**
   In a ring buffer, stored slots wrap around `head_`. The method that copies all stored frames must unroll them into strict chronological order (oldest first, newest last) rather than a raw array copy, so the resulting PNG sequence is chronologically ordered.

2. **Post-trigger frame collection:**
   When a post-trigger frame arrives on the acquisition thread, `frame` is already available in local memory right before `ringBuffer_->push(frame)` swaps it. Copying that single frame directly in the pipeline avoids acquiring the ring buffer mutex a second time for a `copyNewest()` call.

3. **Two-frame detection rule & timing:**
   With an injected flash duration of 3 to 4 frames:
   - Frame 1 of flash: bright-pixel count exceeds threshold. Detector records 1 consecutive detection frame. Frame 1 is pushed to the ring buffer.
   - Frame 2 of flash: bright-pixel count exceeds threshold again. Detector reaches 2 consecutive frames and fires the trigger.
   - Pre-event copy: copying the ring buffer at the moment of trigger naturally includes undisturbed baseline frames plus the initial onset frame (Frame 1).

4. **Lockout / debounce:**
   While the coordinator is collecting post-trigger frames and writing them to disk, the detector must be locked out so the ongoing flash does not trigger overlapping clips.

5. **Asynchronous disk writing:**
   Encoding 150–200 frames to PNG via Qt's `QImage::save(..., "PNG")` takes ~200–400 ms. Doing this on a dedicated background thread ensures the live acquisition thread is not blocked and dropped-frame counts remain zero during disk I/O.

6. **Candidate parameters:**
   - Pre-event frames: All frames currently in the ring (up to 150 frames).
   - Post-event frames: 30 frames (~1 second at 30 fps).
   - Flash duration: 3 frames.
   - Flash radius: 8 pixels (area ~200 pixels, vs moving marker radius 4, area ~50 pixels).
   - Flash intensity: 255.
   - Delta threshold: +60 gray levels.
   - Minimum qualifying pixel count: 120 pixels.

### Remarks on the review

Most of the review should stand. One detection step is wrong as written, and one performance claim is stronger than the copy allows.

**Accepted**

- `copyAll` must walk the ring from oldest to newest. A raw copy of the slot array is wrapped and, before the buffer is full, includes empty slots. The PNG sequence has to be chronological.
- Do not add `copyNewest`. The post-event frame is still in hand before `push` swaps its buffer away. Copy that one frame there. The ring buffer gains only the full chronological copy, used once when a candidate fires.
- One flash produces one clip. Ignore further candidates while post-event frames are being collected and while that clip is still being written.
- Encode and write the PNGs on another thread. The source thread must not call `QImage::save`.
- The starting numbers fit the current synthetic image. The disk is about 145–185 gray. A spot set to 255 clears a +60 rise. The moving marker is about 50 pixels and shifts by 3 pixels a frame, so the new pixels it exposes stay well under 120. A radius-8 spot is about 200 pixels and clears 120. Keep these as named constants.

**Changes**

- Frame 2 of the flash must not be compared with frame 1. Both are already bright, so their difference is about zero and the two-frame rule never fires. Hold the pre-flash image as the reference. Frame 1 and frame 2 are both compared with that quiet image. If frame 2 also passes, push it and then copy the ring: the copy contains the baseline, the onset frame, and the triggering frame. If frame 2 fails, drop the count and let the reference advance.
- A background write does not keep dropped frames at zero. Copying the ring still holds the mutex for one pass over the stored pixels, and that can stall acquisition for that pass. That one stall is accepted. The background thread only removes the disk time, which is the long part.

---

## Code review — November 2026

A review of the whole tree as of the uncommitted Stage 4 work (detector, event clip, writer). The code builds cleanly with MSVC at `/W4 /permissive-`; the only warnings come from Qt headers. The Stage 4 flow works as specified. The findings below are ordered by weight. Each item says what is wrong and what fixes it. None of them asks for a new interface or framework.

### A. Correctness and evidence integrity

1. **Writer shutdown can hang on exit.** [`EventWriter::shutdown`](event_writer.cpp#L33-L43) calls `request_stop()` and `notify_all()` without holding `mutex_`. The worker can test the wait predicate (no stop, queue empty), lose the CPU, and only then block. A notify sent in that gap is lost, and `join()` waits forever. The window closes, the process does not. Fix: take the lock around `request_stop()`, or use `std::condition_variable_any` with the `stop_token` overload of `wait`.

2. **Per-frame timing is not saved.** [`event.txt`](event_writer.cpp#L108-L114) records only the trigger time. Each frame carries `frameIndex` and a timestamp, but the PNG files are named `0000.png`, `0001.png`… and lose both. For a flash lasting one to three frames, the time of each frame *is* the evidence. Write one line per frame (file name, frame index, UTC timestamp) in the metadata file.

3. **Times are local, not UTC.** The folder name and `trigger_time` come from `QDateTime::fromMSecsSinceEpoch(...)`, which is local time. Observations are compared in UTC. Write `trigger_time` in UTC with an explicit `Z`, and name the folder from UTC as well.

4. **The onset frame is not identified.** The detector fires on the *second* bright frame. `trigger_frame_index` is that second frame, and `frames_before` counts the onset frame as "before". Someone reading the metadata would place the flash one frame late. Record the first rising frame index next to the trigger index. The detector already knows it: it is the frame that set `consecutive_` to 1.

5. **The two-frame rule will miss most real impact flashes.** Published lunar impact flashes at 25–30 fps are often visible in a single frame. The rule is right for the synthetic stage, where it rejects the marker edge, but it should not be carried to real data as is. Before Stage 5, decide whether a single frame above a higher threshold also counts as a candidate. A missed flash is not recoverable. An extra candidate costs a review. This is a design decision for the next stage, not a bug today.

6. **The detection threshold is written from the detector, not from the clip.** [`event_writer.cpp`](event_writer.cpp#L2) includes `flash_detector.h` to print `FlashDetector::kDeltaThreshold`. The writer then reports what the constant is *now*, not what the detector used. It also makes the recording side depend on the detection side. Put the threshold (and the minimum pixel count) in `EventClip` when the candidate starts, and drop the include.

7. **A partial write leaves no metadata.** `writeClip` writes all PNGs first and `event.txt` last. If PNG number 40 fails, the folder holds 40 images and no note to say what they are. Write `event.txt` first, and append a final line (or a second small file) when all frames are on disk.

8. **The status can show "Candidate" after Stop.** [`beginCapture`](mainwindow.cpp#L260-L263) queues a lambda that sets "Status: Candidate". If Stop is pressed while that lambda is still queued, it runs after `onStopClicked` has set "Stopped". When the partial clip is written, [`onEventWritten`](mainwindow.cpp#L186-L189) only resets the label if the source is running, so "Candidate" stays. Set the label in `onEventWritten` from the current state in every branch.

9. **Events are saved relative to the working directory.** `QDir::current()` depends on how the program was launched (Visual Studio, the shortcut, Explorer). Clips can end up in an unexpected folder or fail in a read-only one. Until there is a setting, resolve the folder once at start (for example next to the executable or under the user's Pictures/Documents) and show the full path in the status bar, which already happens on success.

10. **An exception on the source thread ends the process.** `copyStored()` allocates a full copy of the ring on the source thread. At 1920×1080 and a larger ring that is hundreds of MB. A `std::bad_alloc` there escapes the `jthread` and calls `std::terminate`. The same holds for the writer thread. Catch at the top of both thread functions, stop cleanly, and report the error to the window. Do not try to recover inside the hot loop.

### B. Design and ownership

11. **The event coordinator lives inside `MainWindow`.** The detector, the clip under construction, `collecting_`, `postRemaining_`, the lockout, and the ring buffer pushes are all `MainWindow` members, and [`onFrameArrived`](mainwindow.cpp#L207-L232) runs them on the source thread. This is the "Event coordinator" box of the architecture, inside the UI class. It breaks two stated rules: the processing core should not depend on Qt UI classes, and each piece of mutable state should have one clear owner. Those fields are touched by the source thread while running and by the GUI thread after `stop()` joins. That is correct today, but only because of the join, and nothing in the code says so.

    Move this into one plain class (for example `EventCapture`) that owns the ring buffer, the detector, and the clip in progress, and exposes `onFrame(Frame&)` plus a "clip finished" callback. `MainWindow` keeps the preview, the counters, and the buttons. The new class can be tested without a window (see item 18). This is a layer with its own responsibility, not an abstraction for its own sake.

12. **The lunar disk geometry is written twice.** Both [`SyntheticFrameSource::generateFrame`](synthetic_frame_source.cpp#L184-L187) and [`FlashDetector::countRisingPixels`](flash_detector.cpp#L56-L59) compute "centre of frame, radius 0.38 × short side". The detector only works because it knows how the synthetic image is drawn. A real Moon is not centred and changes size. For now, give the disk region to the detector from one place (a small struct or a precomputed mask), so the coupling is visible and there is one number to change. Precomputing the mask also removes the per-pixel distance test from the hot loop.

13. **`Frame` depends on QtGui.** [`Frame::toQImage`](frame.h#L27-L45) puts `QImage` in the core frame type. Every core file that includes `frame.h` pulls in QtGui. Move the conversion to a free function used by the preview and the writer. `Frame` stays plain data.

14. **Frame fields are copied by hand in two places.** [`FrameRingBuffer::push`](frame_ring_buffer.cpp#L16-L26) and [`copyStored`](frame_ring_buffer.cpp#L50-L58) list every metadata field. When `Frame` gains a field (exposure, gain, sensor temperature), both must change, and missing one fails silently. In `copyStored`, `Frame copy = slot;` does the same work. In `push`, swap the buffers first and then assign the metadata in one statement, or keep a short helper next to `Frame`.

15. **The trigger frame is passed after its pixels are gone.** In the trigger path, `ringBuffer_->push(frame)` swaps `frame.data` away, and then `beginCapture(frame)` receives it. It only reads `frameIndex` and `timestamp`, so it works, but the next person who reads pixels there will get the previous slot's image. Pass the index and time explicitly, or call `beginCapture` with what it needs before the push.

### C. Unused or misleading code (principle 3)

16. **Unused API in `SyntheticFrameSource`.** `setResolution`, `width()`, `height()` and `targetFps()` have no caller. `setResolution` also writes `width_`/`height_` without synchronisation against the worker thread. `start()` always returns `true` and the result is ignored. Either remove them, or use `width()`/`height()` for the resolution label, which is currently the hard-coded text `"640 x 480 (Mono8)"`.

17. **The Qt 5 path has no caller.** [`CMakeLists.txt`](CMakeLists.txt#L11) searches for Qt 6 *or* Qt 5, and [`qt.cmake`](qt.cmake) defines Qt 5 fallbacks. The code needs Qt 6 (the `QSpinBox::valueChanged` connect does not compile against Qt 5), and the Qt 5 macro has a bug (`add_library(name ...)` uses the literal word `name`). Require Qt 6 directly, mark the components `REQUIRED`, and delete `qt.cmake`. Link Qt `PRIVATE`, not `PUBLIC`; nothing links against the executable. Smaller items: the FPS clamp in `setTargetFps` allows 240 while the spin box stops at 120, and the `context_ == nullptr || !finished_` check in the writer guards a case the only caller never creates.

### D. Tests and tooling

18. **There are no automated tests.** The project description asks for them, and the current pieces are easy to test without a window or a camera:
    - `FrameRingBuffer`: oldest-first order after wrap, before the first wrap, after `clear()`.
    - `FlashDetector`: the marker alone never fires; a 3-frame spot fires on frame 2; a 1-frame spot does not; the reference holds during a candidate.
    - The event capture class from item 11: one clip per flash, the right number of post frames, a partial clip on stop.

    Qt Test is already available under the same LGPL terms as the rest of Qt and needs no new dependency. Add a `tests/` target with CTest. The Stage 4 "Done when" check is then automatic instead of manual.

19. **Compiler settings.** Set `/W4 /permissive- /utf-8` in `CMakeLists.txt` (MSVC only). The tree is already clean at `/W4`, so this costs nothing and keeps it clean. `/utf-8` matters because comments and the window title contain non-ASCII characters (`–`, `—`).

### E. Documentation drift

20. Stage 4 is implemented but still described above as open, and [implemented features.md](implemented%20features.md) stops at Stage 3. It also still says `FrameRingBuffer` has no copy method; it now has `copyStored`. The review notes above call the method `copyAll`. [README.md](README.md) says only the Qt scaffold exists. Move Stage 4 to *implemented features.md* when it is committed, keep the review decisions, and update the README status line.

21. The rules file is referred to as `AGENTS.md`, but the file in the tree is `Agents.md`. Windows does not care; GitHub links and other tools do. Pick one name.

### Not raised

These were checked and are fine as they are: the pixel-buffer swap in `push` and its reuse in `generateFrame`; the preview back-pressure flag; the 1 ms timer request and its release; the oldest-first walk in `copyStored`; the lockout covering post-event collection and the write; the queued delivery of writer results to the window, including on shutdown, where Qt discards events for a destroyed receiver.

### Suggested order

Items 1–4 and 6–8 are small and touch evidence directly; do them first. Item 11, with tests from item 18, is the one structural change, and it is easier to make before a real camera arrives than after. Item 5 should be decided before Stage 5. The rest can follow.

### Remarks on the code review

The review is right about the evidence and about one real hang. The structural move is justified later, together with tests. A few items should stay smaller than the review suggests.

**Fix now**

- Item 1 is a real lost wakeup. `shutdown` sets the stop flag and notifies without holding `mutex_`, so the worker can pass the predicate, miss the notify, and block in `wait` forever. Take the lock around `request_stop`, or wait with the `stop_token` overload.
- Items 2, 3, 4, 6, and 7 are the clip's scientific record. Save UTC times, one line per frame (file name, frame index, timestamp), and the index of the first rising frame next to the trigger index. The detector does not store that index today; remember it when `consecutive_` becomes 1. Store the threshold and the pixel count that were used, on the clip. Write `event.txt` before the PNGs, and mark it complete after the last file.
- Item 8 is a real status bug. The queued "Candidate" update can run after Stop has set "Stopped", and a successful save does not correct the label when the stream has already stopped.
- Item 15 is a footgun. `beginCapture` is called after `push` has swapped the pixel buffer away. It only reads the index and the time today. Pass those two values in before the swap.

**Do with the next structural pass**

- Item 11 belongs with item 18, not before the evidence fixes. One plain `EventCapture` type that owns the ring, the detector, and the clip is a real boundary, and it is the seam the tests need. It should not be an interface.
- Item 12: keep a single disk description so the generator and the detector cannot drift. A precomputed mask can wait.
- Item 13: move `toQImage` off `Frame` when the tests arrive, so the core frame type does not pull in Qt Gui.
- Item 19 is cheap and worth setting. `/W4` is already clean. `/utf-8` matches the non-ASCII text already in the sources.

**Decisions, not defects in this stage**

- Item 5 is right, and it is not a bug in the synthetic stage. A real impact flash is often one frame. Decide that rule before a camera is attached. An extra saved candidate is cheaper than a missed flash.
- Item 9: pick one stable folder, next to the executable, and keep showing the full path. Do not add a settings window for it.
- Item 10 can throw at a much larger frame, and an exception on the `jthread` would end the process. Catch it at the thread boundary when `EventCapture` exists. Do not put recovery in the per-frame loop. At 640×480 this is not the failure we are hitting.
- Item 16: remove `setResolution`, `width`, `height`, and `targetFps`. Nothing calls them, and `setResolution` writes sizes the worker also reads. Do not keep them just to fill the resolution label. `start()` returning `true` with no failure path can stay until there is a failure to report.
- Item 17: require Qt 6 and delete the Qt 5 fallback. The `add_library(name ...)` line is a real bug, and it is also dead. The spin box stops at 120 fps while `setTargetFps` allows 240. Make the clamp match the spin box.
- Items 20 and 21 are documentation. Stage 4 is in the program and `implemented features.md` does not say so yet. The rules file was created as `Agents.md`. Tools that look up `AGENTS.md` will miss it on a case-sensitive checkout, so the canonical name should be `AGENTS.md`.

**One smaller edit**

- Item 14: `copyStored` can push a copy of the slot instead of listing every field. `push` must keep the explicit metadata write and the buffer swap. Assigning the whole `Frame` there would copy the pixels and throw away the recycle. A metadata helper is optional.

### Close-out

The behaviour above is in the program, including the corrections under "Remarks on the review" and the items marked "Fix now" in the remarks on the code review.

The structural pass those remarks scheduled with the tests is also in:

- `EventCapture` owns the ring, the detector, and the clip in progress. The source thread calls `onFrame`. The window calls `reset`, `finishPartial`, and `onWriteFinished` only while that thread is joined or has not started. The window keeps the preview, the counters, the buttons, and the status text.
- `LunarDisk::centered` is the disk used by the generator and the detector. The marker and flash constants sit beside it in `synthetic_scene.h`. A precomputed mask is still later work.
- `copyStored` copies each slot as a `Frame`. `frameToQImage` is a free function, and `Frame` does not include Qt Gui.
- The source thread and the writer thread catch exceptions at the top of their thread functions and report them to the window. An exception ends that thread.
- MSVC builds use `/W4 /permissive- /utf-8`.
- `setResolution`, `width`, `height`, and `targetFps` are gone. The build requires Qt 6 and links it privately. The frame-rate clamp stops at 120, matching the spin box.
- Qt Test covers ring order, the detector rules, one clip per flash, the write lockout, a partial clip on stop, and the `event.txt` record.
- Event folders are written next to the executable. The rules file is `AGENTS.md`.

The single-frame rule for real impact flashes remains a decision for the camera stage.

---

## Feature-7 — Evidence safety: shared frames, no blind detector, and a lossless file path

Two faults in the Feature-4 code break evidence rules 3 and 5 of [PROJECT_DESCRIPTION.md](PROJECT_DESCRIPTION.md#4-evidence-rules). Neither shows on the synthetic source today. Both would lose or damage real data. This step fixes them before Feature-6 brings recordings and 16-bit frames, and Feature-10 a camera.

It also changes who owns a frame, and it does that first. Fixing the blind detector means clips that overlap and clips that wait for the writer. If each of them copies the ring, the fix is paid for in RAM and in a stall at every trigger. With shared frames it costs nothing, and the rules for the writer become simpler.

### Step 1 — published frames are shared, not copied

Today [`FrameRingBuffer::copyStored`](frame_ring_buffer.cpp#L35-L52) duplicates every stored pixel when a candidate fires and holds the ring lock while it does. The preview makes its own copy on the source thread in [`MainWindow::publishPreview`](mainwindow.cpp#L230-L242). At 640×480 both are cheap. At 1920×1080 Mono16 a 150-frame ring is about 620 MB, and one trigger doubles it and stalls acquisition for the length of the copy.

- **A frame has one writer, then it is published.** The source takes a writable frame from a `FramePool`, fills it, and hands it on as the sole owner. Publication turns it into a `FramePtr` (`std::shared_ptr<const Frame>`). After publication nobody writes it. Feature-9 places the injected test signal just before publication; nothing else changes pixels (Evidence rules 1 and 6).
- **The ring, a clip, and the preview hold pointers.** `FrameRingBuffer` stores `FramePtr`. A push drops the oldest pointer. `copyStored` becomes `stored()`: it copies the pointers, oldest first, under the lock, and copies no pixel. `EventClip::frames` is a list of `FramePtr`, so two clips that overlap share their frames.
- **The pool recycles pixel buffers.** When the last pointer to a frame is dropped, on whichever thread, its buffer goes back to the pool. A warm stream still allocates no pixel buffer per frame. The pool keeps only a few spare buffers; when a written clip lets go of hundreds of frames at once, the rest are freed. The small reference-count block that `std::shared_ptr` allocates per frame is accepted. This replaces the `std::swap` recycling in `push`. The pool belongs to the source. A frame that outlives its pool is simply freed.
- **The preview converts on the GUI thread.** The source thread puts the latest `FramePtr` in a one-slot mailbox; a newer frame replaces an unread one. The GUI thread takes it and converts it. This is what the threads table in the project description already says, and it keeps a later display stretch off the source thread.
- **Memory is bounded by what holds frames.** Frames alive = the ring, plus the open clip, plus the clips waiting for the writer. The ring is fixed. The open clip is bounded by the clip length cap (Step 2). The waiting clips are bounded by the writer's queue limit (Step 3). The buffer readout shows the bytes of all live frames, not only the ring.

**Why this and not protected ring slots.** The project description left the choice open, to be decided by measurement together with the SER writer. Shared frames are chosen now because Step 2 needs overlapping clips, and three readers (ring, clips, preview) already want the same frame; Feature-8 adds a fourth. The cost is a pool and a reference count in place of a swap. What stays open for measurement is the writer's speed at camera sizes, which decides how many frames wait in RAM (Feature-5).

### Problem 1 — the detector is blind while a clip is busy

[`EventCapture::onFrame`](event_capture.cpp#L21-L47) calls `observe` only when no clip is being collected and no write is in flight. Otherwise it calls `advanceReference`, which moves the reference and never tests the frame. The blind period is the post-event frames (30) plus the time the writer needs. At 640×480 that is about a second plus a few hundred milliseconds of PNG encoding. With a camera and a ring of several seconds it is several seconds per candidate. A second flash in that period is neither saved nor logged, and nothing records that the detector was not looking.

The lockout also runs through the window. `writesInFlight_` is raised by the source thread and lowered by [`MainWindow::onEventWritten`](mainwindow.cpp#L184-L213) after a queued call, so the detector's state depends on the GUI event loop.

### Step 2 — detect on every frame

- The detector runs on every frame. The busy path no longer calls `advanceReference` in place of `observe`.
- **A new candidate during collection joins the open clip.** A new candidate is a new onset after at least one quiet frame; frames that keep firing in the same run are the same candidate. The clip records each trigger (onset index, trigger index, time, measured values). The post-event count runs from the last frame on which the detector fired, not from the trigger frame: a clip ends after `kPostEventFrames` quiet frames in a row, so a long event is kept whole and the tail follows its end.
- **A clip has a length cap.** After its first trigger a clip collects at most `kMaxPostEventFrames` frames (starting value 300, about 10 s at 30 fps). At the cap the clip is handed off. If the detector is still firing, a new clip starts at once from the ring. Its history overlaps the previous clip; the two share those frames.
- **A candidate during a write starts a new clip.** The write lockout goes, and `writesInFlight_` and `onWriteFinished` go with it. `EventCapture` no longer knows how busy the writer is. It hands every finished clip to the writer, and the writer decides (Step 3).
- **Every candidate is logged.** `events/candidates.txt` gets one line per trigger, saved or not: UTC time, onset and trigger index, measured values, and either the clip folder or the reason it was not saved. The writer thread appends the lines after it has written or refused the clip, so the folder or the reason is known. The source thread still never touches the disk.
- `event.txt` lists every trigger in its clip.
- **Inject flash** stays enabled while the stream runs, so two quick flashes can be tested by hand.

### Step 3 — the writer owns its backlog and survives a bad clip

Today one exception anywhere in [`EventWriter::run`](event_writer.cpp#L65-L110) ends the writer thread. The next clip is queued for a thread that no longer exists, and with the Feature-4 lockout the detector then stays blind for the rest of the session behind a single "Save failed" message.

- **A bounded queue, counted in frames.** `submit` never blocks. A clip is accepted when the frames already waiting plus its own stay within `kMaxQueuedFrames` (starting value 900: two clips of the maximum length, 150 frames of history plus 300 after the trigger). A clip that does not fit is dropped at once, which releases its frames, and its triggers are logged as "not saved: writer busy". The limit becomes a number of bytes when Feature-5 adds the RAM limit.
- **The window is told, not asked.** The writer reports each result to the window for the status bar. Nothing in the frame path waits for that report or depends on it.
- **A failed clip is one failed clip.** An error or an exception while a clip is being written fails that clip. Its triggers are logged as "not saved" with the reason, its folder is left without the completion marker, and the writer goes on to the next clip.
- **A failed record is a session state.** If `candidates.txt` itself cannot be written, or the writer thread ends for any other reason, the window shows "Recording failed" and keeps showing it until the stream is restarted. Detection continues and the candidate count on screen still rises (Evidence rule 5). A clip submitted to a writer that has ended is refused and counted, never queued.
- **The output folder is given to the writer.** `EventWriter` takes the output root in its constructor. The window passes `events/` next to the executable, as decided in Feature-4. The tests pass a temporary folder and stop writing into the build tree.
- **A folder is never reused.** If `events/<UTC stamp>/` already exists, the writer adds `-2`, `-3`, and so on (Evidence rule 7). Today this cannot happen. With Feature-6 it happens whenever the same recording is played twice, because a recording's frame times come from the file.

### Problem 2 — files are written through the preview conversion

`EventWriter` saves each frame with `frameToQImage`, the same function the window uses for the preview. For Mono8 and RGB888 the two needs happen to agree. Feature-6 adds Mono16 and says its preview is "a fixed shift so the image is visible". If that shift goes into the shared function, every saved clip silently becomes 8-bit.

### Step 4 — two conversions, two contracts

- `frameToQImage` is renamed `frameToPreviewImage` and belongs to the window. It may shift, stretch, or invert, and it returns an 8-bit image.
- The writer gets its own conversion, next to the writer code, which returns the stored samples unchanged: Mono8 as `Format_Grayscale8`, RGB888 as `Format_RGB888`, and Mono16 as `Format_Grayscale16` once Feature-6 adds it. A format it cannot write losslessly is an error reported like any other write failure, never a fallback to 8 bits.
- The two functions are nearly identical today. The duplication is intended: they have different contracts, and they diverge with Feature-6 (preview shift, SER) and Feature-5 (stretch).
- When clips move to SER (Feature-6), the SER frame write takes over the writer's conversion. The few preview PNGs in the event folder may then use the preview conversion, because they are not evidence.

### Done when

1. A test fills the ring past its capacity and takes `stored()`: the result points at the same frame objects the ring holds, and the number of pixel buffers the pool has allocated stops growing once the ring is warm.
2. A test keeps a clip alive while the ring wraps twice: the clip's pixels are unchanged, and its buffers return to the pool only when the clip is dropped.
3. A test feeds two flashes ten frames apart: one clip with two triggers, and the quiet tail counted from the end of the second flash.
4. A test feeds a flash while the previous clip is still waiting for the writer: a second clip is produced, and the frames the two clips have in common are the same objects.
5. A test submits a clip larger than the writer's queue limit: a "not saved: writer busy" log line and no folder.
6. A test with a trigger that never stops: the clip is handed off at the cap and a new clip starts.
7. A test submits a clip the file conversion cannot write, then a good one: the first is logged as not saved with its reason, the second is written.
8. A test writes two clips with the same trigger time: two folders.
9. A Mono8 clip written to PNG and read back has the same pixel values, bit for bit. When Feature-6 adds Mono16, the same test runs on a Mono16 frame with values above 255 and with the low bits set.
10. By hand: two quick presses of **Inject flash** while streaming are both saved, and `candidates.txt` lists both.

### Out of this step

- The writer's speed at camera sizes, and a queue limit in bytes. PNG encoding of large 16-bit frames is slow; that is settled with the SER writer (Feature-6) and measured in Feature-5.
- Merging rules tuned for long transits.
- An event browser.

### Order

Before Feature-6. Step 1 comes first inside this feature, because Steps 2 and 3 are written against shared frames. The conversion split must exist before the first Mono16 frame is written. The detection change must exist before a recording or a camera is monitored.
### Close-out

Feature-7 is in the program as specified above. Steps 1 to 4 are all built, and the ten "Done when" items pass.

**Decisions made while building it**

- **The quiet tail runs from the last firing frame.** The first draft counted post-event frames from the trigger. A long event would then have been cut off 30 frames after its trigger while it was still going on. The text above was corrected before this move.
- **The detector fires once per run.** `FlashDetector::observe` is true on the one frame where a run becomes a candidate. `firing()` says whether the latest frame still belongs to that run. `advanceReference` had no caller left and was removed.
- **A clip that carries on after the cap is not a new candidate.** Its trigger is marked `continues_previous_clip` in `event.txt` and in `candidates.txt`, and the window's candidate count does not rise for it.
- **The pool keeps at most four spare frames** (`FramePool::kMaxSpareFrames`). The by-hand run showed why: after a 187-frame clip was written the readout stayed at 81 MB, because every returned buffer was kept for reuse. With the limit it returns to 47 MB.
- **`FramePool::acquire` takes the frame's size in bytes.** The pool can then report the bytes it holds exactly. `SyntheticFrameSource` owns the pool and reports `liveFrameBytes()` for the buffer readout.
- **The preview mailbox is a small class, `LatestFrameSlot`.** Feature-8 will use a second one for the guider.
- **The writer reports a `ClipWriteResult`:** the folder, or the reason the clip was not saved, and whether the session's record is broken. The window shows `Candidates: N (M not saved)` and a `Recording failed` status that stays until the stream is restarted. The status label is worked out from the current state each time, so a late notification cannot leave a stale text.
- **File formats.** `event.txt` has one `trigger:` line per candidate. `candidates.txt` has one line per candidate: the UTC time, the frame indices, the measured values, the settings, and last either `clip=<folder>` or `not_saved=<reason>`.
- **Removed, because nothing calls them any more:** `EventCapture::writesInFlight`, `onWriteFinished`, and `memoryUsageBytes`; `FrameRingBuffer::memoryUsageBytes` and `copyStored`.
- **Renamed:** `frame_image` to `preview_image`, and `tests/stage4_tests.cpp` to `tests/core_tests.cpp`. The CTest name is now `core`.

**Tests**

`SeleneWatchTests` has 27 tests in six classes: the pool, the ring, the mailbox, the detector, the capture, and the writer. Beyond the "Done when" list they cover a frame that outlives its pool, a clip submitted after the writer has stopped, an output folder that cannot be created (a record failure), and a run from the capture through the writer to the files on disk.

**By hand (item 10), 13 November 2026**

The application was started and its buttons pressed through Windows UI Automation, on the development machine.

- Two presses of **Inject flash** 150 ms apart: both detected. They fell six frames apart, so they joined one clip with two triggers: 149 frames before, 37 after, 187 PNG files, the completion marker, and two lines in `candidates.txt`. **Inject flash** stayed enabled between the presses.
- Two presses 1.5 s apart: two clips. The second started 46 frames after the first trigger, while the first clip was with the writer. Both are complete, and `candidates.txt` has both.
- The stream held 30 fps throughout. The readout was 46.4 MB before the flashes and 47.3 MB after the clips were written.

**Carried forward**

- The Mono16 half of item 9 belongs to Feature-6, where clips become SER. Its round-trip test is item 4 of that feature.
- Qt Test's text output does not reach the console or CTest's log on this machine; only the pass or fail result does. Running `SeleneWatchTests -o results.txt,txt` writes it to a file. Worth fixing when the tests are next touched.


---

## Feature-6 — Recordings in, SER out

SeleneWatch has only ever seen its own painted Moon. The observer has years of real lunar recordings, as SER and as AVI. This step lets those recordings run through the same path as the synthetic source, and it replaces the PNG clip with a SER clip. After it, every later step, starting with the trigger of Feature-9, is developed and tested on real data.

The SER reader and the SER writer are built together. They are one piece of knowledge about one format, and each is the other's test.

### Selectable source

Several sources now do the same job, so one narrow source type is justified. It starts, stops, and delivers frames on a worker thread, with the same error report the synthetic source already has. Each delivered frame is writable and has one owner, as set out in Feature-7. There is no plugin registry.

- **Synthetic.** The source that exists. Its fixed flash button remains.
- **Video file.** The user picks a `.ser` or `.avi` recording. Both are read by SeleneWatch's own readers. A file that cannot be read is reported on the status bar with the reason, and the stream does not start.
- **Cameras** are adapters of the same source type and arrive in Feature-10. Nothing in this step may assume that a source is a file.

The capture path does not care which source produced the frame. The ring, the detector, and the writer stay where they are. The Feature-4 trigger still runs in this step; on real recordings it will fire wrongly or not at all, and that is expected until Feature-9.

**The frame path moves out of the window.** Today `MainWindow::onFrameArrived` is the frame path: it counts the frame, offers it to the preview, and calls the capture. With a selectable source, the blip, and trigger settings, that path would grow inside the UI class. A plain `Session` class takes it over. It owns the selected source, `EventCapture`, and the writer. On the source thread it publishes the frame, runs the capture, and offers the frame to the preview mailbox. Part C adds the blip there, just before publication. The window owns the `Session`, sends it settings, and reads its counters. The need is real: a recording is this project's calibration tool, and a `Session` without a window lets a test, and later a command-line scan, run a recording through the whole path.

**The source describes its stream.** When it starts, a source reports a `StreamInfo` that holds for the run: what the source is (camera model and serial, or file path), exposure, gain, offset, binning, ROI, and frame-rate setting where it knows them, what its frame time means (Section 5 of the project description), and whether its frame index is a hardware counter. A value the source cannot give is marked unknown, not guessed. The writer copies `StreamInfo` into each clip (Evidence rule 8).

`Frame` gains `PixelFormat::Mono16`, stored as little-endian `uint16_t` in the existing byte buffer. There is no separate 12-bit format. A frame also records its number of significant bits, whether they sit at the top or the bottom of the word, and its Bayer pattern if it is a raw colour mosaic. A 12-bit frame is stored exactly as its source delivers it, as Mono16 with 12 significant bits and its alignment recorded (Evidence rule 2). The preview reads those fields to pick a fixed shift so the image is visible. A Bayer mosaic is previewed as the grey mosaic it is; debayering for display comes with the stretch in Feature-5.

### Playback

A recording is played in one of two ways, chosen before Start.

- **The whole file, once.** At the end the source reports that it has ended, the way it already reports a failure. On the source thread the `Session` hands off any clip still being collected, so the last candidate is kept. The window then stops the stream and shows "Playback finished". The window still touches the capture only while the source thread is joined.
- **A loop over the first seconds of the file.** The observer sets a length in seconds. The source plays the frames in that span and starts again. A loop gives a steady stream while trigger settings are changed or a blip is placed by hand, which is how the trigger is tuned (Feature-9).

**The jump at the end of a loop is not a change in the sky.** Over a few seconds the Moon drifts and the seeing changes, so the jump from the last frame back to the first looks to the detector like a large sudden change, and it would fire on every lap. The source therefore says that the next frame does not follow the previous one, and the `Session` restarts the capture there as if Start had been pressed: the open clip is handed off, and the ring and the detector start empty. A clip never spans the jump.

**Frame index and time keep increasing across laps.** Lap n adds n times the loop's frame count to the index and n times the loop's length to the time. Every clip and every line of `candidates.txt` then stays distinct, and no folder name repeats. `StreamInfo` says that the playback is a loop and over which frames, so the position in the file can be worked out from the index. A loop is a test mode. Its times after the first lap are not the file's times, and the clip says so.

**Speed.** Real time, or as fast as the detector can run. The fast speed is how a recording is searched. The preview may drop frames, as it already does. The detector may not. Real time follows the intervals between the file's own frame times, so it replays the original jitter and gaps. No single interval is waited for longer than one second, so a long gap in a file does not stall playback. The speed can be changed while the stream runs.

### SER reader

- Mono and raw Bayer, 8 and 16 bits per sample, and 8-bit RGB and BGR. A file of another kind is reported as unsupported and does not start.
- The frame time is the time in the file's trailer, not the time of playback. A file without a trailer gets times counted from the header's start time and the playback rate, and `StreamInfo` says the times are nominal. SER has no frame-rate field, so that rate is the one set in the window's frame-rate box, and `StreamInfo` records it. When the header's `DateTime_UTC` is zero, the start time is unknown and the times count from zero.
- The frame index is the position in the file.
- **Significant bits.** For 16-bit data the reader combines (bitwise OR) the samples of the first frames. Bits at the bottom of the word that are zero in every sample are not significant: with `PixelDepthPerPlane` 16 and four such bits, the frames record 12 significant bits at the top of the word. With `PixelDepthPerPlane` between 9 and 15 and no sample wider than that, the bits sit at the bottom.
- A file shorter than its header says plays the whole frames it holds, without a trailer. `StreamInfo` says how many of the header's frames are there.
- 16-bit data in a file whose `LittleEndian` flag is 1 is read as big-endian, as SER Player, PIPP, and Siril read it, and is turned into little-endian samples.
- The header fields that affect correctness are listed in the [project description](PROJECT_DESCRIPTION.md#ser-details-that-affect-correctness): the 178-byte header, the trailer epoch, and the `LittleEndian` flag that is used inverted in practice.
- **What the observer's SER files show** (27 files, all written by FireCapture 2.x, which signs itself `LUCAM-RECORDER`, from a mono Point Grey Chameleon):
  - `LittleEndian` is 0 in every file, and the 16-bit samples are little-endian. This confirms the inverted use of the flag on real files.
  - The 16-bit file holds 12-bit data in the top bits: the low four bits are zero in every frame checked, and `PixelDepthPerPlane` is 16. So the reader cannot learn the significant bits from the header alone. It reads `PixelDepthPerPlane`, and when that is 16 it looks at the low bits of the first frames and records what it finds.
  - *Corrected when Part A was built (13 November 2026).* Reading every sample of 21 frames spread through the file shows that the low four bits are not zero everywhere: 11 samples out of 26 million are a half-step (low bits `1000`), one in each of 11 of those frames. That is most likely the camera's defect-pixel correction averaging two neighbours. The reader records 13 significant bits for this file, because the data uses 13. The samples are stored unchanged either way.
  - The same file (`2013.06.25 ISS\raw\Moon_202643.ser`) holds no lunar image. Its samples have a median of 1 and a maximum of 65 in 12-bit units, and a stretched frame is noise. It was probably a transit attempt on dark sky. It tests the 16-bit path, but it is no 16-bit lunar test case. The archive has none; one is needed before Feature-5 measures the stretch on the earthshine.
  - Every file has a full trailer, and the trailer times are UT. The header's "local" `DateTime` also holds UT in these files, so the reader takes its start time from `DateTime_UTC` and never from the local field.
  - The trailer intervals are not regular. One 18 fps file has intervals from 10 to 112 ms. These are the host's arrival times, with its jitter, and `StreamInfo` says so. Another file has intervals up to 653 ms, which is what dropped frames look like in a file with no counter.
- **Still to check.** The archive has no file from SharpCap and none from the ZWO or QHY cameras. How those store 12-bit data is checked on the first such file, before the writer's convention is fixed, and the finding goes into the project description.

### SER clip writer

Instead of writing hundreds of separate PNG files—which costs CPU time for DEFLATE compression, scatters one event over many files, and carries no standard astronomical metadata—candidate clips will be saved in the astronomical standard **SER v3 format** (`.ser`). PNG itself is lossless and supports 16-bit grayscale, so it remains acceptable for preview images.

#### Advantages:
- **Zero compression overhead:** Streams sequential raw pixel blocks directly to disk. Writing hundreds of frames takes fractions of a second on NVMe/SSD storage without stalling acquisition.
- **Native 8, 12, and 16-bit support:** Standardized by `PixelDepth` (8, 12, or 16) and `ColorID` in the SER header.
- **Per-frame 64-bit UTC timestamps:** SER v3 appends a trailer with one 64-bit UTC timestamp per frame, in 100 ns ticks since 0001-01-01 (the .NET epoch, not Windows `FILETIME`, which counts from 1601). See also the SER notes in [PROJECT_DESCRIPTION.md](PROJECT_DESCRIPTION.md) on the inverted `LittleEndian` flag and 12-bit alignment.
- **Ecosystem compatibility:** Natively supported by SER Player, PIPP, AutoStakkert!, Siril, RegiStax, and Python astropy pipelines.

#### Event folder and preview images

To allow immediate visual inspection of detections without opening an external SER player, each event directory will contain:

```text
events/
└── 20261111-170522-123Z/
    ├── event.ser               # Lossless raw SER v3 clip with trailer timestamps
    ├── event_summary.json      # Structured metadata (trigger time, onset frame, SNR, ROI, parameters)
    ├── 01_baseline.png         # Reference frame immediately prior to event onset
    ├── 02_event_peak.png       # Peak detection frame (maximum flash intensity or transit silhouette)
    └── 03_diff_annotated.png   # Differential image with ROI bounding box / trajectory annotation
```

`event.ser` is the evidence. Its frames go through the writer's own lossless conversion from Feature-7, never through the preview conversion. `event.txt` stays the metadata file in this step; moving to `event_summary.json` is the open decision on the clip metadata format in the project description, and it is taken once, for all clips. The baseline and peak images are previews, written through the preview conversion, and are not evidence. The annotated difference image needs the patch the new trigger measures, so it arrives with Feature-9.

The completion marker of Feature-7 is written after `event.ser` is closed. A SER file whose header frame count does not match its size is also recognisably partial.

### AVI reader

The observer has many lunar recordings as AVI, so AVI is a real input and not a speculative one. The headers of all 352 AVI files in the archive were read in November 2026. They decide what the reader must handle:

| Kind | Files | Becomes |
| --- | --- | --- |
| 8-bit DIB with an identity grey palette (FireCapture, mono camera) | 101, most of the lunar work since 2015 | Mono8 |
| `Y800`, 8-bit grey | 17 | Mono8 |
| 24-bit DIB (FlyCapture, FireCapture, K3CCD, the ALccd5 capture program, VirtualDub exports) | 208 | RGB888 |
| 32-bit DIB | 4 | RGB888, the fourth byte dropped |
| `YUY2`, 16 bits per pixel (webcams, 2010–2012) | 20 | Mono8 from the luma samples, marked as derived |
| Microsoft Video 1 (`CRAM`), compressed | 1 | refused |
| Not a RIFF file | 1 | refused |

- **One small RIFF reader covers all but two files.** No decoder library is needed. Windows Media Foundation is not used.
- **OpenDML.** Larger recordings continue in further `RIFF AVIX` chunks; 22 files in the archive do, with up to three chunks. The reader follows them.
- **Frame chunks.** Uncompressed frames appear under both `00db` and `00dc` (45 files use the second). The reader accepts both and checks the chunk size against the frame layout.
- **Row order.** Every DIB in the archive is bottom-up. The reader turns the rows the right way up and swaps the stored BGR order to RGB. Neither loses anything, and `StreamInfo` says both were done. For `Y800` and `YUY2` the row order is confirmed by eye on the first file of each kind.
- **An 8-bit palette that is not an identity grey ramp** is refused, because the stored bytes would not be the pixel values.
- **Grey stored as colour.** Many 24-bit files come from mono cameras and have equal red, green, and blue in every pixel. They are still stored as RGB888, as delivered. The trigger's mean of the three channels is then the grey value. Reading them as Mono8 is an optimisation, added only if playback speed needs it.
- **`YUY2` is not kept as delivered.** Only its luma is read, so a clip cut from such a file says that its pixels are derived. These are old webcam recordings. They are useful for exercising the path, not as evidence.
- **AVI has no frame times.** The frame time is counted from a start time and the frame rate, and `StreamInfo` says the times are nominal.
- **FireCapture's log, when it is there.** FireCapture writes a text file beside each recording (`Moon_180548.txt` beside `Moon_180548.avi`) with `key=value` lines. When the file exists, the reader takes the start time from `Date` and `Start(UT)`, and the camera, shutter, and gain for `StreamInfo`. Without it, the start time is unknown and the times count from zero.

### Injected blip

*Moved here from Feature-9 on 13 November 2026, with its text unchanged except where noted below. The observer wants to test with it as soon as recordings play, and Feature-9 then finds its calibration tool ready.*

A blip is a small spot added to the live frames for a chosen number of frames. It is how a recording becomes a measurement. "Inject flash" on the synthetic source is the same idea with fixed numbers. The blip works on every source.

The blip is a Gaussian added to the pixel values and clipped at the format's maximum. A real flash is a point of light spread by the optics and the seeing, and it adds to the surface under it. A hard-edged disk painted at one gray level has neither property, and a faint limit measured with it would be too optimistic.

The user sets the centre by clicking the preview, and sets the width (FWHM in pixels), the peak amplitude in gray levels of the frame's own format, and the duration in frames. The status line shows that amplitude again as a multiple of the noise at the centre, so a value of 200 ADU on the bright limb and on the earthshine is not mistaken for the same event. *(The noise at the centre is measured by the trigger of Feature-9. Until then the status line shows the amplitude in gray levels only.)*

The `Session` adds the blip before the frame is published, so the frames with the blip are what the detector sees and what the clip stores. Each such frame is marked (Evidence rule 6). `event.txt` records that the blip was injected and records its centre, width, amplitude, and duration. A clip from a blip is a test. A clip with no blip line is a candidate from the data.

Added when the blip moved:

- **The blip respects the frame's bit layout.** On a Mono16 frame whose significant bits sit at the top of the word, the amplitude is in units of those bits and is shifted into place. The unused low bits stay zero, and the frame is still a valid 12-bit frame.
- **Clicking the preview needs a mapping from widget to frame coordinates.** It is added here, and the feature lock of Feature-8 reuses it.
- **The Feature-4 detector will mostly ignore a realistic blip.** It needs about 120 pixels each rising by more than 60 gray levels, on two frames in a row. A Gaussian reaches that only at roughly 9 px FWHM at full brightness. That is the detector's limit, not the blip's, and Feature-9 removes it.

### Done when

1. The window can run the synthetic source or a chosen recording through the same capture path. A file that cannot be read is reported and does not start.
2. A test runs a SER file through a `Session` with no window and finds the expected clip folder.
3. The fast playback speed runs the detector over the file without waiting for real time.
4. A SER file written by SeleneWatch's writer is read back by its reader with the same pixels, frame count, bit depth, and timestamps, for Mono8 and for Mono16 with values above 255 and the low bits set. The header bytes are checked against the documented layout.
5. A 12-bit frame delivered in the top bits and one delivered in the low bits are both stored unchanged, each with its significant bits and alignment, and both give a visible preview.
6. A clip is written as `event.ser`, `event.txt`, and the two preview images. Playing the same recording twice gives two folders.
7. An uncompressed AVI written by the test, split into two RIFF chunks the way OpenDML does, is read back with the same pixels, for 8-bit grey and for 24-bit. A compressed AVI is refused with its FourCC. A FireCapture log written by the test supplies the start time.
8. By hand, from the observer's archive (the path is in [local environment.txt](local%20environment.txt)): one file of each kind in the table above opens and plays the right way up, among them an 8-bit FireCapture lunar AVI with its log, a multi-chunk AVI above 2 GB, a 24-bit FlyCapture AVI, the 16-bit SER, and an 8-bit SER. For each, the size, bit depth, frame count, and times agree with the capture program's log or with SER Player.
9. By hand: an `event.ser` written from one of those recordings opens in SER Player, PIPP, or Siril with the right frame count, bit depth, and times.
10. Played whole, a recording ends with "Playback finished", and a clip that was open at the end is saved.
11. A test plays a loop for several laps: the capture restarts at each lap, the frame index and time keep increasing, and the jump back to the first frame fires no candidate.
12. A Mono16 clip written to PNG and read back has the same values, above 255 and with the low bits set. This is the half of Feature-7's item 9 that waited for Mono16.
13. While a recording plays, clicking the preview sets the blip centre. Width, amplitude, and duration are editable. Injecting the blip adds it for that many frames, those frames are marked, and `event.txt` records the blip. *(Item 1 of Feature-9, moved with the blip.)*
14. A test adds a blip to a 12-bit frame stored in the top bits: the low bits stay zero, the values clip at the format's maximum, and the frames before and after the blip are unchanged.

**Which part delivers which item.** Part A: 1 and 8 for SER files, 2, 3, 5, 10, 11, and 12. Part B: 1 and 8 for AVI files, and 7. Part C: 13 and 14. Part D: 4, 6, and 9.

### Out of this step

- The new trigger. That is Feature-9.
- Display stretch, debayering for display, and a duration-based ring. Those are Feature-5.
- Cameras. Those are Feature-10.
- Continuous recording to SER. The writer built here is the one it will use, but the recording mode, its controls, and its disk-rate display come with the session record stage.
- Decoding compressed video. One file in the archive needs it.
- An event browser.

### Order

The feature is built in four parts. Each one ends with the tests passing and the app usable.

- **Part A — playback.** The source type, `Session`, `StreamInfo`, the Mono16 frame with its significant bits, the SER reader, and playback: the whole file or a loop, at real time or fast. Clips are still PNG.
- **Part B — AVI.** The AVI reader: 8-bit grey first, since that is most of the lunar archive, then 24- and 32-bit, then `Y800` and `YUY2`, and the FireCapture log.
- **Part C — the blip.** The injected blip, its controls, and the preview coordinate mapping.
- **Part D — SER clips.** The SER writer, the round-trip tests, and the new clip folder.

The synthetic source stays, and its fixed flash remains the check that the whole path still works.

### Decisions taken before building (13 November 2026)

- **The order changed.** The first plan had sources, then SER clips, then AVI, with the blip in Feature-9. The observer's best test recordings may be AVI, and the blip makes a played recording a test bench, so both come first. SER clips have to exist only before a camera is used (Feature-10), so they move to the end of this feature.
- **The playback is written once.** Whole file or loop, the speed, and the end of the file sit in one recording source, with the file reader beneath it. In Part A the source uses the SER reader directly. The reader becomes an interface in Part B, when the AVI reader is its second implementation.
- **The SER reader is tested against a file the test builds byte by byte** from the documented layout. That file does not come from SeleneWatch's writer, so a mistake made the same way in the reader and the writer (the inverted `LittleEndian` flag, the .NET epoch) is still caught. Part D adds the writer, its header-byte check, and the round trip. The observer's own FireCapture files remain the authority, checked by hand.
- **The Feature-4 detector reads one value per pixel.** Mono8 as stored, Mono16 as its top 8 significant bits, so its 60-gray-level threshold keeps its meaning, and RGB888 as the mean of the three channels. It looks at the whole frame. The centred disk it used was a property of the painted image, not of a recording, and it made detection depend on the synthetic source. Its thresholds stay as they are until Feature-9.
- **Clips name their source from Part A.** `StreamInfo` goes into `event.txt`. `candidates.txt` gets a `session_start` line at each Start that names the source and the playback, so a candidate that was not saved still says which recording it came from (Evidence rule 5).
- **The writer's file conversion gains Mono16** as a 16-bit greyscale PNG while clips are PNG. Part D replaces it with the SER frame write.
- **The directory split waits for Part D.** The project description expects `sources/` and `recording/` with this feature. Where the SER format knowledge sits is easier to decide when both the reader and the writer exist.
- **Qt Test output** that does not reach the console (carried forward from Feature-7) is fixed in Part A, since Part A touches the tests.

### Part A — built (13 November 2026)

Part A is in the program. Done-when items 2, 3, 5, 10, 11, and 12 pass as tests. Items 1 and 8 pass for SER files by hand. The observer compared the orientation in SeleneWatch with another player on 13 November 2026 and confirmed it.

**What it added**

- `FrameSource`, the one source type, with `FrameSourceListener`. `SyntheticFrameSource` and `RecordingSource` implement it.
- `SerReader`, which reads only. `RecordingSource` plays a file through it: whole or looped, at real time or fast.
- `StreamInfo`, the source's description of its stream, written at the top of `event.txt`.
- `Session`, which holds the frame path that used to be `MainWindow::onFrameArrived`. It owns the source, the capture, the writer, and the preview slot.
- `Frame` gains `Mono16`, `significantBits`, `alignment`, and `bayer`. The preview, the Feature-4 detector, and the writer's PNG conversion read them.
- The window has a source selector (synthetic or recording file), **Open…**, a speed box, and **Loop first … s**. **Inject flash** works on the synthetic source only, until the blip (Part C).

**Decisions made while building it**

- **A source is opened, then started.** `open` reads the file and works out the `StreamInfo` on the window thread, before any worker exists. `start` runs the worker. The `Session` copies the `StreamInfo` before the first frame, so the source thread only ever reads it.
- **A source reports to a listener.** `FrameSourceListener` has four calls: a frame, a discontinuity, the end, and a failure. The `Session` implements it, and the tests have a second, collecting listener. It replaces the synthetic source's frame and error callbacks.
- **The window makes a new source at each Start**, from the controls. The file and the loop are read then. The speed and the synthetic frame rate can change while it runs.
- **A late notification is ignored.** The window acts on "ended" or "failed" only when `Session::sourceFinished()` says the current run's source has finished, so a notification from an earlier run cannot stop a new one.
- **A recording's monotonic time is when the frame was played.** Its UTC time is the file's.
- **The 1 ms timer resolution** is a small class, `FineSleepResolution`, used by both sources.
- **The `session_start` line** has quoted fields, `camera`, `playback`, and `source`, with the path last. Its time is the host's clock at Start; the candidate lines after it carry the frames' own times. A `ClipWriteResult` with neither a folder nor a reason reports a `session_start` line that could not be written.
- **The Feature-4 detector throws** for a frame whose data does not match its size and format. That is a bug in a source, and the exception ends the source thread with a report.
- **CTest runs the tests with `-o -,tap`.** On Windows, Qt Test's plain text goes to the debugger when the process has no console of its own, which is how CTest may start it. TAP always reaches stdout. Run by hand from a console, the tests print plain text. This was the cause of the Feature-7 note.

**Tests**

`SeleneWatchTests` has 51 tests in ten classes. New in Part A: the SER reader (10 tests, against files built byte by byte from the documented layout), the recording source (4), the session (4), the detector on Mono16 and RGB frames (2), the preview of 12-bit data (1), and the writer (3: the Mono16 PNG round trip, the stream lines in `event.txt`, and the `session_start` line). The suite passed three runs in a row.

**By hand, 13 November 2026**

The application was driven through Windows UI Automation on the development machine.

- `2015.12.21 Moon 8 Newt\...\Moon_165104.ser`, 8-bit, FireCapture 2.4: 1296×964 Mono8, 714 frames, with a trailer. The first frame is at 15:51:04.505 UT and the file spans 38.899 s; the log says `Start(UT)=155104.516` and 38.945 s. The preview shows the Clavius region. Real time played the file in 39.3 to 39.9 s, fast in 4.1 s (about 175 fps with the detector, in a Debug build), and both ended with "Playback finished". The Feature-4 detector fired at frames 316 and 664 on every run. Both clips were written with the file, the camera, and the playback in `event.txt`. Played three times, the clips went to `…-746`, `…-746-2`, and `…-746-3`.
- The same file looped over its first 5 s at fast speed for 8 s: 92 frames per lap, about 17 laps, 1558 frames, no candidate.
- `2013.06.25 ISS\raw\Moon_202643.ser`, 16-bit: opens as 1296×964 Mono16 with 13 significant bits at the top, 1286 frames over 213.0 s, as its log says (1286 frames, 213 s). The preview is black because the file is (see the SER reader notes above).

**Seen while testing, for later**

- **Closing the window waits for the writer.** With two 180-frame PNG clips at 1296×964 queued, the Debug build took 55 s to close, and the window looked frozen. That is the Feature-7 rule: shutdown writes what is queued. SER clips (Part D) remove most of the cost. If it still matters then, the window can say what it is waiting for.
- **A killed process loses the log lines of the clip it was writing.** The clip is left partial, without its completion marker, so Evidence rule 7 holds. But its candidates are not in `candidates.txt`, because the writer logs a candidate after its clip is written or refused (Feature-7). Rule 5 asks that every candidate be on record. Writing each candidate's line when it is queued, and the clip's outcome after, would close this. That is a change to the log format, to decide with the observer.
- The status bar's message area is squeezed by the permanent labels, so a message like "Playback finished" is cut off at the left. Cosmetic.

### Part B — built (13 November 2026)

Part B is in the program. Done-when item 7 passes as tests. Items 1 and 8 pass for AVI files by hand. The observer checked the AVI files' orientation on 13 November 2026 and confirmed it.

**What it added**

- `RecordingReader`, the interface beneath the playback, now that it has two implementations: `SerReader` and `AviReader`. `RecordingSource` picks one by the file's extension and plays either the same way.
- `AviReader`, for every kind in the table above. It reads only.
- `FireCaptureLog`, the reader of FireCapture's text file beside a recording. Both readers use it.
- `StreamInfo` gains `exposure`, `gain`, `frameRate`, and `conversion`, and `event.txt` writes them.

**Decisions made while building it**

- **Frames are found through the file's index.** The archive is on a USB hard disk. Walking an AVI chunk by chunk costs one seek per frame, so opening a 2 GB file would take tens of seconds. The reader uses the OpenDML index of a file in several RIFF parts, else the AVI 1.0 `idx1`, and walks the `movi` lists only when neither is usable. An `idx1` covers only the first RIFF part, so a file of several parts without an OpenDML index is walked.
- **`idx1` offsets** count from the `movi` type field in most files and from the start of the file in some. The reader tries both against the first frame's chunk header.
- **An empty frame chunk is a frame dropped during capture.** The plan did not foresee these. The first survey with the new reader found them in 20 files, all webcam and K3CCD captures from 2010 and 2011, five of them lunar. AVI timing is by position, so skipping such a chunk would shift every later frame's time. Instead the empty chunk keeps its number: the frames after it keep their numbers and times, and the gap shows in the frame index, which is how Evidence rule 4 records a dropped frame. `RecordingReader::frameNumber` carries this; for SER it is the position. A loop counts the gaps too.
- **The UTC start from FireCapture's log.** `Date` and `Start` are local and `Start(UT)` is UT, so near midnight the local date is not the UT date. The reader takes the zone offset from the difference between `Start` and `Start(UT)` and subtracts it from the local date and time. A log without `Start(UT)` (FireCapture 2.2) gives no start, rather than a guessed zone. A log whose `Filename` names another file is ignored. Every log in the archive has `Date_format=ddMMyy`, and only that format is read.
- **FireCapture's log is read beside SER files too.** It supplies the exposure and the gain. A SER file's times still come from its trailer.
- **A frame's AVI time is its number at the header's rate**, from the log's start time or from zero.

**Tests**

`SeleneWatchTests` has 59 tests in eleven classes. New in Part B: the AVI reader (7 tests) and two recording-source tests. All of them use AVI files built byte by byte from the documented layout: one or two RIFF parts with an OpenDML index, `idx1` with relative or absolute offsets, or no index; padded and bottom-up DIB rows; BGR and BGRA; Y800 and YUY2; a colour palette and a compressed stream, both refused; FireCapture logs across midnight, without `Start(UT)`, and naming another file; and an empty chunk, which leaves gaps through all three ways of finding frames, whole and looped.

**By hand, 13 November 2026**

- **The whole archive.** The reader opened 350 of the 352 AVI files and read their first and last frames. The two it refuses are the ones the table above expects: the `CRAM` file and the file that is not RIFF. 142 files were found through their OpenDML index and 185 through `idx1`; opening took a median of 23 to 29 ms from the USB disk. Three files have no usable index. Two of them, `2011.01.16 moon\raw\dark_00017.AVI` and `dark_00024.AVI`, are dark frames whose capture stopped before writing an index, and opening them took 47 s and 12 s. Nothing is done about that now. 99 files took their start time from FireCapture's log.
- `2015.12.19 Moon C9.25\...\Moon_180548.avi`, 8-bit FireCapture with its log: 500 frames, 1296×964 Mono8, first frame at 17:05:48.333 UT. The log says 500 frames and `Start(UT)=170548.333`. Camera, shutter, and gain match the log. The preview shows Archimedes, Autolycus, and Aristillus. The app played it whole at fast speed in 5.1 s.
- `2015.10.26 Moon\raw\Moon_200059.avi`, above 2 GB in two RIFF parts: 1883 frames, as the log says. The last frame, from the second part, shows the limb cleanly.
- `2019.09.15 moon\raw\moon_2019-09-15-011146-0000.avi`, 24-bit FlyCapture: 500 frames, 1280×960, 15 fps, no log, so the times count from zero.
- `2012.05.02 moon\raw\ps3eye 5_2_2012 11_08_44 PM.avi`, 32-bit: 466 frames, colour kept.
- `2011.01.16 moon\raw\K3CCD_0005.avi`, YUY2: 754 frames of Copernicus and its rays, no striping from the colour samples, marked derived.
- `2010.08.18 jupiter\raw\video0001 10-08-18 00-22-35.avi`, Y800: 2679 frames numbered 0 to 2836, with the 158 dropped frames as gaps.
- **Still for the observer:** compare orientation once with another player (SER Player does not read AVI; VirtualDub or VLC will). The DIB rule (bottom-up unless the height is negative) is certain. The Y800 and YUY2 files follow Microsoft's rule that YUV frames are stored top-down. Their images are coherent, but a mirrored crater still looks like a crater.

**Seen while testing, for later**

- **The header rate is not the real rate.** FireCapture writes 18.000 fps into the header, but its logs record the real duration: `Moon_180548` holds 500 frames in 27.602 s, and `Moon_200059` holds 1883 frames in 103.672 s. Timed at the header rate, the last frame of the second file is 0.9 s late. The times are marked nominal, so nothing is claimed wrongly. But the log's `Start(UT)` and `End(UT)` would give the mean rate, and with it nominal times within a frame or two everywhere. That is a small change, to decide with the observer: it needs only to be settled what FireCapture's `End` marks.
- **Opening runs on the window thread.** For the two unindexed dark-frame files, the window waits 12 to 47 s at Start. Moving the open onto the worker thread, or showing that it is reading, would fix it if such files turn out to matter.

### Part C — built (13 November 2026)

Part C is in the program. Done-when items 13 and 14 are covered by automated checks. Feature-6 remains open until Part D supplies SER clips and the independent-player check.

**What it added**

- `BlipInjector`, owned by `Session`. It adds a Gaussian to the writable source frame immediately before publication. Preview, detection, ring, and writer then share that same marked, read-only frame.
- A **Test flash** group with width (FWHM in original frame pixels), peak amplitude (native ADU), duration (delivered frames), and **Inject blip**. Clicking the image selects the centre. The readout repeats the amplitude in ADU; the noise-unit readout still waits for Feature-9.
- `PreviewWidget`, which fits the image and maps clicks through the same rectangle it paints. It ignores margins, keeps the selected frame pixel through a resize, and clears the selection for a new run or image size. Its screen-only marker leaves the centre clear so it does not hide a small blip. Feature-8 can reuse the coordinate mapping.
- `BlipSettings` and `BlipMark`: every affected frame records the settings, the first injected frame's index, and its ordinal within the injection. `event.txt` says `contains_test_signal: yes`, lists each injection's full settings, and marks the individual frame lines. The settings are still available when the start of an injection is outside the clip.
- The original synthetic flash remains as **Fixed flash**. Its frames now carry a separate `synthetic_flash` mark. SER and AVI readers and the synthetic painter clear stale test marks when reusing a frame.
- `candidates.txt` adds `contains_test_signal=yes` for candidates whose clip contains injected frames or the fixed synthetic flash. A refused clip keeps that flag after its pixels have been released.

**Decisions made while building it**

- **One injection at a time.** The request slot and the busy flag are protected by a short lock. The source thread owns the active injection and does the pixel work outside the lock. A second request is refused until the current one ends. Editing controls changes the next request, not the settings already in flight.
- **The Gaussian is additive and rounded to native ADU.** For a high-aligned 12-bit frame, the rounded addition is shifted into the high bits, and saturation is at the aligned 12-bit maximum. Previously zero low bits stay zero. Low-aligned data stays low-aligned. RGB receives the same addition in each channel, with independent saturation; Bayer samples are changed in place without debayering or changing the pattern. No source file is modified.
- **There is no arbitrary spatial cutoff.** Only pixels for which the Gaussian can round to at least half an ADU are visited. A requested frame is marked even if saturation or rounding leaves its samples unchanged, so it cannot be mistaken for untreated data.
- **Duration counts delivered frames.** Index gaps do not use up frames of the injection. An injection may continue over a playback-loop boundary; the capture still resets there and no clip spans the jump. Stop cancels pending and unfinished injections, and a new run starts without one.
- **The existing detector stays unchanged.** A small realistic blip can be correctly injected without firing the Feature-4 trigger. The button's tooltip explains this. Broad, bright multi-frame blips exercise today's complete capture path; faint and single-frame sensitivity is Feature-9's work.
- **Clip logging order stays unchanged.** The known process-kill gap documented under Part A still belongs with the writer/logging follow-up. The added test flag does not change when a candidate line is written.

**Tests and verification**

- Debug and Release configure, build, and CTest runs passed: 75 test cases across the core and preview executables, excluding Qt Test's lifecycle entries. No dependency was added.
- Six injector tests cover the additive peak and half-maximum width, unchanged timing and indices, high- and low-aligned 12- and 16-bit samples, saturation, preserved Bayer pattern, RGB channel saturation and an image-edge centre, exact duration across index gaps, settings snapshots, stale marks, rejected requests, and cancellation.
- The end-to-end recording test has Mono8, high-aligned 12-bit Bayer, and RGB cases. A quiet SER recording plays through a real `Session`; a requested three-frame blip fires the existing detector. The saved PNG pixels, per-frame marks, full settings, and candidate-log test flag are checked, and the input file remains byte-for-byte unchanged. A separate stop/restart test verifies that an unfinished injection cannot leak into the next run.
- A writer test checks two injections in one clip, an injection whose first frame is outside the clip, the fixed synthetic mark, and retention of the test flag when the writer refuses a clip.
- Four widget tests cover edge pixels, margins, left/right clicks, resizing, selection lifetime, and a marker that changes neither the supplied image nor its centre pixel.
- The actual `MainWindow` was also exercised and rendered in a temporary offscreen Qt harness: Start, choose a pixel, inject one frame, resize, and Stop. The layout was inspected at 900×679 and 1280×900. Native desktop automation could not connect to its helper, so no live desktop smoke check is claimed.

### Part D — built (13 November 2026)

Feature-6 is complete. Done-when items 4 and 6 pass automated checks, and item 9 passed with the installed Siril 1.4.4 command-line reader. Full verification and measured times are in [docs/feature-6-validation.md](docs/feature-6-validation.md).

**What it added and decisions made**

- `SerWriter` streams unchanged pixels and UTC trailer times to a seekable output. It validates every frame's layout, leaves the count zero until finalization, and reports short writes and finalization failures. The `QIODevice` boundary is exercised by the full-disk tests.
- `event.ser` replaces per-frame PNG evidence. `event.txt` stays the sidecar; JSON migration is still a separate open decision. The folder also contains `01_baseline.png` and `02_event_peak.png`, both display previews. An unavailable pre-onset baseline is labelled explicitly. The current peak preview uses the trigger with the highest bright-pixel count; Feature-9 supplies a measured peak over the candidate.
- Mono16 sample words are never shifted. Low-aligned 9–15-bit data names its significant depth; high-aligned data names depth 16. Both use two-byte samples. Exact significance and alignment remain in the sidecar. Constructed examples of both 12-bit alignments were independently accepted by Siril. The absent SharpCap/ZWO/QHY samples remain a camera-adapter validation task, not a reason to guess their layouts.
- Metadata records the software revision, exact SER UTC ticks, source indices and gaps, and test marks. A test clip also carries `SeleneWatch TEST DATA` in the SER Observer field; replay conservatively marks that entire source as a test even if its sidecar is missing.
- The writer flushes a `candidate_pending` line before starting a clip write, then appends the outcome with the same UUID. Killed writes therefore retain their pending candidate. Discovery still waits for collection and queued work; RAM-only work can be lost in a process crash. This does not promise power-loss durability.
- Format readers/writers are in `recording/`, and acquisition/playback in `sources/`. A single `selenewatch_core` static library is shared by app, tests, and manual probe and has no Qt Widgets dependency. The remaining small core files stay at the root.
- `SeleneWatchProbe` provides explicit-path, manually invoked archive checks. It is excluded from CTest. Its `crash` mode is only for a dedicated disposable writer process.

**Verification**

- Debug and Release build/CTest passed: 87 cases excluding Qt lifecycle entries. Nine SER layout combinations, independent header-byte and epoch constants, exact pixel/time round trips, native low bits, all four Bayer patterns, failed writes, changed layouts, and replayed test marks are covered. Existing overlap, queue, stop/EOF, and failed-clip recovery checks remain.
- Siril opened five constructed layout clips and a six-frame sample of the observer's 16-bit SER, agreeing on size, type, depth, frame counts, UTC start, and ordered timestamps. All validation output was written outside the archive.
- A dedicated writer was killed with 67,109,042 bytes in its partial SER. Its pending record survived; the header count was zero and no completion marker existed.
- The 714-frame lunar SER produced the same candidates at frames 316 and 664. Release source processing/collection took 15,922 ms in this run, total including writer drain 15,931 ms. The residual writer wait was 9 ms. A six-frame 1296×964 Mono16 sample including previews took 78 ms to write and shut down. USB/cache effects limit comparison of total playback times.

### Follow-up — 16 November 2026: the AVI frame rate, and files without an index

Both items under Part B's "Seen while testing, for later" are settled.

**The frame rate from FireCapture's log.** The question left open was what FireCapture's `End` marks. FireCapture's SER files carry their own frame times and have the same log beside them, so they answer it. On the 24 lunar SER files with a log in `2015.12.21 Moon 8 Newt`, the last frame's own time is 38 to 57 ms before `End(UT)`, about one frame interval (54.6 ms), and the first is within 47 ms of `Start(UT)`. Spacing the frames evenly from `Start` at `Duration / Frames captured` put every frame within 80 ms of its recorded time; the mean difference per file was −20 to +16 ms. On two ISS captures whose rate varied, the same rule was off by up to 1.2 s and 5.8 s, so the times stay "nominal, not measured".

The headers are worse. FireCapture writes the rate at the start of a capture into the header, rounded to a whole number: 18 fps where the logs show 18.0 to 18.3, and also 18 fps for `2018.08.21 moon mars saturn\moon\raw\Moon_220119.avi`, whose log shows 175 frames in 47.625 s (`FPS (avg.)=3`). Timed at the header's rate, that file's last frame came 38 s early. `Moon_200059.avi`'s came 0.9 s late.

- `AviReader` uses `Frames captured / Duration` when the log gives `Duration` to the millisecond (FireCapture 2.4 and 2.5) and `Frames captured` equals the file's frame chunks, empty ones included. Otherwise it uses the header's rate, and says why when the log counts other frames. FireCapture 2.2 writes whole seconds, too coarse to time frames by.
- `frame_rate` names the source, for example `18.163 fps, the mean in FireCapture's log Moon_200059.txt (1883 frames captured in its Duration of 103.672 s); the AVI header states 18.000 fps`. `frame_time` adds that the frames are spread evenly over the log's Duration.
- An AVI frame time is rounded to the nearest clock tick instead of truncated, so frame 3 at 25 fps is at 120 ms, not one tick before.
- In the archive, 99 AVI files take their rate from the log. No log disagreed with its file's frame count.

**Files without an index.** `dark_00017.AVI` is 2.1 GB and holds 308 frames, 1.2 GB. The remaining 936 MB of its `movi` list are zeros: the capture program reserved the file and stopped early, without writing an index. The walk read every 8 bytes of zeros as an empty chunk, 117 million of them. That, not a seek per frame, was the 47 s.

- A chunk id is four printable ASCII characters. The walk stops at anything else, and `frame_index` records the bytes left unread.
- From the USB disk, `dark_00017.AVI` now opens in 2.2 s and `dark_00024.AVI` in 1.5 s, with the same 308 and 201 frames. Opening still runs on the window thread.
- All 352 archive AVI files were opened again with the changed reader: the same 350 open, each through the same index and with the same frame count as before, and every first and last frame reads. The median opening time is 26 ms.

**Tests.** Two reader tests are new: a walk that stops at reserved zero bytes and reports them, with an empty chunk before them; and a log that gives the mean rate, with the two cases where it is not used (another frame count, and whole seconds).

---

## Feature-11 — Sky watch

*Proposed on 16 November 2026, from a discussion with the observer.*

The same camera, ring, detector and clips can watch the open sky: a camera with a wide lens, left outside for a night, saving anything that happens. Fireballs and meteors, aircraft, satellites and lightning are what it is for.

The lunar design treats most of these as false positives (PROJECT_DESCRIPTION.md, Section 3), and its settings reject them on purpose. A meteor crossing the frame at an angle is too spread out for the box test. A bright one is larger than the maximum patch. A frame where much of the image brightens at once is never split into patches. Watching the sky also brings problems the Moon does not have: stars drift past a fixed camera, the ground has lights and trees, and an unattended night can fill a disk.

So SeleneWatch gets a second mode. **Moon** is the program as it is today. **Sky** changes what watching the sky needs and nothing else.

### What shapes the design

1. **Moon mode does not change.** Its settings, its detector and its clips stay exactly as they are, so lunar results and the measurements of Feature-9 still hold. Each Sky behaviour below is off in Moon mode.
2. **One pipeline.** Sky mode uses the same sources, ring, detector, writer and evidence rules. It adds settings and a few behaviours; it is not a second program.
3. **The mode is on record.** Every clip and every candidate line says which mode recorded it, with the Sky settings in force.
4. **A night outside runs unattended.** Nobody watches the window, so the program must not fill the disk or record one star all night.

### Part A — the mode and its settings

- A **Target** choice, Moon or Sky, on the Detection panel. It changes only while the stream is stopped, because both the detection and the capture settings change with it.
- Each mode keeps its own detection and capture settings. Switching never changes the other mode's values. The settings saved today become Moon's, so nothing changes for an observer who never picks Sky.
- The Guiding tab is off in Sky mode.
- `event.txt` and `candidates.txt` record `mode=moon` or `mode=sky`.

Starting values for Sky, to be checked on the first nights:

| Setting | Moon (today) | Sky |
| --- | --- | --- |
| Sensitivity K | 6 | 6 |
| Maximum patch | 400 px | 3000 px |
| Maximum box / patch | 4× | 30× |
| Allow a one-frame trigger | on | on |
| Pre-event history | 5 s | 3 s |
| Quiet tail | 3 s | 5 s |
| Maximum after trigger | 10 s | 20 s |

- **Box / patch 30×.** A 45° streak 30 px long and 3 px wide is about 90 pixels in a box of about 24 × 24, near 6×. At the same angle the ratio grows with the streak's length, so 30× passes a streak of about 180 px.
- **Quiet tail 5 s.** A fireball's flare and repeated lightning strokes stay in one clip.
- **Maximum after trigger 20 s.** At full frame (1280 × 960, 8 bits, 30 fps) a clip grows by about 37 MB a second. Its history and 20 s fit the clip's share of the default 2 GiB RAM ceiling. A longer event continues in a linked clip.

### Part B — a trigger for large brightenings

Lightning and a fireball's flare light a large part of the frame at once. Today such a frame cannot fire. When more pixels pass K than four times the maximum patch (and at least 4096), the frame is not split into patches. A smaller bright area is still larger than the maximum patch. On the Moon this is right, because seeing, haze and cloud do the same.

In Sky mode a frame also fires when the pixels at or above K are at least `kBrighteningShare` of the unmasked frame (starting value 2%). This is a new trigger kind, `brightening`, recorded with the share, the median rise in ADU, and the median rise in units of the noise. One frame is enough, because a lightning stroke can last a single frame.

- While the share stays above the limit, the frame counts as activity, so the quiet tail runs from the last bright frame. Repeated strokes inside the quiet tail stay in one clip.
- The background does not learn a brightening frame, so the flash does not raise the noise estimate for the frames after it. A brightening that lasts longer than the release limit of Part C is learned like a patch.
- Slow changes such as twilight, moonrise and thin cloud are learned by the background as they happen and do not reach K.
- A change larger than the maximum patch but smaller than the share fires nothing. That is where moving cloud usually falls. The first nights set both numbers.
- Masked pixels (Part D) are not counted.

### Part C — release slow drifters

A patch that is firing is not learned into the background. That is what keeps a long event on the Moon from fading into it. On a fixed camera the stars move. A bright star or planet can fire on its leading edge and then keep firing as it drifts, and the clips would continue until it leaves the frame.

In Sky mode, a patch that has kept firing for longer than `kSkyReleaseSeconds` (starting value 20 s) is no longer protected, and its pixels are learned with the normal time constant. An aircraft or a satellite crosses each pixel faster than the background learns, so it keeps firing after the release. A star drifts slowly enough to fade into the background, and its clip ends one quiet tail later. The clip records the release and its time.

Part C is needed only for a camera that does not track. On a tracking mount the stars stay still (see the open decisions).

### Part D — a detection mask

The ground, trees, buildings, street lights and passing cars do not belong to the sky. The observer drags rectangles on the preview to exclude them, and the masked area is shaded on the preview.

- Masked pixels are not tested and do not count towards a patch or a brightening.
- They are still recorded in the SER file unchanged (Evidence rule 1).
- The mask belongs to the Sky settings, and each clip lists its rectangles.
- Rectangles come first. A polygon follows only if a horizon needs it.

### Part E — a night unattended

- **Disk reserve.** Before a clip is written, the writer checks the free space on the output drive. Below `kDiskReserveBytes` (starting value 10 GiB, editable) the clip is not written. Its candidates are still logged, with `not_saved=disk reserve` (Evidence rule 5). The window says that saving has stopped and how much space is left. Today the program has no such check: a full disk shows only as failed writes, and a full system drive harms the rest of the computer.
- **Linked clips without repeated history.** Today a clip that continues a long event starts with the frames then in the ring, so it repeats up to a whole pre-event history from the clip before. An aircraft in view for two minutes makes several linked clips, and the repeats add up. In Sky mode a continuing clip starts at the frame after the last frame of the clip before, and its metadata names that clip.
- **The whole path in one picture.** The previews written today show one moment: the baseline, the peak frame, and its difference. A meteor in the peak frame is a short segment of its path. Feature-12's overview draws everything that changed during the clip on one frame, so a meteor, an aircraft or a satellite shows as its whole path. Sky mode adds nothing of its own here; it relies on that overview.

### Evidence

Sky mode changes no pixel and writes evidence the same way, so the evidence rules stand. Each clip records the mode, the mask, the release limit, the brightening share, and any release or brightening (rule 8). A clip refused for the disk reserve still has its candidates logged (rule 5).

### Done when

1. A test switches modes: each keeps its own settings, Moon's are the ones saved before this feature, and clips and candidate lines name the mode.
2. A test moves a 3-pixel-wide streak at 45° across a synthetic sky at 20 px per frame. Sky with its starting values records it as one clip from entry to exit. Moon with its starting values does not fire; that is the documented difference, not a fault.
3. A test brightens 40% of the frame for one frame, three times, 0.3 s apart. Sky records one clip with three brightening triggers, and the noise estimate after the last stroke is within 10% of the one before the first. Moon records nothing. A brightness ramp over ten minutes fires nothing in either mode.
4. A test drifts a bright point at 0.2 px per second, as a fixed camera sees a star. Once it fires, it is released after the limit, and its clip ends one quiet tail later. A point moving 5 px per frame keeps firing past the limit until it leaves the frame.
5. A test flashes inside and outside a masked rectangle. Only the outside flash fires, and the SER frames hold the masked pixels unchanged.
6. A test sets the free space below the reserve, through a seam in place of the drive. The clip is not written, its candidates are logged with `not_saved=disk reserve`, and the window says that saving stopped.
7. A test keeps an event firing for 50 s with a 20 s maximum. The linked clips' frame indices are contiguous and do not overlap, and each names the clip before.
8. A test moves a point across a synthetic sky in Sky mode: the clip's overview (Feature-12) shows a line along its whole path, with the trigger marked.
9. By hand, a night outside with the ASI120MM Mini and a wide lens: the clips by kind, the disk used per hour, whether a star or planet stayed firing, and whether the starting values hold.

### Out of this step

- Starting and stopping at dusk and dawn.
- Changing exposure and gain as the sky brightens and darkens.
- Sorting clips by kind (meteor, aircraft, satellite, lightning) from speed, duration and blinking.
- Satellite predictions, astrometric calibration of the lens, meteor trajectories, and triangulation with other stations. The UTC frame times already recorded are what those need.
- Polygon masks.

### Open decisions

- **Fixed camera or on the mount.** On the tracking mount the stars stay still and Part C can wait. A fixed camera needs it from the start.
- **Camera and lens.** The starting values in Part A assume the ASI120MM Mini with a wide lens. Another lens changes how far a meteor moves per frame and how fast the stars drift.
- **Disk reserve in Moon mode.** Proposed: yes. It changes nothing until the disk is nearly full.
- **Repeated history in Moon mode.** Moon's linked clips repeat the history on purpose, so each clip stands on its own. Sky stops this. Whether Moon follows is the observer's choice.
- **Release in Moon mode.** Not proposed. The camera follows the Moon, and a lunar event does not last 20 s.

### Order

Part A comes first, and the others build on it. Part E's disk reserve has no dependency and can be built before the rest, for both modes. Parts B, C and D are independent of each other. Feature-12 is built before this feature, so the first sky clips already have overviews.

### Implementation — 16 November 2026

Built. Done-when items 1 to 8 pass; item 9, a night outside, is open. The open decisions were taken as proposed: Part C is built (it costs nothing on a tracking mount), the disk reserve applies to both modes, the Moon keeps repeating the history in linked clips, and the release limit is off on the Moon.

**Where it lives.**

- `Target` (Moon, Sky) and the disk reserve are capture settings, since both change only at Start; `CaptureSettings{}` has no reserve, and the window's default is 10 GiB. The large-brightening share, the release limit and the mask are detection settings, so every trigger records the values in force. They are zero or empty on the Moon, which is what makes Moon mode the detector as it was. The mask is a fixed array of up to 16 rectangles, because every measurement carries a copy of its settings. `target_defaults.h` holds each target's starting values.
- `FlashDetector` builds the mask as pixels when it or the frame size changes. Masked pixels are left out of the threshold, the peak, the patches and the noise-floor grid. A large brightening is a new `ChangeKind`, `LargeRise`; while it lasts every pixel is held from learning. A patch, or a brightening, that reaches the release limit is no longer protected, and the frame reports it as newly released.
- `EventCapture` records each release in the clip. In Sky mode a clip that continues a long event starts with the next frame. In both modes it records the first trigger time of the clip before, which `event.txt` prints as `continues_clip:` with that clip's folder name.
- `EventWriter` checks the free space before each clip, through a replaceable query (`setFreeSpace`) that tests use. Below the reserve the result is `not_saved=disk reserve` with the free bytes, and the window says saving has stopped. `event.txt` gets `mode:`, `disk_reserve_bytes:`, the releases, and the Sky settings on each trigger line when they are on (`brightening_share=`, `release_seconds=`, `mask=`). A brightening is `kind=brightening` with its `share=` and `median_difference_adu=`. Every `candidates.txt` line gets `mode=`.
- The window keeps each target's settings in its own `QSettings` group. The Moon keeps the keys used before (`detection/…`, `capture/…`); the sky's are under `sky/`. The Detection panel's choice box only asks for another target: the window saves the old target's settings first, then loads the new ones. Otherwise a switch from Sky to Moon would have saved the Sky settings with their Sky parts already emptied. The Sky controls and the mask buttons show only in Sky mode; the preview hatches the mask, and a drag adds a rectangle while **Draw mask** is on. In Sky mode the guiding panel is disabled, its tab reads "Guiding (Moon only)", and a drag never requests a lock.
- The overview (Feature-12) leaves the mask out of its measurement and hatches it, does not mark a large brightening (it covers much of the frame), and names the mode in its caption.

**Changes from the proposal.**

- The **median rise** recorded with a brightening is the frame's median difference from the background, the same number the noise floor removes.
- The **track image** of Part E became Feature-12's overview, which shows the whole path in every mode.
- A linked clip names the clip before by that clip's first trigger time, which is its folder name unless the name was taken.

**Tests.** A new suite, `sky` (8 tests), and one window test:

- **Streak (items 2 and 8):** a 3-pixel-wide streak at 45°, 20 px a frame: one Sky clip from entry to exit, nothing on the Moon, and an overview whose path covers the whole diagonal.
- **Lightning (item 3):** three strokes over 40% of the frame, 0.3 s apart: one Sky clip with three `brightening` triggers, the struck area's noise unchanged afterwards, and the Sky settings and `mode=sky` in the records.
- **Twilight (item 3):** a ramp from 10 to 200 ADU over ten minutes fires nothing in either mode.
- **Drifting star (item 4):** released at the limit, and its clip ends one quiet tail later. A moving light keeps firing past the limit until it leaves the frame. Both use a 3 s limit to keep the test short.
- **Mask (item 5):** a flash on the masked ground does not fire, one in the sky does, and the SER frame holds the masked pixels byte for byte.
- **Disk reserve (item 6):** the clip is refused and logged with `not_saved=disk reserve`, and written when there is room.
- **Linked clips (item 7):** in Sky mode they are contiguous and do not overlap; on the Moon they repeat the history. Each names the clip before.
- **Window (item 1):** each target keeps its own settings and defaults, the Moon's under the old keys, the mask saved and restored, and guiding off in Sky mode.

All 14 suites pass in Debug and Release. By hand, the Release window in Sky mode showed the Sky controls, the hatched mask on the preview, the Sky capture defaults with the 10 GiB reserve, and the "Guiding (Moon only)" tab.

**A finding about the Moon, unchanged by this feature.** In the lightning test the Moon, which has no brightening trigger, recorded 18 candidates on the third stroke. Each stroke is learned on the Moon, so the struck area's noise estimate rises. By the third stroke the area is only just above K, and it breaks into small patches that pass the size test. Thin cloud clearing from the Moon could do the same. The Moon's behaviour was left as it was; whether it needs a rule is a question for the earthshine measurements of Feature-9.

### Field acceptance — 18 November 2026

Verified by the observer watching the sky overnight with a fixed **ZWO ASI120MM Mini** (`K 13.9`, `patch 20 to 30761 px`, rooftop polygon horizon mask), successfully capturing planes, meteors/single-frame streaks (`2026-11-18 01:02:56 UTC`), cosmic rays, and flashes (`2026-11-17 23:56:58 UTC`); moved from `features.md` to `implemented features.md`.

---

## Feature-15 — Sky extras

*Proposed on 16 November 2026, from a discussion with the observer. Out-of-step items of Feature-11.*

A sky camera is meant to run unattended for whole nights. Four things stand in the way: someone has to start it at dusk and stop it at dawn; the exposure set at dusk is wrong an hour later; a night leaves many clips to sort; and a horizon of trees and roofs is not a set of rectangles.

### Part A — from dusk to dawn

- In Sky mode, with a site set (Feature-14), **Watch from dusk to dawn** with a Sun altitude (starting value −10°). Every 30 s the window computes the Sun's altitude from the site and the UTC time, by the NOAA formulas (within a few hundredths of a degree). When it is below the limit it starts the stream if stopped and starts Monitoring; when it rises above, it stops Monitoring and the stream. It acts only on what it started itself, and the panel shows the next change.

### Part B — exposure that follows the sky

- In Sky mode with a camera, **Follow the sky's brightness** keeps the sky's median, outside the mask, between bounds (starting 8% to 30% of the full scale, aiming at 15%). It is measured every 5 s from the latest frame.
- After 60 s outside the bounds: Monitoring stops (the clip in hand is written), the exposure changes by the ratio needed (at most a factor of two) within the observer's minimum and maximum; when the exposure is at a limit, the gain moves by a set step instead. Monitoring then starts again, with the fresh boundary a camera needs. At most one change every 2 minutes.
- Each change is logged in `candidates.txt` as an `exposure_change` line with the old and new values and the measured level, and shown in the window.

### Part C — a suggested kind for each clip

- The overview names a kind from its measurements, with the reasons: **flash** (in place, at most 0.2 s), **meteor** (a straight, fast, short rise), **satellite** (steady, straight and slow, without blinking, for seconds), **aircraft** (moving with blinking or several lights), **dark transit** (a moving fall), **lightning** (a large brightening), **seeing** (many triggers scattered over the frame), or **unclear**. Speeds are in degrees per second when the image scale is known (Feature-14), otherwise in frame widths per second.
- It appears in the caption, in `event.txt` as `suggested_kind:` and on the `candidates.txt` outcome line. It is a suggestion for review, not a decision (Evidence rule 7).

### Part D — polygon masks

- A mask shape is a polygon. With **Draw mask** on, clicks on the preview place corners and a double-click closes the shape; a drag still makes a rectangle. Up to 16 shapes of up to 32 corners. Saved, recorded and hatched as before. The detector and the overview fill them as pixels.

### Done when

1. A test computes the Sun's altitude for known places and times: within 0.1° of the NOAA calculator. A test steps the schedule through a night: the stream and Monitoring start once below the limit and stop once above, and nothing happens when the schedule is off or no site is set.
2. A test of the exposure rule: a dark sky raises the exposure, then the gain at the maximum exposure; a bright one lowers them; nothing changes within the bounds, before 60 s, or within 2 minutes of a change. A window test with a constructed camera shows Monitoring stopping, the exposure applied, Monitoring restarting, and the `exposure_change` line.
3. Tests of the kinds on constructed clips: a one-frame flash, a fast streak, a steady slow point, a blinking slow point, a dark disk, a lightning stroke, scattered seeing.
4. A test draws a triangle mask: a flash inside it does not fire and one outside does; the mask is saved, recorded and restored.
5. By hand: a night outside, started and stopped by the schedule, with the exposure following the sky.

### Out of this step

- Sorting by kind beyond the suggestion: no clip is moved, hidden or deleted by its kind.
- Moonrise and moonset for the Moon target.

### Implementation — 17 November 2026

Built. Done-when items 1 to 4 pass; item 5, a night outside, is open.

**Where it lives.**

- **Part A.** `sky_schedule`: the Sun's geometric altitude by the NOAA formulas; the next crossing of a given altitude, found in five-minute steps and halved to the second; and the decision, start, stop or nothing, as a plain function. The Detection panel's Sky group has **Watch from dusk to dawn** and **Sun below**. The window checks every 30 s and on any change, using the site saved in **Site and instrument**. With no position it says so and does nothing. It shows the Sun's altitude and the next start or stop. It starts once a night, so an observer's **Stop** in the night holds until the next dusk. The same holds when a camera fails: restarting after a failure is left for a later step. The window keeps what the schedule started and still owns: the stream, or only Monitoring when the observer's stream was already running. The observer's **Stop**, or Monitoring turned off, ends that ownership. At dawn it ends only what it owns.
- **Part B.** `sky_exposure`: the sky's level (the median of a bounded grid of samples outside the mask, as a share of full scale) and the rule as a plain function with its memory. The window measures every 5 s from the latest frame while a camera runs. It changes the requested exposure and gain in the camera's settings form, which gained `controlValue`, `controlRange` and `setControlValue`. While Monitoring it then starts Monitoring again, which reopens the camera with the new settings and reads them back. In Preview it applies them live. Each change goes into `candidates.txt` as an `exposure_change` line, through the session to the clip writer.
- **Part C.** The overview computes the kind from the run of activity it already measures: its sign, whether it moved (three linked frames or more), its speed, its straightness (every centre within the larger of 3 px and 5% of the path from the line between the first and last), and blinking (at least two separate jumps to 2.5 times the run's median strength, over 1.5 s or more). A large brightening in the clip makes it lightning, and eight or more triggers spread over a quarter of the frame make it seeing. The writer records `suggested_kind:` in `event.txt` and `suggested_kind=` before the outcome on the clip's `candidates.txt` line (spaces become underscores there). The kind and the reason end the overview's caption.
- **Part D.** `detection_mask`: a mask of up to 16 polygons of up to 32 corners, shared rather than copied, since every measurement carries a copy of its settings. A pixel is masked when its centre is inside (even-odd rule), so a rectangle masks exactly its pixels as before. It is filled by the detector, the overview and the sky level alike. It is saved as corners `x,y` separated by spaces and shapes separated by `;`, and a rectangle saved as `x,y,w,h` before this feature still reads. In `event.txt` the spaces become underscores, since a trigger line separates its fields by spaces. On the preview, clicks with **Draw mask** on place corners, joined by a dashed line, and a double-click closes the shape; a drag still makes a rectangle.

**Part C on an archive recording.** `2018.07.27-28 moon eclipse iss/iss/raw/Moon_223619.avi` (1296 × 964, about 18 fps, filed with the observer's ISS recordings) was run through the probe in 300-frame windows at K 12. A bright blob about 100 px across appears in single frames, about six frames (0.33 s) apart, along a straight line, in every window up to frame 2100. Each appearance is a run of its own, so the suggestion is "flash", or "unclear" where two blobs touch. A light that shows in single frames along a line would need runs linked across gaps. That waits until the observer says what the recording shows.

**A change to the overview found by the tests.** The overview's background model learned a changed pixel like any other. A slow light, crossing at half a pixel a frame, raised its own noise within two frames, and only its leading edge stayed at K, so it showed as a one-frame flash. The overview now holds a changed pixel from learning, as the detector holds a firing patch. Every earlier overview test passes unchanged.

**Tests.** A new suite, `sky_extras` (6 tests):

- **The Sun (item 1):** NREL's Golden, Colorado example within 0.1°, the June solstice noon in Athens within 0.1°, a winter midnight far below, the next dusk at −10° found to the second, and no crossing in polar night.
- **The schedule's decision (item 1).**
- **The exposure rule (item 2):** nothing within the bounds, before 60 s outside, or within 2 minutes of a change; exposure first and then gain when dark, gain first and then exposure when bright; nothing at every limit.
- **The sky level** leaves the mask out.
- **Kinds (item 3):** constructed clips give flash, meteor, satellite, aircraft, dark transit, lightning and seeing.
- **The polygon mask (item 4):** filled exactly, saved and read back (old rectangles too), and a flash under a triangle does not fire while one above it does.

Window tests:
- **The schedule:** off does nothing; with no position the panel says why; local midnight starts the stream and Monitoring; the observer's Stop in the night holds; the next night starts again and local noon stops it; on a stream the observer started, the night adds Monitoring and the day ends only that. The site is placed where it is midnight or noon now, so the test runs at any hour.
- **The exposure follower with the simulated camera:** its sky at 42% of full scale halves the exposure after a minute outside, Monitoring starts again, and the change is logged.
- **A mask shape:** clicked corners closed by the double-click; two corners are refused; the shape is saved.

All 17 suites pass.

### Field acceptance — 18 November 2026

Verified by the observer watching the sky overnight with a fixed **ZWO ASI120MM Mini** (`K 13.9`, `patch 20 to 30761 px`, rooftop polygon horizon mask), successfully capturing planes, meteors/single-frame streaks (`2026-11-18 01:02:56 UTC`), cosmic rays, and flashes (`2026-11-17 23:56:58 UTC`); moved from `features.md` to `implemented features.md`.

---

## Feature-19 — Event clip animated GIF preview

*Proposed and implemented on 18 November 2026, from a discussion with the observer.*

Every event clip in both **The Moon** (`events/moon/<UTC>/`) and **The sky** (`events/sky/<UTC>/`) modes already writes lossless `event.ser` evidence plus static PNG previews (`00_overview.png`, `01_baseline.png`, `02_event_peak.png`, `03_diff_annotated.png`). A compact animated GIF beside them lets the observer inspect whether a candidate blinked, flashed on one frame, or moved across the field before opening the full SER file.

### Design and constraints

1. **Both lunar and sky event clips:** `EventWriter::writeClip` generates `04_event_preview.gif` automatically for every saved event clip across `Target::Moon` and `Target::Sky` (flashes, dark transits, meteors, lightning, aircraft, satellites, and manual `Save now`).
2. **Peak-centred frame selection capped at 10 frames:**
   - Uses `ClipOverview`'s active run positions (`firstActivePosition`, `mainPosition`, `lastActivePosition`)—or falls back to the detector peak / trigger frame when no active run was measured—to span `[firstActive - 2 .. lastActive + 2]` clamped to the clip bounds.
   - Events whose `[first - 2 .. last + 2]` window is at most 10 frames (such as a 1-frame impact flash: `peak - 2, peak - 1, peak, peak + 1, peak + 2` = 5 frames) include every consecutive frame verbatim.
   - Longer events (`> 10` frames) are uniformly sampled to strictly **10 frames maximum**, pinning the pre-event boundary, peak frame, and post-event boundary.
3. **Downscaling and file-size ceiling:**
   - Large frames are downscaled immediately to fit within `512 px` long edge (`even × even` dimensions), preserving small frames un-upscaled.
   - Frames are rendered with one locked `AutoStretchCurve` (`computeAutoStretchCurve` anchored on the quiet pre/post reference frame, `renderAutoStretchedFrame`) so faint earthshine or night sky detail stays visible without frame-to-frame auto-exposure pumping.
   - `encodeEventPreviewGif(...)` encodes at `4 fps` via LGPL FFmpeg (`palettegen=max_colors=...:stats_mode=full` + Bayer dithering) and automatically steps down resolution/palette tiers if needed so `04_event_preview.gif` stays at or below **512 KiB** (524,288 bytes).
4. **Evidence safety:**
   - Like `00_overview.png`, `04_event_preview.gif` is explicitly a display preview (`preview_gif: 04_event_preview.gif ...; display only, not evidence` in `event.txt`). `event.ser` holds the native unaltered evidence pixels, and any `MemoryLimitError` or FFmpeg failure leaves the clip valid with `preview_gif: not written: ...` and `complete: yes`.

### Implementation and tests

- **Files:** [preview_image.h](preview_image.h), [preview_image.cpp](preview_image.cpp), [recording/clip_overview.h](recording/clip_overview.h), [recording/clip_overview.cpp](recording/clip_overview.cpp), [timelapse/video_exporter.h](timelapse/video_exporter.h), [timelapse/video_exporter.cpp](timelapse/video_exporter.cpp), [recording/event_writer.h](recording/event_writer.h), [recording/event_writer.cpp](recording/event_writer.cpp).
- **Tests:** `overview` (`gifFrameSelectionRespectsPaddingAndCapsAtTen`, `theWriterSavesTheOverviewBesideTheEvidence`, `largeEventClipProducesDownscaledBoundedAnimatedGif`, `aRefusedOverviewLeavesACompleteClip`), `sky` (`lightningIsOneClipOfLargeBrighteningsOnlyInSkyMode`), and `darkening` (`theCrossingSavesAsDarkening`).

## Feature-20 — GitHub release notification

**Status:** Implemented and verified on 20 November 2026.

### Request and reference behavior

The maintainer requested the same release notification used by SpacePixels: when a new GitHub release is published, an older application shows a notice at the top right of its GUI. The SpacePixels implementation was read in `ApplicationWindow.java`: it checks the public latest-release API once at startup, compares the release tag with the running version, and displays a clickable notice opening GitHub. Its check runs in the background and errors remain quiet.

### Specification

- Check `https://api.github.com/repos/ppissias/SeleneWatch/releases/latest` once per normal application launch, starting one second after the window is shown.
- Make the request asynchronously. It must not block startup, the GUI event loop, acquisition, detection, recording, guiding, or time-lapse processing.
- Compare the published tag with the compiled `SELENEWATCH_RELEASE` from CMake. Accept `vYYYY.MM-NN`, `VYYYY.MM-NN`, and `YYYY.MM-NN`, comparing the numeric year, month, and monthly release number. Leading-zero spelling differences do not make a version newer.
- Ignore equal/older versions, invalid tags or local versions, suffixes such as beta/dirty, draft/prerelease responses, and missing/malformed metadata. Month must be 1–12 and the release number must be positive.
- Hide the notice until a newer stable release is found. Then display **New version <tag> available** in a clickable button at the right corner of the menu bar.
- Clicking opens the fixed `https://github.com/ppissias/SeleneWatch/releases` page in the user's browser. It does not install software or download an asset automatically.
- Stay silent on offline/DNS/TLS failures, HTTP failures including GitHub rate limits, and a repository without a published release. There are no modal dialogs or retries during that launch.
- Bound the entire request with a four-second deadline and the buffered response with a 1 MiB limit. Keep HTTPS certificate verification enabled and redirects restricted to the API origin.
- Use the public API without credentials or observing/session data. The request identifies the application and release in its User-Agent.
- Skip the startup request for isolated package/GUI launches using `SELENEWATCH_SETTINGS_NAME`.
- Preserve the BSD-2-Clause application license and document/deploy the Qt dependency required for HTTPS.

### Design and rationale

- `ReleaseChecker` owns the request behavior and version comparison. It belongs to the UI library and has no Session or frame-path dependency. The processing core does not acquire a Qt Network dependency.
- Qt Network supplies asynchronous HTTP and normal certificate handling. This avoids a custom HTTP stack or an application-owned worker thread with shutdown/timeout coordination.
- The checker creates its own QObject-owned network manager by default. Tests can supply a `QNetworkAccessManager` subclass with deterministic replies; this is an actively used test seam, not a new generic transport interface.
- `MainWindow` owns the checker and the existing menu bar owns the notice widget. The checker's newer-release signal changes only the notice. The button uses the current Qt highlight/text palette so it follows the system theme.
- The comparison follows SeleneWatch's established date-based release identity rather than lexicographic string order or arbitrary digit extraction. Unknown formats are ignored rather than guessed. The fixed releases-page destination avoids depending on an API-provided browser URL.
- The behavior intentionally matches SpacePixels' startup check. It does not poll throughout a long observing session or implement a self-updater.
- Release publishers must increment `SELENEWATCH_RELEASE`, tag the release commit with `vYYYY.MM-NN`, and publish a stable GitHub Release marked latest. Pushing a tag without publishing a release does not create an announcement.

### Packaging and licensing

- Qt 6.12.0 Network is dynamically linked under LGPLv3. The Windows package includes `Qt6Network.dll` and `tls/qschannelbackend.dll` alongside the existing Qt libraries.
- Windows Schannel provides TLS without adding OpenSSL binaries. Unused Qt Svg, OpenSSL/certificate-only TLS backends, and network-information plugins remain excluded.
- The package checker requires the new network DLL and Schannel plugin and rejects unused backends, checks imported DLLs, and launches the packaged program with only its own files and Windows on PATH.
- Qt Network's libpsl (BSD-3-Clause) and Public Suffix List (MPL-2.0) attributions/license texts are included by the extended Qt notice generator. THIRD_PARTY_LICENSES.md records the versions, sources, and obligations. The project LICENSE is unchanged.
- README.md, MANUAL.md, and DEVELOPER.md document the notice, release publishing rules, tests, and package changes.

### Acceptance and validation

- [x] Release build succeeds with the new UI-only dependency.
- [x] All 22 CTest suites pass, including `release_check`.
- [x] Deterministic release tests cover newer/equal/older releases, numeric ordering and year/month rollovers, optional v/V, padding equality, malformed tags/JSON/flags, drafts/prereleases, no-release/forbidden/rate-limit/server/DNS/TLS failures, a silent pending request, oversized responses, and one-request-only behavior. No test contacts GitHub.
- [x] The timeout test confirms the Qt event loop remains responsive while a request is pending, then the overall deadline aborts it without a notice.
- [x] The offscreen UI test verifies that the button starts hidden, occupies the top-right menu corner, displays the supplied tag, opens the correct releases page through an intercepted URL handler, and leaves a running synthetic Preview acquiring frames. The UI suite was rerun after adding the live-frame assertion and passed.
- [x] Notice screenshots are saved in `out/qa-update/new-release.png` and `new-release-narrow.png` for inspection. Resizing respects the application's existing minimum width; the notice stays within the menu bar.
- [x] `Release-packages` produces ZIP and MSI packages. The ZIP file/content/DLL-dependency/isolated-launch checks pass with Qt Network and Schannel included.
- [x] The existing real Windows GUI E2E passes all four workflows: synthetic Moon bright/dark clips, synthetic Sky meteor/lightning clips, time-lapse with Re-sharpen/video rebuild, and real lunar AVI capture/time-lapse. Screenshots are in `out/gui-e2e/`.

### Verification limits and review notes

The newer-release branch is exercised with controlled API replies and a supplied version signal, without creating or publishing a GitHub release. A future public release is not fabricated to test the notice. The production path uses the documented public GitHub latest-release endpoint and Qt's HTTPS implementation. Isolated package and GUI E2E runs intentionally skip the live startup request.

No acquisition, detector, evidence format, raw-pixel handling, or observing configuration is changed. Generated packages are local validation artifacts; source changes remain available for maintainer review and a later commit/release.

## Feature-21 — Lunar and planetary time-lapse wording

**Date:** 20 November 2026. **Status:** Implemented.

### Request

Use **lunar and planetary time-lapses** throughout the application and website, replacing the former processing jargon everywhere. Allow a more evocative description of time-lapses, centered on planetary motion, animations, and shadows moving across the lunar surface.

### Specification and decisions

- Keep **Time-lapse** as the short control name and **lunar and planetary time-lapses** as the full feature name.
- Use **Watch planets turn and lunar shadows unfold** in the introductory time-lapse copy, without claiming unique observing capabilities or changing the scientific scope.
- Update the application startup tip, README, manual, camera settings guide, Feature-18 specification, developer terminology guidance, and the time-lapse session's header comment.
- Describe frame selection and stacking directly in technical instructions. Preserve exposure guidance, frame limits, evidence rules, operating states, and validation details.
- Apply the corresponding terminology, animation description, and factual homepage introduction to the separate SeleneWatchWeb project (Feature-Web-2).
- Preserve existing completed feature sections without rewriting their history. No occurrence of the retired term was present in those sections.

### Validation

- Release build and all 22 CTest suites pass, including the existing UI and time-lapse suites.
- ZIP/MSI packages rebuilt with the revised application tip and packaged documentation; package file, DLL dependency, and isolated launch checks pass.
- Repository-wide searches find no retired terminology in maintained application sources, documentation, or feature specifications.
- Website TypeScript/production build and rendered-page, navigation/ARIA, asset integrity, and production HTTP checks pass.
- Browser review of the revised website wording was stopped because the computer-use tool could not identify Chrome's current URL confidently. No new visual verification is claimed for this copy revision.

This is a wording change. Capture, frame selection, stacking, scientific evidence, and saved observing results are unaffected.

---

## Feature-9 — A measured trigger

> **14 November 2026: implementation complete; acceptance item 7 partly open.** The controls, detector, overlays, evidence, and automated/window checks are built. Recording measurements below cover mare, terminator, bright limb, crater rim, and RGB terrain. Earthshine was not identified in the survey, and the bright-limb comparison is saturation-limited. The full feature remains here until that observing calibration is completed; its proposal and review history are preserved below.

The detector today fires when two frames rise by more than 60 gray levels across 120 pixels of the synthetic disk. Those numbers match the painted test image. They do not match a recording or a camera: the Moon is not centred, the noise depends on gain and sky, and a published lunar impact flash is often one frame. The trigger has to be set from the frames being watched, and the same trigger has to run on the synthetic source, on a recording, and on a camera.

This is the step where the design is most likely to be wrong, because it is the first one judged by real lunar data. It comes before any camera work for that reason. Feature-6 supplies the recordings.

### Injected blip

The blip moved to Feature-6, Part C, on 13 November 2026. Its full description is in [implemented features.md](implemented%20features.md). The observer can test with it as soon as recordings play, and this feature finds its calibration tool ready.

What this feature adds to it: the status line shows the blip's amplitude as a multiple of the noise at its centre, once the trigger below measures that noise.

### The trigger

The trigger is four numbers, applied to the difference against a held reference. They are editable while the stream runs, and the values that fired are copied onto the clip.

- **Reference.** A running mean per pixel over the recent quiet frames, with a time constant of about two seconds (a named constant). It stays frozen while a candidate is open, so a bright frame is not compared with the previous bright frame.
- **Noise.** A running variance per pixel, kept beside the mean and frozen with it. Noise on the Moon is not one number. Photon noise and seeing make the sunlit limb and every sharp edge far noisier than the earthshine, and the earthshine is where impact flashes are found. One scale for the whole frame would either fire on the bright part or be deaf on the dark part. The per-pixel value has a floor: a robust scale of the whole difference, estimated from a subsampled grid so the frame is not sorted. The floor keeps a saturated or clipped pixel, whose own variance is zero, from firing on nothing. The floor updates every frame and is the "noise" number shown live.
- **Sigma.** A pixel counts when its rise exceeds K times its own noise. K is the sensitivity. The starting value is 6.
- **Size.** The counting pixels must form a compact patch: the count lies between a minimum and a maximum, and their bounding box is not much larger than the count. The minimum rejects a hot pixel. The maximum and the box reject a cloud, a bump of the telescope, or scattered noise. Starting values: minimum 8 pixels, maximum 400, box area at most 4 times the count.
- **Persistence.** One frame fires when its peak is at least K times the noise and the patch passes the size test. Two consecutive frames fire at the same K. The one-frame path is on by default, because a missed one-frame flash is not recoverable. If a recording shows that one-frame candidates are mostly noise, the user turns that path off and only the two-frame rule remains.

Hot pixels need no list of their own at first. A steady hot pixel does not rise. One that flickers has a large variance of its own, and the minimum size rejects a single pixel in any case. A learned list (a position that exceeds K on more than a third of the frames in a few seconds is ignored afterwards) is added only if a recording shows hot pixels that still fire.

The mean and the variance are two float buffers the size of the frame, updated in the same pass that tests the pixels. The cost is measured on the largest frame in use before the camera stage; the overload policy in the project description applies if it does not keep pace.

Every frame the detection panel (below) shows the noise floor, the peak in units of its own noise, the patch size, and whether the frame passed. That is the sensitivity meter. There is no separate filter stack. *(The first draft put this meter in a status-bar line. The panel replaced it on 13 November 2026.)*

### The detection panel

*Added on 13 November 2026, from a discussion with the observer.* Setting a trigger from numbers in a status line is hard. The observer needs to see, while the image plays, how close the ordinary frames come to firing. The panel is where the trigger is set and watched.

```
Detection ───────────────────────────────────────────────────
 Sensitivity K  [·····│·······▲·····┃········]  6.0σ
                     now 3.1σ   ▲ highest in last 10 s: 4.7σ
 Min size       [··▲┃························]  8 px   now 3 px
 Max size       [·▲··························┃]  400 px
 One-frame trigger [x]
 Peak σ, last 10 s:  ▁▂▁▃▂▁▅▂▁▁▂▃▁▁▂ ┄┄┄ K
 Noise floor 2.3 ADU   peak at (812, 433)   frame: quiet
 Overlay:  ( ) none   (•) σ map   ( ) noise map
```

- **A slider per setting, with the live value on it.** The slider for K carries the frame's peak in units of its own noise; the size sliders carry the current patch size. A value read at 30 frames per second flickers too fast to judge, so each slider also holds the highest value of the last few seconds. The distance between that mark and the setting answers "how close am I to a detection".
- **A short history.** A strip of the peak per frame over the last seconds, with K drawn across it. The ordinary noise shows as low grass, the margin above it is visible, and a blip shows as a spike.
- **Overlays on the preview.** A σ map colours each pixel by its rise in units of its own noise and marks the pixels over K. A noise map shows each pixel's noise, which is the threshold in gray levels divided by K: high on the sunlit limb and at edges, low on the earthshine. A box marks the peak.
- **A panel, not a mode.** The same detector runs whether the panel is open or not, and what the panel shows is what the detector does. It can stay open during a real session, where it shows cloud or a falling transparency as rising noise.
- **The rules it keeps.** The detector runs on the source thread and owns its buffers. It sends a small per-frame summary, and the overlay at preview rate, through a one-slot mailbox like the preview's; the window never reads the detector's state. Settings travel the other way and take effect from the next frame. The overlays are drawn for the screen only and never touch a stored frame (Evidence rules 1 and 3). The values in force when a candidate fires are copied onto its clip.
- **Settings are remembered between runs.** The panel is the first settings page of the program, so the last trigger values are kept and restored at the next start.
- **Not for the Feature-4 detector.** Its two numbers (60 gray levels, 120 pixels) are replaced by this feature, so the panel is built with the new trigger and not before.

### One set of numbers for the whole disk

The observer asked whether the bright part of the Moon and the earthshine need settings of their own. A single threshold in gray levels cannot serve both: one value either fires on the sunlit limb or is deaf on the earthshine. This trigger is built around that problem. Each pixel learns its own noise, and K counts in units of that noise, so one K gives every pixel its own threshold in gray levels, high where the image is noisy and low where it is quiet. The noise map overlay shows this directly.

Settings per region are therefore not built now, for three reasons.

- **The calibration tests the question.** Steps 2 and 3 of "How the numbers are chosen" measure the faint limit on the earthshine and on the bright limb in units of noise. If the two agree, one K serves the whole disk. If they differ, that measurement is the case for regions, and it is recorded under item 7 of "Done when".
- **The Moon moves under a drawn region.** It drifts through the field over a session, and the terminator and the earthshine move with it. A region drawn on the image would need to follow the feature lock of Feature-8. The per-pixel noise follows the drift by itself, within its time constant of about two seconds.
- **The likely weak spot is the edges, not the halves.** At the limb and the terminator, seeing moves the edges between frames. That noise has heavier tails than the per-pixel variance assumes, so false candidates may gather along edges at a K that is quiet elsewhere. If a recording shows that, the remedy is a rule tied to strong gradients, or registration. A hand-drawn region is not.

One kind of region may still earn its place later: a mask that watches only the dark side. Flashes cannot be seen against the sunlit surface anyway, so the mask would cut false candidates and work. It would have to follow the Moon's drift and be recorded on every clip. It is added only if recordings show the need.

### OpenCV

The project description lists OpenCV as something to consider, not as a requirement. It is the usual library for the later alignment work: a whole-frame shift when the mount drifts, and optical flow or a Kalman filter when a transit has to be followed. Feature-5 already leaves both of those out.

The flash trigger does not use them. The difference, the noise scale, the threshold, and the compact-patch test are plain loops over the pixels. A blur, a morphology pass, or a background-subtractor model would hide the same four numbers behind another library, and a background model treats lunar drift as the event. Connected components are not worth the dependency either: the bounding box of the pixels that passed the threshold is the clump test, and it is one pass.

OpenCV comes back only if a real recording shows that the noise floor is mount drift, the limb moving between frames, rather than photon noise and hot pixels. The measurement is the meter on that recording. If the ordinary peak is a bright rim that slides a few pixels a frame, the fix is a shift of the whole frame before the difference, and that is a later feature. A small FFT is enough for that one shift. OpenCV is the library to take if that feature also needs optical flow and feature matching. It is Apache-2.0, which the project can link dynamically. It is not added on speculation.

### How the numbers are chosen

The recording is the calibration source.

1. Play a recording of the lunar conditions that matter, with the blip off. Read the meter, looped over a few seconds if that helps (Feature-6, Playback). K and the minimum size have to sit above the ordinary peaks. If the ordinary patch is already large, the noise estimate or the box test is wrong, and raising K will not fix it.
2. Place a small blip on the dark limb. Step the amplitude down until the trigger stops. That amplitude, in noise units, is the faint limit for those conditions.
3. Repeat on the bright limb. The same amplitude in gray levels is a smaller multiple of the noise there. The gray-level number will differ. The sigma number is the one that should agree.
4. Inject a blip of one frame at the amplitude from step 2. If it must be kept, leave the one-frame path on and raise K only until a run with no blip writes no folder.
5. Leave the minimum size above a hot pixel and below the blip. Leave the maximum size above the blip and below a frame that changed across the disk.

Those four numbers are the session's trigger. They are stored on every clip from that run. They are not compiled in, and they are not claimed to be universal.

### Colour frames

The trigger works on one value per pixel. For an RGB frame it reads the mean of the three channels, and for a raw Bayer mosaic it reads the mosaic as it is. Both are derived views; the stored frame is not touched (Evidence rule 1).

### Done when

1. While a recording plays, the detection panel shows the blip's amplitude as a multiple of the noise at its centre. *(This item first described the blip's controls. Those moved to Feature-6 with the blip, as its item 13.)*
2. With the blip off, a recording whose ordinary peaks sit under the trigger writes no folder. The same recording with a blip above the trigger writes one folder. `event.txt` names the sigma, the size limits, the measured peak, and the blip, and the folder holds the annotated difference image.
3. Changing K or the size limits affects the next frame without a restart.
4. Tests cover the sigma rule on a constructed noisy frame: a compact patch at the threshold fires, a patch just below it does not, a single hot pixel does not, and a change spread across the frame does not. On a frame with a quiet half and a noisy half, the same blip in gray levels fires on the quiet half only, and the same blip in units of noise fires on both.
5. The synthetic source's fixed flash still fires the new trigger, and its moving marker still does not.
6. The cost of the trigger per frame is measured on the largest recording in hand and written down here.
7. By hand, on the observer's own recordings of at least three conditions (earthshine, the sunlit limb, the terminator): the steps under "How the numbers are chosen" are carried out, and the faint limit and the false-candidate rate found for each are written down here. If the ordinary peaks on those recordings come from drift or seeing at edges and not from noise, that finding is recorded and decides whether registration moves forward. Whether the faint limit in units of noise agrees between the earthshine and the bright limb is written down too, and decides whether settings per region are needed.
8. The detection panel shows each setting as a slider carrying the live value and the highest value of the last few seconds, the peak history with K across it, and the σ map and noise map overlays. Moving a slider changes the next frame.
9. A test shows that opening the panel or switching an overlay changes no stored frame and no detection result.
10. The trigger values in force at Stop are restored at the next start, and a clip records the values that fired, not the values shown later.

### Implementation and validation review — 14 November 2026

The implementation is in `FlashDetector`, `DetectionPanel`, `Session`, `EventCapture`, and the recording writer. It uses native ADU for Mono8/Mono16, channel-mean RGB, and the unchanged Bayer mosaic. Threshold comparison is inclusive. The reference learns cumulatively at startup, then at the named two-second exponential rate; the first frame initializes it. The noise floor is at least 0.5 ADU and uses the median absolute deviation on a bounded 4096-point grid.

Two original implementation choices above were revised on purpose. Detection and quiet reference updates use two passes: the global decision must be known before changing any reference sample. A sparse 8-connected patch search replaces the single global bounding box, because a regression showed that one unrelated hot/moving pixel could veto a real compact flash. This uses plain C++, with no OpenCV dependency, and rejects dense changes before the bounded sparse work. The strongest passing patch is selected, or the strongest rejected patch when none passes. The synthetic pacing marker was reduced to five pixels, below the default minimum; the fixed flash keeps radius eight. Detection has no synthetic-disk mask or other source-specific rule.

The dock implements the sliders and exact controls, current and recent markers, ten seconds of source-time history, selected-centre noise units, and full-resolution sigma/noise maps. Settings reach the next frame and are restored at the next launch. Frame and immutable measurements travel together at preview rate (also on triggers); maps use the actual pre-update noise. Closing the dock leaves every-frame detection running. Tests compare bytes and decisions across overlay modes and exercise the actual window with the dock hidden during injection.

Each trigger records its original K, size limits, persistence mode, normalized peak, noise floor, and patch coordinates. The strongest passing frame keeps its actual difference from the held reference for `03_diff_annotated.png`. This derived preview is separate from the raw SER; its frame and settings are recorded explicitly. Test markers survive a standalone SER replay, including an injection occurring after its first frame. The writer releases the difference buffer when it refuses a clip. The software-version header now refreshes on every build, so source edits and commits without reconfiguration cannot retain an earlier clean version in the metadata; an isolated Git-repository check covers both and verifies that unchanged headers are not rewritten.

All five CTest targets pass in Debug and Release, including threshold/size/noisy-half checks, native low/high-aligned Mono16, the fixed synthetic flash and nonfiring marker, next-frame settings, persistence, EOF/stop and loop boundaries, original trigger settings after later changes, and actual-window overlay/injection/settings checks. Window testing also found and fixed a dock visibility callback during destruction. No new dependency or license change was introduced.

Measured on an AMD Ryzen 9 9955HX in Release, the largest archive frame (1280×1024 RGB) takes **5.050 ms mean / 5.130 ms 95th percentile** without a map; sigma/noise maps made every frame take **5.666 / 5.635 ms mean**. The 1296×964 Mono8 case takes **3.577 ms mean / 3.666 ms 95th percentile**, or **4.230 / 4.276 ms mean** with maps. These exclude reading, GUI colouring, and disk writing. Both are below the recordings' nominal 100 / 55.6 ms periods; a separate detection thread is not justified by these measurements. Full model/map/difference memory is additional to the frame-pool readout and remains part of Feature-5's RAM-budget work.

The real-recording controls expose a sensitivity cost. At K=6, the roughly thirteen-second prefixes produced 8 mare, 10 terminator/limb, 21 crater-rim, and 2 RGB background candidates (36.15, 45.19, 96.61, and 8.89 candidates/minute over those short prefixes). They are unclassified candidates, not a verified false-impact rate. Tested quiet K values were 18, 24, 12, and 24 respectively. Changing K can change reference freezing, so candidate counts are not necessarily monotonic in K.

With FWHM five, one- and three-frame blips had these tested miss-to-recovery brackets: mare **22.5σ → 27σ (36.01 → 43.21 ADU)** at K=18; terminator **30σ → 36σ (150.98 → 181.18 ADU)** at K=24; crater rim **15σ → 18σ (131.59 → 157.91 ADU)** at K=12. These are single-position/time trials, not recovery probabilities or universal faint limits. The bright limb and RGB recover only after saturation in the chosen trials, so their requested amplitudes do not establish an unclipped faint limit. A real mare control writes zero folders without injection and exactly one complete 180-frame SER with a one-frame blip; Siril 1.4.4 independently reads its format, timestamps, and test marker.

The archive first-frame survey opened 240 lunar-named recordings and did not identify a suitable earthshine exposure. Black sky or clipped shadows are not substitutes. Annotated ordinary-frame differences show crater rims and the limb, consistent with motion/seeing against the held reference. **A registration experiment should move ahead of camera deployment**; whether global drift or local seeing dominates still needs measurement. **No region settings UI is justified yet:** earthshine versus bright-limb agreement is unanswered, and the available sunlit result is saturation-limited.

Acceptance items **1–6 and 8–10 are implemented and checked**. Item **7 is partial**: real-terrain rates and recovery brackets are recorded, but suitable earthshine/unclipped comparison data and the final one-K conclusion are still needed. The detailed methods, per-condition coordinates, timing meanings, saturation limits, runtime table, and reproduction commands are in [docs/feature-9-validation.md](docs/feature-9-validation.md); the measured data subset is [docs/feature-9-calibration.json](docs/feature-9-calibration.json). Full local QA artifacts are under ignored `out/qa-feature9/`. This incomplete calibration is why Feature-9 has not been moved into the append-only implemented history.

### Registration follow-up review — 14 November 2026

The planned whole-frame experiment now exists in the manual probe, with a tested native-word integer translator and four recording comparisons. It is linked into the probe/tests only. Cropped and aligned trials use the same 64-pixel interior and the same injected lunar target; a full-field control identifies cropping effects. All 856 shifts pass the prototype's internal checks, with mean estimation costs of 5.35–5.98 ms. No archive/evidence pixels or dependencies changed.

Candidate counts alone were misleading. At K=6 the aligned mare falls from eight cropped candidates to one, but 238/240 frames pass in one long firing run; the rim similarly has 239/240 passing frames. RGB remains active for 135/136 frames in both cropped and aligned modes. Passing occupancy and longest-run metrics are therefore now recorded alongside counts. At the previously quiet K values, all controls are quiet; the mare and terminator have unchanged tested recovery brackets, while the rim/RGB aligned recoveries are saturation-limited. Short, single-position trials establish neither a long-session rate nor an unclipped sensitivity improvement.

**Registration stays experimental.** Investigate startup, held references, and rearming during sustained edge/seeing activity before production integration, then repeat longer controls and independent injections at several positions/times with suitable unclipped earthshine/bright-limb data. The evidence does not yet separate residual seeing from reference holding or integer registration error. Feature-9 acceptance item 7 remains partial. Methods, all comparison tables, limits, and reproduction are in [docs/registration-experiment.md](docs/registration-experiment.md), with [docs/registration-measurements.json](docs/registration-measurements.json) retaining the measured cases. Earlier proposal and validation text above remain historical records.

### Reference and rearming implementation review — 14 November 2026

The sustained-activity follow-up reproduces and fixes three faults: one global run could hide a separate new patch, unrelated successive patches could confirm each other in two-frame mode, and an open clip prevented quiet background learning. The original whole-frame freeze rule is revised deliberately: passing patch boxes plus one pixel are held, while background elsewhere keeps learning through collection. Separate patches have independent persistence; adjacent/overlapping patches inherit state across merges/splits, and source-index gaps break pending confirmation. All new candidate patches, including several in one frame, reach the writer's records. A measured difference is copied before the explicit reference-update phase. Raw published pixels remain unchanged.

The panel and trigger records now expose active patch count, longest active duration, protected pixels, and model learning frames. A constructed 359.9-second TEST run recovers all 98 independent one-frame flashes beside a continuously stronger patch, with the expected 99 total new candidates and no duplicate for that persistent patch. Regression tests also cover merge/split identity and pre-update snapshots. The shared budget now charges the one-byte-per-pixel protection mask.

Four complete 500-frame recordings were checked with five independent one-frame injections each, at K=6 and the earlier quiet comparison K. At K=6 the matched counts are 4/5 mare, 4/5 terminator, 5/5 rim, and 5/5 RGB; several recover while other activity is already firing. Background updates on all 499 post-initialization frames. This does not establish universal recovery or a quiet default: higher-K recovery is position-dependent, some first-opportunity flashes are missed, and rim/RGB examples include saturation. The revised common-crop experiment reduces aligned passing occupancy from 238/240 to 15/240 on the mare, 226/240 to 27/240 on the terminator, and 239/240 to 15/240 on the rim; RGB remains 135/136. New candidate totals count independent patch runs and cannot be compared directly with older global-run totals. Registration stays experimental; acceptance item 7 remains partial.

Methods, runtime, unchanged historical measurements, scientific limitations, and validation are in [docs/reference-and-manual-validation.md](docs/reference-and-manual-validation.md), with complete trial summaries in [docs/reference-rearming-measurements.json](docs/reference-rearming-measurements.json). A connected/overlapping transient inside an already active patch remains unresolved by spatial persistence; no blind warm-up interval or automatic threshold tuning was added.

### Live threshold controls and rejection feedback — 15 November 2026

The observer can adjust six numeric settings with sliders and exact entry, plus the existing one- or two-frame confirmation choice. The maximum bounding-box area per above-K pixel defaults to 4.0. The **Background and noise** section exposes the reference time constant (2.0 s) and the minimum noise floor (0.50 ADU). Their values apply at the next frame and are remembered with the other detector settings. The time constant controls future reference updates. Each trigger, candidate record and measured clip peak carries its own settings.

The live panel distinguishes a peak below K, a patch outside the pixel bounds, a box-to-patch ratio above its limit, and a frame that exceeds the bounded patch search. It also shows the pending 1 / 2 frames state when two-frame confirmation is selected. The measure and measure-batch probes accept `maxPatchBoxRatio`, `referenceTimeConstantSeconds` and `minNoiseAdu` for replay calibration. Constructed tests show the corresponding changes in patch acceptance, noise-normalised response and background learning. Field calibration remains open. [Preview and Monitoring](docs/preview-monitoring.md)

### Out of this step

- Limb fitting, registration, optical flow, and a separate transit detector. OpenCV is not a dependency of this feature.
- A control that picks K by itself.
- Settings per region of the disk, and a dark-side mask. Each waits for a recording that shows the need (see "One set of numbers for the whole disk").
- An event browser.

### Order

After Feature-6, which supplies the recordings, the `Session`, and the blip. Before Feature-10, so that the trigger has been through real data before a night at the telescope depends on it.

---

## Feature-5 — Display stretch and a ring sized in seconds

> **14 November 2026: implemented; real-earthshine display acceptance remains open.** Native-bit stretch, Bayer display, source-time capture windows, a shared image/analysis byte budget, writer admission/rate reporting, and window checks are built. The constructed faint-recording check passes; no suitable real earthshine sequence was identified. The proposal and implementation notes stay together here until that field check is available.

Storing a Mono16 frame and reading and writing SER are Feature-6. The trigger is Feature-9. This feature keeps the display-stretch controls and the duration-based ring under one RAM limit. Both are needed before a camera is used: without a stretch the earthshine side of a 16-bit image is black on the screen and cannot be pointed at or focused, and a ring counted in frames means a different length of history at every frame rate. Both can be built and tested on 16-bit recordings, with no hardware.

Astronomical cameras provide 8-bit, 12-bit, or 16-bit raw pixel streams. Faint lunar phenomena (such as impact flashes on the unilluminated limb or earthshine) occupy the lower bit ranges, while bright illuminated terrain occupies the high end. This feature introduces a non-destructive display stretch engine for live preview and a configurable time-based ring buffer.

### 1. Event duration research and buffer sizing

To determine the ideal ring buffer capacity and recording durations, events observable against the Moon are categorized by their physics and duration:

| Event Type | Typical Duration | Frame Count (30–60 fps) | Detection & Capture Strategy |
| :--- | :--- | :--- | :--- |
| **Lunar Impact Flash** | 20 ms – 150 ms (rarely up to 1–2 s) | 1 – 5 frames | Sudden point-source brightening on earthshine or night side. Fast onset; 1–2 frame trigger. |
| **Atmospheric Meteor Transit** | 0.1 s – 0.8 s | 3 – 45 frames | Fast luminous streak crossing the lunar disk. |
| **ISS / Tiangong Transit** | 0.4 s – 1.5 s (up to ~2.5 s at low elevations) | 15 – 150 frames | Rapid silhouette crossing. At 400 km orbital altitude (~7.6 km/s), transit across 31' Moon takes ~0.5 s near zenith. |
| **LEO Satellite Transit** (Starlink, etc.) | 0.5 s – 3.0 s | 15 – 180 frames | Fast silhouette or specular solar glint. |
| **Commercial Aircraft Transit** | 0.5 s – 4.0 s | 15 – 240 frames | Silhouette, exhaust turbulence, and contrails. Distant or slow aircraft can take up to 4–5 s. |
| **Birds / Bats** | 0.1 s – 1.0 s | 3 – 60 frames | Fast silhouette with rapidly shifting geometry. |
| **Impact Ejecta / Vapor Plume** | 1.0 s – 8.0 s | 30 – 480 frames | Expanding dust/vapor cloud scattering sunlight or obscuring surface features. |
| **Stellar Occultation** (Ingress / Egress) | < 50 ms (diffraction limit) | Instantaneous edge | Step-function disappearance/reappearance. Requires 5–10 s window for baseline calibration. |
| **Grazing Stellar Occultation** | 1 – 3 minutes | 1,800 – 10,000 frames | Star blinks multiple times through lunar topography. (Planned ephemeris event). |
| **Planetary Occultation** (e.g. Jupiter, Mars) | 60 – 120 s (ingress alone) | 1,800 – 7,200 frames | Extended planetary disc occultation. (Planned ephemeris event). |

#### Capture window conclusions:
- **Transient / Unplanned Events (Flashes, Meteors, Transits, Plumes):** An overall capture window of **5 to 10 seconds** is optimal. A configurable pre-trigger history of **2 to 5 seconds** guarantees recording the object's entry into the field of view even if detection occurs midway across the disk. A post-trigger duration of **3 to 5 seconds** captures the transit exit or plume dissipation.
- **Extended / Ephemeris Events (Occultations):** Long multi-minute events are best served by continuous manual or scheduled streaming to SER, rather than maintaining an impractically large RAM ring buffer.

### 2. Multi-bit-depth data representation

The storage formats are the ones Feature-6 defines:
- `PixelFormat::Mono8` (1 byte per pixel, 0–255)
- `PixelFormat::Mono16` (stored in memory as 16-bit little-endian `uint16_t`, 2 bytes per pixel)
- `PixelFormat::RGB888` (3 bytes per pixel)

There is no `Mono12` format. Twelve-bit data is a Mono16 frame that records 12 significant bits and whether they sit at the top or the bottom of the word, stored exactly as the source delivered it (Evidence rule 2). The display stretch and the SER header read those two fields.

#### Memory budgeting and buffer sizing:
For a 10-second ring buffer:
- **640 × 480 Mono16 @ 60 fps:** ~368 MB
- **1920 × 1080 Mono16 @ 30 fps:** ~1.24 GB
- **1920 × 1080 Mono16 @ 60 fps:** ~2.48 GB
- **3840 × 2160 (4K) Mono16 @ 30 fps:** ~4.98 GB

The ring buffer capacity must no longer be a hard-coded constant (150 frames). It will be configured by **target duration in seconds** (e.g. default 3–5 seconds) clamped by a **user-configurable maximum RAM ceiling** (e.g. default 2.0 GB).

The ceiling covers every live frame, not only the ring. Since Feature-7 frames are shared, and the frames held by the open clip and by clips waiting for the writer count against the same limit. The writer's queue limit, counted in frames in Feature-7, becomes a share of this ceiling in bytes. How large that share must be depends on how fast the SER writer drains it, and that is measured here.

### 3. Non-destructive display stretch pipeline

Standard monitors and Qt GUI widgets (`QImage`) display 8 bits per channel. If 12-bit or 16-bit data is simply shifted or clamped, faint features on the dark limb and earthshine appear completely black.

The display stretch converts high-bit-depth frames into an 8-bit `QImage` (`Format_Grayscale8` or `Format_RGB888`) strictly for GUI rendering:
- **Data integrity rule:** The raw frame data stored in `Frame`, buffered in `FrameRingBuffer`, and recorded to disk remains **100% linear, untouched, and unclipped**.
- **Display modes:**
  - *High-bit shift / Linear:* Fast bit-shift (`>> 4` or `>> 8`), zero CPU overhead, optimal for bright illuminated lunar maria and highlands.
  - *Window / Level (Min/Max):* Sliders for Black Point ($B$) and White Point ($W$) mapping linearly to 0–255.
  - *Auto-stretch (MTF / Percentile):* Automatically samples frame median and dispersion (e.g. median ± $k \times \text{MAD}$ or 0.1% / 99.9% percentiles) to automatically reveal earthshine and faint details.
  - *Invert mode:* Inverts brightness for high-contrast tracking of dark transit silhouettes.

### 4. Colour display

A raw Bayer mosaic is debayered for the screen only, with a simple bilinear interpolation in plain loops. The stored frame keeps the mosaic and its pattern (Evidence rule 2).

### Done when

1. `SyntheticFrameSource` can produce Mono8 and Mono16 test frames, the latter with 12 or 16 significant bits.
2. The preview window displays 12-bit and 16-bit feeds with interactive stretch controls (Min/Max sliders and Auto-stretch). On a 16-bit recording of the earthshine side, the auto-stretch shows surface detail that the fixed shift shows as black.
3. The ring buffer can be configured by duration in seconds with memory use tracked and capped against a RAM limit. The limit covers the ring, the open clip, and the clips waiting for the writer.
4. The SER writer's rate is measured on the largest frames in hand and shown as the write rate. The share of the RAM limit given to waiting clips is set from it.
5. A test shows that no stretch setting changes a stored frame or a written clip.

### Implementation and validation review — 14 November 2026

The Display and capture dock is tabbed beside Detection. Linear/high-bit, native-ADU black/white sliders and exact controls, percentile/midtones Auto-stretch, inversion, and bilinear Bayer colour are display-only. Changes also redraw a stopped recording from its retained raw frame. Settings persist. Capture controls apply at Start; synthetic input adds low/high Mono12, Mono16, and RGGB12 with a deliberately faint test half-disk.

History, quiet tail, and maximum post-trigger collection now use source seconds, defaulting to 5, 3, and 10. Playback speed does not change the window. Long events continue at time or RAM boundaries. Each clip records requested durations, available history, byte allowances, and its collection ending. Completed files and a completed requested tail are distinct. A RAM ending is visible in the window's counter/message.

One shared `MemoryBudget` follows numeric image/analysis allocations across pools, detector/sparse arrays, maps, differences, and display images, including old sources still held by the writer. Shared pixels count once, copies separately, and capacity/reallocation peaks/spares count. This is not a process-RSS ceiling: metadata, bounded diagnostic histories, indices, Qt caches, codec workspaces and allocator overhead are additional. A layout-dependent working reserve precedes the history/open-clip/writer shares; actual admission remains authoritative. The collection allowance leaves room for its difference and one incoming frame. Writer admission counts active plus queued bytes. Refused clips/continuations are logged. Optional-map refusal leaves detection unchanged; a required allocation failure stops acquisition visibly and hands off the available clip with the failure recorded. The complete ownership and admission policy is in [docs/feature-5-validation.md](docs/feature-5-validation.md).

Ten new core cases cover native low/high 12/16-bit contrast and evidence invariance, actual synthetic native layouts/faint detail, all Bayer patterns/edges, shared/copy/image lifetimes, optional-map refusal, time/byte-limited history, tails at different rates, long-event continuation, forced allocation failure, and RAM splitting with its difference. The actual window plays and stretches a generated 12-bit SER during a one-frame injection, checks unmodified saved frames and the original file byte-for-byte, restretches after Stop, and restores settings. All 800 frames of the pressure sequence are analysed even when a capped writer refuses a continuation. Qt offscreen rendering is used; no manual native-desktop check is claimed. Siril independently opens new Mono8/RGB/Mono16 samples; profiler/measurement output cannot name the input itself or its hardlink.

Release preview conversion means (linear/window/auto): **1296×964 Mono8: 2.583 / 5.147 / 6.367 ms**; **1280×1024 RGB: 7.909 / 23.318 / 25.249 ms**; **1296×964 Mono16, 13 significant high bits: 3.233 / 14.622 / 14.051 ms**. Reading and QWidget composition are excluded. Buffered 128-repeat SER writes measured **3,641.71 / 4,283.34 / 3,863.77 MB/s**, respectively, including Qt flush but excluding display previews. These generated TEST clips exercise roughly 160/503/320 MB and are not sustained physical-disk guarantees. The measured headroom on the available 22.5/39.3 MB/s inputs does not justify increasing the conservative writer share. Full measurements are in [docs/feature-5-measurements.json](docs/feature-5-measurements.json).

Acceptance **1, 3, 4, and 5 pass**. Item **2 is partial**: controls, native-bit handling, and constructed faint-detail visibility pass; a real earthshine recording remains unidentified in the survey. Auto-stretch of the sole Mono16 archive file shows noise, not usable lunar terrain. This shares Feature-9's field-data gap. No dependencies or license terms changed. The original proposal is preserved above; the feature has not moved into implemented history while that field check remains open.

### Optional live histogram — 15 November 2026

**View → Histogram** opens a dock below the preview. Its fixed bin array counts samples from the latest GUI frame up to five times per second when the dock is visible. The horizontal axis uses the declared native ADU range or the observed range with **Fit range** enabled. The vertical scale supports linear or logarithmic counts. The dock remembers visibility and the two scale options.

Counts are calculated before display conversion and use the declared sample alignment. A single distribution combines Bayer sample codes or the stored RGB channels. The readout includes the exact observed range and the fractions at zero and at the maximum code. The maximum code follows the stream's declared layout and can be 65535 for a camera that preserves full RAW16 words. Tests cover high/low alignment, Bayer and RGB, endpoint counts, range fitting, and the optional dock in Preview. A bench check used the histogram during RAW8 and RAW16 Preview and Monitoring on the ASI120MM Mini. [Preview and Monitoring](docs/preview-monitoring.md)

### Out of this step

- Hardware camera SDK integration (Feature-10).
- Advanced automated transit / silhouette tracking detectors (optical flow / Kalman filtering).
- Lunar limb sub-pixel registration.

### Order

After Feature-9 and before Feature-10. If the recordings used for Feature-9 are 16-bit and too dark to place a blip on with the fixed shift, the stretch moves ahead of Feature-9; nothing in it depends on the trigger.

---

## Feature-10 — First light: camera adapters (ZWO, then QHY) and manual save

> **15 November 2026 — ZWO, QHY and manual capture software are integrated.** The Mini has passed RAW8/RAW16, readback, evidence, injection, induced-loss and two 30-minute soak checks. QHY loads the user-installed runtime. QHY hardware validation and lunar observing acceptance are pending.

This is the step where SeleneWatch watches the real Moon. By now the path has run on recordings, the trigger has been measured on them, clips are SER, and the preview can show the earthshine. What is missing is the camera.

The observer has a ZWO camera and a QHY camera, and both SDKs are installed on the development machine (paths in [local environment.txt](local%20environment.txt)). ZWO comes first. QHY follows in the same feature, because the second adapter is what shows which code the two really share.

### The two cameras

| | ZWO ASI120MM | QHY ALccd5L-II colour (a QHY5L-II-C) |
| --- | --- | --- |
| Sensor | mono | colour, Bayer mosaic |
| Frame | 1280×960, 3.75 µm pixels | 1280×960, 3.75 µm pixels |
| Sample depth | 8 bits, or 12 bits in a 16-bit word | 8 bits, or 12 bits in a 16-bit word |
| GPS | none | none |
| SDK | ASICamera2 | qhyccd; its header lists the QHY5L-II-C |

The two have the same frame size and pixel size, and between them they cover the two cases that matter: mono and colour. That makes them a good pair to build the adapters on.

At this frame size the numbers are small. A frame is 1.2 MB at 8 bits and 2.5 MB at 16. At 30 fps that is 37 or 74 MB/s, and five seconds of history is 184 or 369 MB. The larger rows of the scaling table in the project description are for other observers' cameras. The frame rates these two actually reach over USB, at 8 and at 16 bits, are measured at first light and written down here.

### What an adapter is

A camera adapter is a frame source (Feature-6). It opens one camera, applies the settings, and on its worker thread fetches each frame straight into a writable frame from its `FramePool`. Both SDKs fill a buffer the caller supplies, so a frame is not copied on the way in.

An adapter reports, in `StreamInfo` and on each frame:

- camera model and serial number, and the SDK version read at run time;
- frame size, storage format, significant bits, where those bits sit in the word, and the Bayer pattern if the sensor is colour;
- exposure, gain, offset, binning, and ROI as the camera reports them back, not as they were requested;
- what its frame time means: the host's arrival time, or a GPS-stamped exposure where the camera has one;
- whether its frame index is a hardware counter, and how dropped frames are known.

An adapter that cannot answer one of these says "unknown". It does not guess (Evidence rules 2 and 4).

Nothing outside an adapter may include a vendor header or depend on a vendor's behaviour.

### Build

- Each adapter has its own CMake switch and SDK path: `SELENEWATCH_ZWO_SDK_DIR` and `SELENEWATCH_QHY_SDK_DIR`. With a path set, the adapter is built and the SDK's DLLs are copied next to the executable after the build. With none set, the application builds and runs on synthetic and recorded sources, as it does today.
- The SDKs stay outside the repository.
- Each SDK's license and redistribution terms are recorded in `THIRD_PARTY_LICENSES.md` before its adapter is merged.

### ZWO ASI (ASICamera2 SDK)

Read from the SDK installed on the development machine:

- **License.** The SDK folder carries a permissive license text (MIT wording, copyright ZWO 2015). Using and redistributing the DLL with its notice is allowed. It is recorded when the adapter is merged.
- **Capture.** Video mode: `ASIStartVideoCapture`, then `ASIGetVideoData` with a timeout, into the pool frame.
- **Formats.** The adapter offers `RAW8` and `RAW16` only. `RGB24` and `Y8` are processed inside the SDK and are not what the sensor delivered. A colour camera's raw output is stored as the Bayer mosaic with its pattern.
- **12-bit alignment.** The project description notes that ZWO's `RAW16` puts 12-bit data in the top bits. The adapter does not rely on that note. A test on the camera (the lowest bits of a real frame are zero or they are not) confirms it, and the frame records what was found.
- **Frame index and drops.** The SDK has no per-frame counter. It reports a running count of dropped frames (`ASIGetDroppedFrames`). The adapter reads it after each frame and advances the frame index by the frames delivered plus the frames dropped since the last one, so a drop shows as a gap in the index (Evidence rule 4). `StreamInfo` says the index is derived, not a hardware counter.
- **Frame time.** The host's clock when `ASIGetVideoData` returns. That is after the exposure, the readout, and the USB transfer, and `StreamInfo` says so.
- **GPS is left for later.** Some ZWO models have a GPS module and deliver a stamped exposure time through `ASIGetVideoDataGPS`. The observer's camera is not expected to have one, and a GPS path cannot be tested without such a camera. Nothing blocks it: `StreamInfo` already says what the frame time means, and an adapter that has a GPS time would report it there. It is added when a GPS camera is in hand.
- **Controls.** Exposure, gain, offset, binning, ROI, bit depth, high-speed mode, and USB bandwidth. Changing format, binning, or ROI stops and restarts the stream, because the frame layout changes.
- The SDK's guide-port calls (`ASIPulseGuideOn`) are not used. Guiding goes through the mount (Feature-8).

### QHYCCD (qhyccd SDK)

Read from the SDK installed on the development machine (version 25.06.16):

- **License.** The SDK folder carries no license text. Its use and redistribution terms must be found and recorded before the adapter is merged. Until then the adapter is built on the development machine only and nothing of the SDK is distributed.
- **Capture.** Live mode: `SetQHYCCDStreamMode`, `BeginQHYCCDLive`, then `GetQHYCCDLiveFrame`, which is polled and reports width, height, bits, and channels with each frame.
- **Formats.** 8 and 16 bits through `SetQHYCCDBitsMode`. Where the significant bits sit is checked on the camera in the same way as for ZWO.
- **Frame index, drops, and time.** To be established from the SDK and the camera before the adapter is written: whether live mode exposes a frame counter, and what the host can know about dropped frames. Where the answer is "the SDK does not say", `StreamInfo` says unknown. The SDK has GPS support (`CAM_GPS`) and precise exposure timing (`GetQHYCCDPreciseExposureInfo`) for the models that have them; like the ZWO GPS path, that is left for later.
- The SDK brings its own runtime DLLs (USB and threading libraries). They are copied with it and listed in `THIRD_PARTY_LICENSES.md`.

**Shared code.** When the QHY adapter is written, what it repeats from the ZWO adapter (the fetch loop with its timeout and stop check, the pool, the error report, the restart on a layout change) moves into one helper. It is not designed ahead of the second adapter.

### Mono and colour

Both kinds of camera are supported, and the difference is kept to three places.

- **Stored.** A colour camera's raw output is the Bayer mosaic, stored as it arrives in Mono8 or Mono16 with its pattern recorded (Evidence rule 2). The SDKs' processed colour formats are not used.
- **Shown.** The preview debayers for the screen only (Feature-5).
- **Analysed.** The trigger compares each pixel with its own history, so it runs on the mosaic unchanged (Feature-9). The feature lock bins a mosaic 2×2 before matching, so the colour pattern does not enter the match (Feature-8).

Everything else, including the ring, the clips, and the writer, does not know whether the sensor is mono or colour.

### Camera controls in the window

The source selector lists the cameras the built adapters find. The controls an adapter reports are shown with their ranges. Values are read back from the camera after each change, and the values in force are what `StreamInfo` records. A camera that is unplugged ends the source thread with a reported error, as any source failure does.

### Dropped frames and overload, shown

The status bar shows the dropped-frame count for the session beside the frame rate. Gaps inside a clip are written into its metadata (Evidence rule 4). If the frame path cannot keep pace with the camera, the SDK drops frames and the count rises; that is the overload signal the project description asks for, and it is visible, not silent.

### Manual save

**Save now** keeps the current ring and a short interval after it, as a clip marked manual, with a line in `candidates.txt`. It costs almost nothing since clips are lists of shared frames, and it matters from the first night: it is how the observer keeps something the detector did not fire on.

### Done when

1. With no SDK path set, the application builds, runs, and passes its tests.
2. With the ZWO SDK path set and the camera connected, the camera appears as a source, streams at 8 and at 16 bits, and its frames reach the same ring, detector, and writer as a recording's.
3. The same with the QHY camera.
4. For each camera: where the significant bits sit has been checked on the hardware, and frames carry the result.
5. For each camera: a clip saved from the live stream opens in SER Player, PIPP, or Siril with the right size, depth, frame count, and times, and `event.txt` holds the camera, its settings, the SDK version, and what the frame time means.
6. Loading the machine until frames are dropped raises the dropped count on screen, and a clip saved then records the gaps.
7. Unplugging the camera while streaming is reported, and the application stays usable.
8. **Save now** writes a clip marked manual and a line in `candidates.txt`.
9. A first session on the Moon of at least an hour with each camera: the frame rate held, the frames dropped, the detector's cost per frame, the candidates logged, and the write rate are written down here.

### Manual capture implementation review — 14 November 2026

Save now is available for both existing source types. A source-thread request marks the latest acquired frame, retains the current time/byte-bounded history, and collects the configured quiet tail. Requests join an open clip without interrupting analysis, and a manual tail can continue across its cap. The record distinguishes host request UTC, original applied source UTC/index, and continuation frames. Manual marks do not invent threshold measurements or increment the automatic-candidate count; repeated requests remain separate marks. Native SER output, the shared allocation ceiling, writer refusal, partial endings, and pending/outcome logging use the existing path.

Tests cover configured history/tail duration, overlapping automatic/manual capture, continuation, pending requests at Stop/EOF/failure/loop boundaries, explicit rejection when no frame exists, writer refusal logging, and exact Mono8/low-high 12-bit Bayer/RGB pixel and timestamp round-trips. An actual offscreen window plays a constructed native recording and saves it manually with the original file unchanged. Acceptance item **8 is implemented and checked** for synthetic/recorded sources. Items involving camera adapters, hardware formats, dropped frames, SDK terms, and hour-long first-light sessions remain open. Details are in [docs/reference-and-manual-validation.md](docs/reference-and-manual-validation.md). No camera SDK/dependency was added; this feature remains an open proposal.

### Out of this step

- Guiding through a camera's ST-4 port.
- GPS-stamped frame times, until a camera with GPS is in hand.
- Cooling control, filter wheels, and long single exposures.
- Cameras other than these two. Each later family is its own adapter, added when an observer has the hardware.
- Continuous recording and the full time model (the session record stage).

### Order

After Feature-5, so the preview can show what the camera is pointed at. ZWO first, then QHY, then the shared helper. Manual save can be built at any point after Feature-7.

### ZWO implementation and hardware review — 14 November 2026

The ZWO portion is implemented behind optional `SELENEWATCH_ZWO_SDK_DIR`; without it, synthetic and recorded sources still build and run without the ASI DLL. The only vendor-header consumer is `cameras/zwo_sdk.cpp`. `ZwoSource` owns the camera and worker, fills shared-budget pool buffers directly, and uses the existing Session/detector/ring/writer. A narrow API boundary is actually used by deterministic camera tests; no shared QHY helper is introduced ahead of the second adapter. The installed SDK reports 1.41.0.0. Its MIT-worded ZWO 2015 notice and exact DLL are copied by CMake, and its source/version/obligations are recorded in `THIRD_PARTY_LICENSES.md`.

The connected device identifies as **ZWO ASI120MM Mini**, USB2, 1280×960 mono, advertised 12-bit ADC, bins 1/2. RAW8 and RAW16 work through the real Session. The Camera tab discovers devices explicitly, shows supported ranges and reads back exposure, gain, offset, raw format, bin, ROI and bandwidth. Unsupported high-speed mode is absent. Every applied change restarts acquisition and finishes the old clip, keeping settings snapshots separate; invalid geometry does not stop a healthy stream. SDK dark subtraction and flip are disabled. Raw colour binning beyond 1 remains refused pending camera-specific Bayer verification.

**Packing decision, revising the proposal's fixed-depth expectation:** bin-1 RAW16 samples had zero low four bits (`word OR 0x3ff0`), but the bin-2 sequence used lower bits (`0x7ffc`, including bits 2 and 3). Sampled zeros do not establish a padding contract. Frames therefore retain and interpret all 16 delivered word bits, low aligned, and record the advertised ADC depth separately as 12. No native bits are removed or rescaled. New SER files declare the interpretation in the standard Observer text (`SeleneWatch;layout=16L`, with the existing TEST prefix where applicable), so live and replay detector units agree. Malformed/contradictory declarations are refused; foreign/legacy inference remains available. Existing clips are unchanged.

The source records host UTC immediately after the SDK read, an accompanying steady time, and cumulative SDK losses. Its index is delivery ordinal plus observed losses, explicitly derived with approximate gap placement because the SDK buffers frames. A failed/reset drop counter preserves the just-received frame with unknown telemetry, reports failure and closes. Stop polls at 100 ms; no-frame failure allows twice the actual exposure plus five seconds. Physical USB removal is not claimed as tested.

One-minute, full-frame Release runs at 1000 µs, gain 0, offset 9 and bandwidth 80 delivered **1662 RAW8 frames at 28.020 arrival fps** and **830 RAW16 frames at 14.001 fps**, with zero SDK drops and zero image/analysis memory refusals. Charged peaks were 647.6/630.4 MB; these are payload values, not process RSS. A 640×480 bin-2 RAW16 run at gain 20/offset 12 delivered 41 frames at 14.005 fps. A one-frame Gaussian test (FWHM 4, peak 8192 delivered-word units, K=6) produced a new candidate matched to an actually brightened sample and saved marked test data. This does not establish observing sensitivity.

A manual QA-only delayed consumer induced **343 real SDK drops** in 15 seconds; its TEST clips recorded frame gaps. The window test separately verifies the on-screen drop count and saved gap metadata. Up to 20 sampled preview-frame SHA256 hashes per hardware run matched saved native pixels. Siril 1.4.4 independently read every frame of new 31-frame RAW8, 30-frame RAW16 and 43-frame overload TEST files; independent checks matched sizes, storage depths, frame counts, exact UTC trailer ticks and sidecars. Overlapping clips intentionally repeat frames; write counters measure buffered output rather than durable disk speed.

All **nine CTest targets pass in Debug and Release, with and without the SDK**, without touching physical hardware. Cases cover cleanup, readback clamps, native buffers, geometry/Bayer constraints, timeout/stop, simulated disconnect, loss/reset/telemetry failure, immutable settings across window restarts, native manual evidence and declared-layout replay decisions. Offscreen window rendering is inspected; no manual desktop interaction is claimed. Full results and limits are in [docs/zwo-validation.md](docs/zwo-validation.md) and [docs/zwo-measurements.json](docs/zwo-measurements.json).

Acceptance items **1 and the ZWO portion of 2/5/8** are checked. Item 4 is addressed by preserving all delivered bits and explicitly reporting unverified ADC packing. Item 6 has real SDK induced-loss/gap evidence plus a deterministic window-count check; a loaded native desktop session is still a field check. **QHY, physical unplug, raw-colour hardware, manual real-camera desktop use and the hour-long Moon sessions remain open**, as do Feature-9/Feature-5 observing calibration. Feature-10 remains here; no historical record is moved or condensed.

### Unattended soak implementation and review — 14 November 2026

The manual camera probe now has a soak mode with periodic manual clips and flushed progress records. It uses the normal Session/detector/ring/writer and keeps automatic capture active. It records acquisition, SDK losses/unknown state, charged payload, sampled Windows working set/private memory, writer backlog/bytes, candidates and output size. Once-per-second output/free-space checks end acquisition visibly; pending and available partial evidence finishes, so output can exceed the stop threshold by those final writes. No clip is deleted to enforce a quota. A `stop.request` file ends an unattended run gracefully. The actual command is exercised with the deterministic SDK boundary, including native RAW8/RAW16 files, sampled byte checks, periodic gaps, output limits, disconnect partial endings, invalid configuration, existing-output protection and requested stops. All **10 CTest targets pass in Debug/Release with and without the ASI SDK**.

Two 30-minute runs used full-frame 1280×960, bin 1, exposure 1000 µs, gain 0, offset 9, bandwidth 80, and the normal 5/3/10-second capture windows/2 GiB allocation ceiling. RAW8 acquired **50,417 frames** and RAW16 **25,192**, with zero SDK-reported drops and zero memory refusals. After warm-up their progress-derived rates were **28.020/14.000 fps**. All **210 native byte samples per run** matched saved pixels; 3253/1633 frames were kept in periodic clips, with successful evidence outcomes and a drained writer. Charged peaks were 292.5/296.2 MB. Ten-second process-memory snapshots can miss brief collection/write peaks and do not establish leak-free behavior; post-warm-up private usage changed by 4.5/5.6 MB. Builds/tests ran concurrently, and neither illumination nor temperature was controlled. No candidates fired; this is not a lunar sensitivity or false-positive result.

Siril independently read the first and last clips from each run, with exact size/depth/count/tick checks and unchanged SER hashes. Initial capture controls and RAW8/full-frame/bin-1 settings were read back and restored before the camera was closed. Full measurements, sampling limits and reproduction are in [docs/zwo-soak-validation.md](docs/zwo-soak-validation.md), [docs/zwo-soak-measurements.json](docs/zwo-soak-measurements.json) and [docs/camera-soak.md](docs/camera-soak.md). **Physical unplug, desktop/hardware QHY qualification and the one-hour lunar sessions remain open**; these bench runs do not close acceptance item 9. The complete proposal and previous reviews remain intact.

### QHY development draft review — 14 November 2026

The original BSD-2-Clause QHY wrapper/source/controls are prepared on `feature-10-qhy-development` in an isolated worktree. The selected Windows SDK is 25.6.16.15, confirmed by header/file/runtime version, with all 26 used exports present. No SDK-wide Windows redistribution grant was found in the installed package or inspected vendor documentation/download pages; the compatibility header's copyright/license reference does not establish DLL rights. SDK terms and exact redistribution/notice scope remain unverified and are recorded in `THIRD_PARTY_LICENSES.md`. The draft stays unmerged, off by default, loads the installed DLL in place when explicitly configured, and copies/bundles no vendor files. No vendor contact, driver installation or firmware operation was performed.

`QhySource` uses the existing Session/detector/ring/writer and a narrow API boundary implemented by the SDK and deterministic TEST device. SDK-reported buffer length is allocated from the shared pool; excess capacity remains charged, while only checked native image bytes are published. Unexpected width/height/depth/channel counts fail visibly and finish available prior evidence. RAW8/RAW16, finite/ranged exposure/gain/offset/USB-traffic/transfer-speed controls and ROI are supported as reported/read back. SDK debayer is disabled, as are reported row-noise/automatic-exposure controls. RAW16 retains all word bits with ADC depth separate. The opaque SDK device ID is separate from an unknown serial. Transfer-speed units are separate from ZWO bandwidth/high-speed controls.

The draft intentionally limits binning to 1 because no independent bin getter was established and colour/bin behavior needs hardware qualification. It labels bin 1 as commanded and checks delivered geometry, rather than presenting a request as an independent readback. ROI origin adjusts the SDK-reported Bayer phase. Host arrival UTC/steady time are recorded; exposure timing is unknown. A hardware exposure counter has not been decoded, so indices are delivery ordinals and dropped frames remain unknown in metadata, the window and diagnostics. Arrival timing does not invent loss counts or prove adjacency for two-frame confirmation.

The SDK live read has no timeout argument in the installed API. Returned generic error/not-ready states are retried under a twice-exposure-plus-five-second deadline; this cannot bound a call that blocks inside the driver. Actual Stop/removal/reconnect behavior remains a required hardware check. A shared production worker abstraction was not introduced around these different error/telemetry contracts. Concrete shared code now consists of native-unit settings editing, Bayer phase, and the ASI/QHY diagnostic loop. Source selection uses kind data rather than assuming SDK entry positions.

All **11 CTest targets pass in six configurations** (Debug/Release without SDKs, QHY alone, both SDKs), using fake APIs without opening hardware. New cases cover cleanup, buffer tails/capacity accounting, exact native bytes and Bayer origin, clamped fractional controls, not-ready/disconnect/start/layout failures, manual native evidence and unknown loss/serial semantics. An actual offscreen window changes RAW8 to RAW16/ROI/gain, checks separate evidence settings and partial endings, and shows unknown losses. The shared soak runner checks QHY Bayer clips and sampled bytes too. Native-unit editing preserves values offset from a fractional step grid. The installed SDK's version-only command and DLL export/import policy are checked independently of cameras.

The observer-assisted checklist, SDK review, commands and limitations are in [docs/qhy-development.md](docs/qhy-development.md), with [matrix results](docs/qhy-development-measurements.json). **QHY hardware, colour orientation/packing, getters, Stop/unplug/reconnect, sustained throughput and lunar acceptance remain unverified**, alongside SDK redistribution terms. This is software preparation, not completion of Feature-10 or a hardware-qualified release. The full proposal and historical reviews remain preserved.

---

### Preview and Monitoring implementation review — 14 November 2026

The observer-approved workflow separates tuning from evidence capture. **Start preview** runs acquisition, bounded history and the same detector with capture OFF; it creates neither automatic/manual clips nor candidate records. **Start monitoring** enables automatic event clips and Save now. **Stop monitoring** finishes the current available clip with `monitoring stopped`, returns to Preview and keeps acquisition running. Previously queued immutable jobs finish writing independently. **Stop stream** ends acquisition and closes the camera. A prominent banner and explicit buttons expose the current state and pending transitions. Preview diagnostic decisions are labelled **Would trigger**, rather than appearing as observing candidates. Evidence rule 5 is explicitly scoped to Monitoring; analysis remains active in both modes.

In Preview, every supported writable control currently exposed by the ZWO adapter—exposure, gain, offset, USB bandwidth and high-speed mode—can be adjusted live. A coalesced request reaches the camera worker between SDK reads; actual controls/layout are read back and copied safely to the UI. Requested values remain separate from actual quantised values. Unsupported controls are absent, flip stays disabled for raw orientation, and format/bin/ROI changes explicitly restart Preview after preflight validation. Monitoring fixes acquisition settings; display stretch and detector thresholds remain editable and each trigger retains its effective thresholds.

Camera and Detection docks are visible together. Measurements include peak sigma versus K and percentage of threshold, patch size versus bounds, compactness versus its limit, native noise, persistence, active patches, maps and recent history. Live camera edits invalidate history/reference and show estimated **Settling** before threshold feedback resumes; charged arrays are reused during repeated reference initialisation. SDK buffer age and per-frame settings association remain unknown. Consequently camera Monitoring starts through a fresh open/readback with empty history/reference; no buffered tuning frame is labelled with the new fixed evidence snapshot. The short transition interruption and initially short history are deliberate. Synthetic/recorded streams retain valid same-configuration history/reference and reconfirm patches on arming, including an already-active Preview patch and two-frame persistence.

`Session` owns mode state and processes changes on the source thread before frames or at camera wait checkpoints. Stop monitoring therefore also works during a long exposure without a hardware restart. A live readback outside Preview fails before changed frames can reach evidence, and a camera change racing a pending arm request cannot enable capture without a reopen. Preview creates no candidate journal; entry to Monitoring queues the existing session-start record. Existing QA commands explicitly start in Monitoring, preserving their unattended capture behavior.

Tests cover Preview without output, Would-trigger feedback through a real offscreen window, native live controls/readback clamps on the acquisition worker without restart, invalid geometry, history and persistence boundaries, disarm-frame exclusion, a pending-arm race, long-exposure mode changes, fixed evidence metadata, partial clips and simulated disconnects. The connected Mini additionally passed automated real-SDK RAW8/RAW16 window checks of live exposure/gain/offset/bandwidth changes, fresh Monitoring starts, manual native clips, continuing acquisition after disarming and balanced connection cleanup. High-speed mode is tested with the SDK boundary because this Mini does not expose it. Detailed build/hardware results and the limits of settling estimates are in [Preview and Monitoring](docs/preview-monitoring.md).

This refines Feature-10 without closing QHY, physical unplug, manual desktop use, raw-colour hardware or lunar observing acceptance. No dependencies or licence terms change. The complete original proposal and all previous reviews remain above; `implemented features.md` is unchanged.

### QHY runtime discovery and Preview/Monitoring integration — 15 November 2026

The QHY adapter moved to `main` with the user's installed QHY All-In-One driver and DLL as its runtime. `SELENEWATCH_QHY_SDK_DIR` supplies headers for the optional build. Automatic lookup checks the application directory, the vendor's Windows installation directory and the Desktop SDK folder. The camera panel saves an explicit DLL path and reports an unusable path until the observer changes it or restores automatic discovery. The panel and inspection probe report the loaded version and path. The build uses dynamic lookup and includes no QHY runtime, import library, drivers or firmware. Any future bundling requires verifying redistribution terms.

QHY Preview supports reported exposure, gain, offset, USB traffic and transfer speed. The source worker reads back each change and notifies the Session, which resets the detector reference and history. Changes to and from exposures of at least one second restart SDK live video on the same open connection. Layout changes reopen Preview. Monitoring starts with a fresh camera open and an empty reference and history. The Session handles Stop monitoring at the next delivered frame or when the SDK returns without a frame. Bin 1, unknown loss counts and host arrival timestamps remain the QHY evidence contract.

All 11 CTest suites passed in each of eight build configurations. The real QHY runtime probe verified discovery, override and missing or incompatible DLL diagnostics with an empty device list. A combined Release run on the ASI120MM Mini matched all 10 saved native RAW8/RAW16 frames and verified restoration of the original settings. The physical QHY camera, unplug and reconnect, native Bayer validation and lunar sessions remain open. [Runtime details and qualification checklist](docs/qhy-development.md)

---

## Feature-8 — Feature lock and mount guiding

A long session only works if the Moon stays in the field. A mount's lunar rate follows the Moon's mean motion in right ascension. It does not follow the motion in declination, which reaches about a quarter of an arcsecond per second, or half the Moon's diameter in an hour. Polar misalignment, flexure, and refraction add their own drift. Without correction the watched region walks out of the frame, and the observer has to keep nudging the mount.

This feature lets the observer lock on a lunar feature, shows how far it has drifted, and, when asked, corrects the mount with small guide pulses.

Mount control was out of scope in Feature-4 and in the README. This feature reverses that on purpose. The reason is that field drift decides how long an unattended session can run, and the measurement needed to correct it (the image shift) is the same one registration needs later.

### What shapes the design

1. **A correction is a disturbance to the detector.** It moves the image under a held reference, and edges light up in the difference. So corrections are few, slow, and recorded. Guiding keeps the feature inside a tolerance box; it does not chase the seeing.
2. **A mount command is a physical action.** SeleneWatch sends guide pulses and nothing else. A pulse ends by itself, so a crash or a lost connection cannot leave the mount moving. Slew, sync, park, tracking on or off, axis rates, and rate offsets are never sent.
3. **A wrong measurement must not move the telescope.** No command is sent on a weak match, a lost lock, or a mount state the guider does not expect. When in doubt the guider stops and says why.
4. **The measurement is useful without a mount.** The lock and the drift readout stand alone. They tell the observer when to nudge by hand, and they put the field offset on record.
5. **It is testable without hardware.** The loop is closed in tests with a drifting synthetic scene and a simulated mount.

### Part A — lock and drift readout (no mount)

**Lock.** The observer drags a rectangle on the preview, or clicks to get a default box. `FeatureLock` keeps that region as a template, with the position it was taken from. A large region is binned by a whole factor so the template is at most 96 pixels on its longer side. A Bayer mosaic is always binned by an even factor, at least 2×2, so the colour pattern does not enter the match. The preview needs a mapping from widget to frame coordinates; the blip of Feature-6 adds it.

**The region must be lockable.** A flat or saturated region has nothing to match. A straight piece of limb or terminator fixes the position across the edge and not along it. At lock time the gradients of the template are checked in both directions. A region with too little contrast, or with structure in only one direction, is refused with that reason.

**Measurement.** A few times a second the guide thread takes the latest published frame and finds the template in a search window around the last found position. The match is a zero-mean normalised cross-correlation in plain loops, which does not depend on gain, exposure, or bit depth. A parabola through the peak and its neighbours gives the sub-pixel position. A measurement is valid when the peak score is above `kMinLockScore` (starting value 0.6) and the peak is not on the edge of the window.

**Smoothing.** Seeing moves a single frame by an arcsecond or two at random. The drift estimate is the median of the valid measurements of the last few seconds. Decisions use the estimate, never one measurement.

**Lock lost.** When valid measurements stop for longer than `kLockLostSeconds` (cloud, a bumped mount, the feature out of the window), the state is "Lock lost". The search widens for a while. If the feature is found again the lock resumes. Otherwise it stays lost until the observer locks again.

**Shown.** A box on the preview at the lock position and a second one at the found position. The status line shows the offset in pixels, the score, and the state. Once a calibration exists the offset is also shown in arcseconds.

**Recorded.** `events/guiding.txt` gets one line per second while a lock is held: UTC time, frame index, offset, score, state. The writer thread appends it; the guide thread never touches the disk.

### Part B — the guiding loop, on a simulated mount

**One narrow mount type.** It connects and disconnects, reports a state (connected, tracking, slewing, parked, side of pier, whether it can pulse-guide), sends one pulse (north, south, east, or west, for a number of milliseconds), and says whether a pulse is still running. It has no other motion. Two implementations exist from the start, the simulated mount and the ASCOM adapter of Part C, so the interface is justified.

**Simulated pointing.** `SimulatedPointing` is a small object holding where the telescope points relative to the Moon. A drift rate moves it. Pulses from `SimulatedMount` move it back at a guide rate, with an optional declination backlash. The synthetic source paints the disk at that offset, turned by a camera angle. The synthetic scene gains a few fixed crater-like features, because its present texture repeats every 78 pixels and a repeating pattern cannot test a lock.

**Calibration.** Guiding needs to know which way the image moves for each pulse direction, and how far per millisecond. That is measured, not entered. With the lock held and guiding off, the guider pulses west until the feature has moved a set distance, returns east, then does the same north and south, taking up the declination backlash first. The result is two image vectors, one per mount axis. Calibration fails, with the reason, if the feature does not move, if the two vectors are far from perpendicular, or if the lock is lost on the way. The result covers camera angle, mirror flips, plate scale, and guide rate in one measurement. It is kept for the run and is tied to the side of pier it was made on.

**Control.** The rule is a tolerance box with a pause.

- While the estimate is inside `kGuideTolerancePx` on both axes, nothing is sent.
- When it leaves the box, one pulse per axis is sent, sized from the calibration to remove `kGuideGain` of the error (starting value 0.7) and never longer than `kMaxPulseMs`. One axis moves at a time.
- After a pulse the guider waits for the pulse to end, for a settle time, and for a fresh estimate, before it decides again.
- Declination is not reversed for a small overshoot. The Moon's declination drift keeps one sign for days, and each reversal costs the backlash.

The decision is a plain function of the estimate, the mount state, and the time. It has no thread and no clock of its own, so a test can step it.

**Speed of a correction.** A pulse moves the image at the mount's guide rate. At half sidereal rate and 2 arcseconds per pixel that is about 0.13 pixels per frame at 30 fps, which is less than the seeing. The calibration measures this number, and the window shows it. If it is more than `kMaxGuideSpeedPxPerFrame`, guiding refuses to start and asks for a lower guide rate on the mount.

**Nothing in guiding assumes a telescope or a camera.** SeleneWatch is meant for many observers and many combinations, so the guider is given no focal length and no pixel size. Everything it needs it measures in the calibration, and its limits are checked against those measurements. The example below shows why the limits exist; it is a worked case, not a target configuration.

**A worked example at long focal length.** With 3.75 µm pixels on a 2350 mm telescope the scale is 0.33 arcseconds per pixel and the field is 7.0 by 5.3 arcminutes. That is a high-resolution setup, dominated by the seeing. Three things follow.

- The declination drift alone, up to 0.27 arcseconds per second, is 0.8 pixels per second. A feature in the middle of the frame reaches the edge in about ten minutes. Without guiding, a session at this focal length is short.
- At half sidereal rate a pulse moves the image 23 pixels per second, 0.76 pixels per frame at 30 fps. That is too fast for the detector. The mount's guide rate has to be set near a tenth of sidereal, which gives 0.15 pixels per frame. The check above is what catches this.
- A tolerance of a few pixels would be about one arcsecond, smaller than the seeing, and the guider would chase noise. At this scale the box is tens of pixels. This is why the tolerance is better stated in arcseconds or as a fraction of the field (see the open decisions).

A shorter telescope scales all three numbers down in proportion to its focal length.

### Part C — the ASCOM adapter

ASCOM is the driver layer almost every mount on Windows provides, so it is the first real mount. The adapter talks to the installed driver through late-bound COM (`IDispatch`). The driver is found at run time by its ProgID, chosen with ASCOM's own chooser dialog. No ASCOM code is copied into the repository or linked at build time.

- The adapter reads `Connected`, `CanPulseGuide`, `Tracking`, `Slewing`, `AtPark`, `SideOfPier`, `AlignmentMode`, the guide rates, and `IsPulseGuiding`. It writes `Connected` and calls `PulseGuide`. It uses nothing else.
- Some drivers block in `PulseGuide` until the pulse ends; others return at once. Both work, because all mount calls are on the guide thread and the guider waits for `IsPulseGuiding` to clear.
- The driver object is created and used on the guide thread only (COM apartment rules).
- It is built behind its own CMake switch, like a camera adapter. Without the ASCOM Platform installed the app still builds, and the mount list shows the simulated mount only.
- The ASCOM Platform's license and redistribution position is checked and recorded in `THIRD_PARTY_LICENSES.md` before the adapter is merged.
- **Known risk:** SeleneWatch is a 64-bit program, and a 32-bit in-process driver cannot be loaded into it. Connecting to one fails with a clear message. Drivers that run as their own process are not affected. If this turns out to be common, the second adapter is ASCOM Alpaca (HTTP), which reaches any driver through ASCOM Remote.
- **On the development machine the risk does not apply.** It has ASCOM Platform 7.1, and every telescope driver installed on it (EQMOD, GS Sky, Device Hub, and the simulators) is registered as its own process. The OmniSim telescope simulator is installed and is the first target for this part; the observer's mount driver follows.

### Evidence

Guiding changes no pixel, so Evidence rules 1 to 8 stand. It adds rule 9: **mount corrections are recorded.**

- Every pulse is a line in `events/guiding.txt`: UTC time, direction, duration, the estimate that caused it, and the mount state. Calibration pulses are logged the same way and marked as calibration.
- A clip's metadata records the guiding state at the trigger (off, locked, guiding, lock lost), the field offset nearest the trigger, and every pulse that falls inside the clip's span.
- A candidate whose trigger falls inside a pulse or its settle time is marked "during mount correction" in `candidates.txt` and in the clip. It is still a candidate and is still saved (Evidence rule 5). The mark tells the reviewer that the image was moving.
- The writer does the matching. It already receives clips, candidate lines, and guide lines in order, so it compares their times when it writes. `EventCapture` and the detector know nothing about the mount.

### Threads and ownership

| Thread | Owns and runs | Must never |
| --- | --- | --- |
| Guide thread | The template, the measurements, the estimate, the guiding decision, the calibration, and the mount connection | Sit on the frame path; it takes the latest frame and skips the rest |

- The source thread offers the latest `FramePtr` through a one-slot mailbox, exactly as it does for the preview. This is why the feature needs the shared frames of Feature-7.
- A driver call that hangs stalls the guide thread only. Acquisition, detection, and the window continue. The window shows "Mount not responding" when a call exceeds a time limit.
- The window sends requests to the guide thread (lock, unlock, calibrate, guide on or off, connect) and receives status. It holds no guiding state of its own.

### Safety rules

1. Guiding is off at every start. The observer turns it on, and only with a valid lock, a connected mount, and a calibration.
2. Only guide pulses are sent, each no longer than `kMaxPulseMs`.
3. No pulse is sent unless the mount reports that it is connected, tracking, not slewing, and not parked.
4. No pulse is sent on an invalid estimate or in "Lock lost".
5. A change of side of pier ends guiding and discards the calibration.
6. If `kMaxFruitlessCorrections` corrections in a row do not reduce the error, guiding stops with "Corrections have no effect". This catches a wrong calibration, a mount that ignores pulses, and a feature that is not what was locked.
7. The total pulse time per minute is capped. Reaching the cap stops guiding.
8. Stopping the stream, a source failure, or closing the window ends guiding. Because only pulses are sent, nothing has to be undone on the mount.
9. An alt-azimuth mount (`AlignmentMode`) is refused in this step; see the open decisions.

A stop by rules 5 to 7 is not resumed automatically. The observer looks, and turns guiding on again.

### Done when

1. A test locks on a feature of the synthetic scene and moves the scene by a known sub-pixel amount: the measured offset agrees within a tenth of a pixel. The same test passes on a Mono16 scene and on one with half the brightness.
2. A test offers a flat region and a straight edge: both are refused at lock time, each with its reason.
3. A test blanks the scene for longer than `kLockLostSeconds`: the state is "Lock lost" and the guiding decision sends nothing. Restoring the scene restores the lock.
4. A test runs calibration against the simulated mount with a camera angle of 30° and a mirror flip: the two vectors match the simulation. With a mount that ignores pulses, calibration fails with its reason.
5. A test runs the stepped loop with a constant drift for a simulated hour: the feature stays inside the tolerance box, the pulse count is close to what the drift and the box predict, and declination is never reversed.
6. Tests for the safety rules: slewing, parked, not tracking, a pier flip, a mount that moves the wrong way, and the per-minute cap each stop or withhold pulses as written above.
7. A test fires a flash during a pulse: the candidate is saved and marked "during mount correction", and the clip lists the pulse.
8. By hand, with the synthetic source and the simulated mount: lock, calibrate, turn guiding on, and watch the drift readout stay in the box while `guiding.txt` fills.
9. By hand, with the ASCOM telescope simulator: connect through the chooser, calibrate, and guide. Then the same on a real mount under the Moon, with the readout and the pulse log checked against what the mount did.

### Out of this step

- Slewing to the Moon, goto, plate solving, or any pointing model.
- Rate offsets or axis-rate commands. They would remove a steady drift without pulses, but they persist after a crash; see the open decisions.
- Guiding through a camera's ST-4 port. It gives no mount state, so safety rule 3 cannot be checked.
- Alt-azimuth mounts and field rotation.
- Using the measured shift to align the detector's reference. That is registration (Stage 12). The shift is recorded so that it can be added later.
- Saving a calibration between runs. It waits for the settings page.

### Open decisions

- **Template refresh.** Shadows near the terminator change over an hour, and the score will fall. The proposed rule is to replace the template with the current patch at the matched position when the score has stayed low but valid for some minutes, and to log each refresh, since each one can shift the lock point by a fraction of a pixel. It is added only if a real session shows the score decaying.
- **Rate offsets.** If pulses turn out to disturb the detector on real data, a mount that accepts tracking-rate offsets could be steered without pulses. That needs a watchdog on the mount side or an explicit decision to accept a rate that outlives a crash.
- **Alt-azimuth mounts.** The image axes turn against the mount axes through the night, so one calibration does not last. Either recalibrate on a timer or compute the rotation. Decided when someone needs it.
- **Tolerance in arcseconds.** The starting values are in pixels. The observer's setup already shows that pixels are the wrong unit: the same box is one arcsecond on the C9.25 and several on a short telescope. The calibration gives pixels per millisecond of pulse, not arcseconds per pixel, unless the mount reports its guide rate. The choice is between arcseconds (from the reported guide rate, or a focal length the observer enters) and a fraction of the field (which needs neither). Decided in Part B.

### Order

Part A needs the shared frames of Feature-7 and real recordings to try a lock on (Feature-6), and can start once those exist. It reuses the preview coordinate mapping that the blip of Feature-6 adds. Part B follows and needs no hardware. Part C needs the ASCOM Platform and is only meaningful with a camera (Feature-10). Parts A and B can run alongside Feature-9 and Feature-5.

### Part A implementation — 15 November 2026

Part A is built. Parts B and C are not started. No mount code exists yet.

**Where it lives.** `guiding/` has one job, the lock, and depends only on frames: `FeatureLock` (template, lockability check, search), `LockTracker` (the steppable state of one lock: last found position, the median estimate, the lost-lock rule), and `Guider` (the guide thread, its newest-frame mailbox, requests, and the guiding log lines). The `Session` owns the `Guider`, beside the writer it feeds. It offers each published frame after detection and does nothing more when no lock is held or requested. The window has a **Guiding** dock (View → Guiding), lock and found boxes on the preview, and a `Lock:` readout in the status bar. It holds no lock state.

**Choosing a region.** A click already selects a pixel for the test flash and the detection probe, so it stays that way. A **drag** of more than 5 screen pixels selects a region and locks on it at once. **Lock at selection** locks a 64 × 64 box centred on the selected pixel; this is the plan's "click for a default box". A lock taken while the window shows a slightly older preview frame uses the newest frame; the feature moves far less than a pixel in that time.

**Lockability, as built.** All are measured on the binned template and reported in the panel and in `guide_lock`.
- *Saturation:* refused when more than half the region's pixels are at the stream's highest code.
- *Contrast:* the template's standard deviation divided by the pixel noise. The noise comes from a 3 × 3 operator that is a second difference across times a second difference down. Smooth shading and ramps give it almost nothing and white noise gives six times its standard deviation; the median of its magnitude is used. A first try with neighbouring-pixel differences counted crater detail as noise and refused good regions. The threshold is 3: with noise in template and frame, a perfect match then scores about 1 − 1/c² = 0.89, safely above `kMinLockScore`; a flat region measures about 1.
- *Structure:* the eigenvalues of the summed gradient outer products, less the share the noise alone contributes. Refused when the weaker is below 0.1 of the stronger. Upright and tilted straight edges are refused with that reason.
- The region is clipped to the frame and must be at least 8 × 8 binned pixels on each side, so a long thin strip is refused.

**Searching, as built.** A Bayer mosaic is binned by an even factor of at least 2. The search base on a mosaic is kept at an even offset, so each block holds the same arrangement of colour sites as the template's blocks. Each search window's mean and variance come from integral images; the cross term is a plain loop over the template.

**Starting values.** Measuring interval 0.2 s of *source* time, so a recording played fast measures as it did at the telescope, and the CPU limit only skips more frames. Estimate window 3 s, at least 3 valid matches. Track radius 24 px; after `kLockLostSeconds` = 2 s without a valid match the state becomes *lock lost, searching* with a 64 px radius around the last found position. A single match while searching could be a look-alike, so the lock resumes only when two consecutive matches agree within 3 px. After `kSearchSeconds` = 60 s of searching the state becomes *lock lost* and nothing more is measured until the observer locks again.

**Across runs.** The lock survives Stop and Start, including the camera reopen when Monitoring starts. A restarted stream, a loop boundary, or a clock that goes back starts a fresh estimate and fresh timers. A frame of another size, format or colour pattern releases the lock with that reason.

**Recorded.** `guiding.txt` sits beside `candidates.txt`. Like the candidate record, it is written only while Monitoring; Preview writes nothing. Lines carry the frame's UTC time: `guide_lock` (region, binning, contrast, structure, saturated share), `guide_refused`, `guide_state` (each change, with the reason), `guide_offset` (one per second of source time: state, region and binning, so the line stands alone when the lock was taken in Preview; latest dx, dy, score, valid; the estimate or `estimate=none`; samples) and `guide_unlock`. The writer appends them in order with its other work. A batch that cannot be written is counted in `WriterUsage::guidingWriteFailures` and shown in the Guiding dock. It is not reported as a broken candidate record.

**Tests.** `SeleneWatchGuidingTests` (CTest `guiding`) uses a scene of 360 fixed pseudo-random crater-like blobs with noise. It does not use the synthetic source's texture, which repeats every 78 px.

| Done-when item | Result |
| --- | --- |
| 1. Sub-pixel shift, Mono8 / 12-bit Mono16 / half brightness | worst error 0.020 / 0.017 / 0.041 px over five shifts up to 7.3 px (limit 0.1) |
| also: 2 × 2 binned region; RGGB mosaic | 0.015 px; worst 0.053 px |
| 2. Flat region; upright and tilted straight edge | refused for contrast; refused as one direction |
| 3. Blank longer than `kLockLostSeconds`, then restored | Searching, no estimate; restored after two agreeing matches 36 px away; *lock lost* after 60 s of searching |

The tests also cover the median rejecting one outlier, old matches leaving the window, a match on the window edge being invalid, restart and layout change, and the guider writing nothing in Preview and once per second in Monitoring. A window test drags a lock on the synthetic source, unlocks it, then locks again through the selected pixel; Preview leaves the output folder empty.

**Real recordings (manual probe).** `SeleneWatchProbe lock INPUT OUTPUT.csv [X Y W H]` locks on the first frame and follows the feature at the guider's rate, reading only the frames it measures. Without a region, it picks the most lockable 64 × 64 box of a grid. Debug build:

| Recording | Frames, span | Searches valid | Score min / median | Drift (linear fit) | Scatter about the fit | Search time |
| --- | --- | --- | --- | --- | --- | --- |
| 2015.12.19 C9.25, `Moon_180548.avi`, 8-bit | 500, 27.6 s | 124 of 124 | 0.975 / 0.988 | +1.10, −0.82 px/s | 1.24, 1.49 px RMS | 24 ms |
| 2015.12.21 8" Newtonian, `Moon_165104.ser`, 8-bit | 714, 38.7 s | 177 of 177 | 0.986 / 0.991 | −1.29, −0.44 px/s | 1.89, 2.44 px RMS | 24 ms |

Findings for Part B:
- The field drifted 1.4 px/s on both nights. At 0.33″/px that is about 0.45″/s, more than the Moon's declination drift alone. A feature in mid-frame would leave a 1296 px frame in about 8 minutes. This confirms the reason for guiding.
- Single-frame seeing scatter is 1.2–2.4 px RMS. A tolerance box has to be several times this.
- The 3 s median lags a steady drift by about half its window, here about 2 px. The control rule should allow for that lag, or estimate the rate, rather than shorten the window.
- The widened 64 px search costs about seven times a tracking search. In a Debug build that is roughly 0.2 s per search, which is acceptable on the guide thread.

Still open for Part A: the earthshine side (no recording yet), a terminator region over an hour (template refresh, see the open decisions), and a check by hand at the telescope with the ZWO camera.

### Part B implementation — 15 November 2026

**Where it lives.** `guiding/mount.h` is the narrow mount type: connect, disconnect, state, and one guide pulse. `SimulatedPointing` and `SimulatedMount` are the simulation. `Calibrator` and `GuideController` are plain state machines, stepped with a `GuideObservation` (time, lock, estimate, mount state, frame interval). Each returns a `GuideDecision`: a pulse to send, and whether to restart the estimate. Neither has a thread or a clock. `Guider` (the guide thread) owns the mount, the calibration, and both machines; it reads the mount, steps the active machine, sends its pulse, and records it. The window's Guiding dock has Mount and Guiding sections and holds no guiding state.

**The simulation.** The offset is kept in arcseconds along RA and Dec. Defaults are 0.10″/s RA and 0.25″/s Dec drift, a guide rate of 3.75″/s (a quarter of sidereal), 1″ per pixel, and a 30° camera angle. Declination backlash and a mirror flip are optional; so is a mount that ignores pulses, as a test fault. Connecting the simulated mount activates the pointing and disconnecting freezes it, so the synthetic Moon moves only while that mount is in use. The synthetic scene gained 14 fixed crater-like features (dark floor, bright rim) in a ring between 0.25 and 0.85 of the radius, clear of the centre and of the fixed flash. The disk, its texture, the craters, and the flash are painted at the pointing's offset; the pacing marker stays fixed in the frame.

**Calibration, as built.**
- Settle 1 s, then a fresh estimate of at least 8 matches.
- West in 500 ms steps until the feature has moved 25 px (at most 30 s), then a fresh estimate. East for the same pulse time, then another fresh estimate.
- The two legs share the field's own drift, so their sum gives the drift and their difference the west vector, with the drift removed.
- The backlash is taken up by pulsing north until the feature moves 4 px beyond the drift (at most 10 s). Then a north leg is measured the same way, less the drift, and the mount returns south for the north and backlash time together.
- Fails, with the reason, when a leg moves the feature less than 8 px, when the two axes are more than 20° from perpendicular, when the lock is lost, when the pier side changes, when the mount may not be pulsed, or when a pulse overruns by 10 s.
- The result records both vectors, the drift, the axis angle, the backlash time, the pier side, and arcseconds per pixel when the mount reports its declination guide rate.

**Control, as built.**
- The estimate is split along the two calibrated mount axes. The tolerance box applies to each *mount* axis, not to the image's x and y, since corrections are made per mount axis.
- When an axis component passes the tolerance, a pulse removes 70 % of it. Pulses are 20–1500 ms; RA goes first and declination after it ends.
- After the pulses, the guider waits for each to end (time and `IsPulseGuiding`), settles 1 s, restarts the estimate, and waits for a fresh one.
- A declination pulse opposite to the last one is withheld unless the error exceeds twice the tolerance.
- A correction is fruitless when the fresh error is not smaller than before; three in a row stop guiding.
- Pulse time in any minute is capped at 20 s.
- A pulse is refused when it would move the image more than 0.25 px per frame, measured from the calibration and the frame interval.

**Open decision closed: the tolerance unit.** The observer sets the tolerance as a share of the frame's shorter side (default 3 %, so 14 px on the 480-line synthetic frame and 29 px on the 960-line cameras). The dock shows it in pixels, and in arcseconds when the calibration has an image scale. This needs neither a focal length nor a guide rate. The finding from the recordings (1.2–2.4 px of seeing scatter at 0.33″/px) puts the default well above the scatter.

**Evidence, as built.** Every pulse goes to the writer as a `GuidePulseRecord` (start, duration, settle, direction, calibration or guiding). Its `guide_pulse` line in `guiding.txt` is written only while Monitoring and gives the estimate, the last match, the RA and Dec error, and the mount state. The once-per-second `guide_offset` line also carries a `GuideStateRecord`. The writer keeps 15 minutes of both and does the matching itself, as the plan says:
- a candidate whose trigger falls inside a pulse or its settle time gets `during_mount_correction=yes` in `candidates.txt` and on its `event.txt` trigger line;
- `event.txt` gains `guiding_at_first_trigger` (the nearest state record within 2 s, or "no lock record") and `mount_pulses_in_clip` with one `mount_pulse` line per pulse overlapping the clip.

`EventCapture` and the detector know nothing about the mount. Calibration and guiding starts and stops, mount connects and disconnects, and failures are also logged.

**Ownership and threads.** The mount is created by a factory on the guide thread, used only there, and released there when the guider ends. While a mount is connected, the guide thread wakes at least every 100 ms to follow pulses. It reads the mount's state every step while calibrating or guiding, and once a second otherwise. A mount call running for more than 5 s shows "Mount not responding"; the window also polls once a second, because a hung call publishes nothing. `Session::start` and `Session::stop` end calibration and guiding (safety rules 1 and 8). The lock and the calibration survive a restart; a new lock or an unlock ends guiding. Disconnecting discards the calibration.

**Tests (`guiding`, 28 cases, about 4 s).**

| Done-when item | Result |
| --- | --- |
| 4. Calibration, 30° camera angle; mirrored with 20″ backlash | west −3.236, −1.903 px/s against −3.248, −1.875 simulated; mirrored 3.250, 1.822 against 3.248, 1.875; axes within 5° of 90°; 1.0″/px recovered; backlash 6.5 s taken up (20″ at 3.75″/s = 5.3 s) |
| 4. A mount that ignores pulses | fails: "does not respond to pulses" |
| 5. One hour of constant drift, 10 px tolerance, 0.5 px seeing noise | worst 10.4 px RA, 10.9 px Dec; 222 pulses against 180 predicted; no declination reversal |
| 6. Slewing, parked, not tracking, pier flip (calibration discarded), cannot pulse-guide, alt-azimuth | each stops with its reason and sends nothing |
| 6. A mount that moves the wrong way; the per-minute cap | "corrections have no effect" after three; "cap" |
| 6. Lost lock or invalid estimate | no pulse |
| 7. A flash during a pulse | saved, marked `during_mount_correction=yes`; its clip lists the pulse and the guiding state; a later clip lists none |

Also: the simulation's pulses and backlash; a guide rate too fast for the frame rate is refused. The window test connects the simulated mount, starts a calibration, disconnects, and finds the output folder empty in Preview.

**Through the real threads (done-when 8, by tool).** `SeleneWatchProbe guide-sim OUTPUT 180` runs a Monitoring session on the synthetic source with the simulated mount and the full frame path. It locks on the most lockable 64 × 64 box, calibrates, and guides for 180 s (Debug build):
- Calibration took 46.5 s. It measured west −3.247, −1.874 px/s against −3.248, −1.875 simulated, and north 1.872, −3.257 against 1.875, −3.248; axes 89.9° apart, 0.998″/px, 0.126 px per frame.
- The lock held in all 178 one-second samples.
- From where guiding started, the field stayed within 9.8 px in RA and 2.9 px in Dec (tolerance 14.4 px). Unguided, it would have drifted 18 and 45 px.
- Each correction was one 1500 ms north pulse about every 22 s. The pulse cap limited each correction to 5.6 px, so the field was held at the edge of the box rather than brought back to centre, as a tolerance box should.
- `guiding.txt` recorded every calibration and guiding pulse.

**Finding: field motion triggers the detector on the synthetic scene.** In that run the detector fired from 2.7 s after the simulated mount connected, before any pulse, and kept firing. It produced 26 candidates in chained clips, 9 of them correctly marked `during_mount_correction=yes`. The cause is the scene: the new craters have sharp rims on a noise-free render, so the per-pixel noise there is about 1.5 ADU, and 0.27 px/s of drift is many sigma against a 2 s reference. Real frames carry seeing motion and sensor noise in the noise model, but whether steady drift and guide pulses disturb the detector on real data is exactly design point 1 of this feature. It has to be checked on the first guided lunar session, before trusting unattended candidates during guiding. If they do disturb it, the open decision on rate offsets, or registration (Stage 12), is the remedy.

### Part C implementation — 15 November 2026

`AscomMount` (`guiding/ascom_mount.cpp`) uses late-bound COM by ProgID. It reads and writes only the members listed in Part C; DISPIDs are looked up once per member. The driver is created on the guide thread, in the multithreaded apartment. Errors carry the driver's own exception text. A driver that cannot be created gets the 32-bit in-process explanation. Optional members (`SideOfPier`, `AlignmentMode`, guide rates) stay unknown when a driver does not implement them. **Choose…** opens `ASCOM.Utilities.Chooser` on the GUI thread, and the chosen ProgID is remembered. The CMake option `SELENEWATCH_WITH_ASCOM` is on by default for Windows; it needs no SDK and links only `ole32` and `oleaut32`. Without the Platform, the dock offers the simulated mount only. License position: [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) (Platform CC BY-SA 3.0; nothing distributed or linked).

Checked by hand with `SeleneWatchProbe ascom ASCOM.OmniSim.Telescope OUTPUT.txt`, from a 64-bit worker thread:
- Driver created in 335 ms; the first full state read took 34 ms.
- OmniSim reports German equatorial, pier east, `CanPulseGuide`, guide rates of 0.004178°/s (1× sidereal), and tracking off.
- `PulseGuide` returned within 12 ms each time (an asynchronous driver), and `IsPulseGuiding` cleared about 390 ms after each 300 ms pulse in all four directions.
- Safety rule 3 correctly reported "not tracking", so the guider would have refused to pulse.

Still open for Part C, by hand: connecting through the chooser in the window; EQMOD with the observer's mount; and calibrate and guide under the Moon. There, check the readout and `guiding.txt` against what the mount did. With OmniSim and a camera the image does not respond to the mount, so calibration correctly fails with "does not respond".

### Guide corrections and the detector on recordings — 16 November 2026

Part B's finding asked whether field motion and guide pulses disturb the detector on real data. Before the first guided session, `SeleneWatchProbe guide-pulses` measured it on five archive recordings: mare, terminator, crater rim, the largest RGB file, and a 104 s mare-and-limb file. It moves a crop of every frame the way corrections move the image, in whole pixels, every 6 s, at 0.05 to 1 px per frame for 0.3 or 1.5 s, and compares the candidates with an unmoved control in the same windows, at K 6, 12, 18 and 24. Method, tables and limits: [docs/guide-pulse-detector.md](docs/guide-pulse-detector.md); every count: [docs/guide-pulse-measurements.json](docs/guide-pulse-measurements.json).

- **At K 12 to 24, corrections at the allowed speeds add almost nothing.** In 648 corrections, no trial had more than one candidate above its control, each extra one fell inside a window the writer marks `during_mount_correction=yes`, and no trial or control had a candidate after a window. At K 18 and 24 nothing fired after start-up, even at four times the speed limit.
- **At K 6, every recording already fires unmoved** (35 to 435 candidates after start-up). Corrections add more, almost all inside the marked windows: 114 against 27 on the mare at the strongest allowed correction. After the windows, trials stay within the control's own range, so the 1 s settle time is long enough here.
- **The 0.25 px per frame limit stays.** At 1 px per frame, the mare and the crater rim fire at K 12.
- **The patch size and shape rules carry part of the protection.** On the RGB file the peak rose to 37.8 σ during corrections (control 13.3 σ) without a candidate.
- **The synthetic finding does not carry over.** The recordings' controls, with their own drift and seeing, are quiet at K 18 and 24. The synthetic scene's sharp, noise-free rims make it far more sensitive to motion than a real frame.

So for guiding, marking is enough on this evidence, and neither rate offsets nor registration is needed. Sunlit terrain, whole-pixel steps and a simulated cadence are its limits. The first guided session under the Moon, on earthshine, is still the check of Done-when item 9.

---

## Feature-12 — An overview of every clip

*Proposed on 16 November 2026, from a discussion with the observer.*

A night can leave dozens of clips, and each has to be judged by a person: a flash on the earthshine, a plane, a hot pixel, a guide pulse. The observer needs to see at a glance what triggered, where, how it changed, and when. The clip's previews do not show that today.

- `01_baseline.png` is the last frame before the onset. `02_event_peak.png` is the frame with the strongest patch, with no mark on it.
- `03_diff_annotated.png` is that frame's difference from the background, with a red box one pixel wide around the strongest patch and its sigma in the corner. A flash patch can be 3 × 3 pixels in a 1280 × 960 frame. The box disappears in a thumbnail and is hard to find at full size.
- `01` and `02` are converted linearly over the whole sample range. On a 12- or 16-bit frame the earthshine is almost black, and a faint flash hardly shows.
- Only the strongest patch is marked. Other triggers in the same clip are not.
- No image carries the time, the frame number, or the clip's flags (during a mount correction, dropped frames, test signal).
- Each image is one moment. A flash appearing and fading, or the path of a moving object, cannot be seen.
- A dark silhouette, such as a plane, the ISS or a bird in front of the sunlit Moon, does not show in a difference that keeps only rises.

### What shapes the design

1. **One image per clip, `00_overview.png`, readable as a thumbnail and at full size.** The existing three previews stay as they are.
2. **The same layout for every clip.** The contents adapt to what happened: a flash, a moving object, a silhouette, or a manual save in which nothing is found.
3. **It is made from the clip's own frames.** A manual save, a clip that continues a long event, and the history before a trigger are covered the same way. The overview does not depend on what the detector held in memory.
4. **It is a display image, not evidence** (Evidence rule 3). The writer makes it while the clip's frames are still in memory, with its own conversion beside the writer code, and charges its buffers to the memory budget.

### The picture

```
┌───────────────────────────────────────────────────────────────┐
│  Main view: the peak frame, stretched so the earthshine       │
│  shows. Rises orange, falls blue, over the image. Each        │
│  trigger in a thick box with ticks pointing at it, numbered.  │
├──────────┬──────────┬──────────┬──────────┬──────────┬────────┤
│ before   │  −0.03 s │   0.00 s │  +0.07 s │  after   │ change │
│ (crop)   │  (crop)  │  (peak)  │  (crop)  │  (crop)  │ (peak) │
├──────────┴──────────┴──────────┴──────────┴──────────┴────────┤
│ 2026-11-16 21:43:07.512 UTC · frame 18 342 · automatic · Moon │
│ 9.8 σ · 14 px · 3 frames, 0.10 s · during mount correction    │
└───────────────────────────────────────────────────────────────┘
```

**Activity.** What changed is measured from the clip's frames with the detector's own per-pixel model: a running mean and variance with the detector's time constant, and its noise floor. The first second of the clip only learns. After that, a pixel is active on a frame when it rises or falls by at least K times its noise, with K taken from the clip's first trigger (the detector's current K for a manual save). For each frame the overview keeps how many pixels rose and fell, where they are, and how far they spread. For each pixel it keeps the largest rise and the largest fall over the clip. A slow drift of the image, unguided, is learned by the running mean as it is by the detector, so it does not paint every crater edge.

**Main view.** The peak frame is the frame with the most activity, or the detector's peak frame when there is one. It is stretched with the display's automatic stretch, so the earthshine and the sky show, and scaled to at most 1280 pixels wide.

- Pixels that rose by at least K are drawn in orange, and pixels that fell by at least K in blue. The stronger the change, the more opaque the colour, so the frame shows through. A flash is an orange dot, a meteor an orange line, a plane against the Moon a blue band with orange dots for its lights, the ISS a thin blue line.
- Each trigger is marked after scaling, so the marks keep their size: a box at least 24 pixels across with a margin around the patch, four ticks pointing at it from outside, and its number when there are several.
- In Sky mode the masked area (Feature-11) is hatched.

**Film strip.** Up to six cells, each a crop enlarged without smoothing, so single pixels stay visible.

- The cells are the frame before the activity starts, up to three frames spread over the activity (always including the peak), and the frame after it ends. The last cell is the change at the peak, rises orange and falls blue.
- Each crop is centred where the activity is on that frame, so the strip follows a moving object. A crop covers the activity's spread with a margin, and is at least 32 pixels across. For a flash every crop is in the same place, and the strip shows it appear and fade.
- Each cell is labelled with its time from the first trigger and its frame number.

**Caption.**

- The UTC time and frame number of the first trigger, the trigger kind (automatic, manual, a continuation), the mode, and the number of triggers.
- The peak in sigma, the patch size in pixels, and how many frames the activity lasted and for how long.
- For activity that moved more than a few pixels: its direction and speed in pixels per second, and in arcseconds per second when the image scale is known.
- Flags: during mount correction, dropped frames inside the clip, test signal, a clip limited by RAM.
- When no activity is found, for example in a manual save, the caption says so, and the main view is the save's frame with no marks.

### Also for recordings and old clips

`SeleneWatchProbe overview <SER file> <PNG file>` makes the same picture for any SER file, without triggers. The tests use it, and the observer can use it on archive recordings and on clips written before this feature. It writes only where it is told, never into a clip folder (Evidence rule 7).

### Evidence

The overview changes no pixel and no evidence file. It is listed in the clip's metadata like the other previews, with the frame it shows as its main view and the K it used. Unlike the other three previews, whose failure fails the clip today, an overview that cannot be made (for example when the memory budget refuses its buffers) leaves a complete clip, with the reason in its metadata. A review aid must not cost the evidence.

### Done when

1. A test fires a one-frame 3 × 3 flash on a dim Mono16 scene. The overview exists, its mark is at least 24 pixels across at full size and still visible when the image is scaled to 320 pixels wide, the strip shows the flash appear and fade in the same place, and the caption gives the UTC time, frame number and sigma.
2. A test moves a bright point across the frame. The main view shows an orange line along its whole path, the strip's crops follow it, and the caption's speed is within 10% of the true speed.
3. A test moves a dark disk across a bright scene and saves it with Save now. The main view shows a blue path, and the strip shows the disk.
4. A test saves a clip with Save now while nothing happens. The overview says that no activity was found.
5. A test drifts the scene at 1 pixel per second with no event. The main view marks almost nothing: fewer than 0.1% of the pixels.
6. A test with two separate triggers in one clip marks and numbers both.
7. A test runs the writer under a tight memory budget. The overview's buffers are charged to it, and a refusal leaves a complete clip with the failure noted.
8. The probe command makes an overview of an archive recording.
9. Measured: the time the overview adds to writing a 10 s full-frame clip, in Release, recorded here.
10. By hand: the overviews of real lunar clips, reviewed by the observer.

### Out of this step

- A browser for the clips in the window (Stage 12).
- An index of a night's overviews in one page or contact sheet.
- Animated previews.

### Order

This feature comes before Feature-11 and Feature-13, so the clips they produce are reviewed with it from the start.

### Implementation — 16 November 2026

Built. Done-when items 1 to 9 pass; item 10, the observer's review of real lunar clips, is open.

**Where it lives.** `recording/clip_overview` measures the activity and draws the picture; it knows nothing of clips or triggers. `EventWriter::writeOverview` turns a clip into an `OverviewRequest` (the first trigger's K and model, its onset, the detector's peak frame, the trigger boxes, and the caption lines) and saves `00_overview.png` after `event.ser` is closed and before the frames are released. `event.txt` gets an `overview:` line: the main frame, K, the active frames and the changed pixels, or why it was not written. `SeleneWatchProbe overview` (`tools/overview_probe`) makes the picture of any recording. No dependency was added.

**Changes from the proposal, and why.**

- **Learning.** The overview learns for the first second of the clip, or until the first trigger's onset if that comes sooner. A clip whose trigger falls in its first second would otherwise show nothing.
- **A run stays in one place.** The first picture of an archive recording (the mare file, K 6) chained the seeing on 29 frames across 3.6 s into one run and reported a motion of 76 px/s. A frame now joins a run only when its activity is within 48 pixels, or four times its spread, of the run's nearest frame; activity elsewhere in between is passed over. A motion is reported only for a run of three frames or more, because two frames can be seeing on neighbouring edges (the RGB file showed this). The run on the mare is now one frame.
- **The change cell** shows the clip's change around the peak, not the peak frame's change alone. For a flash they are the same; for a moving object it shows the path through the crop.
- **No arcseconds per second.** The writer does not know the image scale. It stays open until the scale is known to the writer (the guiding calibration, or an entered focal length).
- **Scale.** A frame narrower than 640 pixels is enlarged by a whole factor; one wider than 1280 is reduced, and each picture pixel then takes the strongest change in the block it covers, so a one-pixel flash survives.
- **Colour.** The main view is debayered as the display does. The strip averages a Bayer mosaic over its 2 × 2 cells, so the filter pattern does not show when enlarged. The activity is measured on the mosaic, as the detector measures it.

**Tests.** A new suite, `overview` (8 tests): a one-frame 3 × 3 flash on a dim Mono16 scene, marked and visible in a 320-pixel thumbnail, with the strip before, at and after it in one place (item 1); a 3 × 3 point at 90 px/s, its path coloured end to end and its speed within 10% (item 2); a dark disk on a bright scene without a trigger, reported as a fall at 120 px/s (item 3); a Save now with nothing in it (item 4); a textured scene drifting 1 px/s, under 0.1% of pixels marked (item 5); two triggers, both marked (item 6); the writer saving the overview beside the evidence; and a budget that refuses the overview's buffers, leaving a complete clip that says `overview: not written: RAM limit` (item 7). Two older writer tests now count four PNG files in a clip folder instead of three. All 13 suites pass in Debug and Release.

**Measured** (Release, Ryzen 9 9955HX, one writer thread; item 9):

| Recording | Frames | Overview |
| --- | --- | --- |
| `2015.10.26 Moon/raw/Moon_200059.avi`, 1296 × 964 Mono8 | 150 / 300 / 450 | 238 / 465 / 636 ms |
| `2012.11.25 moon 25.11.2012/raw/alccd5_00023.AVI`, 1280 × 1024 RGB888 | 300 | 574 to 657 ms |

About 1.4 ms a frame at 1.25 megapixels, so a full-frame clip of 5 s history and 10 s after the trigger at 30 fps adds about 0.6 s to its write. Item 8: the probe made the pictures above, and `SeleneWatchProbe capture` on the crater-rim recording (`2015.12.21 Moon 8 Newt`, K 6) wrote three clips, each with its overview. Their 76, 29 and 32 numbered marks, scattered along the crater rims, show at a glance that those clips are seeing.

---

## Feature-13 — A trigger for darkening

*Proposed on 16 November 2026, from a discussion with the observer.*

The detector counts a pixel only when it gets brighter. That is right for an impact flash. But a plane, the ISS, a satellite or a bird in front of the sunlit Moon is a dark silhouette, and the pixels it covers get darker. Today such a transit is never a candidate. Only its bright parts can fire: a plane's lights against the earthshine, the sunlit ISS beside the Moon, or by chance the shimmer from a plane's exhaust along a crater edge. Transits are among the events the project means to record (PROJECT_DESCRIPTION.md, Section 3), and the observer can catch an unexpected one today only with Save now.

### What shapes the design

1. **The same test with the sign reversed.** A pixel counts as dark when it falls by at least K times its own noise, measured by the same per-pixel model. Dark pixels form their own patches. A rising patch and a falling patch are never merged, even when they touch, because a moving object makes both and each is reported for what it is.
2. **Silhouettes are larger than flashes.** At the observer's 0.33″ per pixel, the ISS at 400 km is about 170 pixels across. A plane 40 km away is several hundred pixels across, and one overhead is larger than the 7′ field. A bird near the telescope is far out of focus: a large, faint, soft shadow. Dark patches have their own maximum size and box ratio.
3. **They cross fast.** The ISS crosses a 7′ field in about a tenth of a second, three or four frames at 30 fps. A plane takes from a few frames to about a second. The persistence rule stays as it is: one frame, or two consecutive frames.
4. **It is measured on recordings before it changes Moon mode.** Seeing darkens a crater edge as often as it brightens it, so the dark side may fire as often as the bright side does on sunlit terrain. Darkening is off by default in both modes until the measurement in Part C decides.

### Part A — dark patches

- A checkbox, **Also trigger on darkening**, in the Detection panel, saved per mode (Feature-11).
- Falling pixels at or above K form 8-connected patches, tested against **Minimum patch** (shared with the bright side), **Maximum dark patch** (starting value 20 000 px) and **Maximum dark box / patch** (starting value 10×).
- The persistence rule, the one-frame option, and the following of a moving patch from frame to frame are those of bright patches.
- A firing dark patch is protected from learning like a bright one, so a silhouette that stops in the field is not learned as background at once. Feature-11's release limit applies to it in Sky mode.
- The search for dark patches has its own bound, like the bright one: four times the maximum dark patch, and at least 4096 pixels.
- The trigger is recorded as `darkening`, with the size, the box, the deepest fall in sigma and in ADU, and the position of the deepest pixel.
- The Detection panel's readouts show the dark side beside the bright side: the deepest fall in sigma, and the size of the largest dark patch.

### Part B — large darkenings

A silhouette larger than the maximum dark patch, such as a plane overhead or a bird filling the field, darkens a large share of the frame. Feature-11 Part B adds a trigger for a large share that rises; this part adds the same for a share that falls, `kDarkeningShare` of the unmasked frame. It is off by default in both modes, because a cloud edge crossing the field does the same, and the first measurements decide whether it is worth having.

### Part C — measurement on recordings

The probe that measured guide corrections (`docs/guide-pulse-detector.md`) runs the same five archive recordings with darkening on, at K 6, 12, 18 and 24.

- The count of dark candidates against bright candidates, per recording and per K, after start-up.
- A synthetic silhouette injected into the same recordings: a dark ellipse at the size of the ISS and of a distant plane, crossing in 3 and in 15 frames, at several depths. The share of crossings that fire, per K.
- The result is written in `docs/darkening-trigger.md`, with every count in a JSON file beside it, and summarised here. It decides whether darkening is on by default in Moon mode, and the starting values of the dark limits.

### Evidence

Darkening changes no pixel. A dark trigger is a candidate like any other: it is logged in `candidates.txt` with its kind, saved as a clip, and described in `event.txt` with the dark limits in force (rules 5 and 8).

### Done when

1. A test darkens a 5 × 5 patch for two frames on a bright synthetic scene. With darkening on, it fires as `darkening`; with it off, nothing fires. The existing flash tests pass unchanged.
2. A test moves a dark disk 40 pixels across a bright scene at 30 pixels per frame. One clip, with its triggers recorded as `darkening`.
3. A test puts a rise and a fall side by side on one frame. Two patches, one of each kind, never merged.
4. A test darkens 30% of the frame for three frames with the large-darkening trigger on: one trigger. A darkening over 30 s fires nothing.
5. A test fills the frame with dark pixels beyond the search bound. The search stops at the bound and says so, as the bright search does.
6. The overview (Feature-12) of a dark trigger shows the path in blue.
7. Part C is measured and recorded, and the defaults are set from it.
8. By hand: a real transit, a plane or a predicted ISS pass, recorded and reviewed.

### Out of this step

- Telling a plane, a satellite, a bird and a cloud apart.
- Predicting ISS and satellite transits, and recording around a predicted time. That is continuous recording (PROJECT_DESCRIPTION.md, Section 7).

### Order

After Feature-12, so dark triggers are reviewed with the overview. Part A and its tests first, then Part C on recordings, then the defaults. Part B shares its code with Feature-11 Part B and is built after it.

### Implementation — 16 November 2026

Parts A and B are built; Part C is measured below. Done-when items 1 to 6 pass; item 8, a real transit, is open.

**Where it lives.**

- `DetectionSettings` gains `darkening`, `maxDarkPixels`, `maxDarkBoxRatio` and `darkeningShare`, saved per target. All are off by default in both modes, so the detector is unchanged unless the observer turns them on.
- `FlashDetector`'s threshold pass also collects the pixels that fall by K, with their own search bound. One patch search now serves both signs: it is given a sign's pixels, its limits and its patches from the frame before, so a rising and a falling patch are never merged and each is followed only by its own kind. Rises go through exactly the steps they went through before; every earlier detector test passes unchanged.
- A dark patch is a `ChangeKind::Fall`. Its pixel count, `peakSigma` and `peakAdu` describe the fall: its size, its depth in sigma and its (negative) difference. It is protected from learning like a bright patch, and the release limit applies to it. The clip's peak preview stays the strongest rising patch, because `03_diff_annotated.png` shows a positive difference; a clip of falls gets its picture from the overview.
- The large brightening of Feature-11 and the large darkening share one rule, with a state each. Either one holds the whole frame from learning while it lasts.
- The frame reports the dark pixels, the deepest fall, the largest dark patch, and whether the dark search was stopped at its bound. The Detection panel shows these under its darkening controls, at the bottom of the panel, rather than beside the bright readouts as proposed; that keeps the bright readouts' reserved room unchanged.
- `event.txt` and `candidates.txt` record a dark patch as `kind=darkening fall_adu=…`, a large darkening as `kind=large_darkening share=… median_difference_adu=…`, and the dark settings when they are on (`darkening=yes max_dark_pixels=… max_dark_box_ratio=…`, `darkening_share=…`). The overview marks dark patches like bright ones and names the trigger in its caption.

**Tests.** A new suite, `darkening` (5 tests):

- **One dark patch (item 1):** a 5 × 5 patch darkened for two frames fires once, as `Fall`, with its size, box and depth, only when darkening is on.
- **A crossing (items 2 and 6):** a dark disk 40 pixels across crosses at 30 px a frame and makes one clip of `Fall` triggers. Its overview reports a fall that moved, with the path in blue, and `event.txt` records `kind=darkening` and the dark settings.
- **Rise and fall together (item 3):** a rise and a fall touching on one frame are two candidates, one of each kind.
- **Large darkening (item 4):** 30% of the frame darkened for three frames fires once as `LargeFall`. A darkening of 25% over 30 s fires nothing.
- **Search bound (item 5):** 5000 dark pixels with a 100-pixel maximum dark patch stop the dark search, and the frame says so. A flash elsewhere in the frame still fires.

The window test also checks that darkening is saved per target. All 15 suites pass in Debug and Release.

**Two findings from writing the tests.**

- In a small test frame a large darkening can also pass as a dark patch: 30% of 100 × 100 is 3000 pixels, under the 20 000-pixel limit. At full frame the 5% share is about 61 000 pixels, far above the limit, so one darkening does not fire twice there.
- When half the frame darkens, the frame's noise floor, a robust median, rises with it, and a flash elsewhere is no longer at K. That is the noise floor doing its job. It means a very large darkening deafens the detector for that frame.

### Part C, measured on recordings — 16 November 2026

`SeleneWatchProbe darkening` ran the five archive recordings of `docs/guide-pulse-detector.md` with darkening on, at K 6, 12, 18 and 24. It also injected elliptical silhouettes crossing the frame: 60 × 24 and 160 × 60 px, in 3 and in 15 frames, at depths of 30%, 60% and 90%. Method, tables and limits: [docs/darkening-trigger.md](docs/darkening-trigger.md); every count: [docs/darkening-measurements.json](docs/darkening-measurements.json).

- **At K 12 and above, darkening adds nothing to an unchanged field.** No control and no injected run had a dark candidate outside the crossings.
- **At K 6, the dark side fires less than the bright side, but not never:** 1 to 170 dark candidates against 77 to 514 rising ones. That is up to half again as many on the terminator and the long recording.
- **A near-black silhouette is caught at K 12.** At 90% depth every crossing fired on four of the five recordings, at both sizes and both speeds; the long one caught 52 of 68. At 60% depth K 12 still catches most; at 30% only the RGB recording caught any.
- **The defaults it sets.** Darkening stays off in both modes, because at the default K of 6 it adds candidates and Moon mode is to behave as before. An observer who wants transits turns it on, at K 12 or more on sunlit fields. The dark limits keep 20 000 px and 10×. Large darkening stays off, with nothing yet to measure it on.

Done-when item 7 is met. The archive holds no earthshine and no real transit, so a real transit (item 8) remains the test.

---

## Feature-14 — The full session record

*Proposed on 16 November 2026, from a discussion with the observer. This is Stage 11 of PROJECT_DESCRIPTION.md.*

Three things the record still lacks. A predicted event, such as an ISS transit, a lunar occultation or a graze, can only be caught today with Save now and a few seconds of history; Section 7 plans a continuous recording for them. A clip's time is a number without the evidence of how far to trust it (Section 5). And a clip does not say where it was observed from or with what (Evidence rule 8).

### What shapes the design

1. **A recording never loses a frame silently.** It takes every frame from its start to its end. If the disk cannot keep up or fills, the recording stops at once, finishes its file, and says why (Section 6).
2. **Nothing on the frame path waits.** The recording has its own writer thread and queue, like the clip writer. The clock check runs on its own thread.
3. **Detection keeps running during a recording.** A clip written meanwhile names the recording (Section 7).
4. **Contacting the internet is the observer's choice.** The clock check against an NTP server is off until turned on.

### Part A — continuous recording

- A **Record** button beside Save now, enabled while Monitoring. Every frame from the first press to the second goes into one SER file, unchanged, with its UTC time. Stopping monitoring or the stream, or the end of a recording being played, ends it too, with that reason.
- **A scheduled recording** for predicted events: **Record from** a UTC time **for** a number of seconds. Armed while Monitoring, it starts on the first frame whose time reaches the start and ends on the first frame at the end. It goes by frame times, so it also works, and is tested, on a recording being played.
- **Files:** `events/recordings/<UTC stamp>/` holds `recording.ser`; `frames.txt`, one line per frame with its index, UTC time and any test mark; and `recording.txt`, with what `event.txt` holds for a clip. That is the source, the camera settings, the layout, what the time means, the site and instrument, and the time record. It adds the start and end, the frames written, the dropped-frame gaps, the write rate, why it ended, and `complete: yes` last.
- **Its own writer.** Frames are shared, not copied, into a queue with a byte allowance of a quarter of the RAM ceiling. When the queue is full the disk is not keeping up: the recording stops with `disk too slow`. The disk reserve (Feature-11) is checked every second; below it the recording stops with `disk reserve`.
- **A crash leaves a readable file.** The SER header's frame count is brought up to date every second and `frames.txt` is flushed, so after a crash the file can be read up to the last update; without `complete: yes` it is known to be partial.
- `candidates.txt` gets `recording_start` and `recording_stop` lines; a clip written during a recording records `during_recording:` with its name.

### Part B — the time record

- **Frame intervals.** Each clip and recording records the mean, standard deviation, smallest and largest interval between frames: from the host's monotonic clock for a camera, from the frame times for a file. It also records the largest step between the UTC and monotonic clocks over its span, which shows a clock adjusted mid-clip.
- **The PC clock.** At each Start, the Windows time service's status is read when the service runs (its source, last synchronisation and phase offset). When the observer has turned it on, the PC clock is also compared with an NTP server (SNTP: four queries, the one with the shortest round trip kept): its offset and round trip. Both go on the `session_start` line and into every clip and recording. A failure is recorded as such; nothing waits for an answer.

### Part C — site and instrument

- **Session → Site and instrument…**: observer, site name, latitude, longitude and height; telescope, aperture, focal length and pixel size, from which the image scale is shown. Saved, and written on `session_start`, in every clip and recording, and in the SER header's Observer and Telescope fields (Instrument keeps the camera).
- With the image scale known, the overview (Feature-12) gives speeds in degrees per second as well as pixels per second.

### Evidence

The recording's SER file holds the frames unchanged (rules 1 to 3); `frames.txt` holds every frame's index and time and the gaps (rule 4); `recording.txt` describes it (rule 8). Detection continues (rule 5). The time record and the site add to rule 8 what it asked for once configured.

### Done when

1. A test records while Monitoring on a constructed source: the SER file holds every frame from the press to the stop, in order, unchanged; `frames.txt` matches it; `recording.txt` ends with `complete: yes`; `candidates.txt` has the start and stop; a clip during it names it.
2. A test schedules a recording on a played file: it starts and ends on the frames whose times reach the start and the end.
3. A test slows the recording's writer until its queue fills: the recording stops with `disk too slow`, its file is complete and holds a contiguous run of frames, and the window says so.
4. A test sets the free space below the reserve: the recording stops with `disk reserve`.
5. A test stops a recording's writer without finishing: the SER file can still be read up to its last header update.
6. A test gives frames known intervals with jitter: the recorded statistics match.
7. A test runs an SNTP responder on this computer with a known offset: the measured offset is within 5 ms of it. An unanswered query is recorded as such.
8. A test saves a site and instrument: they appear on `session_start`, in `event.txt`, in `recording.txt` and in the SER header, and the overview gives a speed in degrees per second.
9. By hand: a predicted ISS transit recorded with a schedule.

### Out of this step

- A GPS time reference (Section 5).
- Recording to a format other than SER.

### Implementation — 17 November 2026

Built. Done-when items 1 to 8 pass; item 9, a predicted ISS transit recorded with a schedule, is open.

**Where it lives.**

- `recording/recording_writer`: the continuous recording. It has its own thread and a queue of shared frames with a byte allowance. The source thread hands frames over and never waits. The writer thread makes the folder and files, so the source thread does not touch the disk either. A full queue stops the recording with `disk too slow`, and the disk reserve is checked once a second; in both cases what is queued is still written and the file finished. Once a second the SER header's frame count is brought up to date (`SerWriter::updateCount`) and `frames.txt` is flushed.
- `Session`: the source thread starts, feeds and ends the recording before each frame goes to detection. The causes are a request, a schedule, the end of Monitoring, a Stop, the end of a played file or a source failure. A recording's queue allowance is the ring's (half the share left after the working reserve, halved again): a backlog longer than the ring's history is a disk that is not keeping up. The writer logs `recording_start` and `recording_stop` lines in `candidates.txt` through the clip writer, so one thread writes that file. A clip that overlaps a recording's frames records `during_recording:`.
- `recording/frame_timing`: the frame intervals of each clip and recording, from the host's monotonic clock when the source is a camera and from the frame times otherwise, with the largest UTC-minus-monotonic step.
- `clock_check`: the Windows time service's status (`w32tm /query /status`, kept as the system prints it, in its language) and the SNTP query, through Winsock, which is part of Windows; no dependency was added. The session runs the check on its own thread at each Start when the window turns it on (the window always does; the NTP part only when the observer ticks it). Each clip, recording and `session_start` line carries the last finished check.
- `observing_site.h` and `SiteDialog` (**Session → Site and instrument…**); `recording/metadata_text` holds the stream, site and time text that clips and recordings share. **Session → Schedule a recording…** sets a UTC start and a length; **Record** sits beside Save now; the capture mode line shows a running or scheduled recording.

**Changes from the proposal, and why.**

- **The SER header's Observer field keeps SeleneWatch's mark.** It already holds the sample-layout and test mark that SeleneWatch's reader parses. So the observer's name is in the text records only; the telescope goes into the Telescope field as proposed.
- **No separate `clock_check` line in `candidates.txt`.** The check finishes some seconds after Start, at a moment nothing else is written, and a line then would land between other lines at random. The `session_start` line, the clips and the recordings carry the last finished check instead. The first `session_start` after the program starts says `not made`.
- **The window message on a stopped recording** comes from the session's notification; it is checked by the window test for a recording started and stopped by the observer, and by the writer tests for the reasons.

**Tests.** A new suite, `session_record` (8 tests):

- **Schedule (items 1 and 2):** from frame 40's time for 1.5 s, on a played file. The SER file holds frames 40 to 85 unchanged, with their times; `frames.txt` matches; `recording.txt` is complete; the log has the start and the stop; a clip of a flash inside names the recording.
- **Started by the observer (item 1):** at real-time speed, started and stopped by request, complete and without gaps.
- **Slow disk (item 3):** a writer slowed to 20 ms a frame with a ten-frame allowance stops with `disk too slow`. Its file is complete and holds exactly the frames it accepted.
- **Disk reserve (item 4):** a free space of 1 GiB against a 10 GiB reserve stops the recording within a second.
- **Unfinished file (item 5):** a recording still running is opened and read up to its header's count.
- **Intervals (item 6):** known intervals, and a clock put forward by 500 ms, give the expected statistics and step.
- **SNTP (item 7):** a server on this computer 2.5 s ahead is measured within 5 ms; a silent port is recorded as no answer.
- **Site (item 8):** the site appears on `session_start`, in `event.txt`, in `recording.txt` and in the SER header, and the overview gives degrees per second.

The window test checks the site dialog, the saved site, and Record offered only while Monitoring, with the readout while it runs. All 16 suites pass.

### Later change — 17 November 2026: the recordings folder

At the observer's request, recordings can go to a folder of their own, for example a larger or faster drive: **Session → Recordings folder…**, with **Default** for `events/recordings`. The session owns the setting (`setRecordingFolder`; empty means the default) and hands it to each recording's start, so `RecordingWriter::Start` now names the folder that holds the recordings instead of the events folder. The disk reserve was already checked on the recording's own folder, so it follows the recording to its drive. A folder that cannot be written is refused when it is chosen, not when a recording starts. Clips and `candidates.txt` stay in `events`, and the `recording_start` line gains `folder="…"`. The window test records once to the default and once to a chosen folder, and refuses a folder below a file.

---

## Feature-16 — A third camera family

*Proposed on 17 November 2026, from an investigation the observer asked for. The observer chose both Player One and ToupTek the same day; see the implementation notes at the end of this section. Nobody here has a camera of either family to test with.*

The observer asked about Player One Astronomy, ToupTek, Altair Astro, SVBONY and Atik. Each was checked for what it is used for, what its SDK looks like, and the terms its SDK comes with. The terms are the license files found with each SDK in the INDI project's `indi-3rdparty` repository, read on 17 November 2026; details in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

| Family | Used for | SDK | Terms found | Fit with SeleneWatch |
| --- | --- | --- | --- | --- |
| **Player One Astronomy** | Planetary and lunar first: fast small-pixel cameras such as the Neptune and Mars series, alongside deep-sky models | C API (`POAGetCameraCount`, `POAOpenCamera`, `POAStartExposure`, `POAGetImageData`), close to ZWO's | Use for developing products with their cameras; nothing explicit on redistribution | Close to the ZWO adapter's boundary |
| **ToupTek** (also sold under other names, among them **Altair Astro**) | Planetary, lunar and deep-sky, at lower prices | C API with callbacks and pulled frames (`Toupcam_EnumV2`, `Toupcam_Open`, `Toupcam_PullImage…`); Altair's `altaircam` is the same SDK renamed (same version, `Altaircam_` for `Toupcam_`) | A generic LGPL 2.1 text only; no vendor statement | One adapter could serve several brands, each through its renamed library; a different acquisition style from ZWO and QHY |
| **SVBONY** | Entry-level planetary and guiding | C API almost identical to ZWO's (`SVBGetNumOfConnectedCameras`, `SVBStartVideoCapture`, `SVBGetVideoData`) | No license file | The simplest adapter, for cameras with a smaller share of serious lunar work |
| **Atik** | Deep-sky and scientific imaging, with larger sensors and longer exposures | C API around single exposures (`ArtemisConnect`, `ArtemisStartExposure`, `ArtemisImageReady`) | No license file; a EULA was added in the 2025.11.24 SDK, not read | A poor fit: SeleneWatch needs a continuous stream of short frames |

**Recommendation: Player One.** For lunar and planetary work it is, after ZWO, the family most often met among the cameras built for it, and QHY is already supported. Its SDK follows ZWO's model: enumerate, open, set controls, start, and pull frames with a timeout, so the adapter can follow `cameras/zwo_source` and its test boundary closely. ToupTek is the alternative if the aim is the number of brands covered rather than planetary use: one adapter for ToupTek, Altair and others, at the cost of a different acquisition model. SVBONY would be cheap to add later on the same pattern as Player One. Atik is not recommended.

### Licensing

No SDK grants redistribution clearly, so Player One would follow the QHY pattern (Feature-10): the SDK's header is used at build time from outside the repository (`SELENEWATCH_PLAYERONE_SDK_DIR`), its DLL is never committed or shipped, and SeleneWatch loads the observer's copy, with a **Choose DLL…** override as for QHY. Where Player One's Windows installation puts `PlayerOneCamera.dll`, and whether its driver package installs it at all, has to be checked with their current download before the design is fixed.

### Proposed scope

- `cameras/playerone_api.h` (the boundary, as `ZwoApi`), `playerone_sdk.cpp` (the only file that includes the vendor header), `playerone_source.cpp`, and a Camera panel through the shared `CameraSettingsEditor`.
- RAW8 and RAW16 at bin 1 and 2, with ROI; exposure, gain, offset and USB bandwidth live in Preview, fixed in Monitoring; the camera's own frame drop count when the SDK gives one.
- A fake API in the tests, like `FakeZwoApi`, so CTest needs no DLL or camera.
- The exposure follower of Feature-15 works through the shared form as it does for ZWO and QHY.

### Done when

1. With no Player One SDK path the application builds, runs and passes its tests.
2. Tests with the fake API cover discovery, the controls, Preview and Monitoring boundaries, a disconnect, and timeouts, as for ZWO.
3. With the SDK path set, the adapter builds, and the version query finds the observer's DLL.
4. By hand, with a Player One camera, by an observer who has one: RAW8 and RAW16 stream, where the significant bits sit is checked, a clip opens in SER Player or Siril with the right size, depth and times, and drops are reported.

### Open questions for the observer

- Player One or ToupTek? *Answered: both.*
- Is there a Player One owner who could run item 4? Without it the adapter would ship marked "built; hardware test pending", as QHY is now.

### Implementation — 17 November 2026

Built for both families. Items 1 and 2 pass, for Player One and for ToupTek. Item 3 passes: the observer ran `SeleneWatchRuntimeProbe` against the vendors' DLLs on 17 November 2026 (results below). Item 4 needs cameras.

**The SDKs used to build.**
- Player One Windows camera SDK 3.10.1 (`PlayerOne_Camera_SDK_Windows_V3.10.1.zip`, sha256 `428cdf88…f2e7e5`), header `include/PlayerOneCamera.h`.
- ToupTek `toupcamsdk.20261024.zip` (sha256 `8845f9d7…cfc444`), header `inc/toupcam.h`, version 60.33015.20261024.
- Both are unpacked in `C:\dev\tools\SDKs`, outside the repository. `SELENEWATCH_PLAYERONE_SDK_DIR` and `SELENEWATCH_TOUPTEK_SDK_DIR` point at them. Without them, those families are not built and do not appear.

**Where it lives.**
- `cameras/playerone_*`: the boundary (`PlayerOneApi`), the binding, and `PlayerOneSource`. They follow ZWO's: index, properties, open, initialize, config attributes for exposure, gain, offset and USB bandwidth, then bin, raw format, ROI size and origin, video mode, a wait on `POAImageReady` with a bounded read, and the SDK's dropped-frame total. Flip is turned off; binned pixels are averaged, not summed. Colour stays at bin 1, as for ZWO. ROI widths are multiples of 4 and heights of 2, as the SDK requires.
- `cameras/touptek_*`: the boundary (`ToupTekApi`), the binding, and `ToupTekSource`, handle-based like QHY's.
  - The SDK turns the image upside down on Windows by default, which would also change the Bayer cell. The adapter turns that off as soon as the camera opens.
  - Raw mode is set at 8 or 16 bits, in video mode, with flips, automatic exposure and digital binning off. Bin is 1 only, and the ROI is even with sides of at least 8.
  - Frames are read with `Toupcam_WaitImageV4` and a bounded wait.
  - The controls are exposure, gain (ToupTek's percent, 100 for unity), black level, bandwidth and speed level. The black level's range grows with the raw depth (31 at 8 bits), so the source sets the raw depth before checking the requested controls.
  - Frame indices come from the camera's own sequence numbers when the SDK reports them. Each frame advances the index by its step from the one before, so a lost frame is counted where it happened, and the 32-bit counter's wrap is carried. A repeat or a step back stops the stream, since losses could no longer be attributed. Without sequence numbers, losses are unknown, as for QHY.
- `cameras/vendor_runtime`: loading a vendor DLL that the observer installs, by absolute path, with its dependencies from its own folder and System32. It was taken out of the QHY adapter, which now uses it too, and is shared by Player One and ToupTek. Their automatic location is beside `SeleneWatch.exe`. Otherwise the observer chooses the DLL with **Choose … DLL** (`RuntimeChooser`, which the QHY panel now uses as well). *See the later change below for the other programs' copies.*
- `camera_family_panel.h`: what the window needs from a camera family: its Source entry, discovery, the requested settings, the source it makes, readbacks, and live controls. With four families, the window keeps a list of them instead of a branch per family at every place that touched a camera (about twenty). The ZWO and QHY panels implement it with their behaviour unchanged.
- `tools/runtime_probe_main.cpp`, `SeleneWatchRuntimeProbe qhy|playerone|touptek [DLL]`: loads the runtime, prints its path, version and cameras, and opens nothing.

**Tests.**
- `playerone` (5 tests): settings read back at bin 2 and both depths; invalid ROI, binning and controls, and SDK failures, all leaving the camera closed; dropped frames counted and a disconnect reported; live controls on the same connection; a manual clip whose `event.txt` names the camera and whose SER holds the native words.
- `touptek` (6 tests): raw at 16 bits with a black level only valid there; losses from sequence gaps, through the counter's wrap, and a stream stopped on a step back; invalid settings and SDK failures; not-ready and disconnect; live controls; a manual clip.
- A window test drives both families through the window: the saved DLL choice reaching the SDK, discovery, Preview, a live gain change, Monitoring reopening the camera, the drop readout, and the docks following the Source choice.
- The refactored ZWO and QHY panels pass all their earlier window tests unchanged.

**The vendors' DLLs (item 3).** Run by the observer on 17 November 2026, with no camera of these families connected. Every export each binding uses resolved, and each SDK reported its version:

| Command | Runtime loaded | SDK version | Cameras |
| --- | --- | --- | --- |
| `SeleneWatchRuntimeProbe playerone "…\PlayerOne SDK\lib\x64\PlayerOneCamera.dll"` | the SDK's x64 DLL | 3.10.1 | 0 |
| `SeleneWatchRuntimeProbe touptek "…\ToupTek SDK\win\x64\toupcam.dll"` | the SDK's x64 DLL | 60.33015.20261024 | 0 |
| `SeleneWatchRuntimeProbe qhy` | `C:\Program Files\QHYCCD\AllInOne\sdk\x64\qhyccd.dll`, by automatic discovery | 25.6.16.15 | 0 |

The last row shows that the QHY adapter, which now loads its DLL through the shared loader, still finds the installed QHY runtime.

**Not verified.** Anything with a Player One or ToupTek camera (item 4).

### Later change — 17 November 2026: other programs' copies of the DLLs

At the observer's request, the automatic search also looks where other 64-bit astronomy programs install these DLLs for themselves, as it already did for QHY's All-In-One folder. Neither vendor's own driver installs the DLL in a documented place: Player One's manual on replacing its SDK DLL tells users to copy it from the SDK into each program.

**The order.**
1. The DLL beside `SeleneWatch.exe`, always first.
2. The copies found in the folders below, the newest file version first.

The loader already skips a copy without the exports SeleneWatch needs, for example a `toupcam.dll` too old to have `Toupcam_WaitImageV4`, and says why.

| Folder, under the 64-bit Program Files | DLL | Source |
| --- | --- | --- |
| `N.I.N.A. - Nighttime Imaging 'N' Astronomy\External\x64\PlayerOne` | `PlayerOneCamera.dll` | Player One's *Manually replace the SDK* manual (revision 3.9.0, screenshots of the installed folders) |
| `N.I.N.A. - Nighttime Imaging 'N' Astronomy\External\x64\ToupTek` | `toupcam.dll` | N.I.N.A.'s `nina.external` repository (folders `x64/ToupTek` and `x64/PlayerOne`), installed as the folder above |
| each `SharpCap … (64 bit)` folder, newest name first | both | the same manual (`SharpCap 4.1 (64 bit)`); SharpCap's forum: SharpCap installs its own `toupcam.dll` |
| `Common Files\ASCOM\x64`, under `Program Files (x86)` | `toupcam.dll` | an observer's report of ToupTek's ASCOM driver (astronomie-va.com forum, November 2023); not a ToupTek statement |

32-bit programs' copies, under `Program Files (x86)`, are not looked at, since 64-bit SeleneWatch cannot load them. On the development machine, APT and PHD2 hold 32-bit copies only, so the search finds nothing there yet.

**Where it lives.** `copiesInCapturePrograms` and `newestFirst` in `cameras/vendor_runtime` (file versions read with the Windows version API), used by the Player One and ToupTek bindings. The panels, the error messages and the Camera support window say where SeleneWatch looks.

**Windows' error boxes are off while candidates are tried.** The new test's first run under CTest hung for its five minutes. Loading a file that is not a DLL had made Windows raise a modal "Bad Image" box, waiting for a click, possibly on the observer's screen. The shell used for direct runs suppresses such boxes, which is why the direct run passed. The loader now sets the thread's error mode to `SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX` while it tries candidates, and restores it afterwards. So a damaged or wrong DLL among the automatic locations, or one the observer chose, is reported with its reason, as other failures are, and never waits on a click. The test checks that the mode is set during a load, and CTest stops it after 60 s should a box ever appear again.

**Tests.** A new `vendor_runtime` suite, using a fake Program Files folder and Windows' own DLLs, so that no vendor code is loaded:
- N.I.N.A.'s and 64-bit SharpCap's copies are found, and a 32-bit SharpCap folder is passed over;
- a file with a version comes before those without, and missing files are left out;
- the loader refuses a non-DLL and a DLL lacking an export, each with its reason, takes the first usable one, and names a chosen file that is missing.

---

## Feature-17 — One remembered output folder and Preview manual recording

*Proposed on 18 November 2026, from a discussion with the observer.*

SeleneWatch currently writes clips, `candidates.txt` and `guiding.txt` into `events/` next to `SeleneWatch.exe`, with only a separate override for continuous recordings (`Session → Recordings folder…`). Placing data inside the install folder breaks when upgrading a `.zip` install, fails if installed into a read-only location, and splits outputs across directories. In addition, the **Record** button currently works only during `Monitoring`, even though observers tuning a lunar or planetary camera in `Preview` often want to capture a raw `.ser` video immediately—either continuously or for a chosen number of frames—without running impact-flash monitoring.

### What shapes the design

1. **One configurable root for everything SeleneWatch writes.** Events, continuous/manual recordings, and time-lapses live in fixed subfolders of one user-chosen folder, remembered across restarts and version upgrades.
2. **Safe Windows defaults and cloud-sync awareness.** Never default to the program directory or silently fall back to another location if an external drive is unplugged. Avoid `OneDrive`-redirected folders by default, and warn if a cloud-synced directory is chosen.
3. **Manual SER capture belongs in Preview as well as Monitoring.** Tuning planetary or sunlit lunar captures happens in Preview (Evidence rule 5 separates Preview from Monitoring's candidate log). Manual recording in Preview must produce complete, unmodified `.ser` evidence without creating candidate records.
4. **Preserve scheduled recordings and existing disk-reserve protection.** The existing UTC schedule dialog stays intact for predicted events while Monitoring, and the existing free-space reserve continues to guard every writer.

### Part A — one remembered output folder

- **Settings > Output folder:** A folder picker showing the active path and available free space on its volume. Replaces the separate `Session → Recordings folder…` override so all outputs stay under one root (removing split-folder surprises).
- **Subfolder layout:**
  ```text
  <output folder>/
      events/
          moon/<UTC>/      clips, guiding.txt, and session candidates.txt
          sky/<UTC>/       clips, guiding.txt, and session candidates.txt
      recordings/<UTC>/    manual and scheduled SER recordings (recording.ser, frames.txt, recording.txt)
      timelapses/<UTC>/    time-lapse stacks, sharpened copies, MP4/GIF, and metadata (Feature-18)
  ```
  - Splitting `events/moon/` and `events/sky/` keeps both modes separated cleanly without needing extra folder settings.
  - Putting `candidates.txt` inside each session/mode folder rather than loose at the root keeps every session folder self-contained and archivable.
  - All `<UTC>` folder and file stamps use Windows-safe formatting without colons (matching `utcStamp()`).
- **First-run default:** A local non-synced folder under the user profile (for example `%USERPROFILE%\SeleneWatch`, or `Videos\SeleneWatch` when `Pictures`/`Documents` are redirected into OneDrive). If the observer explicitly picks a folder inside `OneDrive`, `Dropbox`, or `Google Drive`, Settings warns that high-rate FITS/SER writes can saturate uploads or cause file-locking conflicts.
- **Surviving upgrades:**
  - Persist the setting outside the install directory using `QSettings()` (already configured in `main.cpp` with `SeleneWatch` / `SeleneWatch` and `SELENEWATCH_SETTINGS_NAME` test isolation), or an INI file in `%APPDATA%\SeleneWatch\` (`QStandardPaths::AppConfigLocation`) if unified across settings, with a `settingsVersion` key for future migrations and optional priority for a portable settings file placed beside the executable.
  - Never key settings by release version or executable path.
- **Missing folder, permissions, and legacy data:**
  - Before starting Monitoring, a manual/scheduled Recording, or a Time-lapse, verify that the root exists (distinguishing an unplugged external drive from a deleted subfolder on a mounted drive), is writable (`QStorageInfo` + write probe), and meets `diskReserveBytes`. If missing or unwritable, warn clearly and offer to choose another folder or recreate it—never silently fall back to another location.
  - Handle mid-session USB drive disconnects gracefully by stopping writes visibly without crashing.
  - Changing the output folder applies to new output only; existing files are never moved automatically. On first run after upgrading, if legacy `events/` folders exist next to `SeleneWatch.exe`, show a one-time notice with an option to open the old folder rather than risking slow or UAC-blocked cross-drive moves.

### Part B — manual recording in Preview with optional frame limit

- **Available in Preview and Monitoring:** The **Record** button works whenever a stream is running (`Mode::Preview` or `Mode::Monitoring`), writing raw frames via `RecordingWriter` to `<output folder>/recordings/<UTC>/` (`recording.ser`, `frames.txt`, `recording.txt`).
- **Optional frame count limit:**
  - An optional frame count control next to `Record` (for example a numeric box where `0` / blank means **Unlimited**, i.e., record until stopped).
  - When a positive count `N` is set, the recording stops automatically after `N` frames with reason `reached frame limit` and `complete: yes` in `recording.txt`.
  - When left blank / `0`, recording continues until the observer presses Stop (`Record` again), stops the stream, or hits `disk too slow` / `disk reserve`.
- **Mode transitions and scheduled recording:**
  - Keeping `Session → Schedule a recording…` unchanged preserves UTC-scheduled captures while Monitoring.
  - If a manual recording is active in Preview and the observer clicks **Start monitoring** (which reopens camera devices to flush buffered frames) or edits a stream-restarting control (ROI, pixel format, binning), the active Preview recording finishes cleanly first (`monitoring started` / `stream restarted`).
  - `recording.txt` records the session mode (`preview` vs `monitoring` and target `moon`/`sky`) and `frame_limit` when set.

### Evidence

Manual recordings in Preview preserve Evidence rules 1–4 and 8 (`recording.ser` holds raw unaltered samples with native bit depth, `frames.txt` records every index/UTC/gap, and `recording.txt` records source, layout, site, clock check, and completion). In line with Evidence rule 5, recording in Preview never starts flash detection or writes entries into `candidates.txt`; only recordings active during Monitoring appear in `candidates.txt`.

### Done when

1. Choosing an output folder in Settings persists across restarts, `.zip`/`.msi` upgrades, and `SELENEWATCH_SETTINGS_NAME` isolation, and updates `events/moon/`, `events/sky/`, `recordings/`, and `timelapses/` under that root without touching old files.
2. First-run default avoids `OneDrive`-redirected folders and warns when a cloud-synced folder is selected.
3. Attempting to start Monitoring or Recording when the configured drive/folder is missing or read-only warns before starting and never silently writes elsewhere.
4. A one-time upgrade notice appears (without moving files) when old output folders exist beside the executable.
5. Clicking **Record** in Preview writes a valid, complete `recording.ser`, `frames.txt`, and `recording.txt` with no `candidates.txt` entries created.
6. Setting an optional frame count `N` stops the recording cleanly at `N` frames (`complete: yes`), while leaving it unset records continuously until Stop or `disk reserve` / `disk too slow`.
7. Existing scheduled recordings while Monitoring continue to pass their tests unchanged.

### Out of this step

- Moving or migrating historical `events/` archives in the background.
- Compressed video formats (MP4/GIF) for raw manual recordings (manual recordings stay lossless SER; time-lapse video encoding is Feature-18).

### Order

Feature-17 comes before Feature-18 so Time-lapse builds directly on the unified `<output folder>/timelapses/` root and updated `Session` output ownership.

---

### Feature-17 status & verification
- **Status:** Implemented (`recording/output_paths.h/.cpp`, `recording/event_writer.h/.cpp`, `recording/recording_writer.h/.cpp`, `main.cpp`, `mainwindow.h/.cpp`, `session.h/.cpp`).
- **Automated tests:** `core`, `session_record`, `display_capture`, `manual_capture`, `zwo`, `ui` (`outputFolderSafetyAndMigration` testing custom root persistence, `isCloudSyncedPath`, missing drive/folder refusal without fallback, legacy `events/` notice isolation, and Preview manual `Record` with optional frame count).

---

## Feature-18 — Time-lapse mode

*Proposed on 18 November 2026, from a discussion with the observer.*

Observers want to record multi-minute to multi-hour sessions of the Moon (e.g., crater shadows advancing along the terminator) or a planet (e.g., Jupiter rotating) and turn them into smooth, sharp animations. Impact-flash monitoring cannot serve this well: flash monitoring uses long exposures and high gain for faint earthshine, whereas bright lunar/planetary time-lapse capture uses short exposures, lower gain, high frame rates, and multi-frame registration/stacking.

### What shapes the design

1. **A separate mode, not part of Monitoring.** Time-lapse runs as a third `Session::Mode` alongside `Preview` and `Monitoring`. Impact-flash detection is off while it runs, keeping Monitoring's "never go blind" rule untouched.
2. **Bounded per-period frame selection and stacking (100–200 frames max per period).** Each period collects up to 100–200 frames max (selecting the sharpest `N%` from the period's capture window), keeping RAM usage, alignment latency, and `MemoryBudget` impact predictable for both lunar and planetary targets.
3. **Fixed-cadence parallel pipeline with overload protection.** Waiting sequentially *after* processing causes cadence drift (`interval + window + T_proc`), making planetary rotation or shadow movement stutter. Instead, acquisition/collection runs on fixed period timestamps while heavy alignment/stacking/FITS writing runs in parallel on a worker thread behind a **depth-1 pending queue** with a **pre-capture overload skip gate**.
4. **Scientific preservation and non-destructive re-sharpening.** Every finished stack is saved immediately as **linear 32-bit float FITS** (both unsharpened `stacks/` and sharpened `sharpened/`), so a crash or early stop never loses data and the entire sequence can be re-sharpened and re-encoded later without touching the unsharpened data.
5. **Respect existing SeleneWatch protections and compatible third-party packaging.** Honors `CaptureSettings::diskReserveBytes` (`freeBytesAt()`), integrates with `MemoryBudget` and `FeatureLock` / ASCOM guiding, and uses compatible permissive/LGPL libraries (**OpenCV**, **CFITSIO**, and **LGPL FFmpeg**) dynamically linked and shipped with their license texts alongside `SeleneWatch.exe` (just like ZWO's DLL).

### User flow and controls

1. **Set up in Preview:** Focus, frame, tune exposure/gain/ROI, inspect histogram, and optionally enable `FeatureLock` and ASCOM guiding.
2. **Configure Time-lapse panel:**
   - **Target preset:** `Moon` or `Planet` (fills editable defaults).
   - **Cadence:** `Interval` (default `60 s`) and `Capture window` (default `15 s`, validated `captureWindow <= interval`), showing the expected frame count at current FPS.
   - **Keep best & cap:** Percentage of sharpest frames to stack (Moon default `25%`, Planet default `15%`), capped at **100–200 frames max per period**.
   - **Region & Lunar constant anchor:** Full frame or crop around the locked feature; for `Moon`, an **optional user-selected constant sunlit area** (away from the terminator where shadows will not shift significantly over the session) to anchor multi-hour rotation/translation alignment.
   - **Sharpening:** `Off`, `Mild` (default), `Medium`, or a saved named profile.
   - **Stop condition:** Fixed duration, explicit date + UTC end time (with clear rollover preview), stack count, or "until I press Stop".
   - **Output options:** `MP4` and/or `GIF`, animation frame rate (`10–15 fps`, default `12–15 fps`), and optional raw `SER` burst saving (off by default, displaying estimated GB/hr).
3. **Start / Stop:** Pressing Stop early (or hitting a stop condition / low-disk stop) cleanly finishes any active stack and builds the animation from all completed stacks.

### Live feedback while running

- Progress bar (elapsed/remaining time for bounded runs, elapsed for manual stop), stacks completed, and countdown to next capture period.
- **Latest stack thumbnail** beside the live preview so improvement over raw frames is immediately visible.
- **Mini-filmstrip / live loop preview** backed by lightweight downscaled (≤512 px) 8-bit thumbnails of completed stacks.
- **Per-stack telemetry:** Frames captured, frames kept, brightness-normalized quality score, shift `(dx, dy)` and rotation angle.
- **Warnings:** Guiding lost, sudden cloud brightness/quality drop, processing falling behind the interval (period skipped), and low disk space approaching `diskReserveBytes`.

### Fixed-cadence parallel pipeline and overload protection

- **Cadence clock:** Periods open on fixed timestamps `t_k = t_0 + k × interval` (`steady_clock` for live cameras; source frame time during recorded playback).
- **Collector (source-side / lightweight):** During `[t_k, t_k + captureWindow)`, copies (and crops if ROI is active) incoming frames out of `FramePtr` immediately so `FramePool` slots are never held and acquisition never stalls. Frames are scored on arrival so at most the top `100–200` frames are retained for the period. At `t_k + captureWindow`, the burst (`BurstJob`) is handed to the stacker worker.
- **Stacker worker & depth-1 queue:** A dedicated worker thread processes one active `BurstJob` at a time behind a **single-slot (depth-1) pending queue**. Processing overlaps cleanly with idle time and even the next capture window as long as average processing time `T_proc <= interval` (only `captureWindow <= interval` is required, not `captureWindow + T_proc <= interval`).
- **Pre-capture overload skip gate:** Before opening period `k` at `t_k`, check:
  1. Is the depth-1 pending slot still occupied (worker has not yet started the previous queued burst), **or**
  2. Would admitting another burst exceed `MemoryBudget`?
  If either is true, **skip period `k` immediately** without collecting frames, increment the skipped counter, log the timestamp and reason (`processing overload` / `memory limit`) in `timelapse.txt`, and surface a warning in the UI (suggesting larger interval, tighter ROI, or lower frame cap if skips repeat). As a final safety backstop, if the pending slot or `MemoryBudget` rejects at window end, the newly collected burst is dropped non-blockingly and logged without stalling acquisition or interrupting the active stack.
- **Existing disk-reserve protection:** Before starting and before writing each stack (or optional SER burst), check `freeBytesAt(outputRoot)` against `CaptureSettings::diskReserveBytes`. If free space falls below the reserve, stop capture cleanly with reason `disk reserve` and immediately assemble the video from all completed stacks.

### Per-period image processing

1. **Color handling (v1):** If the stream is Bayer color, debayer frames before scoring and alignment; use luminance/green channel for quality scoring and alignment transforms. (Raw Bayer stacking / Bayer-drizzle stays out of v1.)
2. **Quality scoring & cloud tracking:** Measure sharpness on the illuminated target ROI (not dark sky) using a mildly smoothed gradient/Laplacian-of-Gaussian normalized by mean target intensity, so high-gain noise and thin cloud dimming do not distort sharpness ranks. Track mean target brightness separately to flag cloud-affected frames/stacks.
3. **Within-burst alignment & stacking:**
   - Two-pass apodized (Hann-windowed, mean-subtracted) subpixel phase correlation: align the sharpest subset to build a low-noise temporary mean reference, then align all kept frames (`<= 200`) to that reference.
   - Resample with bicubic/Lanczos interpolation and stack using floating-point sigma-clipped (or trimmed) averaging to remove hot pixels and brief transits, cropping/tracking valid pixel coverage cleanly.
4. **Inter-stack session alignment:**
   - **Planet:** Align finished stacks across the session using **planetary disc centroid / limb fit** so rotating surface features (e.g., Jupiter's belts / Great Red Spot) do not pull the planet across the frame over hours.
   - **Moon:** Best-effort **2D rigid alignment (translation + rotation)** against the session reference (handling Alt-Az field rotation and polar drift), prioritizing the **user-selected constant sunlit anchor region** when defined (or full lit region / sequential local keyframe fallback as shadows evolve).
5. **Sharpening & linear 32-bit float FITS output:**
   - Write **both** the unsharpened stack (`stacks/<idx>_<UTC>.fits`) and the sharpened copy (`sharpened/<idx>_<UTC>.fits`) immediately as **linear 32-bit IEEE float FITS** (`NAXIS=2` mono or plane-sequential `NAXIS=3` RGB).
   - Headers carry standard FITS keywords: `DATE-OBS`, `DATE-AVG`, `DATE-END`, `EXPTIME`, `GAIN`, camera/site/instrument metadata, frames captured and kept, quality score, shift `(dx, dy)` and rotation angle, and sharpening profile (`none` for `stacks/`).
   - **Limits to respect:** Warn in the UI if the Planet capture window exceeds ~60–120 s (planetary rotation smearing) or if expected kept frames per period at current FPS fall too low (e.g., `< 10` frames).

### End-of-session video assembly & Re-sharpen window

```text
<output folder>/timelapses/<UTC start>/
    stacks/                 0001_<UTC>.fits, 0002_<UTC>.fits ...  (unsharpened, linear 32-bit float)
    sharpened/              0001_<UTC>.fits ...                   (linear sharpened, current profile)
    sharpening_profile.json
    timelapse.mp4
    timelapse.gif           (optional)
    timelapse.txt           (settings, skipped periods, UTC times, per-stack stats)
```

- **Video encoding:**
  - Optionally filter out cloud-ruined stacks below a quality threshold, crop to the common valid overlap (rounded to even width/height for H.264 `yuv420p`), apply **target-masked multiplicative brightness levelling** (measuring foreground target intensity rather than whole-frame mean), and apply a **consistent session black/white stretch + gamma** solely during 8-bit video export (never altering the linear FITS files).
  - Encode high-quality `MP4` (low CRF / high bitrate so crater rims aren't crushed); when `GIF` is enabled, downscale to a safe maximum width (e.g., ≤800 px) with palette optimization so multi-hundred-frame GIFs remain practical.
- **Re-sharpen / Rebuild window:**
  - Opens any existing session folder, defaulting its preview to the **highest-quality stack** in `stacks/` (with any stack selectable).
  - Live before/after tuning split into:
    - **Linear sharpening:** method (`Unsharp Mask` in v1; wavelet layers later), radius, amount, noise threshold/floor, and optional slight denoise (applied to FITS + video).
    - **Video export & tone-mapping:** black/white point stretch, gamma, brightness levelling, quality-drop threshold, crop, and FPS (applied to MP4/GIF only).
  - Save/load named reusable profiles (sanitizing profile names for Windows paths) and optionally set a default profile for new sessions.
  - **Apply to all** writes non-destructively into a new `sharpened_<profile>_<UTC>/` folder (never overwriting `stacks/` or earlier runs), and provides a fast **"Rebuild video only"** action when only video/tone settings change.

### Architecture and dependencies

- All added dependencies follow [AGENTS.md](AGENTS.md), [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md), and [packaging/package.cmake](packaging/package.cmake), dynamically linked and distributed with their required license texts beside `SeleneWatch.exe`:
  - **OpenCV 4.14.0 (`Apache-2.0`):** `phaseCorrelate` (Hanning-windowed subpixel translation), `findTransformECC` / `estimateAffinePartial2D` (2D rigid translation + rotation alignment), `warpAffine` (Lanczos-4 / bicubic resampling), edge-aware Bayer debayering (`cvtColor`), LoG/Sobel quality metrics, and unsharp mask / float image processing.
  - **CFITSIO 4.7.0 (`NASA / BSD-like permissive`):** Reading and writing standard 2D (`NAXIS=2`) and plane-sequential RGB (`NAXIS=3`) 32-bit float (`BITPIX=-32`) FITS stacks with strict 2880-byte formatting and full astronomical headers (`DATE-OBS`, `DATE-AVG`, `DATE-END`, `EXPTIME`, `GAIN`, site/instrument, alignment, and sharpening metadata), while also allowing Re-sharpen to open external FITS stacks from tools like Siril or PixInsight.
  - **FFmpeg 9.0 (`win64-lgpl-shared`, `LGPL` without `--enable-gpl`):** High-quality `MP4` encoding (e.g., `libopenh264` / `h264_mf` via `libavcodec` / `libavformat` / `libswscale` or LGPL `ffmpeg.exe`) and two-pass palette-optimized `GIF` generation (`palettegen` / `paletteuse`) with no GPL components (`libx264` excluded).

### Evidence

Time-lapse never modifies raw frames from the `FramePool`, writes strictly linear unaltered float averages to `stacks/*.fits`, preserves full provenance and UTC timing in FITS headers and `timelapse.txt`, and keeps video stretch/brightness-levelling separate from FITS pixel data. Raw SER bursts remain available as an opt-in lossless archive setting.

### Done when

1. Starting Time-lapse runs independently of Monitoring (flash detector off) on synthetic, recorded, and camera streams, and stopping early or hitting `diskReserveBytes` still produces a playable video from completed stacks.
2. Each period enforces the `100–200` max kept frame cap and stream-scores frames without holding `FramePool` buffers or exceeding `MemoryBudget`.
3. Under an artificially slowed stacker (`T_proc > interval`), the pre-capture skip gate prevents queue/RAM growth, logs skipped periods in `timelapse.txt`, and triggers the overload UI warning.
4. Synthetic moving/rotating lunar test sequences align cleanly using rigid translation + rotation around a selected anchor region, while rotating synthetic planetary sequences stay centered via disc centroid alignment.
5. Output `stacks/*.fits` and `sharpened/*.fits` (both Mono 2D and RGB 3D) read back validly in tests and open cleanly in standard astronomical tools (such as Siril), with linear pixel values preserved and full FITS headers written.
6. End-of-session and Re-sharpen/Rebuild produce valid `MP4` (even dimensions, consistent stretch, target-masked brightness levelling) and `GIF` outputs into non-destructive `sharpened_<profile>_<UTC>/` folders without overwriting `stacks/`.

### Out of this step

- Multi-point (local/de-warping) lunar alignment and planetary surface map derotation (WinJUPOS-style).
- Raw Bayer-drizzle stacking without prior debayering.
- Wavelet layer sharpening in v1 (architecture leaves method extensible from Unsharp Mask to wavelets).
- Automatic PNG copies of every stack (optional later export).

### Order

After Feature-17 (which provides `<output folder>/timelapses/` and the unified output settings). Internal build order: FITS reader/writer (CFITSIO) & OpenCV stacking/alignment pipeline (tested synthetically) → Time-lapse session controller & parallel overload gate → Time-lapse UI & live filmstrip → FFmpeg MP4 / GIF encoder → Re-sharpen / Rebuild window.

### Feature-18 status & verification

- **Status:** Implemented (`timelapse/timelapse_settings.h/.cpp`, `timelapse/fits_io.h/.cpp`, `timelapse/stack_processor.h/.cpp`, `timelapse/video_exporter.h/.cpp`, `timelapse/timelapse_session.h/.cpp`, `timelapse_panel.h/.cpp`, `resharpen_dialog.h/.cpp`, `session.h/.cpp`, `mainwindow.h/.cpp`, `preview_widget.h/.cpp`).
- **Automated tests:** `timelapse` (`SeleneWatchTimelapseTests`, 11 test cases covering CFITSIO 2D/3D `BITPIX=-32` FITS + metadata & external 16-bit integer FITS loading, OpenCV Bayer RGGB/BGGR demosaic + brightness-normalized sharpness, 2-pass phase correlation + sigma clipping, Planet centroid + Moon rigid translation/rotation with `lunarAnchor` against moving shadows, linear sharpening, `100–200` per-period cap + parallel pipeline without skips, pre-capture overload skip gate + `MemoryBudget`, `diskReserveBytes` stop-and-build, `Session::startTimeLapse` MP4/GIF export, and non-destructive `resharpenTimelapseSession` + `rebuildVideoOnly`) and `ui` (`timelapsePanelAndResharpenWorkflow`).
- **Pending field verification:** overnight Moon and Planet hardware capture at the telescope.

---

## Feature-22 — Separate Moon and Sky controls

*Proposed on 21 November 2026, from the observer's first nights with the program on a laptop.*

The Detection panel shows **Also trigger on darkening** and **Large darkening** in Sky mode. Feature-13 made them for silhouettes against the sunlit Moon: against a night sky an object has nothing to darken. A control that does nothing useful in a mode, or that a value saved earlier keeps active without being seen, misleads the observer.

### What shapes the design

1. **Each target shows only the controls that act on it.** Sky-only controls (horizon mask, large brightening, release) already sit in their own group shown only in Sky mode. Moon-only ones get the same treatment.
2. **A hidden control is also off.** In Sky mode the detector runs with darkening off and **Large darkening** at zero, whatever an older saved Sky setting says. The Moon's darkening settings are untouched.
3. **Audit every dock.** Guiding is already disabled in Sky mode. The other docks are checked for controls that only make sense for one target.

### Done when

1. In Sky mode the darkening controls are hidden and the detector never fires on darkening, even with darkening saved on for Sky by an older version.
2. In Moon mode the controls and their saved values are as before.
3. A UI test switches between targets and checks which controls are shown and which settings reach the detector.


### Feature-22 status & verification

- **Implemented** in `detection_panel.cpp`: the darkening check box and its limits are hidden in Sky mode, and `DetectionPanel::settings()` gives darkening off and **Large darkening** zero there whatever was saved. The other docks were checked: Guiding is already disabled in Sky mode ("Guiding (Moon only)") and the lunar anchor is cleared; no other control acts on one target only.
- **Test:** `UiTest::darkeningIsForTheMoonOnly`.

---

## Feature-23 — A window that fits a small laptop screen

*Proposed on 21 November 2026.*

On a 1920 × 1200 laptop at 125 % scaling (1536 × 960 logical pixels) the text of the controls above the preview is squeezed: the row of buttons, frame-rate, speed and loop controls is wider than the space beside the docks.

### What shapes the design

1. **Wrap instead of squeeze.** The controls above the preview flow onto a second line when the window is narrow, and stay on one line when it is wide. Controls that belong together (a label and its box, Record and its frame limit) stay together.
2. **Measured, not eyeballed.** A UI test opens the window at 1366 × 768 and 1536 × 960, shows each dock tab in turn, and fails if any button, label, box or list is drawn smaller than its text needs.

### Done when

1. The test passes at both sizes with the testing tools on (the most controls).
2. On a wide screen the controls take the same single line as before.


### Feature-23 status & verification

- **Implemented:** `FlowLayout` (`flow_layout.h/.cpp`) wraps the stream buttons, Record, frame rate, speed and loop controls, and the test-flash controls; `MainWindow::arrangeTopControls()` groups controls that belong together. The recording name shortens with "…" instead of widening its row.
- **Measured cause:** the single row of controls needed 1082 px, the right-hand docks about 380 px and a camera dock about 300 px: about 1780 px against 1536 px on the observer's laptop.
- **Test:** `UiTest::everyControlFitsOnASmallLaptopScreen` (1366 × 700 and 1536 × 880, camera chosen, testing tools on, every dock tab). **Pending:** a look on the laptop itself.
- **Width (observer's report, 21 November 2026):** the window could be resized in height but hardly in width. Before this feature its minimum width was 1484 px on a 1536 px screen. With the stream controls wrapping it was 1270 px; the source row (Source, Connect at startup, Open…, the recording name, the testing badge) now wraps too, the recording name taking the rest of its line, and the minimum is 1108 px for either target. `FlowLayout` gives a line's spare width to its first expanding item and narrows an item wider than the line down to its minimum. The UI test fails if the window cannot be narrower than 1150 px. The real-window test (`tests\gui_e2e_test.ps1`) passed with these changes.

---

## Feature-24 — Help on every control

*Proposed on 21 November 2026.*

Many controls have tooltips, but not all, and a tooltip is easy to miss. The observer wants to click something next to a control's name to read what it affects.

### What shapes the design

1. **One text per control.** The same text is the tooltip and the clickable help, so the two never disagree.
2. **No extra column.** A small ⓘ at the end of the control's label opens the help; a separate button on every row would take the width that Feature-23 needs.
3. **A test keeps it complete.** Every input control in the window and docks has help text; a new control without it fails the UI test.

### Done when

1. Every input control has a tooltip, and labelled controls in the docks show a clickable ⓘ that opens the same text.
2. The UI test fails when a control without help is added.


### Feature-24 status & verification

- **Implemented:** `control_help.h/.cpp`. `installControlHelp()` copies each tool tip to What's This and adds a clickable ⓘ (in Segoe UI Symbol, which every Windows has; Segoe UI lacks the glyph) to the label naming a control: form row labels and labels with a buddy. **Help → What's This?** (`Shift+F1`) covers check boxes and buttons. About 75 controls that had no tool tip got one; camera controls get theirs from the name their SDK gives them.
- **Test:** `UiTest::everyControlHasHelp` fails for any control in the window or its docks without help, for both targets with a camera chosen.

---

## Feature-25 — Sliders for camera settings

*Proposed on 21 November 2026.*

Gain, offset and exposure are adjusted by eye while watching the preview and the histogram, which a slider suits better than typing.

### What shapes the design

1. **Slider beside the exact value.** Every writable camera control with a range of at least ten steps gets a slider in the same row as its box; the box stays for exact entry. On/off and few-valued controls keep only the box.
2. **Logarithmic when the range is wide.** A control whose range spans more than three decades (exposure: microseconds to seconds) gets a logarithmic slider, so short exposures are not crowded into the first pixel.
3. **Same live rules as the box.** In Preview a change reaches the camera after the existing short pause (a drag sends one request when it pauses, not one per pixel). During Monitoring the camera settings stay locked, as now.
4. **One place for all camera families.** The slider lives in the shared camera settings form, so ZWO, QHY, Player One and ToupTek all get it.

### Done when

1. Gain, offset and exposure have sliders for each camera family (checked with the fake cameras); moving one changes the box and reaches the camera once after the pause in Preview.
2. The exposure slider is logarithmic, and its ends are the camera's minimum and maximum.


### Feature-25 status & verification

- **Implemented** in `CameraSettingsEditor`, shared by all four camera families: a writable control with at least ten steps has a slider beside its box (one position per step up to 1000), logarithmic when its range spans more than three decades. The existing 180 ms pause sends one live request per drag pause.
- **Test:** `UiTest::cameraSlidersSetTheBoxAndReachTheCameraOnce`. **Pending:** a drag with a real camera in Preview.

---

## Feature-26 — Auto-tune and suggested camera settings

*Proposed on 21 November 2026. Designed and revised the same day, after the observer's decisions and two design reviews (all below). Implemented on 21 November 2026 at the observer's request; see the status section at the end.*

Tonight's settings are found by hand: the observer reads the histogram, compares it with [CAMERA_SETTINGS_GUIDE.md](CAMERA_SETTINGS_GUIDE.md), clicks pixels to read their noise, injects test flashes and adjusts K until Preview stops saying "Would trigger" on nothing. Auto-tune does that measurement for them. It watches the Preview for a short or a longer time and proposes camera and detection settings, separately for the Moon and the sky. The observer accepts the suggestions, or some of them, or none.

### What the observer does

Auto-tune has two steps, because a K measured with one exposure and gain is no longer valid after either changes: **first the camera, then K**.

1. Start Preview with a camera (or a recording: K only, see design point 10) and choose the target, the Moon or the sky.
2. Press **Auto-tune…**. It is a prominent full-width button at the top of the Detection dock, above Profile, visible without scrolling. A panel opens beside the preview; it is not a modal dialog, so the preview stays live.
3. **Where to measure:**
   - **Moon, impact flashes:** drag a box on the earthshine. Auto-tune then finds the whole earthshine area that the box belongs to and outlines it on the preview, so the observer can see what it will measure (design point 3). The box is remembered for the next run.
   - **Moon, transits (darkening on):** the brightest sunlit areas of the whole frame are measured, so no box is needed.
   - **Sky:** the sky outside the mask is measured, so there is nothing to draw.
4. **Step 1, camera.** Press **Measure camera** (a few seconds is enough for brightness). The panel shows the measured level and its aim, then the suggested exposure, gain, and the follower's limits (Sky), each with a tick box, plus any warnings. **Apply** sends the ticked rows to the camera together. The panel then waits until the camera reports the new values back and the detector has settled, and measures again to check: the brightness should now be in the aim. When it is, or when the camera cannot reach it (the panel says why), step 2 is offered.
5. **Step 2, K.** Choose **Quick (15 s)** or **Thorough (60 s)** and press **Watch**. Several real detectors run on the same frames at different K values (design point 4). The panel then shows a table of what each K would have done:

   | K | Events in 60 s | Per-pixel threshold in the earthshine |
   | --- | --- | --- |
   | 6.0 (now) | 4 | 31 ADU |
   | 7.0 | 1 | 36 ADU |
   | **8.0 (suggested)** | **0** | **41 ADU** |
   | 10.0 | 0 | 52 ADU |

   The table also lists the events found, each with its time, position, size and the K values that found it. An event that was real (a meteor, a plane, a satellite) can be unticked; it is then not counted, and one plane lasting many frames counts once. **Apply K** sets the ticked K in the Detection panel.
6. **Close** changes nothing that was not applied.

### What shapes the design

1. **Suggest, never impose.**
   - Nothing changes until the observer applies it, and only the ticked rows change.
   - Auto-tune runs only in Preview. Its button and Apply are disabled while Monitoring, like the camera settings, including when Watch from dusk to dawn starts Monitoring while the panel is open: that cancels a watch in progress.
   - During Monitoring the only thing that changes camera settings is the exposure follower (Feature-15), under its own fixed rules.

2. **Different aims for each target and workflow.** The aims are the ones [CAMERA_SETTINGS_GUIDE.md](CAMERA_SETTINGS_GUIDE.md) already gives, kept in one place in the code so the guide, the help and the suggestions agree:

   | Watching | What is measured | Aim | How brightness is corrected |
   | --- | --- | --- | --- |
   | **The Moon**, impact flashes (darkening off) | Median of the earthshine area (design point 3) | **3–10 %** of full scale, aiming at 6 %; nothing in the area at 0 | Gain. The exposure stays between 10 and 40 ms, because a flash lasts 15–100 ms and a longer exposure adds background but no flash light. An exposure outside that range is brought into it first. |
   | **The Moon**, transits and shadows (darkening on) | Brightest sunlit pixels (99.9th percentile) in the whole frame | **60–80 %**, aiming at 70 %; nothing at the maximum code | The exposure, at most 10 ms so a 0.5 s ISS pass stays sharp; gain as low as that allows. |
   | **The sky** | Median outside the mask, the follower's own measure | **8–30 %**, aiming at 15 %, the follower's own band | The follower's order. A darker sky lengthens the exposure first, up to the longest exposure for meteors (250 ms, editable in the panel), then raises gain. A brighter sky lowers gain first, then shortens the exposure. |

3. **The Moon's earthshine area, shown to the observer.** The observer's box says where the earthshine is. Auto-tune then grows it to the whole earthshine area:
   - **Working image:** the frame is binned 8 × 8, so single-pixel noise and stars do not matter.
   - **Off-limb sky level:** the darkest 2 % of the frame (or the camera's black level if no sky is in view).
   - **Area:** the cells connected to the box whose level is closer to the box's earthshine than to the off-limb sky, no more than three times as far above the sky as the box's median, and with no saturated pixel. This keeps the maria and highlands, which differ by about a factor of two, and leaves out the off-limb sky, the glare near the terminator and the sunlit side.
   - **Shown on the preview:** an outline in its own colour, with the share of the frame it covers.
   - **When it fails:** if the area cannot be separated (it is smaller than the box, or it covers nearly the whole frame), the panel says so and measures the box alone.

   Brightness and noise are measured over the whole area, which is more representative than one box; the box only says where to start. The observer sees at a glance whether auto-tune understood the Moon, and redraws the box if not.

4. **K from real detectors, not from a model.** Which K would have triggered cannot be read from one detector run at a low K:
   - At a lower K, two bright cores joined by a faint bridge can make one patch too large to pass, which at a higher K would be two patches that pass.
   - A dense frame can exceed the bounded patch search.
   - K also changes which pixels learn the background, and which patches reach confirmation.

   The archive validation already shows a flash missed at K = 6 and found at a higher K ([reference-and-manual-validation.md](docs/reference-and-manual-validation.md)).

   So during a K watch, the session runs **several complete detectors** on the same frames, one per K value:
   - **The K values:** the current K and up to three others (for example the current K − 1, + 1 and + 2, never below 5.0). Each detector has the current patch limits and the triggers that are switched on (large brightening, darkening), and learns exactly as Monitoring would.
   - **What is counted:** each detector counts what Monitoring would count, new candidates (events), not frames.
   - **When the computer cannot keep up:** the number of extra detectors depends on the measured processing time per frame. If not even one extra fits, the watch measures the current K only, and the panel offers **Try K …** for a second watch at another value.
   - **The suggestion:** the lowest tested K with no unticked event during the watch. If even the highest tested K had events, the panel says so and offers a watch at higher values.

5. **A threshold is not a detection.**
   - **What the table shows:** K × the measured noise is shown as the **per-pixel threshold** in ADU, never as "caught". A flash can exceed it at its centre and still be too small for the minimum patch size, clip on bright terrain, or vanish before confirmation.
   - **What counts as caught:** only a flash actually recovered. With the testing tools on, the panel offers **Check with a test flash**. It injects a marked flash of a chosen size into the measured area, through the existing test-flash path (marked as test data, as now), and reports whether a detector at the suggested K found it at that place and time.

6. **One settled configuration at a time.**
   - **Results that go stale:** a K watch belongs to the camera settings it was measured with. Changing exposure, gain or offset, the target, the mask, the earthshine box or the source discards pending results and says so; a stale result can never be applied. A change made after a watch ends but before Apply discards it too.
   - **Applying camera rows:** they go to the camera together through the editor's existing debounced live request. The next measurement starts only after the camera has reported the new values back and the detector has settled.
   - **The exposure follower:** it adjusts the camera in Preview too, so it is paused while auto-tune measures, and its one-minute hold starts afresh when it resumes.

7. **Measured on the source thread, every frame.**
   - **Why there:** the window sees only the latest frame, about every 50 ms, so a one-frame flash can reach the detector and never reach the window. Measurements are therefore taken in the session, on every frame, with bounded statistics. The session sends progress and results to the panel.
   - **What the panel reports:** how many frames were measured and how much source time they span.
   - **Recordings:** a watch ends at the end of the file or at a loop boundary, and the panel shows the time actually covered. A 10 s clip played six times does not count as a 60 s watch.

8. **Measure, apply, check.** Neither exposure nor gain is trusted to scale the image exactly:
   - **Exposure:** the camera's black level (the pedestal set by Offset) means doubling the exposure does not double the raw median. The suggested exposure is computed above that pedestal, and step 1's check measures the result.
   - **Gain:** its units differ between camera families and models (tenths of a decibel on some, arbitrary steps on others). A gain suggestion is one bounded step in the needed direction:
     - the follower's gain step when one is set, otherwise one twentieth of the camera's gain range;
     - at most a quarter of the range in one apply.

     The check then measures it.
   - **When the aim is out of reach** (the exposure is at its cap and the gain at its limit, or the camera's own range), the panel shows how far the camera can get, instead of suggesting the impossible.

9. **Warnings, not silent changes.** Findings with no single right setting are shown as warnings:
   - **No unmasked samples:** the mask covers the whole frame. No brightness suggestion is made. The exposure follower is fixed the same way: today it would read a fully masked sky as black and keep lengthening the exposure.
   - **Pixels at 0 in the measured area:** raise the Offset. A dark pixel at 0 cannot get darker, and its noise is under-estimated. When the camera has an Offset control, a value is suggested.
   - **8-bit stream with noise below 1 ADU in the area:** each ADU is a coarse step for faint flashes; raise the gain or use RAW16.
   - **Moon: much of the guiding lock box is saturated** (more than 5 %, when a lock box is set): guiding cannot follow a flat white area.
   - **Twilight.** When the site's position is known, the Sun's altitude is shown:
     - **Sky, Sun above −18°:** "The sky will get darker. Auto-tune is best run in full darkness. With Follow the sky's brightness on, the follower will lengthen the exposure as it darkens; otherwise run auto-tune again later."
     - **Moon, Sun above −12°:** "The sky around the Moon will get darker. Run auto-tune again once it is dark." A thin earthshine crescent is often watched in twilight, so this is a reminder, not a block.

10. **Only what tonight's noise decides.** Auto-tune proposes exposure, gain, an Offset warning, K, and (Sky) the follower's limits. It leaves the shape settings unchanged:
    - minimum and maximum patch size;
    - the box limit;
    - large brightening;
    - learn-after time;
    - the dark-patch limits;
    - the mask.

    Those settings describe what an event looks like, not how noisy tonight is. With a SER or AVI recording, only step 2 is offered, and the camera rows read "Not a camera". This makes the K suggestion testable on recorded nights.

11. **With the exposure follower (Sky).** Auto-tune chooses the starting point, and the follower keeps the sky there through the night. Step 1 offers the follower's limits as **their own rows**, separate from the exposure and gain:
    - **Exposure from … to …:** from the camera's shortest exposure (at least 0.1 ms, so a bright dusk can be followed down) to the longest exposure for meteors (250 ms unless changed in the panel).
    - **Gain up to … in steps of …:** the gain applied in step 1 plus a quarter of the camera's gain range (never above the camera's maximum), in steps of one twentieth of the range. The follower raises gain only once the exposure is at its longest, one step at a time, at least 120 s apart. The quarter-range ceiling bounds how far it can go.

    These rows are ticked when the follower is on (the observer's decision 2). The observer can untick them to keep their own limits.

12. **Evidence stays intact.**
    - The watches save nothing.
    - Applied values become ordinary settings, recorded as now: exposure, gain and offset on session_start, and K and the patch limits on every candidate.
    - *(As built.)* Each applied change is logged in `candidates.txt` at the moment it is applied, like the exposure follower's `exposure_change`, instead of one field on the next session_start, which may come hours later or never (Preview and Monitoring in one stream):
      - `autotune_camera`: the target, the measured level and the applied rows;
      - `autotune_readback`: the exposure, gain and offset the camera reported back;
      - `autotune_k`: the old and new K, each tested K with its remaining and found events, its time and its frames with a skipped search, the excluded events, the watch length and the measured noise.

### Considered and left out

- **Re-tuning K during Monitoring.** K is measured in noise units, and the detector re-learns the noise continuously. A brighter or darker sky therefore does not make K wrong, and changing the evidence threshold in the middle of a night without the observer would make the night's candidates harder to compare. Brightness during Monitoring is the follower's job.
- **Running auto-tune automatically at dusk** (with Watch from dusk to dawn). It would change K and camera settings while nobody looks at the result, which goes against design point 1.
- **A model of each camera's gain curve.** It would need per-model data that the SDKs do not give. Measuring again is simpler and always right.
- **Estimating every K from one low-K run.** This is wrong for the reasons in design point 4.

### Technical outline

- **`auto_tune.h/.cpp`** (no widgets). These are plain functions and small types, unit-testable on synthetic and recorded frames:
  - the aims table, with the Sky band from `SkyExposureRule`, so the two cannot disagree;
  - `earthshineArea(frame, box)` returns the area and the reason when it fails;
  - the brightness measurement, which returns no value when there are no samples;
  - the camera suggestion;
  - the choice of K from the per-K event counts.
- **Session.** A watch is a bounded measurement the session runs on the source thread. It runs the extra detectors (copies of `FlashDetector` with only K changed), accumulates brightness and noise statistics on every frame, and counts new candidates per K. It stops on a configuration change, at the end of a recording, at a loop boundary, or when Monitoring starts. Progress and results are sent to the panel, as the detection view is now.
- **`skyLevel`** returns no value for a fully masked frame. The follower then does nothing and says why.
- **`AutoTunePanel`** (widget) holds the two steps, the rows, the K table, the events list and the warnings. It is opened by the **Auto-tune…** button at the top of the Detection dock. `MainWindow` applies camera rows through `CameraSettingsEditor::setControlValue` and the live Preview path, which is shared by all four camera families, and pauses the follower during a measurement.
- **Preview overlay:** the earthshine outline, drawn like the mask but in its own colour.
- **Help:** every control in the panel has a tooltip and ⓘ (Feature-24), including the aims, the K values tested, and the twilight advice.

### Done when

1. In core tests on synthetic frames of known brightness, black level and noise:
   - the suggested exposure brings the level into the aim for each of the three workflows;
   - the Moon keeps its exposure within 10–40 ms and corrects with gain;
   - a fully masked sky gives no level and no follower change;
   - the earthshine area of a synthetic crescent (sunlit limb, earthshine, off-limb sky) covers the earthshine and none of the other two.
2. A replay test with two bright cores joined by a faint bridge:
   - each K's count equals that of a detector run alone at that K;
   - the suggested K is never one that had an event;
   - *(Revised after the second review.)* Excluding an event removes it and leaves other events, even in the same frame, counted.
3. On a recorded night from `test_data`, a separate check after the watched span:
   - the suggested K, applied to the same recording, gives no false triggers over a known quiet span;
   - a set of marked test flashes of stated widths, durations and positions is reported with how many were recovered.
4. UI tests with a fake camera:
   - Measure camera → Apply sends exposure and gain together, once, through the live path;
   - the K watch waits for the readback;
   - a setting changed after a watch but before Apply discards the result;
   - Apply and the button are disabled during Monitoring, including when the night schedule starts it;
   - the follower is paused during a watch;
   - with Follow on, the follower's limits are filled in;
   - *(As built.)* every applied change is logged in `candidates.txt`.
5. The real-window test (`tests\gui_e2e_test.ps1`) runs a quick auto-tune on the synthetic source.
6. MANUAL, README and the camera settings guide describe Auto-tune, its aims, its two steps, the twilight advice and its limits.

### The observer's decisions (21 November 2026)

1. **The Moon's measured area:** the observer draws a box on the earthshine. Auto-tune then finds the whole earthshine area and shows it on the preview as a visual confirmation (design point 3).
2. **The follower's gain after accepting:** auto-tune may raise it, within a bounded ceiling (design point 11). The observer's concern is that a lot of gain changes could cause problems. Hence the ceiling, gain only after the exposure is at its longest, the twilight advice to run auto-tune in full darkness (design point 9), and a separate row that can be unticked.
3. **Watch lengths:** 15 s and 60 s.
4. **The button:** in the Detection settings, prominent and visible at once, at the top of the dock.

### Feature-26 design review — 21 November 2026

I recommend keeping the Preview workflow and making two changes before approval. Tune the camera first, then assess K on frames taken at the accepted settings. Give the observer separate readings for the pixel threshold and for any flash actually recovered.

1. **A detector run at K=3 cannot tell us which higher K would have fired.** Two bright cores joined by a faint bridge can fail the maximum patch size at K=3 and pass as separate patches at K=6. A dense frame can also exceed the bounded patch search at the lower K. Across frames, K changes which pixels learn the background and which patches reach two-frame confirmation. The archive tests already contain a flash missed at the lower K and recovered at the higher one. For a first version, count actual Preview candidates at the current K, offer a trial change, then measure again at that K. Report the count and usable duration for each tested K. Include enabled dark and large-change triggers, and group detections of the same event so a plane lasting many frames can be excluded once. [Detector implementation](flash_detector.cpp) · [Measured archive recovery](docs/reference-and-manual-validation.md)

2. **Label K × noise as a per-pixel threshold in ADU.** A flash can exceed that threshold at its centre and still miss the minimum patch size, clip on bright terrain, or disappear before the confirmation frame. Reserve “caught” for a marked injection that produces a candidate at the injected place and time. The existing replay probe already checks this. For acceptance, use a known negative interval and a separate set of marked flashes with stated widths, durations and positions. Report recovery on that second set alongside the quiet-span result. [Replay validation](docs/reference-and-manual-validation.md)

3. **Measure one settled configuration at a time.** Applying exposure, gain or offset invalidates a K measured before the change. Allow camera rows to be applied together through the editor's existing debounced live request, wait for readback and settling, then offer the K watch. The sky follower already writes controls in Preview and can intervene during a 60 s watch. Suspend its adjustments while measuring and clear its hold timer on resuming. Invalidate pending results on a target, mask, box or source change. A scheduled transition into Monitoring should cancel the watch and disable Apply even if the panel is already open. Record the rows that took effect and their readbacks in the matching session's provenance. [Camera editor](camera_settings_editor.cpp) · [Sky follower and schedule](mainwindow.cpp)

4. **Take measurements on the source thread.** The window receives a replaceable latest frame, normally at 50 ms intervals, so a one-frame flash can reach the detector and never reach the widget. Let the session accumulate bounded statistics from the normal detector and publish progress and results to the panel. Report measured frames and elapsed source time. End a recording watch at EOF or a loop boundary and show the actual coverage. A repeated 10 s clip should never qualify as a 60 s observation. [Session frame path](session.cpp)

5. **Handle missing measurements and camera limits explicitly.** A fully masked sky currently gives the same numeric level as a black sky. Report “no unmasked samples” and withhold the brightness suggestion in that case. A black-level pedestal also means doubling the exposure need not double the raw median. Use a bounded trial step and remeasure, especially near clipping. Show when the camera cannot reach the aim within the exposure cap. Correct the example that keeps 50 ms despite the 40 ms flash limit. On a brightening sky the existing follower reduces gain first when it can, so align the proposed correction order with that behavior. [Sky measurement and exposure rule](sky_exposure.cpp)

For the open decisions, I would use the drawn box for earthshine only and skip it for sunlit transits. Keep 15 s and 60 s as convenient watch lengths and put the button beside Profile. Preserve the observer's follower limits by default and offer the expanded gain range as a separately selectable change. A fake-camera test that changes settings after Watch completes but before Apply, plus a replay test with the joined patches described above, would exercise the two easiest mistakes to miss.

### Response to the design review — 21 November 2026

All five points were checked against the code and accepted; the design above is revised accordingly.

1. **Low-K run:** accepted. The archive validation confirms it (a flash missed at K = 6, found higher). Instead of one detector at a low K, several complete detectors run at the K values tested, each exactly as Monitoring would (design point 4). A sequential **Try K …** is the fallback when the computer cannot run them together. Enabled large-change and dark triggers are included, and events are counted as new candidates, so one plane counts once.
2. **"Caught":** accepted. The table shows a per-pixel threshold. "Caught" is reserved for a marked test flash recovered at its place and time (design point 5).
3. **One settled configuration:** accepted. Camera first, then K. A watch waits for the readback and settling. Any change discards pending results. The follower is paused during measurement. The night schedule cancels a watch. The readbacks go into the `autotune` provenance (design points 6 and 12).
4. **Source thread:** accepted. The window's latest-frame path would miss one-frame flashes (design point 7).
5. **Missing samples and camera limits:**
   - **Fully masked sky:** accepted. `skyLevel` returns 0 then, which also affects today's follower, so that is fixed with this feature (design point 9).
   - **Pedestal:** the pedestal and the bounded step are covered by measure, apply, check (design point 8).
   - **Out of reach:** an unreachable aim is reported.
   - **My earlier mistakes:** the 50 ms example and the Sky correction order are corrected; the order is now the follower's in both directions.

On the open decisions the review and the observer agree:
- a box for earthshine only;
- 15 s and 60 s;
- the button in the Detection dock.

For the follower's limits, the review suggested keeping the observer's limits by default. The observer chose to let auto-tune raise the gain. The design does both: the limits are a separate row, ticked by default when the follower is on, and the gain ceiling is bounded.

### Feature-26 second design review — 21 November 2026

The two-step workflow and independent detector runs address the main findings from the first pass. I would keep the observer's four decisions. Before implementation, I would settle three details that determine whether the K recommendation is trustworthy.

1. **A zero count needs usable coverage.** At a low K, enough pixels can cross threshold that `FlashDetector` skips its compact-patch search and sets `patchSearchLimited` or `darkSearchLimited`. With large-change triggers off, that row can show zero candidates even when a higher K resolves two real patches. A fully masked sky also produces zero candidates at every K. Show the usable span and search-limited frames per row. Withhold a quiet-K recommendation when there is no searchable area or an enabled search was skipped during the comparison. Add a dense-frame replay that would otherwise select the lowest K for precisely this reason. [Detector search and limit flags](flash_detector.cpp)

2. **Give each K the same start and protect normal acquisition.** On a live camera, the existing Preview detector may already have minutes of learned history while a new trial detector starts with its first frame. Give every compared row the same initialization frames and count over the same subsequent frames. Budget each extra detector against the session's shared RAM ceiling as well as its frame-time allowance. If none fits, the proposed **Try K** still needs a way to run: offer an explicit change to the ordinary Preview K and label the second watch with its own time span. Test under a tight RAM ceiling that Preview continues and no row claims frames it missed. [Detector state](flash_detector.h) · [Shared memory budget](docs/feature-5-validation.md)

3. **Specify exactly what excluding an event does.** Step 2 says unticking a real event removes it, but design point 4 selects a K with “no unticked event.” Those rules give opposite answers. Use **Exclude from noise count** and choose the lowest eligible K with zero *remaining* candidates. Preserve raw and excluded counts per K in the table and provenance. The detector tracks adjacent patches across frames. A fast plane can move beyond its previous box and produce multiple candidates, and two independent candidates can occur in the same frame. Keep the individual candidates inspectable when grouping them. Test a real transit and a separate noise patch in the same frame: excluding the transit must leave the noise patch counted. [Patch matching](flash_detector.cpp)

Three smaller changes would make the camera and evidence behavior testable:

- **Make the pedestal optional.** The camera adapters expose Offset or Black level in vendor control units. The proposal needs a verified conversion before subtracting that number from a raw median in ADU. If it is unknown, take a bounded exposure step and remeasure. For the earthshine outline, test a tight crop with no off-limb sky: the darkest 2% can be lunar terrain. Fall back to the observer's box when the background estimate is unreliable. Let the observer proceed to K with their current settled settings even if they decline a camera suggestion and the brightness remains outside the aim. [Camera offset readback](cameras/qhy_source.cpp) · [Mode-dependent black-level range](cameras/touptek_sdk.cpp)
- **Cover manual recording in Preview.** An observer can press **Record** in Preview, and the session applies a test flash before passing the frame to the recorder. A recovery check started then would put the flash in the observer's SER. Keep camera Apply and the injection check unavailable during a manual recording, including when Record starts with the panel open. Verify that cancelling a pending check leaves the recorded frames untouched. [Session frame order](session.cpp) · [Manual recording workflow](MANUAL.md)
- **Invalidate on detector edits as well as camera edits.** Changing minimum patch size, one-frame confirmation, noise floor or the reference time changes what the K table means. Bind each result to the complete detection settings used for that watch and check them again at Apply. A UI test can finish a watch, switch one-frame confirmation, and verify that the old K suggestion can no longer be applied. [Detector settings handling](flash_detector.cpp)

### Response to the second design review — 21 November 2026

All six points were checked against the code and accepted. Two are met in a slightly different way, noted below.

1. **A zero count needs usable coverage.** Accepted. Each row shows how much time it measured and on how many frames its patch search was skipped. A row with a skipped search, or one that stopped early or covered less than 80 % of the watch, is never suggested. A fully masked sky stops the watch with "there is nothing to watch". Test: `aSkippedSearchIsNeverAQuietK`.
2. **The same start, within the budgets.**
   - **Same start:** accepted, met differently. Rather than re-learning every copy from the same first frames (about 5 s of a 15 s watch with the Moon's 2 s learning time), every row is a copy of the live detector taken at one frame, then re-armed with the existing `rearm()`. All rows start from the same learned background, and every row counts over the same later frames. The watch first waits until the live detector has learned for three of its time constants (at most 10 s).
   - **Budgets:** copies run only within seven tenths of the frame time and within the part of the RAM ceiling's processing reserve that no buffer is sized for. A copy refused by the RAM ceiling stops only its own row.
   - **No room:** with no room for a copy, the live detector's own candidates are counted at the current K, and **Try K** changes the ordinary Preview K visibly and watches again. Each row keeps its own time span.
3. **Excluding an event.** Accepted. The list offers each event to exclude from the noise count. One listed event is the candidates of different K rows at the same place and time. The suggestion is the lowest eligible K with no remaining events. Raw and remaining counts are shown and logged. Test: `excludingAnEventLeavesOthersCounted`.
4. **The pedestal.** Accepted. No vendor offset is converted.
   - **Black level:** two brightness measurements at the same gain and different exposures give it in ADU. Without them, an exposure change is bounded to a factor of four, and the check measures it.
   - **Tight crop:** the earthshine area falls back to the box. It does so when the darkest cells are not much darker than the box (below 60 %), or when they do not reach the frame's border. **Measure only my box** forces the fallback.
   - **Step 2 any time:** the K watch can be run without accepting a camera suggestion.
5. **Manual recording.** Accepted. Camera Apply and the flash check are unavailable during a recording. The session also cancels a pending check flash, before the flash reaches a frame, when a recording starts or is requested. The cancelled flash is never drawn, so the recorded frames stay untouched.
6. **Detection setting changes.** Accepted. A K result is bound to the complete detection settings and the camera values it was measured with. Any detection change withdraws it, and Apply K checks both again. Test: `autoTuneMeasuresAppliesAndChecks` switches one-frame confirmation after a watch.

### Feature-26 status & verification

- **Implemented** on 21 November 2026:
  - `auto_tune.h/.cpp`: aims, brightness over an area, the earthshine area, the camera suggestion, K values, event groups and the choice of K;
  - `auto_tune_watch.h/.cpp`: the measurement on the source thread, with the K rows, the flash check, and stopping on any change;
  - the `Session` hooks;
  - `auto_tune_panel.h/.cpp` and `mainwindow_autotune.cpp`;
  - the preview's earthshine outline;
  - the **Auto-tune…** button above the Detection dock's settings.
- **Follower fixes:** `skyLevel` returns no value for a fully masked frame, and the follower then waits. The follower also pauses while auto-tune measures.
- **Tests:**
  - **Core:** the 17-test `auto_tune` suite.
  - **Window:** `autoTuneMeasuresAppliesAndChecks` and `autoTuneOutlinesTheEarthshineBox` run the whole flow with a fake ZWO camera. Small-screen fit and help on every control are checked with the panel open.
  - **Real window:** `tests\gui_e2e_test.ps1` runs a quick K watch on the synthetic sky and applies the suggestion; its run gave K 5.0 with a 9 ADU per-pixel threshold.
  - **Suites:** all 23 CTest suites pass.
- **Pending:**
  - **Done-when 3:** a replay on a recorded earthshine night of the suggested K's quiet span and of marked flashes recovered. It needs the representative earthshine recording that Feature-27's field validation also asks for.
  - **Real cameras:** checks on a real camera of the gain step and the readback check.
  - **Night sky:** a run under a real night sky.

---

## Feature-28 — Auto-tune's own window and explicit preview drawing

*Proposed and implemented on 21 November 2026, from the observer's remarks after using Feature-26.*

1. **Auto-tune in its own window.** Pressing **Auto-tune…** expanded the panel at the top of the Detection dock and pushed every setting down. Auto-tune now opens in its own window beside the main one, with a scroll area inside. Its size and place are remembered. Closing it ends a box being drawn and hides the earthshine outline; a measurement in progress goes on and its result is shown when the window is opened again.
2. **A drag draws only what was chosen.** On the Moon every drag locked guiding, so drawing the earthshine box and locking guiding could be confused. A drag on the preview now draws only after the observer chooses what to draw:
   - **Draw lock box** (new, in Guiding): the guiding lock box, cyan, labelled *Guiding lock*;
   - **Draw earthshine box** (Auto-tune): purple, labelled *Earthshine*, its area tinted purple;
   - **Select lunar anchor** (Time-lapse): pink, as before;
   - **Draw mask** (the sky): red, as before.

   Choosing one turns the others off, and each turns itself off after one box. While a box is being drawn, its rubber band has the colour of what it will become. With nothing chosen, a drag draws nothing and the status line says how to choose. **Lock at selection** (a clicked pixel) is unchanged.
3. **Dusk to dawn needs the site's position.** With **Position known** unticked, **Watch from dusk to dawn** stayed ticked and did nothing. Without a position it is now turned off and disabled, as is **Sun below**, and the panel says why. With the position back the observer ticks it again.

### Feature-28 status & verification

- **Implemented:**
  - `MainWindow::setupAutoTune` (the window);
  - the `GuidingPanel` **Draw lock box**;
  - `MainWindow::chooseDrawing` (one drawing at a time, its colour);
  - `PreviewWidget` box labels and the rubber band colour;
  - `DetectionPanel::setSitePositionKnown`.
- **Tests:**
  - `aDragDrawsOnlyWhatWasChosen`: the window opens without changing the dock; a drag with nothing chosen draws nothing and says so; the two drawings are exclusive; an earthshine box is not a lock; closing the window ends drawing.
  - `dragLocksOnAFeatureAndClickStillSelects` now locks through **Draw lock box**.
  - `nightScheduleAndExposureFollower` checks the schedule is turned off, disabled and saved off without a position.
  - Help and small-screen tests cover the auto-tune window.
- **Pending:** `tests\gui_e2e_test.ps1` was updated to find the auto-tune window, but it was not run: SeleneWatch was observing from the Release build. A look on the observer's laptop is also pending. *Later the same day:* the real-window test found the auto-tune window and passed, before the Feature-30 commit.

---

## Feature-29 — Site and instrument presets

*Proposed and implemented on 21 November 2026.*

An observer who observes from more than one place, or with more than one telescope, retyped the site and instrument each time. **Session → Site and instrument…** now has a **Presets** row:
- **Choosing a preset** fills in the observer, the site, its position and the instrument. Nothing is used until **OK**.
- **Save as preset** stores the values in the form under the name typed beside it, replacing a preset of the same name.
- **Delete** removes the chosen preset.

The NTP clock check belongs to the computer, not to a site, so it is not part of a preset. Presets are kept in QSettings under `site/presets/` (`site_presets.h/.cpp`).

### Feature-29 status & verification

- **Implemented** in `site_presets.h/.cpp` and `SiteDialog`.
- **Test:** `sitePresetsSaveLoadAndDelete` saves two presets (one without a position), loads each back exactly, replaces one by name and deletes one.

---

## Feature-30 — Minimum patch from auto-tune

*Proposed on 21 November 2026. Under discussion; not approved for implementation.* *Approved and implemented the same day: see the observer's decisions and the status below.*

The observer asked whether auto-tune can also find the minimum patch, which decides how small an object can be detected.

### What the minimum patch trades

A candidate must cover at least **Minimum patch** pixels at K (8 by default):
- **Too large:** a faint flash covers few pixels above K and is rejected. A flash's footprint at K is set by the optics and seeing (its FWHM) and by how far its peak stands above K × the noise: a flash just above the threshold covers only its core.
- **Too small:** noise, single hot pixels, cosmic-ray hits (one to four pixels) and twinkling stars pass.

So the minimum patch is not a property of the night's noise alone, as K is: it depends on the image scale and seeing (stable for one instrument) and on the faintest flash the observer wants. It is worth measuring rather than guessing, but from two sides.

### Proposal

1. **The signal side: the footprint of a just-detectable flash.**
   - **Moon:** a marked test flash with the seeing's FWHM, at an amplitude just above the threshold (for example 1.5 × K × the measured noise), is injected into the measured area, as the flash check does. The size of the patch it makes at K is the footprint to protect: the minimum patch must not be larger. FWHM is the observer's Test flash setting, or for the sky the measured FWHM of stars outside the mask.
   - **Sky:** meteors are streaks, far larger than a star, so there the minimum patch matters mainly for noise.
2. **The noise side: what smaller minimum patches would trigger.** The K watch's complete detectors also run at smaller minimum patches, for example the current value, two thirds of it and a half. The table then becomes K × minimum patch, with the events of each. This is affordable only within the same frame-time and RAM budgets, so pairs are tested only where there is room. The thorough watch is the natural place.
3. **The suggestion:** the smallest tested minimum patch, never larger than the footprint, whose row at the suggested K has no remaining events, and never below 3 pixels (single hot pixels and most cosmic rays). It is shown together with the faintest flash it keeps.

### Questions for the observer

1. Should the minimum patch be suggested at all, or only measured and shown (footprint and noise at each size), leaving the choice to the observer?
2. Is the Test flash's FWHM the right seeing for the Moon, or should auto-tune measure the sharpness of the earthshine (for example the edge of a crater rim) instead?
3. Is a longer thorough watch acceptable when pairs of K and minimum patch are compared (the copies share the same frame-time budget, so fewer pairs fit at a high frame rate)?

### The observer's decisions (21 November 2026) and the approved design

1. **A value is suggested**, as for K, for the flashes watch only (Feature-31). The shadows keep their fixed 20-pixel default.
2. **The flash width.**
   - **With an image scale:** a real flash is a point source, as wide as a star: the FWHM in pixels is the typical seeing divided by the image scale (″ per pixel, from **Site and instrument**). The typical seeing is one field in the auto-tune window, 2.5″ by default, and is remembered.
   - **Without an image scale** (no focal length or pixel size): the **Test flash** FWHM (3 px by default) is used and labelled as an assumption, with a one-line hint to enter the focal length and pixel size. A narrower assumed flash keeps the minimum patch small, which errs towards catching faint flashes; the noise watch still rules out any value that triggers on noise.
   - **The pixel size** will be filled in from the connected camera's SDK when the observer has not entered it (times binning), so usually only the focal length is needed.
   - **Later:** measuring the blur on the Moon's limb.
3. **A separate step, after K.**
   - **3. Minimum patch (flashes):** the footprint is measured first. One marked test flash of the assumed width is injected with its peak at 1.5 × K × the measured noise, and a copy of the live detector with a minimum patch of 1 counts the pixels it covers at K.
   - **The noise watch** then runs for 60 s at the applied K, with complete detector copies at the current minimum patch and about ⅔, ½ and ⅓ of it (never below 3).
   - **The suggestion** is the smallest tested value with no remaining events and a fully searched watch, no larger than the footprint and never below 3. When noise needs a larger value than the footprint allows, the panel says that flashes of this width cannot be told from noise at this K, and suggests the smallest quiet value.
4. **The MANUAL explains** why a test flash is injected into real frames (section 2.6).

### Implementation plan

1. **Core** (`auto_tune.h/.cpp`): `minPatchValuesToTest`, `flashWidth` (seeing, image scale, fallback), `footprintAmplitude`, `chooseMinPatch`, and the row's `minPixels`; tests in `auto_tune_tests.cpp`. **Done** (21 November 2026): two new tests, all 21 auto-tune tests pass.
2. **Watch** (`auto_tune_watch`):
   - rows that vary the minimum patch at a fixed K;
   - a footprint kind, injecting through the flash path into a copy with minimum patch 1, which reports the patch size at the flash.
3. **Panel and window:** step 3, with the seeing field, the width readout and its source, the 60 s watch, the table, the footprint and Apply; logged as `autotune_min_patch`.
4. **Camera pixel size** from the four SDKs.
5. **Tests:** window and real-window tests, then the MANUAL step.

**Status (21 November 2026): implemented.**
- **Steps 2 to 4:**
  - footprint and minimum-patch rows in `AutoTuneWatch`;
  - step 3 in the panel, with the seeing remembered as `autotune/seeing`;
  - the window flow, logged as `autotune_min_patch`, and Apply bound to the settings it was measured with;
  - the pixel size from the ZWO, QHY and Player One SDKs, and ToupTek's as an optional export.
- **Tests:**
  - `theFootprintOfAJustDetectableFlashIsMeasured`: a 3 px flash covers a few pixels, a 6 px one more;
  - `minimumPatchRowsCountWhatEachValueWould`;
  - `autoTuneSuggestsTheMinimumPatchForFlashes`: the window flow, the Test-flash fallback, the camera's pixel size, and the scale from the seeing.
- **Not in the real-window test:** its 60 s watch is too long there.
- **Pending:**
  - a run on a real earthshine recording or the real sky;
  - measuring the blur on the Moon's limb (later).

---

## Feature-31 — The Moon's flashes and shadows watched apart

*Proposed and implemented on 21 November 2026, at the observer's request.*

Flashes on the earthlit side need a sensitive detector and the earthshine at 3–10 %, which saturates the sunlit side. Shadows on the sunlit side need it unsaturated, and a detector insensitive to seeing on bright terrain. One set of settings cannot serve both.

**Watching** now offers three choices:
- **The Moon: flashes on the earthlit side.** It keeps the Moon's settings and profiles from before, with darkening always off. **Ignore brighter than** (30 % of full scale by default) leaves out pixels whose learned brightness is above it: the sunlit side and the glare by the terminator, where no flash can be seen. It follows the Moon's drift. The test-flash readout says when a chosen pixel is above it.
- **The Moon: shadows on the sunlit side.** It has its own settings and profiles, with darkening always on. Its defaults favour no false triggers: K 12, shadows of at least 20 pixels confirmed over two frames, dark patches up to 20000 px and 10 ×, and large darkening off.
- **The sky**, as before.

The **Also trigger on darkening** checkbox is gone. Both Moon watches save under `events/moon/`, share the Moon's capture settings and guiding, and run one at a time. Auto-tune follows the watch: earthshine aims for the flashes, sunlit aims for the shadows.

**Two cameras, two copies of SeleneWatch** (checked in the code, not with hardware):
- **Files:** no conflict. Session, clip and recording folders are created atomically, with a `-2` suffix on a clash.
- **Settings:** shared unless each copy is started with its own `SELENEWATCH_SETTINGS_NAME`.
- **Hardware:** each copy must open a different camera. Only one may guide the mount. CPU, RAM ceiling, USB and disk add up.

**Tests:**
- `theSunlitSideIsLeftOutForFlashes` (detector).
- `eachTargetKeepsItsOwnSettings` and `darkeningIsForTheMoonOnly` (window), plus the end-to-end window and real-window tests, which now flash in one watch and shadow in another.

---

## Feature-32 — The end of a session

*Proposed on 21 November 2026, from a discussion with the observer.*

The observer often leaves the telescope unattended. A session must then end by itself, at a time the observer chose, and leave the mount in a known state. Today:
- **The sky** ends at dawn through **Watch from dusk to dawn**, which also starts it.
- **A time-lapse** has its own stop condition: until Stop, a fixed duration, a UTC end time, or a number of stacks. The end time is in UTC only.
- **The Moon** has no end: Monitoring runs until the observer stops it or something fails.
- **After any end** the mount keeps tracking. On a German equatorial mount, tracking for hours unattended can drive the telescope into the pier.
- **Lost guiding** does not end anything. When the lock finds no match for 2 s, it searches wider for 60 s and then gives up until the observer locks again. Guiding sends nothing meanwhile, and a time-lapse only shows a warning. A Moon or planet session then goes on while the target drifts out of the field.

### What shapes the design

1. **One way to end, for every mode.** Monitoring (Moon or sky) and Time-lapse share one **Ends** setting, with the same choices and the same wording. Times are shown in local time with UTC beside them.
2. **An end is complete.** Whatever ends the session, the evidence is finished and the mount is left as the observer chose.
3. **The mount: keep or stop tracking, nothing else.** SeleneWatch does not park, slew or unpark. The observer chooses, before the night, whether the mount keeps tracking or stops tracking at the end. The choice cannot be forgotten: it has no default, it is always shown, and keeping tracking carries a warning.
4. **Guiding that is lost ends the session.** An observer who turned guiding on wants a guided session. Without guiding the target drifts away and nobody is there to lock again.
5. **Every end says why.** The reason and what was done to the mount are logged and shown in the nightly report.

### The Ends setting

A row in the stream controls above the preview, beside **Start monitoring**, applies to Monitoring and to a time-lapse. It shows a summary and **Change…**. For example: *Ends 04:55 local (03:55 UTC): the Moon below 10° · then the mount stops tracking.*

**Change…** offers these conditions. Any number can be ticked; the session ends at the first one met. With none ticked, it runs until the observer stops it.
- **At a local time.**
- **After a duration**, from the start.
- **At dawn**: when the Sun rises above the **Sun below** limit. This needs the site's position.
- **When the Moon sinks below** an altitude (10° by default), for the Moon and a Moon time-lapse. This needs the site's position. The Moon's altitude comes from a low-precision lunar position with its parallax (accurate to a few tenths of a degree), in the same file as the Sun's (`sky_schedule`), with no new library. This is the natural end for an evening crescent: earthshine is observed in twilight and ends at moonset, not at dawn.

What changes in the existing controls:
- **The sky:** **Watch from dusk to dawn** is removed (the observer's decision below). Its stop at dawn becomes the **At dawn** condition, ticked for anyone who had the schedule on, and it can be combined with an earlier local time. The automatic start at dusk goes; it may come back later as an extension of **Ends**.
- **Time-lapse:** **Fixed duration** and **UTC end time** move to **Ends**, the end time becoming local. **Number of stacks** stays in the time-lapse panel and is one more condition: whichever comes first.

### What an end does

**Which ends count:**
- an **Ends** condition being met;
- a failure: the camera lost, the source failing, the RAM ceiling;
- the disk reserve. *(New for Monitoring:* today a clip refused for the disk reserve is not saved, and Monitoring goes on saving nothing. It now ends.*)*
- lost guiding (below).

**What happens:**
- **Monitoring:** the open clip and any continuous recording are finished, the nightly report is written, guiding is turned off and the camera is closed.
- **A time-lapse:** the current period is finished and the video is built from the completed stacks, as at an early stop today.
- **Then the mount** is kept tracking or stopped, as chosen.
- **The record:** a `session_end reason="…" mount="…"` line in `candidates.txt` (or `timelapse.txt`). The nightly report shows the end and its reason. The window says what ended, when and why.

**The observer's own Stop leaves the mount as it is.** The observer is there, and may only be changing a setting in Preview.

### The mount at the end

**The choice.**
- **Keep tracking** or **Stop tracking**, shown on the **Ends** row whenever a mount is connected.
- It has no default. The first start of Monitoring or a time-lapse with a mount connected asks for it; it is then remembered, and **Change…** changes it.
- **Keep tracking** shows a warning on the row: *The mount keeps tracking after the session ends. On a German equatorial mount it can reach the pier: set the meridian limits in the mount's driver.*

**How it is done.**
- **Stop tracking** sets ASCOM `Tracking` to false, then reads `Tracking` back.
- A mount that does not let its tracking be set (`CanSetTracking` false) has the choice disabled, with the reason.
- If the mount is disconnected or does not answer, the failure is logged and the window says the mount may still be tracking.

**The mount interface gains one command, `stopTracking`.** It stops motion, so the rule that nothing SeleneWatch sends can leave the mount moving still holds. The [project description](PROJECT_DESCRIPTION.md)'s mount section and `guiding/mount.h` say so. `SimulatedMount` implements it for the tests.

**The sky needs no mount.** It is watched with a fixed camera and lens, so the mount choice is not shown in Sky mode, and the mount stays Moon-only as today.

### Lost guiding ends the session

While guiding is on, for Monitoring and for a time-lapse, the session ends:
- **At once** when guiding stops for a safety reason:
  - the mount stopped tracking, is slewing or is parked;
  - the side of pier changed;
  - corrections have no effect;
  - the pulse cap was reached;
  - a pulse does not end;
  - the mount does not answer.
- **After the grace period** when the lock is lost and not found again. The lock's wide search, 60 s today, lasts the grace period instead.
  - **The grace period** is set in the Guiding tab: 2 minutes by default, from 30 s to 10 minutes. Passing clouds often last longer than 30 s. With the mount tracking, the Moon drifts only slowly meanwhile, and the search covers 64 px.
  - **When the lock is found again** within the grace period, guiding goes on as now and nothing ends.

**Only guiding counts.** A lock without guiding, used only for the drift readout, ends nothing.

**The Guiding tab says it** beside **Start guiding**: *While guiding, a lost lock (after the grace period) or a guiding stop ends the session.* The same text is the control's help.

### Done when

1. **Core tests:**
   - the end decision is a plain function: the first condition met among local time, duration, dawn and the Moon's altitude, with none ticked meaning no end;
   - the Moon's altitude agrees with published positions within 0.3°.
2. **A scheduled end, with the simulated mount:** Monitoring ends, its clip and recording are finished, the stream is closed, tracking stops and the `session_end` line names the reason and the mount.
3. **Lost guiding, with the simulated mount:**
   - a mount that stops tracking ends the session at once;
   - a lock lost for longer than the grace period ends it;
   - a lock found again within the grace period ends nothing.
4. **The disk reserve:** a clip refused for the disk reserve ends Monitoring.
5. **Time-lapse:** an end at a local time builds the video; a lost lock while guiding ends the time-lapse.
6. **The mount choice:**
   - the first start with a mount connected asks for it;
   - **Keep tracking** shows the warning;
   - a mount that cannot set its tracking has the choice disabled;
   - the observer's own Stop leaves the mount tracking.
7. **The sky:** no mount choice is shown. **Watch from dusk to dawn** is gone, and a saved one becomes **At dawn**.
8. **Window:** every new control has help (Feature-24) and fits the small screen (Feature-23).
9. **Documentation:** the MANUAL and README describe **Ends**, the mount choice and the grace period.
10. **By hand:** EQMOD stops tracking at a scheduled end and after guiding is lost.

### Out of this step

- Parking, slewing or unparking the mount (the observer's decision).
- Ending a session because tracking stopped while not guiding.
- Starting a Moon session when the Moon rises above an altitude: a natural follow-up, cheap once the Moon's altitude exists.
- Starting a sky session at dusk (removed with **Watch from dusk to dawn**). It can come back as a start condition beside **Ends**.
- A mount for the sky.

### The observer's decisions (21 November 2026)

1. **One shared Ends row** beside the start buttons, with the choices proposed.
2. **No parking.** At the end the mount keeps tracking or stops tracking. The observer must choose one, and a warning makes sure keeping it tracking is not forgotten.
3. **The choice applies to every end SeleneWatch makes by itself**: the schedule, lost guiding, a lost camera, a full disk.
4. **The sky needs no mount.** It is watched with a fixed camera and lens.
5. **Lost guiding ends the session**, for Monitoring and for a time-lapse (a Moon or planet time-lapse is guided too), after a grace period longer than today's for passing clouds.
6. **Watch from dusk to dawn is removed**, with every reference in the code and the documentation. A start condition can be added later by extending **Ends**.

### Feature-32 status & verification

**Implemented** on 21 November 2026:
- **The conditions:** `session_end.h/.cpp` (the settings, `endTime`, `plannedEnd`, their texts) and the Moon's altitude in `sky_schedule.h/.cpp`: the Astronomical Almanac's low-precision position with its parallax. Dawn is now a rising crossing of the Sun.
- **The window:** `mainwindow_session_end.cpp` (the Ends row, the session's start, the checks every second, the end, the first-start question, the records) and `session_end_dialog.h/.cpp` (**Change…**).
- **The mount:** `Mount::stopTracking` and `MountState::canSetTracking`; `AscomMount` writes `Tracking` false after reading `CanSetTracking` at connect; `SimulatedMount` stops the shared pointing's tracking.
- **The guider:** `requestStopTracking` (ends guiding first, then stops tracking and reads it back), `setLostAfter` (the lock's search time, **Lock lost after** in the Guiding dock, 2 min by default, 30 s to 10 min), and `GuideStatus::unplannedStops`, which counts guiding stops that were not the observer's or the stream's.
- **Removed:** **Watch from dusk to dawn**, **Sun below** and the schedule's reading in the Detection dock, the window's night schedule and `nightAction`; the time-lapse's **Fixed duration** and **UTC end time** (its **Stops** choice is now **When the session ends** or **After a number of stacks**).

**As built, beside the proposal:**
- **The record.** There is no separate `session_end` line. The reason goes on the `monitoring_stop` line of `session.txt` (`reason=session end: …`) and on `stop_reason:` in `timelapse.txt`. What the mount did is a `mount_at_end action=… result="…"` line in `session.txt`, shown in the nightly report, which is written again for it, and a `mount_at_end:` line in `timelapse.txt` once the time-lapse has written that file.
- **The report rewrite** is tried again, a second apart, up to five times. On Windows a report written moments before can still be held open by another program (a virus scan), and replacing it is refused (found by the window test).
- **The status line** keeps why the session ended and what the mount did, also when the nightly report's message arrives after it.
- **A short gap is not an end.** A session counts as stopped by itself only after three seconds without Monitoring or the time-lapse, so the sky follower's restart of Monitoring does not end it.
- **The Moon's altitude** agrees with JPL Horizons within 0.04° at 14 times in 2026 and 2030, against the 0.3° proposed.

**Tests:**
- **Core:** `theMoonsAltitudeMatchesJplHorizons`, `aSessionEndsAtTheFirstConditionMet` and the Sun's rising crossing (`sky_extras`); the lock's search time (`guiding`).
- **Window:**
  - `aSessionEndsByItselfAndStopsTheMountsTracking`: the first-start question (Cancel and Stop tracking), Monitoring ended an hour later with the stream closed, tracking stopped and recorded in `session.txt` and the report; the observer's Stop leaving the mount tracking; a time-lapse ended the same way with its record; no mount choice for the sky.
  - `theDiskReserveEndsMonitoring`.
  - `lostGuidingEndsTheSession`: a real calibration of the simulated mount, guiding, the observer's stop of guiding ending nothing, then the mount's tracking stopping and ending the session at once.
  - `theEndsDialogShowsWhenEachConditionIsMet`, with the migration of a saved **Watch from dusk to dawn**.
- **Suites:** all 23 pass. The window suite takes about 110 s instead of 55 s, most of it the calibration.
- **Real window:** `tests\gui_e2e_test.ps1` passed on the Release build, with the **Ends** row in place and the sky group without **Watch from dusk to dawn**.

**Pending:** EQMOD with the observer's mount stopping its tracking at a scheduled end and after guiding is lost.

## Feature-33 — A Record button that becomes Stop

*Requested and built on 22 November 2026, from a discussion with the observer.*

The observer asked for manual recording to work like a recorder: a **Record** button that becomes a **Stop** button while recording, and stops the recording when clicked. The button already toggled since Feature-14 / Feature-17, but only its text changed ("Record" / "Stop recording") and it looked the same in both states, so the change was easy to miss at the telescope.

### What changed

- **Not recording:** the button shows a red dot and **Record**, in the normal button style.
- **Recording:** the button turns red with white bold text, shows a white square and **Stop** followed by the recording's length, for example **Stop 0:42** (m:ss, h:mm:ss from an hour on). Clicking it stops the recording, as before.
- **The length** is the time between the recording's first and last frames, the same figure the `● RECORDING` line in the mode banner shows, refreshed with it once a second.
- **The button's width** is fixed wide enough for **Stop 0:00:00**, so the controls row does not move as the time grows.
- The tooltip while recording says the button stops it and what the time is.
- What starts, stops and ends a recording (frame limit, disk guard, a scheduled recording) is unchanged.

### Design notes

- `MainWindow::updateRecordButton()` owns the button's look. `updateControls()` calls it and keeps deciding whether the button is enabled; `updateStreamReadout()` calls it each second while recording. The icon, tooltip and style sheet are changed only when the state changes (`recordButtonStops_`), not every second.
- The icons are drawn with `QPainter`, with no new image files. A disabled **Record** uses Qt's greyed version of the red dot.

### Feature-33 status & verification

**Tests:** `UiTest::siteAndRecordingControls` checks that the button reads **Stop m:ss** with the red style while recording in Monitoring, and **Record** with the normal style after it stops. The `ui`, `preview`, `session_record` and `manual_capture` suites pass on the Debug build. Both states were checked in offscreen screenshots.

**Pending:** a look at the real window on the observing laptop (1920×1200 at 125 %).

## Feature-34 — Auto-tune sets the camera itself

*Proposed and agreed on 22 November 2026, from a discussion with the observer.*

**What the observer saw.** Step 1 of auto-tune (Feature-26) moved in small steps. Each **Measure camera** → **Apply** → check round changed the gain by at most a quarter of the camera's range (usually one to three twentieths), and the exposure by at most ×4 before the black level was known. The observer then had to press **Apply** again. Earthshine ten times too dark took three or four rounds of clicks. The observer asked for auto-tune to change exposure and gain live, taking as long as it needs, to find the settings for each case.

**Why the steps were small.** Gain units differ between cameras (tenths of a decibel on ZWO, arbitrary steps on others), and Feature-26 suggested one bounded step at a time because every suggestion waited for the observer. Once the observer has asked auto-tune to set the camera, nothing is gained by stopping between rounds, and each measurement shows how this camera answers.

### Stage 1 — the live loop

1. **One explicit start.** **Tune camera** in step 1 replaces **Measure camera**. It runs only in Preview with a camera, never in Monitoring or during a recording, as the camera settings themselves.
2. **Measure, change, settle, measure again.** Each round measures the area's brightness for two seconds, as before. It then sets the next exposure or gain live through the camera settings editor, waits for the camera to report the values back and for Preview to settle, and measures again. It goes on until the brightness is in the aim, or the camera cannot get closer, or 12 rounds have passed (the brightness may then be changing: clouds or twilight).
3. **One control at a time, in each workflow's order** (as Feature-26):
   - **Moon, flashes:** an exposure outside 10–40 ms is first brought into it; then gain; the exposure moves within 10–40 ms only when the gain is at its limit.
   - **Moon, transits, and the sky:** a darker scene lengthens the exposure first (up to 10 ms for transits, the longest exposure for meteors for the sky), then raises gain; a brighter scene lowers gain first, then shortens the exposure.
4. **Steps from the measurements, not fixed caps.**
   - **Exposure** moves on a logarithmic scale. The first move is in proportion to the brightness. With a black level that move falls short and never overshoots, so the next round corrects it.
   - **The black level** *(added while building)*: once two measurements at the same gain and different exposures differ by more than quantisation, they give the camera's black level, and every later move, exposure or gain, aims at the signal above it. Without it, a gain move after a dark sky's exposure moves overshot to the end of the range and came back.
   - **No answer** *(added while building)*: when the brightness did not change after a move (the signal still hidden under the black level), the next move goes twice as far.
   - **Gain:** the first move assumes one stop for every tenth of the camera's gain range. After that, each move uses the measured response of the last two measurements (a secant step on the logarithm of the brightness).
   - **Never past what was measured:** the measurements on each side of the aim bound the next move. A move that would leave those bounds halves the interval instead, so the loop cannot swing back and forth.
   - **Saturation** hides the true level. A saturated measurement only bounds the move. The next move is a quarter of the exposure, or a quarter of the gain range down.
   - It stops when the next setting would equal the current one, for example when the aim lies between two gain units.
5. **Shown as it goes.** The panel lists each round: the measured level, and the control moved, from and to. The preview shows each change live.
6. **Safe as before.**
   - The camera's own range and each workflow's limits are never exceeded.
   - Changing a camera control by hand, the target, the mask or the measured area stops the loop, and so does **Cancel**.
   - **Restore previous settings** sets the exposure and gain that were in use before the loop began.
   - Every change the loop makes is logged in `candidates.txt` as an `autotune_camera` line with its round, the measured level and the values set. The camera's readback is logged as an `autotune_readback` line, as before.
7. **What stays from Feature-26.** At the end the panel shows the verdict and warnings, as before. The Offset (pixels at 0) and, for the sky, the exposure follower's limits remain rows the observer ticks and applies; applying an Offset runs the loop again, since it shifts the black level.

### Stage 2 — the camera's best gain from its measured noise

*As proposed:* "In the aim" is a stand-in. What decides the faintest flash that can be caught is the threshold, K × the noise, counted in photons rather than ADU. While the loop steps through gains, it could measure, per gain, the variance of each pixel over time against its mean (a photon-transfer measurement). This gives the camera's conversion factor (ADU per electron) and read noise at each gain, from the camera itself. The loop would then choose, within the aim, the gain whose threshold in photons is lowest. It would be a measured optimum for the observer's camera and sky on the night, not a rule of thumb. It needs stage 1 first, and the per-pixel temporal variance that the detector already keeps.

*As built (22 November 2026; the observer asked for both stages without waiting for review):*

1. **No conversion factor is needed.** At a fixed exposure the background puts the same number of electrons into a pixel whatever the gain. The threshold in photons, K × noise ÷ (ADU per electron), is therefore proportional to noise ÷ signal, both measured in ADU. The gain with the highest **background signal-to-noise** has the lowest threshold. A full photon-transfer fit would give the same ranking with more measurements and more assumptions, so it was left out.
2. **What is measured.** Each brightness measurement now also gives the area's temporal noise: for up to about 4096 pixels spread over the area, the standard deviation of each pixel over the measurement's frames, and the median over the pixels (`TemporalNoise`). It is never taken below half a code, the detector's own noise floor (0.5 ADU by default) and about the rounding of each sample. The signal is the level above the black level. A **dark round** measures the black level at a gain: one round at a hundredth of the tuned exposure, with the hundredth of light it still holds taken out. It is skipped, and the black level taken as 0, when the camera cannot go that short.
3. **Which gains are compared:** two, at the exposure stage 1 reached.
   - **The reached gain:** the gain stage 1 found in the aim.
   - **The top gain:** the highest gain measured in the aim. When none was measured above 70 % of the top of the aim, a probe aims at 85 % of it, from the response measured at this exposure above the black level. A probe never goes past a gain already found above the aim; after an overshoot, it halves the interval.
   - **The order:** the reached gain's dark round comes first, so the probe aims at the signal; then the probe; then the top gain's dark round.
   - Comparing only these two keeps stage 2 to about three or four rounds. While building, comparing every gain measured in the aim needed a dark round each and ran out of rounds when the black level alone was in the aim.
4. **The choice.** The higher gain is chosen only when its signal-to-noise is more than 5 % better. A little more gain that changes nothing keeps its headroom, and fewer hot pixels are amplified. Then the chosen settings are set at the tuned exposure and measured once more. After 8 rounds of stage 2 without a choice, the reached gain is kept.
5. **Where it applies:** the Moon's flashes and the sky. For transits, the gain stays as low as the exposure allows (Feature-26).
6. **What to expect.** On most cameras the read noise in electrons is already near its floor at the gain that puts faint earthshine or a dark sky in the aim. The background's own shot noise then dominates, and stage 2 keeps the reached gain. It changes the gain where the read noise still falls inside the aim. The clearest case is a camera with a high-conversion-gain mode (for example the IMX462 and IMX585 sensors around gain 252 on ZWO), where the read noise drops sharply at one gain. It also matters for 8-bit streams, where half a code is a large part of the noise.
7. **The record.**
   - The panel lists each round of stage 2: the level and noise measured, or the dark level, and what comes next.
   - The rounds are logged as `autotune_camera` lines with `stage=refine`, and the chosen settings with `stage=chosen`.
   - The choice is logged as an `autotune_gain_choice` line with the exposure, the gain and, for each gain compared, its level, black level, noise and signal-to-noise.
   - Each `autotune_camera` line carries `measured_noise`.
8. **Stopping.** Cancel, a change of the measured area or of a detection setting, or a readback that does not come during stage 2 returns the camera to the settings stage 1 reached, never leaving it at a dark or probe round's. That return is logged with `stage=stopped`. A change the observer makes to a camera setting is left as it is.
9. **The measured area is fixed for the whole loop**, stages 1 and 2. A dark round's frame would otherwise move the earthshine's outline.

### Stage 1 status & verification

Built on 22 November 2026.

- **Core:** `nextCameraStep` in `auto_tune.cpp` is a plain function over the loop's measurements, like the rest of auto-tune. `suggestCamera` still gives the final verdict, warnings and the Offset and follower rows; the loop removes its exposure and gain rows.
- **Window:** `mainwindow_autotune.cpp` runs the rounds: measure, `nextCameraStep`, set through the camera settings editor, wait for the readback, measure again. **Measure camera** and the check after Apply are replaced by **Tune camera**; the panel lists the rounds and has **Restore previous settings**.
- **Rounds on model cameras** (counting the final measurement in the aim): dark earthshine 4, bright earthshine 3, an exposure outside 10–40 ms 3, a saturated Moon for transits 5, the night sky 1, the dusk sky 3; gain curves from 5 to 60 units per stop on ranges of 100 and 600, 2 to 5. The fake camera of the window test, a dark sky under an 8-bit black level, takes 6: three exposure moves to 250 ms, then two gain moves.
- **Tests:** `auto_tune` (`theLoopReachesEachAimInAFewRounds`, `theLoopLearnsAnyGainCurve`, `saturationOnlyBoundsTheLoopsMove`, `theLoopStopsWhenTheAimIsOutOfReach`); `ui` (`autoTuneTunesTheCameraLiveThenWatchesK` with a fake camera whose frames follow exposure and gain, including Restore; `autoTuneOutlinesTheEarthshineBox` ending out of reach).
- **Not run:** the real-window test `tests\gui_e2e_test.ps1` (its element name was updated).
- **Pending:** a night with a real camera on the earthshine and on the sky.

### Stage 2 status & verification

Built on 22 November 2026.

- **Core:** `TemporalNoise` and `refineGain` in `auto_tune.cpp`; `AutoTuneWatch` measures the noise with the brightness.
- **Window:** `mainwindow_autotune.cpp` runs stage 2 after stage 1 reaches the aim (`refineCameraGain`, `leaveRefining`, `finishCameraTune`).
- **Model cameras** (`auto_tune`): a 12-bit camera whose read noise drops from 6 to 1.2 electrons at gain 340 reaches the aim at gain 282, and stage 2 chooses gain 358, with background signal-to-noise 4.3 against 2.6, in 7 rounds in all. A shot-noise-limited camera and the night sky keep the reached gain (70.1 against 70.1; 28.4 against 28.5). The dark rounds give the black level to within 0.05 % of full scale.
- **Window test** (`ui`, `autoTuneTunesTheCameraLiveThenWatchesK`): the fake camera now has Gaussian noise from a read noise that drops at gain 85. The loop reaches the aim at gain 77 in 6 rounds. Stage 2 then takes a dark round, probes gain 89, takes its dark round, and chooses gain 89 (6.9 against 5.5). It sets it back at 250 ms and confirms, 10 rounds in all.
- **Tests added:** `temporalNoiseIsEachPixelsSpreadOverTime`, `theRefinedGainHasTheFaintestThreshold`, `aShotNoiseLimitedSceneKeepsItsHeadroom`, `theDarkMeasurementGivesTheBlackLevel`.
- **Not run:** the real-window test `tests\gui_e2e_test.ps1`.
- **Pending:** a night with a real camera, ideally one with a high-conversion-gain mode, on the earthshine and on the sky.

### Done when (stage 1)

- A model camera with a black level and an unknown gain curve reaches the aim in each workflow in a few rounds, from far too dark, from far too bright and from saturation, and never beyond the camera's or the workflow's limits.
- The loop stops with the reason when the aim is out of reach, and when the aim lies between two settings.
- A window test with a fake camera whose brightness follows exposure and gain: one press of **Tune camera** brings it into the aim through live changes, logs each round, and **Restore previous settings** sets the earlier values back.
- MANUAL, the camera settings guide and this record describe the loop.

### Done when (stage 2)

- On a model camera whose read noise drops inside the aim, the chosen gain is in the lower-noise range, and its signal-to-noise is within 10 % of the best any gain in the aim gives.
- A shot-noise-limited camera keeps the gain stage 1 reached.
- The dark rounds give the black level.
- In the window, stage 2 runs after stage 1, ends at the tuned exposure, and logs its choice.

## Feature-35 — Two ways to watch the sky

*Discussed with the observer and built on 22 November 2026, at the observer's request without a separate review.*

**The question.** The observer asked what longest exposure auto-tune sets for the sky, and whether the sky's two uses should be told apart: a high frame rate to catch movement, and longer exposures to catch fainter detail.

**What it was.** One sky watch. Auto-tune's **Longest exposure for meteors** was 250 ms by default (10 ms to 10 s), not remembered between launches. The exposure follower's own longest was 2 s by default.

**What decides the split.** Whether the light moves across pixels during the exposure.
- **A moving source** (a meteor, a satellite) crosses a pixel in a few milliseconds on a wide-field lens. Once the exposure is longer than that, each pixel holds the same light from it however long the exposure is; the sky's background grows with the exposure, and so does the noise each pixel is tested against. SeleneWatch's detector tests each pixel against K × its noise, so for meteors a longer exposure does not reach fainter ones, and past the point where sky noise passes read noise it makes them harder to catch. Short exposures also give timing and trajectory frame by frame; meteor networks run at 25–30 frames a second.
- **A flash in place** (lightning, a sprite, a fireball's flare) gains light with the exposure up to the flash's own length, tens of milliseconds.
- **Slow or still light** (aurora, airglow, slow satellites, long glows) keeps adding up, so longer exposures show fainter detail. Faint static detail (the Milky Way) is imaging rather than catching a change.

**What was built.**
1. **`Watch::SkySlow`** beside `Watch::Sky`. In the choice box they are **The sky: fast events (meteors, lightning)** and **The sky: slow and faint (long exposures)**. Both are the sky's target: its folder, mask behaviour, large brightening and release, no guiding.
2. **Each keeps its own settings.**
   - Detection settings and profiles: the fast sky keeps the sky's keys from before (`sky/detection/`, profiles under `sky`), so an observer's saved sky settings are the fast sky's; the slow sky uses `skySlow/`.
   - Capture settings: `skySlow/capture/` for the slow sky; the fast sky keeps `sky/capture/`.
   - The exposure follower's limits: `skySlow/follow/` and `sky/follow/`.
   - Auto-tune's **Longest exposure**, now remembered per watch.
   - Which sky watch was chosen last (`sky/watch`).
3. **Defaults.**
   - Longest exposure (auto-tune and the follower's upper limit): 40 ms for fast events, 2000 ms for slow and faint (`defaultLongestExposureMs`). Values saved before are kept.
   - Slow and faint detection: the sky's, with the background learned over 10 s (about five frames of 2 s) and a patch learned after 60 s of firing.
   - Slow and faint capture: 20 s of history, 10 s after a trigger, clips up to 60 s.
   - These are first values, to be checked on the first nights.
4. **The record.** `monitoring_start` lines in `session.txt` now name the watch: `target=sky watch=sky_slow`.
5. **Wording.** The tooltips no longer say that longer exposures reach fainter meteors; the camera settings guide gives 20–40 ms for fast events and 0.25–2 s for slow and faint light.

**Tests.** `ui`: `eachTargetKeepsItsOwnSettings` now has four watches and checks the slow sky's own detection, capture and follower settings and that each sky watch keeps its own; `autoTuneTunesTheCameraLiveThenWatchesK` runs the fast sky, whose exposure now stops at 40 ms.

**Pending:** a night outside with each sky watch, to check the slow watch's detection defaults on real frames.

## Feature-36 — A time-lapse beside the slow sky watch

*Requested by the observer and built on 22 November 2026, without a separate review.*

**The request.** When watching the sky at longer exposures, optionally make a time-lapse alongside detection: save an image every 30 or 60 s and make a video at the end.

**What was built.**
1. **The setting.** **Time-lapse while monitoring, every … s** in the slow sky's group of the Detection dock (1 s to 1 h, 30 s by default), off by default, remembered (`skySlow/timelapse/`). It is shown only for the slow sky and can be changed only outside Monitoring.
2. **`SkyTimelapse`** (`timelapse/sky_timelapse.h`), owned by the session.
   - **When:** it starts when a watch folder opens with the setting on, spans the watch's automatic restarts (the exposure follower's), and ends when the folder closes. The session offers it every frame in Monitoring; it keeps one every interval of source time, and a recording that loops starts the cadence again.
   - **The source thread never waits.** A kept frame is copied, with its own memory so the camera's frame returns to its pool, into a queue of at most two; the time-lapse's own thread writes it. A frame due while two wait is skipped and counted.
   - **What is kept, in `<watch>/timelapse/`:**
     - `frame_00001.png` …: the camera's samples unchanged, 16-bit words for a 16-bit stream, the Bayer mosaic as delivered;
     - `frames.txt`: a header with the format, significant bits, alignment and Bayer pattern, then each frame's file, UTC time, frame index, and `contains_test_signal=yes` when it held a test signal;
     - `timelapse.mp4`: 25 frames a second, at most 1920 px on its long edge, stretched for display like the preview's auto-stretch, its levels eased from frame to frame (70 % the previous levels, 30 % the frame's) so the video does not flicker;
     - `timelapse.txt`: start, end, the reason, the interval, frames kept and skipped, the video, and any problem.
   - **The disk reserve:** before each frame, the free space must leave the **Disk reserve** and two frames; otherwise no more frames are kept and the reason is recorded.
   - **The record:** `session.txt` gets `timelapse_start interval_s=… folder=timelapse` and `timelapse_stop frames=… skipped=… video=… reason="…"`.
3. **The video is built as the night goes** rather than at the end. `Mp4Stream` (in `video_exporter`) keeps FFmpeg running for the whole watch and is given each frame as it is kept. Stopping only closes the file, so the video is ready at once and closing the program never waits for an encoding.
   - **Crash safety.** It is a fragmented MP4 with a keyframe every 10 frames, and FFmpeg flushes every packet. While building, a first version without the flush left a 28-byte file after 35 frames; with it, a copy of the file taken while FFmpeg still ran decoded 30 of the 35 frames. A crash or power cut therefore loses at most the last few frames of video, and none of the PNGs.
   - **Why per-frame stretch rather than one stretch for the night:** one fixed stretch chosen at the end needs all frames first, and a night from dusk to full dark would be black for most of it. The PNGs keep the true samples for any other rendering.
4. **The window.** The mode banner shows `Time-lapse: N frames kept, one every 30 s.` while Monitoring, with any problem. At the end, a message says where the frames and video are.

**Tests.**
- `timelapse`: `skyTimelapseKeepsAFrameEveryIntervalAndItsVideo` (a frame every 30 s of source time over 200 s, a 12-bit stream's words unchanged in the PNG, `frames.txt`, a loop restarting the cadence, the MP4 decoding, `timelapse.txt`); `skyTimelapseStopsAtTheDiskReserve`; `anUnclosedVideoStillPlays`.
- `ui`: `theSlowSkyKeepsATimelapseWhileMonitoring` (the setting only for the slow sky, locked during Monitoring, three frames at 1 s in the banner, the folder's PNGs, MP4 and record, and the `session.txt` lines).

**Not done.** The real-window test `tests\gui_e2e_test.ps1` was not run.

**Pending:** a night outside with the slow sky and the time-lapse on, ideally from dusk, with the exposure follower on.

## Feature-37 — Transit watch between lunar time-lapse bursts

The observer wants one lunar time-lapse that also preserves unexpected silhouettes crossing the sunlit Moon. A short crossing can fall between sampled bursts or disappear during frame selection and stacking. In an isolated benchmark the Mini's measured 1280 × 960 RAW8 rate of 28 fps supported both jobs. At 2560 × 1920 RAW16, concurrent capture reached the 2 GiB RAM limit at 30 and 60 fps. Alternating completed the bursts. A 10-second burst plus stacking occupied about 13 seconds at the smaller size and about 24–36 seconds at the larger size. The observer chose explicit best-effort transit coverage and priority for the time-lapse.

- **Also watch for transits** is an opt-in on the Moon time-lapse panel, off initially. It uses the saved **The Moon: shadows on the sunlit side** detector settings and Moon clip settings. Built-in defaults work on a new installation. **Configure transit detection…** opens the existing controls in Preview so the observer can check or adjust them. The time-lapse uses the exposure and gain already set on its stream.
- The one camera stream and guiding continue through both activities. The transit detector and ring work in the gaps. They pause during burst collection and while a stack is queued, processed, or written. Reset the reference and history at the pause so a moved image or an old clip lead-up cannot cross the gap. The normal Monitoring mode keeps its continuous coverage rule.
- When a burst is due while a transit clip is collecting or saving, let the clip finish its tail and disk write. Give that burst up to five seconds of grace. Run a delayed burst for its full capture window if it fits before the next scheduled burst. If it cannot begin within grace or fit, log the skip and keep the next scheduled time. The frame path never waits on the writer. A failed write becomes a recorded outcome and releases the wait.
- Show whether transit watching is active, saving, or paused. Record pause and resume times alongside the saved and unsaved candidate outcomes. Keep timestamped native clips under the time-lapse session, and offer **Open transit clips** when the run finishes. Stop closes the active clip and hands off the evidence even if a tail is incomplete.

**Acceptance.** An injected crossing in a gap makes a native SER clip with its lead-up and tail. An injected crossing during a burst makes no candidate and sits inside a logged pause. A clip crossing the scheduled start delays the burst until its writer finishes. A clip occupying the grace interval skips just that period. Verify the Moon-only control, saved/default settings, and normal plain time-lapse and Monitoring behaviour. Field-check the coverage and throughput with a real sunlit lunar stream.

**Status & verification (22 November 2026).** Implemented across `Session`, `TimelapseSession`, `TimelapseSettings`, `EventWriter`, `watch_settings`, `MainWindow`, and `TimelapsePanel`. Debug build and full 25/25 CTest suite passed (`manual_capture`, `timelapse`, `ui`, `dependency_rules`). Not run: Release build and real-window GUI E2E (`tests\gui_e2e_test.ps1`). Field check with a real sunlit lunar stream remains open in `features.md`.

## Feature-38 — Switch observing watches during Preview

Allow **Watching** to switch between Moon flashes, Moon shadows, and both sky watches while a live Preview is running. Stay in Preview on the same camera or playback stream. Apply the chosen watch's saved detector and display settings, clear stale detection and history, and offer the Moon time-lapse controls again when a Moon watch is selected. Starting the time-lapse from a Moon Preview remains a separate action.

Keep the selection locked in Monitoring and Time-lapse, through pending transitions, and during a Preview recording so its provenance and the current guide and camera workflow stay consistent. A Preview watch change invalidates an in-progress Auto-tune measurement. Choosing a watch keeps the camera's active controls and readback; each target's stored camera profile remains available when reopening a stream. Crossing between Moon and sky applies the existing target-specific guiding and pointing controls.

**Acceptance.** Switch Moon → sky → Moon shadows on a running Preview, check the loaded settings, source continuity and control availability, and confirm the next Monitoring run uses the chosen watch. Verify the locks during recording, Monitoring and time-lapse.

**Status & verification (22 November 2026).** Implemented in `Session::requestPreviewWatch` / `applyPreviewWatch` and `MainWindow::onWatchRequested` / `updateControls`. Debug build and full 25/25 CTest suite passed (`UiTest::watchesCanChangeInPreviewAndTransitControlsFollowTheMoon`). Not run: Release build and real-window GUI E2E (`tests\gui_e2e_test.ps1`).

## Feature-39 — Exposure range presets for the camera slider

*Discussed with the observer and built on 22 November 2026.*

**Problem.** Spanning the camera SDK's full exposure range (e.g. `0.03 ms` to `2000 s`) on one logarithmic slider squeezed the useful `1–40 ms` working zone into a narrow sliver, produced awkward decimal values, and risked accidentally commanding multi-minute exposures during live Preview.

**What was built.**
1. **Three exposure ranges in `CameraSettingsEditor`** (shared by ZWO, QHY, Player One, and ToupTek):
   - **Planetary (≤ 20 ms):** `0.05, 0.1, 0.2, 0.5, 1, 1.5, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20 ms`, spin-box arrow step `0.1 ms`.
   - **Fast (5–100 ms):** `5, 8, 10, 12, 15, 16, 20, 25, 30, 33, 40, 50, 60, 75, 100 ms`, spin-box arrow step `1 ms`.
   - **Sky (50 ms–5 s):** `50, 75, 100, 150, 200, 250, 350, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000 ms`, spin-box arrow step `50 ms`.
   Each table is filtered to the connected camera's actual `[min, max]` exposure limits, and each arrow step stays at least the camera's native minimum step.
2. **Fine tuning & full hardware range preserved.** The numeric spin box keeps the camera's full hardware exposure range so typed values, up/down arrow fine-tuning, `controlRange()`, Auto-tune, and the sky exposure follower work unchanged. Changing the range dropdown updates the slider stops and arrow step without mutating the current live exposure value.
3. **Automatic switching with `Watching`.** `MainWindow` selects **Planetary** for *The Moon: shadows on the sunlit side*, **Fast** for *The Moon: flashes* and *The sky: fast events*, and **Sky** for *The sky: slow and faint* (both on startup and on live Preview watch changes), while allowing manual override in the Camera dock at any time.

**Status & verification (22 November 2026).** Implemented in `CameraSettingsEditor` and `MainWindow`, documented in `MANUAL.md`. Debug build and full CTest suite passed (25/25: `dependency_rules`, all 50 `ui` tests including `cameraSlidersSetTheBoxAndReachTheCameraOnce`, `everyControlFitsOnASmallLaptopScreen`, `everyControlHasHelp`, and `numberBoxesFitTheirWidestValue`, plus the 23 core/camera/timelapse suites). Not run: Release build and real-window GUI E2E (`tests\gui_e2e_test.ps1`).

## Feature-40 — Drift-aware guiding for imperfect polar alignment

*Reported by the observer at the telescope and built on 22 November 2026.*

**Problem.** With rough polar alignment, guiding stopped prematurely with *"3 corrections in a row did not reduce the error"* for four compounding reasons:
1. `GuideController` compared total vector error `hypot(dx, dy)` before and after a correction, so steady drift on an unpulsed axis could make a working single-axis pulse look fruitless.
2. Conservative defaults (`gain = 0.7`, `maxPulseMs = 1500 ms`, `maxFruitlessCorrections = 3`, `maxPulseMsPerMinute = 20 s`) had no drift compensation during the pulse + settle + re-measure cycle.
3. Calibration finishes with a South return leg, so a first North guiding pulse had to chew through Dec backlash (`calibration.backlashMs`) before moving the field, tripping the 3-correction stop right before the gears meshed.

**What was built.**
1. **Pulsed-axis effectiveness check (`GuideController`):** Effectiveness is judged on the axis(es) actually pulsed rather than `hypot(dx, dy)` across an unpulsed drifting axis.
2. **Steady-drift feed-forward:** Seeded from `calibration.drift` and refined via an EMA during unpulsed `Watching` intervals. When steady drift opposes the correction, pulse duration accounts for the drift during the pulse and settle/re-measure window (capped so it cannot overshoot past the opposite tolerance edge).
3. **Dec backlash take-up:** Uses the already-measured `calibration.backlashMs` (capped at `15 s`) on a first North pulse after calibration or any Dec reversal, adding it to the clamped pulse and withholding fruitless counts while that finite backlash budget is being consumed.
4. **Tunable guiding controls & stronger safe defaults:** Default `gain = 0.85`, `maxPulseMs = 3000 ms`, `maxPulseMsPerMinute = 30 s`, `maxFruitlessCorrections = 5`. Added **Aggressiveness** (`30–100 %`) and **Max pulse** (`500–5000 ms`) to `GuidingPanel`, applied live through `Guider::setCorrectionTuning` and remembered in `QSettings`. All mount safety rules (pulse-only, pier-side, tracking/slewing/parked, reversed/dead axis stop, duty-cycle cap) remain enforced.

**Status & verification (22 November 2026).** Implemented in `GuideController`, `Guider`, `GuidingPanel`, and `MainWindow`, documented in `MANUAL.md`. Debug build, `dependency_rules`, `guiding` (including `guidingHandlesStrongPolarDriftAndDecBacklash`, `guidingHoldsTheFieldForAnHour`, `mountThatMovesTheWrongWayStopsGuiding`, and `pulseTimeCapStopsGuiding`), and `ui` (`everyControlFitsOnASmallLaptopScreen`, `everyControlHasHelp`, `numberBoxesFitTheirWidestValue`, and `siteAndRecordingControls`) passed. Not run: Release build and real-window GUI E2E (`tests\gui_e2e_test.ps1`). Field validation under real polar-alignment drift and Dec backlash added to `features.md`.

## Feature-41 — Live drift speed readout and drift-rate guiding feed-forward

*Requested by the observer at the telescope and built on 22 November 2026.*

**Idea.** Measuring the live drift speed while a lunar feature is locked serves two purposes at once:
1. Letting the observer see drift speed (and RA/Dec drift once calibrated) in real time while adjusting polar alignment—even with guiding off.
2. Feeding that measured drift speed directly into `GuideController` so guide pulses immediately reflect the current drift rate rather than relying only on calibration-time drift.

**What was built.**
1. **Least-squares drift speed in `LockTracker`:** Keeps up to `20 s` of recent unpulsed valid lock matches (`driftOffsets_`, cleared on `restartEstimate()`, discontinuity, or unlock) and fits `(driftRateDx, driftRateDy)` in `px/s` once at least `5` samples span `4 s`.
2. **Live `Drift speed` row in `GuidingPanel`:** Shows `px/s` (`dx, dy`) while locked; once calibrated, splits the drift speed onto the mount's RA and Dec axes (in `″/s` when `arcsecPerPixel` is known, or `px/s` otherwise) and flags `"— fast"` when drift exceeds `70 %` of the mount's guide speed.
3. **Direct feed-forward into `GuideController`:** `GuideObservation` carries `driftRateValid`, `driftRateDx`, `driftRateDy` from `LockTracker`, updating `GuideController`'s RA/Dec drift rates immediately on every unpulsed decision (falling back to calibration drift + Watching EMA between rapid pulses).

**Status & verification (22 November 2026).** Implemented in `LockTracker`, `GuideObservation`, `GuideController`, `Guider`, and `GuidingPanel`, documented in `MANUAL.md`. Debug build (all targets), `dependency_rules`, `guiding` (including `lockTrackerMeasuresDriftSpeedAndFeedsGuideController`), and UI checks (`everyControlFitsOnASmallLaptopScreen`, `everyControlHasHelp`, `numberBoxesFitTheirWidestValue`) passed. Not run: Release build and real-window GUI E2E (`tests\gui_e2e_test.ps1`).

## Feature-42 — Separate guiding correction tolerance and give-up drift limit

*Proposed by the observer during live lunar guiding and built on 22 November 2026.*

**Problem.** When guiding nearly cancelled strong Dec polar-alignment drift (holding or allowing only very slow creep), two things still stopped guiding within ~30–45 s:
1. Counting any non-shrinking pulse as fruitless even when error was barely creeping well inside the frame.
2. The `30 s/min` pulse cap and `1.0 s` settle time capping duty cycle around `65 %` (burning `30 s` of pulses in ~45 s during continuous Dec corrections).

**What was built.**
1. **Separate `Give up at` limit (`5–45 %` of field, default `15 %`):** Added beside `Tolerance` in `GuidingPanel` (with live pixel/arcsec readout and `QSettings` persistence under `guiding/giveUpPercent`), forwarded live to `GuideController::setGiveUpPixels`.
2. **Hold-vs-runaway check in `GuideController`:** While both axes stay inside `Give up at` and a pulse is not actively pushing error the wrong way (`delta < 0.35 × expectedMovePx`), guiding keeps holding/slowing strong drift instead of counting fruitless corrections. A reversed axis still triggers runaway immediately and stops in `maxFruitlessCorrections` steps; once drift crosses `Give up at` without improving, guiding stops cleanly naming the give-up limit.
3. **Higher duty-cycle headroom:** Reduced default `settleSeconds` from `1.0 s` to `0.6 s` and raised `maxPulseMsPerMinute` from `30 s` to `50 s` so continuous `3–5 s` Dec pulses can hold strong polar-alignment drift indefinitely without hitting a premature 30 s stop.

**Status & verification (22 November 2026).** Implemented in `GuideController`, `Guider`, `GuidingPanel`, and `MainWindow`, documented in `MANUAL.md`. Debug build (all targets), `dependency_rules`, `guiding` (all 31 tests including `giveUpToleranceLetsGuidingHoldSlowCreepThenStopsPastLimit`, `mountThatMovesTheWrongWayStopsGuiding`, and `guidingHandlesStrongPolarDriftAndDecBacklash`), and UI layout/help/width checks passed. Not run: Release build and real-window GUI E2E (`tests\gui_e2e_test.ps1`).

## Feature-43 — Pre-calibration drift measurement and persistent drift speed readout

*Proposed by the observer during live lunar guiding and built on 22 November 2026.*

**What was built.**
1. **Unpulsed drift phase before calibration (`Calibrator::Phase::Drift`):** Before sending the first West pulse, `Calibrator` adopts `LockTracker`'s live unpulsed drift fit immediately if it already spans `≥ 10 s`, or otherwise observes unpulsed for `10 s` (`"measuring field drift"`). `West`, `WestEnd`, `Backlash`, and `North` all subtract that pure drift vector, preventing strong polar-alignment drift from cutting the West leg short, preventing RA backlash on the East return from biasing `drift_`, and catching unresponsive mounts even under fast drift.
2. **Persistent `Drift speed` readout during active guiding:** `GuideStatus` publishes `GuideController`'s active RA/Dec drift rate while guiding so `GuidingPanel`'s **Drift speed** row stays visible even when pulses fire faster than every `4 s`.

## Feature-44 — Lock Detection controls and show active shadow monitoring during Time-lapse

*Reported by the observer during a live Moon time-lapse with transit watch and built on 22 November 2026.*

**What was built.**
- Added `DetectionPanel::setTimeLapseState(...)`, wired from `MainWindow::updateControls()` and `notifications.timeLapseChanged`.
- While a time-lapse runs, Detection editing controls and **Auto-tune…** are disabled, and a top banner plus the decision readout state clearly whether active monitoring for shadows / transits is running between bursts (including watching / saving / paused during burst capture or stacking) or whether detection is OFF for a plain time-lapse. Controls re-enable automatically when the time-lapse ends.

**Status & verification (22 November 2026).** Feature-43 and Feature-44 implemented across `Calibrator`, `GuideController`, `Guider`, `GuidingPanel`, `DetectionPanel`, and `MainWindow`, documented in `MANUAL.md`. Debug build (all targets), `dependency_rules`, `guiding` (all 32 tests including `calibrationMeasuresDriftFirstUnderStrongPolarDrift` and both `calibrationMeasuresTheSimulation` rows), and `ui` (`watchesCanChangeInPreviewAndTransitControlsFollowTheMoon`, `everyControlFitsOnASmallLaptopScreen`, `everyControlHasHelp`, `numberBoxesFitTheirWidestValue`) passed. Not run: Release build and real-window GUI E2E (`tests\gui_e2e_test.ps1`).

## Feature-45 — The shadows watch looks only for shadows

*Raised by the observer on 23 November 2026, discussed and built the same day.*

**What the observer saw.** With **Watching: The Moon: shadows on the sunlit side**, the first controls of the Detection panel (**Sensitivity K**, **Minimum patch**, **Maximum patch**) seemed to be about flashes, and the settings for shadows were at the very bottom. The observer asked whether flash settings make sense in a watch for shadows, when the flashes have a watch of their own.

**What the review found.**
- **Sensitivity K, Minimum patch and Allow a one-frame trigger** applied to both directions, so they belonged at the top.
- **Maximum patch and Maximum box / patch** limited only rising patches. The shadow equivalents, **Maximum dark patch** and **Maximum dark box / patch**, were at the bottom with the **Deepest fall / Largest dark patch** readout.
- **The slider marks, the K readout and the 10 s trace** showed the brightest rise. While tuning K for shadows, they showed the wrong side.
- **The shadows watch also triggered on brightenings.** The detector searched rising patches in every watch; only the dark search depended on the watch. No flash can be seen against the sunlit side, and a brightening there comes from seeing: that is why the flashes watch leaves the sunlit side out (Feature-31). In [the darkening measurements](docs/darkening-trigger.md), the long recording gave 15 rising candidates in about 100 s at K 12 and no falling ones. That run used the flash defaults (8 px, one frame); the shadows watch's 20 px and two frames reduce such triggers, but nothing showed they remove them.

**Decision (the observer's).** The shadows watch looks only for shadows. The alternative was to keep brightenings under an *Also catch brightenings* section below the shadow settings. The only thing lost is a bright glint on the sunlit side, such as a satellite catching the Sun.

**What was built.**
1. **One direction per detector (`FlashDetector`).** With `darkening` the detector looks for falls and for nothing that rises. A pixel's sigma is its change in the direction looked for over its noise, so every measurement is of that direction: `brightPixels` counts the pixels that fell by K, `peakSigma` is the deepest fall, `peakAdu` its (negative) difference, the box and peak place it, `patchSearchLimited` says the dark pixels were too many, and the history and the sigma map are of falls. The large change is a brightening or, with darkening, a darkening, with one state. The separate dark pixel lists, dark active patches and second large-change state are gone, and with them the summary fields `darkPixels`, `deepestSigma`, `largestDarkPatch` and `darkSearchLimited` (none was written to `event.txt`). A change of direction in `setSettings` drops the active patches. `workingBytes` counts one sparse search. A rising patch in a darkening detector no longer holds its pixels from learning. The clip's peak preview stays rises only, so a darkening still leaves it empty.
2. **The limits of the change looked for (`DetectionSettings`).** `patchMaxPixels()` and `patchMaxBoxRatio()` give the dark limits with darkening and the bright ones otherwise. `valid()` requires that maximum to be at least the minimum patch, and the other maximum only to be at least 1, so a shadow minimum above 400 px is valid. `looksForFalls(Watch)` in `target_defaults.h` is the one rule (the shadows' watch looks for falls, every other watch for rises), used by `settingsForWatch` and the Detection panel. Saved settings, the named profiles' JSON and the `event.txt` keys are unchanged.
3. **Detection panel.** In the shadows watch, **Maximum patch** and **Maximum box / patch** at the top edit `maxDarkPixels` and `maxDarkBoxRatio`; the bright limits, which have no control there, keep their values (the panel's `shown_`), and the other way round in the other watches. **Maximum dark patch**, **Maximum dark box / patch** and the dark readout at the bottom are removed; **Large darkening** stays there. The help of K, the patch controls and sliders, the one-frame trigger and the overlay follows the watch. The K readout reads `Deepest fall … / K … sigma (…% of threshold). Recent deepest …`, the state line `Deepest fall (x, y)`, the trace `Deepest fall in sigma, last 10 s…`, and the dense-frame text and sigma-map legend `fell by K or more`. When the minimum and maximum patch cross, the one not just changed follows, on the controls shown. `setWatch` shows the current settings with the new watch's limits until the window sets the watch's own.
4. **Auto-tune.** A K row counts a frame as limited from `patchSearchLimited` alone. **Check with a test flash** is hidden in the transit workflow, where a test flash would always be missed; **Kind: Dark transit** in the **Test flash** bar rehearses a shadow.
5. **`SeleneWatchProbe darkening`** counts the control's rising candidates with four detectors of their own, without darkening, so its report keeps the same fields.

**Tests.**
- `darkening`: `withDarkeningOnlyTheFallIsLookedFor` replaces `aRiseAndAFallSideBySideStayApart`: with a rise and a fall side by side, only the fall fires with darkening and only the rise without, and the summary, history and sigma map are of that direction. `tooManyDarkPixelsStopTheSearchAndSaySo` now checks `patchSearchLimited`, the 5000 pixels that fell, and that a flash beside the darkening is not looked for.
- `ui`: `shadowsUseTheLimitsAtTheTop`: no dark-limit controls or dark readout remain; in the shadows watch the top maximum and box show and set 20000 px and 10 ×, the bright 400 px and 4 × keep their values, a minimum of 500 px is valid, a maximum below the minimum takes it along, and the readouts say *Deepest fall*; in the flashes watch the same controls show 400 px and 4 × and the readout says *Peak*.

**Docs.** MANUAL.md (Workflow 2: functionality, Path A, the controls reference and the screenshot caption; the Detection controls reference; the flash check), README.md, CAMERA_SETTINGS_GUIDE.md, the startup tip on dark transits, [docs/darkening-trigger.md](docs/darkening-trigger.md) (a reproduction note), and features.md (field validation).

**Status & verification (23 November 2026).** Debug build (all targets); all 25 CTest suites passed, among them `darkening`, `detection`, `auto_tune`, `watch_settings`, `dependency_rules`, `session_record`, `manual_capture` and `ui`. On real data, `SeleneWatchProbe darkening` on the archive's Mare recording (`Moon_180548.avi`, 500 frames) at K 12 gave exactly the published results of [the darkening measurements](docs/darkening-trigger.md) for all 12 injected crossing variants: crossings fired, dark candidates inside and outside their windows, and a quiet control (0 rising, 0 falling). On that recording, the dark side detects exactly as before. Not run: the probe on the other four recordings, a Release build and the real-window GUI E2E (`tests\gui_e2e_test.ps1`); an observing run was live from the Release build. Field check: [features.md](features.md#field-validation).

## Feature-46 — A nightly report that shows what was measured

*Raised by the observer on 23 November 2026, reviewed, decided and built the same day.*

**What the observer saw.** In the Sky report of the night of 20–21 November 2026 (55 clips) there were many categories, and it was not clear that the program could tell them apart. Some clips showed many small detections over many frames, but their summary read "53 triggers scattered over the frame", without saying in how many frames. The report is the observer's landing page the next morning. And **Raw SER** made the browser download the file from the disk instead of opening it in the observer's SER player.

**What the review found.** Every clip's trigger positions and times were read, and several overviews looked at. The night held about 12 aircraft (strobes blinking twice every 1.2 s along a straight line) in 41 clips, about 12 isolated brief events, among them the meteor at 03:49:57, and a nearby light at 04:24 in 2 clips. Feature-15's suggested kinds:

| What it was | Suggested kind |
| --- | --- |
| The meteor at 03:49:57 (a streak on two frames) | flash, "a rise in place" |
| Aircraft (40 clips) | flash 27, seeing 3, satellite 5, unclear 5 |
| The nearby light at 04:24 | lightning |

The kinds were mostly wrong, not just imprecise:
1. The kind came from one short run of activity around the clip's strongest frame. A strobe's blink lasts one or two frames, so it read as "a rise in place": a flash. The clip's other triggers along a line were not used (Feature-15 had foreseen this for a strobing light in its archive note).
2. "Seeing" looked only at how far apart the trigger centres were. A long straight aircraft track passed.
3. At 33 ms a meteor is a streak on one or two frames, and motion needed three, so the meteor was a flash.
4. "Lightning" was any large brightening; here a local light.
5. A clip stops after 20 s, so one crossing was saved as up to six clips, each given its own kind.

**Decision (the observer's).** Show only what can be measured reliably: A, groups decided by measurement; B, consecutive clips of one crossing shown as one event; C, facts with frame counts; D, a landing page that leads with the brief events; E, option 1 below, links that open files through SeleneWatch. A report for the latest session was also asked for.

**What was built.**
1. **Four groups (`recording/clip_groups`), one implementation.** `describeClip` gives a clip's group and the facts measured:
   - **Moving:** three or more triggers on three or more frames lie along one straight line and advance along it as time goes on (fitted by orthogonal regression; on average within the larger of 3 px and 5 % of the track's length; never going back by more than twice that). Up to a fifth of the triggers may be left out as strays, and the facts say "(25 of the 28 triggers)". The speed may change: an aircraft heading for the horizon slowed from 27 to 4 px/s on 20 November, and a fit at constant speed split such crossings. With fewer than three triggers, a run around the peak that moved also counts (one trigger whose patch the detector followed for 13.7 s).
   - **Brief:** every trigger within 0.2 s, and no run around the peak lasting longer or moving.
   - **Wide:** a large brightening or darkening (`kind=brightening` / `large_darkening`), with the largest share of the frame.
   - **Other:** the rest, described: "in one place", or "spread over W × H px, not along a straight line", or "saved by hand".
   The facts always count triggers and frames: "53 triggers on 53 frames over 19.6 s, along a straight line from (351, 2) to (954, 289) at 31 px/s, strongest 58.5 σ"; "1 trigger, 21 px in a 6 × 12 box at (547, 219), active on 2 frames over 0.033 s, strongest 27.1 σ". Feature-15's kinds (flash, meteor, satellite, aircraft, dark transit, lightning, seeing, unclear) and their run-shape rules (straightness, blinking) are removed.
2. **Where the group is written.** The overview groups a clip from its triggers (`OverviewRequest::triggers`, which replace `marks` and `largeBrightening`; the patches' boxes are still marked) and its run around the peak. Its caption's last line is the group and the facts, and the line above now reads "Around the peak at K …", because it describes only that run. `event.txt` has `group: moving (…); measured, not an identification` instead of `suggested_kind:`, and the clip's `candidates.txt` line `group=moving`. When no overview can be made, the group comes from the triggers alone. The overview line records the run: `run_frames= run_seconds= run_moved_px=`, so the report groups the clip exactly as the writer did. `triggerPointOf` (in `event_writer`) is the one conversion of a trigger.
3. **The report groups again from `event.txt` (`nightly_report`).** It never opens a SER. Clips saved before this feature are grouped by the same code; their run is read from the words of their `suggested_kind:` line ("2 frames over 0.033 s", "moving at 0.04 frame widths/s for 13.7 s"), the only place it was written.
4. **Events (`clipsIntoEvents`, `describeEvent`).** Consecutive clips are one event when:
   - a clip that stopped at its length or memory limit (`collection_end`) is followed by one starting within 1 s of its last frame; or
   - a clip that starts within 60 s of the event's last trigger fits one straight line together with the event, and that line leaves out no trigger that either keeps on a line of its own. Without the last condition, a two-trigger clip before an aircraft was swallowed as two strays.
   An event's group comes from all its triggers. If they are not on one line but a clip moved, it is Moving.
5. **The landing page.**
   - The header says "25 events in 55 clips: 12 brief · 1 wide · 12 moving" with links. The tiles are Monitoring time, Events, Clips and Automatic triggers; Manual saves and Unsaved or unresolved triggers appear only when not zero.
   - The groups follow in the order Brief, Wide, Other, Moving, each with one sentence on what it means and what it usually is. Filter buttons and the follow-up stars work per event.
   - The time ruler colours each event by its group, with readable times at its ends.
   - Each card's picture is the overview's row of crops (before, peak, after and the change), cut from `00_overview.png` by the page with the layout `overviewLayout` gives; a click opens the whole overview. A whole frame at card size had hidden a 5 px event; the crops show its shape. On 20 November several brief events are visibly streaks.
   - An event of several clips lists them with their own group, facts and files.
6. **Opening files (`recording/report_links`, `--open-link`).** A browser does not hand a local file to a desktop program; it copies it into Downloads, which for a 689-frame clip is about 850 MB. **Open SER** and **Show in folder** keep a plain relative link, which the page turns into `selenewatch:open?file=<file URL>` or `selenewatch:show?…`, so a moved watch folder still works. The browser asks, then Windows runs `SeleneWatch.exe --open-link <link>`. That opens the file with its associated program (SER Player, for example), or Explorer with the file selected, and exits without opening a window. SeleneWatch registers the link for the current user at each start (`HKCU\Software\Classes\selenewatch`, no administrator rights), pointing at the program that started. Runs with their own settings name (the package and GUI checks) do not register. Since any web page can make such a link, `reportLinkTarget` opens only an existing SER, AVI, PNG, GIF, JPEG, MP4 or text file inside a watch folder (one with `candidates.txt` at most three levels up). It runs nothing and passes nothing on; anything else is refused with a message.

**Effect on the night of 20–21 November 2026.** 55 clips become 25 events:
- **12 moving:** 11 aircraft crossings, 41 clips of up to 6 each, and the single trigger at 22:13:54 whose patch moved 701 px.
- **12 brief:** among them the meteor at 03:49:57.
- **1 wide:** the light at 04:24, 2 clips.
This matches the reading of the trigger positions and times by hand. The report was regenerated in the observer's session folder, and the previous report kept beside it as `report-before-feature-46.html`.

**Tests.**
- `sky_extras`:
  - `eachClipGetsAGroup` replaces `eachClipGetsASuggestedKind`: synthetic frames for a flash (brief), a fast streak, a slow light and a dark disk (moving), a wide trigger (wide), and blinks one at a time whose triggers lie along a line (moving, where the run alone gave a flash).
  - `clipGroupsComeFromWhatWasMeasured`, with the night's patterns: the strobe (moving, then with three strays left out), the meteor (brief, with its facts exactly), one trigger followed for 13.7 s (moving), flicker in place, scattered triggers (other), a wide light, falls along a line (moving, "darkening triggers"), two patches on one frame, and a manual save.
  - `consecutiveClipsOfOneCrossingAreOneEvent`: a crossing over three clips and a later single blink become one moving event; a blink off the line and a later flash stay apart; a cut clip continued at once is joined, and not when it ended by itself.
- `manual_capture`:
  - `reportShowsEventsGroupedByWhatWasMeasured`: event.txt files for two clips of one crossing and a brief clip give the summary, the tiles, the crossing's facts and clip range, the brief facts with its run, the crop picture's proportions and the `data-open` links.
  - `reportLinksOpenOnlyASessionsFiles`: a SER and a text file in a session open; a `.bat` there, a SER outside a session, a missing file, an unknown action and a web URL are refused.
  - The existing report test reads "Automatic triggers" and checks that a zero Manual saves tile is not shown.
- `sky`: the synthetic moving streak and lightning are grouped moving and wide. `overview`: requests carry triggers. `ui` and `tests/gui_e2e_test.ps1` accept `group: moving` / `group: wide` in `event.txt`.

**Docs.** MANUAL.md (the sky watches' review aids, the morning step, the Nightly report section, the `event.txt` entry and `--open-link`), README.md, DEVELOPER.md (the `recording/` row and the report's command lines), PROJECT_DESCRIPTION.md (Feature-15's row) and features.md (field validation).

**Not done.** No Release build, and no real-window GUI E2E run. Not tried in a browser: the `selenewatch:` link from a real report in Edge or Chrome, through the registration a Release start makes. The registration is not removed by the installer's uninstall.

**Status & verification (23 November 2026).** Debug build (all targets); all 25 CTest suites passed, among them `sky_extras`, `manual_capture`, `overview`, `sky`, `dependency_rules` and `ui`. On real data, `SeleneWatch --nightly-report` on the 20–21 November Sky watch gave the 25 events above; the report was looked at in Edge (headless screenshots of the header, the brief cards and an expanded six-clip crossing).

## Feature-47 — Checking on SeleneWatch from a phone

*Raised by the observer on 23 November 2026, discussed and built the same day.*

**What the observer asked.** A small read-only web page with what SeleneWatch is doing now, for a phone's browser. The use case: the observer is at home, the telescope and camera run unattended, and from the phone they want to see whether SeleneWatch still monitors, whether it lost the lock, and how many events the session has caught. They asked how the phone would find the page without typing the computer's address: perhaps an app, or something broadcast on the network.

**Discussion and decision.**
- **A page served by SeleneWatch itself, found with a QR code, and no phone app.** A phone's browser cannot listen to a broadcast or browse advertised services, so either would need an app, and an app for iOS and Android is out of proportion for a status page.
- **The QR code** holds the address, the port and an access key. Scanning it once and keeping it as a bookmark is enough. `<computer name>.local` is offered as well: Windows usually answers that name and iPhones resolve it, but not every Android phone or router does, so it cannot be the only way.
- **Qt Network, which SeleneWatch already ships.** Qt's own HTTP Server module was not used: its open-source license is GPLv3 only (AGENTS.md, licensing rule 3). A server that only answers a few GET requests is small on `QTcpServer`.
- **Away from home,** a private network app such as Tailscale, rather than a port opened on the router.
- **Push notifications** (lost lock, an early end, a full disk) need an outside service and were left for later.

**What was built.**
1. **`remote/status_page` (plain functions).**
   - `RemoteStatus` is the snapshot: state and mode badge, watch, source, session start and Ends, frame rate, frames and drops, this session's candidates, clips by group (Feature-46), clips not saved and the last clip, the lock, drift, guiding, mount and last correction, the time-lapse's progress, free disk space, and the status line's last message.
   - `statusJson` turns it into JSON; unknown values are null, not zero.
   - `statusPageHtml` is the page: one HTML file with its style and script, a dark mobile layout that fetches `status.json` every 5 s and shows how long ago SeleneWatch last answered, in red after 20 s.
   - `respond` answers one request:
     - every path but `/favicon.ico` needs `?key=`;
     - only GET is accepted;
     - the paths are `/`, `/status.json`, `/last-clip.png`, `/last-stack.png` and `/preview.jpg`.
   - `httpResponse` writes the answer with `Cache-Control: no-store` and `Connection: close`.
   - `allowedPeer` lets in only private, loopback and link-local addresses, and 100.64.0.0/10 (Tailscale), IPv4-mapped IPv6 included.
   - `newAccessKey` makes 12 characters from an alphabet without look-alikes.
2. **`remote/status_server` (`StatusServer`).**
   - It runs on the window's thread with Qt's event loop and never touches the frame path.
   - It reads a request's head (8 KB at most), answers and closes.
   - A connection from outside the local network is closed at once, one without a complete request within 5 s is dropped, and at most 16 are open.
   - It listens on every interface; tests give it the loopback, which no firewall asks about.
3. **`remote/phone_link`.**
   - `statusAddresses` lists this computer's IPv4 addresses on local networks: Wi-Fi first, then wired, then overlays such as Tailscale, then virtual adapters (Hyper-V, WSL, VirtualBox, VMware, Docker), which a phone cannot reach.
   - `statusUrl` builds the address, `localNetworkName` gives `<name>.local`, and `qrImage` draws the QR code with medium error correction and the standard margin.
   - The encoder is Project Nayuki's QR Code generator, v1.8.0, MIT, vendored unmodified in `third_party/qrcodegen/` after reading it in full (standard C++ only, no input or output), and compiled as `selenewatch_qrcodegen`. Its notice ships as `licenses/QR-Code-generator-LICENSE.txt`, which `check_package.ps1` now expects.
4. **The window (`mainwindow_remote.cpp`, `RemoteStatusDialog`).**
   - **Session → Status on your phone…** turns the page on and off and sets the port (8080). It shows the QR code of the chosen address, the address with **Copy address**, the `.local` address, **New key…** with a confirmation, whether the page runs or why not, and short advice: the same network, the Windows firewall on private networks, reserving the address, Tailscale.
   - The settings are `remote/enabled` (off by default), `remote/port` and `remote/key` (made once). A page left on starts with the program; if its port is taken, the status line says so.
   - The snapshot comes from what the window already shows: the status label, the mode badge, the Ends row, the guider's status, the stream counters, `QStorageInfo` for the output drive, and the detection panel's name of the watch (`DetectionPanel::watchTitle`).
   - The page counts candidates and clips from the start of the observer's session (`beginSessionRun`), through the exposure follower's restarts of the stream, which reset the status bar's own count. `ClipWriteResult` now carries the group's facts (`groupFacts`).
   - The last clip's picture is its overview's row of crops, cut with `overviewLayout`, made once per clip when the page first asks. The time-lapse's latest stack is its thumbnail. The live view is the preview as the screen shows it, as a JPEG at most every 5 s however often the page asks.

**Tests.**
- `remote` (new suite):
  - `theSnapshotBecomesJson`: the fields, times, groups, last clip and drift, and nulls for what is unknown.
  - `everyRequestNeedsTheKeyAndOnlyReads`: 403 without, with an empty or with a wrong key; the page, the JSON and the images with it; 404 for missing images and unknown paths; 405 for POST; 400 for a request that is not HTTP; the response's headers; the access key's form.
  - `onlyTheLocalNetworkIsAnswered`: private, loopback, link-local, IPv4-mapped, Tailscale and IPv6 private addresses are let in, public ones are not, and the address's form.
  - `theServerAnswersOverTheNetwork`, on the loopback: a request sent in two pieces is answered; the JSON over a real socket; 403 without the key; a second server on the same port fails and says why; nothing answers after Stop.
  - `theAddressFitsInAReadableQrCode`: the code's size, its margin and its three finder patterns; a text too long gives no image.
- `ui`: `thePhoneStatusPageIsOffUntilAsked`: the Session entry opens the dialog; the page is off with port 8080 and no QR code; the key is made once and kept by the next window.
- `dependency_rules`: `remote/` uses no other folder, and only `ui/` uses it.
- The page was rendered at a phone's width (390 px) in Edge with sample data, and long lines wrap.

**Docs.** MANUAL.md (section 2.8, its contents entry, and three troubleshooting rows), README.md, DEVELOPER.md (build targets, the `remote/` folder, the test list), PROJECT_DESCRIPTION.md, THIRD_PARTY_LICENSES.md (section 9, Qt Network's use, the package list), ACKNOWLEDGEMENTS.md, and features.md (field validation).

**Not done.**
- No Release build and no real-window GUI E2E run.
- Not tried on a phone: the Windows firewall prompt, the page over Wi-Fi, the QR code read by a phone's camera, `.local` on the observer's phones, and Tailscale.
- No HTTPS: the page is plain HTTP on the local network, with the key in the address.
- No push notifications.

**Status & verification (23 November 2026).** Debug build (all targets). All 26 CTest suites passed when run one after another, among them the new `remote` suite, `ui` (54 of 54, with `thePhoneStatusPageIsOffUntilAsked`) and `dependency_rules`. A run with two suites in parallel (`ctest -j 2`) had two `ui` failures. Their names were not kept, and `ui` passed alone and in the sequential run, so they look like timing under load rather than this feature, but this was not proven.

## Feature-48 — An ISS silhouette test signal, and documentation that shows each feature

*Asked for by the observer on 23 November 2026 with the rewrite of the README, the MANUAL and the website, and built the same day.*

**What the observer asked.** The documentation, README, MANUAL and website, should show the features in this order:
1. Watching the sky (both watches, everything that happened where the camera pointed, and the report with the README's meteor).
2. Lunar and planetary time-lapses (guiding, capture and stacking at an interval, the video, and re-processing).
3. Shadows crossing the Moon (guiding, auto-tune, the automatic end of a session).
4. Lunar impact flashes on the dark side.
The text should be simple, without overstating, without file names, and readable by anyone. The circular dark test transit should stay, with an ISS silhouette at the scale expected for one of the observer's lunar recordings, blurred a little, used as a test and shown in the documentation as test data; the same for a test flash on the dark side.

**What was built.**
1. **The ISS silhouette (`paintIssSilhouette`, `BlipKind::IssSilhouette`).**
   - The outline: the 109 m truss across the path, eight solar-array wings of 12 × 34 m and the module stack along it, and two radiators. It is drawn opaque (the share blocked is the test signal's amplitude, 95% by default).
   - The blur: smeared along the motion during the exposure (8% of a frame's travel), and softened by the seeing (a Gaussian of a fiftieth of its length). Each pixel's coverage is sampled at 3 × 3 points and 7 places along the smear.
   - The motion: the station flies with its modules along its path, so its motion orients it.
   - `issTravelPerFrame`: the ISS covers its own length in about 14 ms (109 m at 7.66 km/s) at any distance, since its size and speed in the image both fall with the distance.
   - One implementation serves the **Test flash** bar and the probe. In the bar, **ISS silhouette (transit)**:
     - the size box becomes **Length**, and defaults to the ISS about 45° up (41″) at the site's image scale, or 120 px;
     - the amplitude box becomes **Blocks**, in percent;
     - the injection moves at the real speed for the stream's measured frame rate.
2. **The scale for the observer's recordings.** The C9.25 (2350 mm) with the 3.75 µm camera gives 0.33″/px. The ISS is 54″ long overhead (162 px), 41″ about 45° up (124 px) and 29″ about 30° up (86 px). At the recordings' 18 frames a second it moves 330 to 630 px from one frame to the next, three to four of its own lengths.
3. **What it found: the shadows watch's two-frame confirmation misses the ISS.** Feature-31 set the shadows watch to confirm a shadow over two frames, with overlapping boxes. The ISS never overlaps itself between frames below about 70 frames a second with continuous exposures. The darkening measurements of Feature-13 had caught three-frame crossings, but with one-frame triggers.
   - `SeleneWatchProbe iss` (new) plays a recording once with ISS crossings at their real speed (depth 0.95, a crossing every 6 s from 6 s) and counts them with the shadows watch's defaults and with a one-frame trigger. Each frame shows the silhouette at the middle of that frame's stretch of the path.
   - Results on the mare and terminator recordings of 19 December 2015 (C9.25, 18 fps, 500 frames each), for 86, 124 and 162 px:

     | Detector | Crossings caught | Dark candidates on the unchanged recordings after 3 s |
     | --- | --- | --- |
     | Shadows watch defaults (two frames) | 0 of 24 | 0 |
     | The same with a one-frame trigger | 23 of 24 (the one missed: 86 px on the terminator) | 0 |
   - The defaults were left unchanged here; the observer then chose one-frame triggers for the shadows watch (Feature-49).
4. **`SeleneWatchProbe inject-clip`** (new) plays a recording through the application's own Monitoring path (a Session in a watch, with clips, overviews, previews and the report) with one marked test signal, from a small JSON configuration. The documentation's test pictures were made with it on the terminator recording:
   - **The ISS**, shadows watch, one-frame trigger: "Moving: 14 darkening triggers on 3 frames over 0.109 s, along a straight line".
   - **The test flash** on the unlit ground beyond the terminator, flashes watch at K 12: "Brief: 1 trigger, 44 px in a 7 × 7 box, active on 2 frames over 0.055 s, strongest 33.7 σ". At the flashes watch's default K 6 this mostly sunlit recording triggered on the seeing hundreds of times per clip.

   Both runs also saved a clip in the recording's first second, when Monitoring starts on a fresh detector (4 and 86 triggers): the start-up the probes leave out. At the telescope Monitoring normally follows Preview. Noted under Ideas not yet proposed.
5. **The documentation.**
   - **README:** rewritten around the four uses in the observer's order, with the meteor GIF and overview, the report of 20 to 21 November, a stack of the 22 November Moon time-lapse, and the ISS and flash test pictures labelled as test data; then the other features in short, download, how far it has been tested, and the documents.
   - **MANUAL:** restructured: getting started (1.1 to 1.9), the four uses (chapters 2 to 5), guiding, recording, the report and the files, test signals, troubleshooting, and what has been tested. It is written in plainer words, with no recording file names; output file names appear only in chapter 8. The re-sharpen quality filter (local or session median, keep sharpest, dropped-stack stepping and per-stack overrides) and the report's GIF buttons are described. The startup tips' anchors follow the new headings (the `ui` test checks each one).
   - **New pictures in `docs/images`:**
     - `sky-report.png`, `timelapse-moon-stack.jpg` and `phone-status.png` (sample data).
     - `transit-iss-test.png` and `flash-test.png`, test data, with the overview's line giving the recording's path removed.
   - **The website (SeleneWatchWeb):** the observing tabs, evidence, how-it-works and examples sections gave way to four showcase sections in the same order. Every picture is labelled Real capture, Test data or In the application. A short grid with the phone page follows, then download and the documents. It was built and looked at in Edge at 1400 px and 390 px.

**Tests.** `darkening`:
- `theIssSilhouetteBlocksTheLightUnderItsOutline`: the truss nearly black, the light around untouched, a few thousand pixels darkened, and the travel per frame.
- `theIssAtRealSpeedNeedsAOneFrameTrigger`: on a bright synthetic field at 30 fps, the shadows watch's defaults never fire on a 124 px ISS. A one-frame trigger fires on every frame it shows, and the clip's triggers group as Moving.

**Not done.** No real ISS transit has been recorded. No Release build, and no real-window GUI E2E run.

**Status & verification (23 November 2026).** Debug build (all targets); all 26 CTest suites passed, run one after another, among them `darkening` (with the two new tests) and `ui`, whose startup-tips test checks every tip's anchor in the restructured MANUAL. Every internal MANUAL link and the README's links to it were checked against the headings. The website passed its TypeScript and production build and was looked at in Edge at 1400 px and 390 px.

## Feature-49 — The shadows watch and the ISS

*Proposed on 23 November 2026 from Feature-48's measurements, accepted by the observer and built the same day. The proposal follows as it was written.*

**The problem.** The shadows watch starts with **Allow a one-frame trigger** off (Feature-31): a shadow must show on two frames, with overlapping boxes. That suits aircraft, which take about a quarter of a second to move their own length. The ISS covers its own length in about 14 ms, at any distance, and a satellite in less. Below about 70 frames a second its shadow never overlaps itself from one frame to the next. So with its defaults the shadows watch misses the ISS and satellites altogether.

**The measurements** (Feature-48, `SeleneWatchProbe iss`, C9.25 at 0.33″/px, 18 fps, ISS silhouettes of 86, 124 and 162 px at their real speed):

| Detector | ISS crossings caught | Dark candidates on the unchanged recordings |
| --- | --- | --- |
| Two frames (today's default) | 0 of 24 | 0 |
| One frame | 23 of 24 | 0 |

Feature-13's darkening measurements, on five recordings of the sunlit Moon with one-frame triggers, also had no dark candidate on any unchanged recording at K 12.

**Proposal.** Start the shadows watch with one-frame triggers on, at K 12. A saved shadows watch keeps its own choice. The MANUAL's chapter 4 and the startup tip would then say that the ISS and satellites are caught as they are, and the troubleshooting row would go.

**Not known.** How often seeing, a flicker or a bird makes a one-frame dark candidate on a long real session; the five recordings are 27 to 104 s long. A night on the sunlit Moon with one-frame triggers on would show it (field validation).


**The observer's question, and the answer.** The observer asked whether the ISS really shows on only one frame. It does not: in the test clip it showed on three frames as it crossed the field, but each about 480 px further on, three to four of its own lengths. The two-frame rule asks for the same shadow on two frames in a row: a patch whose box overlaps the box of a patch on the frame before. So it is never met, however many frames the ISS shows on. With a wider field (the whole Moon, at a shorter focal length) the ISS stays in view longer and shows on more frames, but still never twice in one place. Only a camera running near 70 frames a second with continuous exposures, or exposures so long that the smear of one frame reaches the next, would let it overlap.

**Decision (the observer's).** Accepted: the shadows watch starts with one-frame triggers.

**What was built.**
1. **The default (`target_defaults.h`):** the shadows watch's `oneFrame` is true. K 12, 20 to 20 000 px and 10 × are unchanged.
2. **Settings already saved (`watch_settings`).** The window saves each watch's settings, so an observer's shadows watch already held `oneFrame` false: the old default, not a choice. These settings are now written with `oneFrameSinceFeature49`. Shadows settings without it, saved by an earlier version (the watch's own settings or a named profile), start with one frame. Settings saved since keep the observer's choice, on or off. The flashes watch is not touched.
3. **Documentation:**
   - MANUAL chapter 4: why one frame, with the numbers; how to untick it if seeing makes one-frame shadows, catching aircraft only; and the table's starting value. The step that told the observer to tick it is gone.
   - The troubleshooting row now says to check it is ticked.
   - The camera settings guide and the startup tip on dark transits.

**Tests.**
- `watch_settings`, in `theKeysEarlierVersionsWroteAreRead`: shadows settings saved with `oneFrame` false by an earlier version read as one frame, while the flashes' saved value stays. Shadows settings unticked and saved since read as unticked, and the default is one frame.
- `ui`, `eachTargetKeepsItsOwnSettings`: the shadows watch starts with one frame.
- `darkening`, `theIssAtRealSpeedNeedsAOneFrameTrigger` (Feature-48): still checks both settings explicitly.

---

## Feature-50 — Optional runtime sub-pixel registration for stabilized detection

*Proposed, benchmarked, and implemented on 24 November 2026.*

### Goal

Add an **opt-in checkbox** (off by default) that stabilizes frames against frame-to-frame translation `(dx, dy)` inside the detector's working comparison before evaluating `FlashDetector` — working identically for **both flashes (rises) and shadows (falls)** on the **Moon, Sun, and planetary targets (e.g., Jupiter/Saturn)**.

Unlike the historical 14 November 2026 integer-only prototype ([registration experiment](docs/registration-experiment.md)), which ran on the older whole-frame-hold detector and left ±0.5 px edge residuals, this feature targets the current per-pixel hold-out, single-direction detector (Features 9, 11, 13, 45), supports **sub-pixel** alignment, reuses existing `FeatureLock` measurements where available, and **benchmarks both detection benefit and CPU cost first** before shipping in the UI.

### Scope and design

1. **Opt-in user control (`DetectionSettings::stabilizeDetection`):**
   - A checkbox (**Stabilize detection against drift/shake**) in the **Detection** panel, saved per watch in `watch_settings` (`false` by default).
   - Available on Moon/Sun watches (flashes and shadows) and future planetary watches; hidden and forced off on fixed-camera Sky watches (where horizon masks are fixed and stars drift intentionally).

2. **Two shift estimators (reusing existing code, one implementation per behaviour):**
   - **When Feature Lock is active (Moon / Sun surface):** Reuse the observer's active Feature Lock box, running `FeatureLock::find` on the source thread at full frame rate (~0.65 ms/frame) so fast seeing shake and guide-pulse jitter are removed even though the guider runs asynchronously at 5 Hz.
   - **When no Feature Lock is set (or for isolated planetary / full-disk targets):** A lightweight automatic estimator:
     - *Isolated bright disk (planets, full Moon, full Sun):* clipped-limb thresholded **Center of Gravity (CoG)** centroid (< 0.3 ms at ≤1280×960, ~0.01–0.05 px precision, inherently rotation-invariant and insensitive to interior flashes or small dark transits).
     - *Partial lunar surface without a lock box:* auto-picked high-contrast anchor patch via `FeatureLock`'s own quality gates (saturation, contrast, 2D structure), with periodic anchor-preserving template refresh (~60 s or gentle score dip) for multi-hour slow field rotation and lunar lighting changes. *(Stage 1 also benchmarked downsampled 2D phase correlation and dropped it from production after it performed worse than both `DiskCoG` and `FeatureLock`.)*

3. **Zero-copy shifted sampling inside `FlashDetector` (evidence rules preserved):**
   - Raw `Frame` objects in `FrameRingBuffer` and saved `event.ser` clips remain **100% untouched** (native bytes, timestamps, and layout unchanged).
   - `FlashDetector::analyze(frame, display, shift)` reads shifted coordinates `(x + dx, y + dy)` row-by-row into a reusable L1-cache row buffer without allocating a warped full-frame copy:
     - **Mono8 / Mono16 / RGB:** bilinear sub-pixel interpolation.
     - **Raw Bayer mosaics:** never interpolates across colour channels; bilinear interpolation operates strictly on the 2-pixel same-colour sub-plane lattice (`R`, `G1`, `G2`, `B` independently) while keeping raw evidence untouched.
   - Any detected trigger's `(peakX, peakY)` and bounding `box` are mapped back to **native raw frame coordinates** `(x + round(dx), y + round(dy))`, while internal patch continuity (`active_`) tracks in reference coordinates so stationary flashes stay matched across drift.
   - Border pixels outside the valid shifted overlap are treated as masked for that frame so exposed edges never false-trigger.
   - `event.txt` records `stabilize_detection=yes`, `stabilization_state=...`, `stabilization_method=...`, and `shift=(dx,dy)` on triggers when active.

4. **Failure handling — what happens when registration cannot lock or loses lock:**
   Registration failure is expected in real observing (clouds, slewing, a large shadow covering the lock region, low contrast, or target drifting out of frame). Every failure mode is handled explicitly and without false-trigger storms:
   - **Transient loss (short dip ≤ grace window, 0.5 s — such as a bird/aircraft crossing the lock region, a sudden seeing blur, or an implausible single-frame jump `> maxStepPx` = 12 px):**
     - Reject the bad measurement and **hold the last valid `(dx, dy)`** during the grace window so detection stays active through the exact moment a large shadow passes over the lock area.
   - **Sustained loss (grace window expires — clouds, slew, target left frame, or no lockable texture):**
     - **Never** compare an unshifted frame against a shifted `mean_` (which would fire across every edge in the frame).
     - Transition explicitly to **`LostFallback`**: cleanly reset only the detector's reference (`EventCapture::resetDetector(false)`, keeping the pre-event ring buffer and any open clip intact), emit one `registration_lost reason=...` entry in `session.txt` (no log spam), show clear status in the Detection panel (`Stabilization: lost — running unstabilized`), and continue watching with standard unregistered detection so the observer never goes blind.
     - When registration produces 3 consecutive consistent valid matches again, cleanly re-anchor the reference and log `registration_locked method=...`.
   - **Large accumulated drift (unguided mount drifting past margin, `|dx|` or `|dy| >= 32 px`):**
     - **In-place integer recenter** (`FlashDetector::recenterReference`, even steps on Bayer) of `mean_` and `variance_` by `(stepX, stepY)` (initializing only the newly exposed border strip from clamped current-frame samples and subtracting `(stepX, stepY)` from the accumulated offset), keeping the learned background intact across the interior with zero blind gap and zero false triggers.

### Stage 1 — Benchmark outcome (24 November 2026)

Measured in Release x64 with `SeleneWatchProbe stabilize-bench` ([full benchmark report](docs/stabilized-detection-benchmark.md)):
- **Detection benefit:** On drifting sunlit lunar footage (`Moon_171311.ser`, 1296×964, 500 frames), sub-pixel bilinear improved injected ISS shadow recovery at `K = 12` by +60% (**8/11 vs. 5/11**, 0 false; **11/11 at `K = 8`**, 0 false) while integer-only shifting dropped to 3/11. On real drifting Mars footage (`Mars_222831.avi`, 360×276, 737 frames), `DiskCoG` locked 737/737 frames in 0.09 ms/frame and cut false triggers at `K = 8` from **9 → 0** (`p95 σ`: 12.9 → 6.5). On sample lunar/solar ISS transits and impact flashes, sub-pixel eliminated false triggers at lower K and improved flash SNR (+12% on the 2013 NASA lunar flash).
- **Computational cost (Release x64 mean ms/frame):** ~1.3 ms total at `480×480` (+0.25 ms detector, 0.17 ms `DiskCoG`), ~8.0 ms total at `1280×960` (+1.5 ms detector, 0.65 ms `FeatureLock` / 0.28 ms `DiskCoG`), ~28 ms total at `2128×2128` (+5.2–7.1 ms detector, 0.65 ms `FeatureLock`).
- **Estimator & rotation findings:** Dropped 2D phase correlation (`PhaseCorr` lost lock on Mars and partial lunar clips); kept `FeatureLock` + `DiskCoG` only (zero OpenCV in detection/session stabilization). Verified 6° field rotation with periodic template refresh (`minScore = 0.998`, 0 lost, 0 false) and caught/fixed a border-clamping edge case in `recenterReference`.

### Stage 2 — Implementation & verification (24 November 2026)

- **Core & Session:** `DetectionSettings::stabilizeDetection` (`false` by default, forced `false` on Sky in `target_defaults.h`), `StabilizationState` / `StabilizationMethod` on `DetectionSummary` and `ClipTrigger`, `FlashDetector::analyze(..., FrameShift)` + `recenterReference(...)`, `FrameStabilizer` (`src/session/frame_stabilizer.{h,cpp}`), `EventCapture::resetDetector` / `recenterDetector`, `Session` integration (including time-lapse transit gap watching and `session.txt` transition logging), and `event.txt` metadata in `event_writer.cpp`.
- **Settings & UI:** `watch_settings.cpp` (per-watch & named profiles), **Stabilize detection against drift/shake** checkbox + live status label (`stabilizeStatus`) in `DetectionPanel` (hidden on Sky watches), and `MANUAL.md` controls tables updated.
- **Tests:**
  - `watch_settings`: per-watch & named-profile persistence in registry and `.ini`, default `false`, Sky forced `false`.
  - `detection`: `stabilizedDetectionRecoversShiftedFlashesShadowsAndBayer` (Mono8 + raw Bayer RGGB, rises & falls, native coordinate recovery), `frameStabilizerHandlesOcclusionCloudsAndRecenter` (DiskCentroid, preferred FeatureLock, GraceHold, LostFallback + re-lock, 48 px recenter), and `stabilizedSessionPreservesRawSerAndLogsMetadata` (end-to-end `Session` verifying `event.txt` fields and byte-for-byte untouched `event.ser`).
  - `ui`: `stabilizeDetectionCheckboxIsForMoonOnlyAndShowsStatus` plus `everyControlHasHelp` and layout tests.
  - All **26/26 CTest suites** passed in `Debug-x64` (built with `-j 2` while the observer's live Release session remained undisturbed).
- **Pending field validation:** live telescope check on earthshine, sunlit Moon, and planetary streams; Release build & desktop GUI E2E test once the live Release observing session finishes.

### Stage 2b — Guiding/Stabilization harmonization, multi-hour lunar refresh, and Option B UI readouts (25 November 2026)

- **Shared isolated-disk detection & Disk centroid (`FeatureLock`):**
  - Moved the isolated-disk detector (`FeatureLock::isIsolatedDisk`) and clipped-limb Disk centroid (`FeatureLock::measureDiskCentroid`) into `FeatureLock` (`src/guiding/feature_lock.{h,cpp}`) as the single shared implementation used by both Guiding (`LockTracker`) and Live Detection Stabilization (`FrameStabilizer`).
  - Two-level isolated-disk check (whole frame + drawn box) selects `LockMethod::DiskCentroid` when a guiding box surrounds an isolated planet or full-disk Moon/Sun (making planetary guiding immune to planetary rotation like Jupiter's), while keeping `LockMethod::FeatureLock` (NCC) whenever the box lies on lunar terrain or around a bright crater on flat mare.
  - Added edge-clipping guard (rejects disks touching the 2 px box/frame border) and cloud-area guard (`0.65 <= weight / refWeight <= 1.45`).
- **Multi-hour lunar field rotation & shadow drift (`LockTracker`):**
  - Added a conservative, score-triggered, anchor-preserving template refresh for `LockMethod::FeatureLock`: stays completely idle while score ≥ 0.85; refreshes only if score stays steadily in `[0.72, 0.85)` for ≥ 5 s, at most once every 5 minutes, preserving exact sub-pixel `(anchorDx_, anchorDy_)` with zero jump and logging `guide_template_refresh` in `guiding.txt`.
- **Consistent UI & Option B readouts (`Feature Lock` / `Disk centroid`):**
  - Guiding panel shows `Locked (Disk centroid)` / `Locked (Feature Lock)` and logs `method=` on `guide_lock`.
  - Detection panel shows `Stabilization: Disk centroid (isolated disk)` / `Feature Lock (using guiding box)` / `Feature Lock (auto crater patch)` / `holding last shift (brief dip)` / `lost — running unstabilized`.
  - Time-lapse panel shows both stacking alignment (`Moon (shift & rotation)` vs. `Planet (disk-centred)`) and whether between-burst transit watching is stabilized or unstabilized (with **Also watch for transits** enabled for both Moon and Planet presets).
  - Main window status bar shows the active lock method (`Lock: Feature Lock, dx …` / `Lock: Disk centroid, dx …`) and a compact `Stab: …` readout (hidden when stabilization is off).
- **Documentation:** Added dedicated section **6.1 How SeleneWatch tracks the Moon, Sun and planets** in `MANUAL.md` alongside updated panel/status-bar descriptions.
- **Tests:** Added `diskCentroidTracksRotatingPlanetAndRejectsClippedEdgeAndClouds` and `lockTrackerRefreshesTemplateOnGentleDecay` in `tests/guiding_tests.cpp`, updated status-bar readout assertion in `tests/ui_tests.cpp`, and verified `dependency_rules`, `watch_settings`, `detection`, `ui`, `session_record`, `guiding`, and `timelapse` test suites in `Debug-x64`.


---

## Feature-51 — Observation Workspaces & Instrument UI Redesign (Phases 1–4)

*Proposed, approved, and implemented on 25 November 2026 following the UI & workflow evaluation (`SeleneWatch-UI-Evaluation`) and maintainer design reviews.*

Organize SeleneWatch around the observer's goal ("simple to operate, powerful to configure") while preserving every scientific capability, numeric control, evidence rule, and existing Qt Widgets architecture. Deliberately scoped to **Phases 1–4** (skipping a separate desktop Monitor dashboard since **Status on your phone** already serves browser monitoring on laptops too, skipping a Review workspace for now, and keeping the existing **Night Red** UI theme as-is).

### Phase 1 — Top Mode Bar & Unified Start Controls (commit `c77f8ac`)
- Promoted the four primary observation workflows to a top-level mode bar (`Mode:` **Flashes** | **Shadows / crossings** | **Sky** | **Time-lapse**) using a `QToolBar` + exclusive `QButtonGroup`.
- Switching modes activates the corresponding watch (syncing cleanly with Detection's **Watching** selector, while keeping Fast/Slow Sky selectable in Sky mode), swaps the right sidebar to the active mode's controls, hides Moon-only tools on Sky, and never resets settings or interrupts a running session.
- Unified the primary session action on the main toolbar: **Start monitoring** on detection modes, and **Start time-lapse / Stop time-lapse** in **Time-lapse** mode (synced with the Time-lapse panel button).

### Phase 2 — Essential / Advanced Detection Grouping & Preview Viewport Tools (commit `34e947f`)
- Added one small reusable `CollapsibleSection` widget in `src/ui/widgets/collapsible_section.{h,cpp}` (persisting open/closed state in `QSettings`).
- Moved the live sensitivity trace (`PeakHistory`) directly beneath **Sensitivity K**.
- Kept essential controls immediately visible (`Tune camera & detection…`, `Profile`, `Sensitivity K` + trace, `Minimum patch`, `Allow a one-frame trigger`, `Stabilize detection against drift/shake`, plus Sky's Fast/Slow, horizon mask, and exposure follower) and placed secondary geometry/background/overlay diagnostics in collapsible **Advanced detection** and **Diagnostics & overlays** sections.
- Placed context-sensitive quick drawing buttons (**Lock box**, **Anchor**, **Mask**, **ROI**) on the preview `View:` bar alongside **Stabilized view** so observers do not have to switch tabs to draw regions.

### Phase 3 — Guiding Live Instrument Panel (commit `4f5a24b`)
- Added prominent live telemetry header readouts (**Match score**, **Drift speed**, **Mount**) and a live 2D `(ΔX, ΔY)` **Drift bullseye plot** (`DriftTargetWidget`) showing recent drift trail and current offset inside concentric tolerance rings (resizing immediately when `Tolerance` is edited and supporting Dark, System/Light, and Night Red themes).
- Grouped secondary tuning (`Give up at`, `Aggressiveness`, `Max pulse`, `Lock lost after`) into a collapsible **Advanced guiding** section using `CollapsibleSection`.

### Phase 4 — Dedicated Time-lapse Screen, Floating Tool Windows & Display/Capture Split (25 November 2026)
- **Mode bar & floating tool windows (`Tools: Camera | Guiding | Display`):**
  - Renamed top bar label from `Workspace:` to **`Mode:`** per maintainer decision.
  - Right sidebar now holds **only** the active mode's panel (**Detection** for Flashes/Shadows/Sky, or **Time-lapse** for Time-lapse) plus the optional compact **Histogram** below it—eliminating the redundant 4-tab stack.
  - **Camera**, **Guiding**, and **Display** pop out as floating `QDockWidget` tool windows toggled from the right side of the top bar (still dockable if dragged, smartly placed on first open inside screen bounds, synced on close, and layout state bumped to `saveState(4)`/`restoreState(4)`).
- **Display vs. Capture & storage separation:**
  - Simplified `DisplayPanel` (`src/ui/display_panel.{h,cpp}`) to purely live screen-only controls (`Display` stretch mode, `Black`/`White` spinboxes & sliders, `Invert brightness`, `Show Bayer colour`, live ADU readout).
  - Created `CaptureStorageDialog` (`src/ui/capture_storage_dialog.{h,cpp}`), opened from **`Session → Capture & storage…`**, holding stopped-session clip timing (`Pre-event history`, `Quiet tail`, `Maximum after trigger`), memory & disk limits (`RAM ceiling`, `Disk reserve`), live memory/writer usage, and `Synthetic pixels` (shown only when Testing tools is enabled).
- **Dedicated Time-lapse viewport & collapsible bottom stack strip:**
  - Added a dedicated **`Time-lapse view:`** bar (`Live camera` | `Latest stack` | `Sequence loop`) directly above the central `PreviewWidget` in Time-lapse mode so observers can inspect the latest sharpened stack or watch an animated 4 fps sequence loop full-size at any zoom/pan while capture continues.
  - Added `TimelapseStackStrip` (`src/ui/widgets/timelapse_stack_strip.{h,cpp}`): a compact, collapsible horizontal thumbnail filmstrip below `PreviewWidget` (visible only in Time-lapse mode, persisted via `QSettings`, holding up to 60 crisp stack previews; clicking any card inspects that stack directly in the central preview).
  - Removed the duplicate mini `Latest stack` and `Filmstrip loop` thumbnail boxes from the Time-lapse right sidebar.

### Verification & acceptance
- Preserved all core capture/evidence paths and raw SER guarantees; updated `MANUAL.md`, `tests/ui_tests.cpp`, and `tests/gui_e2e_test.ps1`.
- Verified across full `Release-x64` build, all 26 CTest suites (including `everyControlFitsOnASmallLaptopScreen`, `everyControlHasHelp`, and `observationWorkspacesSyncWatchDocksAndPrimaryAction`), and real Windows GUI E2E (`tests/gui_e2e_test.ps1`) with visual screenshot inspection.


---

## Feature-52 — Detector Learning Period & Preview-First Session Consistency

*Proposed, approved, and implemented on 25 November 2026.*

Two workflow and reliability improvements decided after testing shaky planetary footage (Jupiter) and reviewing session startup across all four modes:

### 1. Detector learning period (warmup)
- **Root cause addressed:** Previously `FlashDetector` set `variance_ = 0` on frame 1 and marked `ready = true` on frame 2, producing immediate `100–500 σ` startup spikes on shaky targets that distorted the 10-second `PeakHistory` graph and could fire false clips in the first second of fresh Monitoring runs.
- **Warmup rule (`FlashDetector`):** When warmup is enabled (enabled by default in `Session` for every live and recorded stream), the detector learns per-pixel mean and variance cleanly with zero pixels protected for `1 × Reference time` (`settings_.referenceTimeConstantSeconds`, capped at `15 s` via `kMaxWarmupSeconds`, minimum `5` frames via `kMinWarmupFrames`).
- **No startup spikes or false triggers:** While `summary.warmingUp` is true, `summary.ready` stays `false`, candidates are suppressed, and `history_` does not record startup spikes. Transitioning from an already-adapted Preview into Monitoring (`rearm()`) preserves `learnedFrames_` and `learnedSeconds_` so Monitoring arms immediately; cold Monitoring starts, watch changes, and stabilization resets adapt cleanly before firing while the pre-event ring buffer keeps recording raw frames.
- **Clear UI feedback (`DetectionPanel` & `AutoTune`):** During warmup, `PeakHistory` paints a calm *"Adapting detector to the scene… (X.X s)"* countdown with a horizontal progress bar, `sigmaReading` and `detectionState` report remaining seconds, `MeterSlider` markers stay clear, and **Tune camera & detection…** (`autoTuneButton`) pauses until adapted—while `Sensitivity K`, `Minimum patch`, `Profile`, `Watching`, and checkboxes remain editable.

### 2. Consistent Preview-first workflow everywhere (including recordings)
- **Time-lapse requires Preview first:** Both the top command bar's **Start time-lapse** (`toolbarTimelapseButton`) and the sidebar's **Start time-lapse** (`timelapseStartButton`) require an active Preview stream (matching **Start monitoring**), and `MainWindow::onStartTimeLapse()` no longer auto-starts a stream from Stopped.
- **Uncluttered Stopped state:** While Stopped, only **Start preview** appears on the command bar across all four modes (`Flashes`, `Shadows / crossings`, `Sky`, `Time-lapse`), ensuring observers always verify framing, exposure/histogram, and lock/anchor regions before starting capture or stacking.

### Verification & acceptance
- Added `DetectionTest::detectorLearningPeriodSuppressesStartupSpikesAndRearmPreservesState` in `tests/detection_tests.cpp` verifying suppression during `1 × Reference time`, empty history during warmup, post-warmup triggering, zero-wait `rearm()`, and the `15 s` cap.
- Updated `MANUAL.md`, `tests/ui_tests.cpp`, and `tests/gui_e2e_test.ps1` (including `Wait-DetectorAdapted` and Preview-first recording Time-lapse in Scenario 4).
- Verified with full `Release-x64` build, all 26 CTest suites, and real Windows GUI E2E (`tests/gui_e2e_test.ps1`) with screenshot inspection.


---

## Feature-53 — Continuous Recording Loop Modes (Ping-Pong & Forward Wrap)

*Proposed, approved, and implemented on 26 November 2026.*

Allows observers and developers to repeat the first *X* seconds of a recorded SER or AVI video as a continuous stream without resetting the detector, history ring, stabilizer, or Auto-Tune at each lap boundary—enabling realistic multi-minute/long-term testing on short sample recordings.

### Playback modes (`RecordingSource::LoopMode`)
- **`ResetEachLap` (default):** Preserves existing `Loop first` behavior—wraps to frame 0 and notifies `onDiscontinuity()` at each lap so detection, history, stabilizer, open clips, and Auto-Tune reset cleanly.
- **`ContinuousPingPong` (primary continuous mode):** Plays forward `0 → N-1` and backward `N-2 → 1 → 0 → 1 …` without repeating endpoint frames and without notifying `onDiscontinuity()`. Frame indices and UTC timestamps advance monotonically forward using each adjacent pair's recorded interval (with a safe fallback for constant timestamps or single-frame files), eliminating scene/drift seam jumps for `FlashDetector`, `FrameRingBuffer`, `FrameStabilizer`, and `AutoTuneWatch`.
- **`ContinuousWrap`:** Wraps forward `0 → N-1 → 0` with monotonically advancing indices and timestamps and without notifying `onDiscontinuity()`.

### Evidence transparency & UI
- `RecordingSource::describe()` records the exact loop mode (`continuous ping-pong loop ... detector not reset` or `continuous wrap loop ... detector not reset`) and timestamp/index policy in `StreamInfo::playback` / `event.txt` / `candidates.txt`.
- Added `loopModeComboBox` (**Reset each lap** | **Continuous (ping-pong)** | **Continuous (wrap)**) beside **Loop first … s** in the recording playback bar ([mainwindow.ui](src/ui/mainwindow.ui), [mainwindow.cpp](src/ui/mainwindow.cpp)), enabled whenever **Loop first** is checked and the stream is stopped, with full Feature-24 tooltip / What's This help.

### Verification & acceptance
- Added `RecordingSourceTest::continuousPingPongLoopsSmoothlyWithoutDiscontinuity` (including non-uniform intervals, 2-frame, and 1-frame edge cases), `RecordingSourceTest::continuousWrapLoopsWithoutDiscontinuity`, and `SessionTest::continuousLoopPreservesDetectorHistoryAndAutoTune` (verifying detector warmup/reference continuity, ring buffer continuity, multi-lap Auto-Tune completion, and clip completion across a turnaround) in `tests/core_tests.cpp`.
- Added `UiTest::recordingContinuousLoopControlsAndPlayback` in `tests/ui_tests.cpp`.
- Updated `MANUAL.md` and `PROJECT_DESCRIPTION.md`.
- Built and verified on `Debug-x64` across the full CTest suite (leaving `out\build\release` untouched during a live overnight sky session; Release build and desktop GUI E2E deferred until observing finishes).

## Feature-54 — Star drift compensation for Sky

### Observing decision

On a fixed tripod, stars move across the sensor and can repeatedly trigger the Sky detector. A longer lens makes the same apparent motion cross more pixels. **Compensate for star drift** is off by default and saved separately for Fast sky and Slow & faint sky, including profiles. In Preview the observer can see when the tracker is looking for stars, following them, holding its last measurement briefly, or back to ordinary detection. The tracking readout shows speed in pixels per second of source time. Monitoring continues with the reference learned in Preview when the lock is maintained. The detector continues to use the observer's chosen sensitivity and reference time.

### Design and acceptance criteria

- Learn a subpixel translation from several stars outside the exclusion mask. Find templates in separate tiles, reject isolated hot pixels, and require at least three agreeing matches and a majority of valid matches. Smooth the speed shown in the interface while using the measured displacement for each comparison. Keep the search bounded, with a larger search for longer frame intervals.
- Refresh templates as new stars enter the view. Recenter the learned background and noise when the accumulated shift reaches 32 pixels, preserving the interior model. Start learning newly visible pixels before letting those pixels trigger. Move by whole Bayer cells when recentering a Bayer frame.
- Keep the mask in camera coordinates. Each pixel used for interpolation must be outside it. The eligible sky area determines the fraction used for large-brightening detection. Display and saved frames retain their original pixels. Clip measurements and the session record carry the tracking state and shift, with the speed in clip measurements.
- Hold the last displacement for up to half a second when stars stop agreeing. When the grace period expires, learn a new ordinary Sky background. Resume aligned detection with a new reference when reliable matches return. The detector marks each fresh reference as learning.
- Use the same shifts and recentering in Sky sensitivity trials. A reference change cancels an in-progress sensitivity or noise measurement. The original camera frames are used to meter exposure and gain. The audit found that both **Tune camera** and **Follow the sky's brightness** already exclude the sky mask. A camera-tuning regression now covers brightness and temporal noise with a bright flickering masked foreground.

### Verification and measured results

The replay compares the ordinary and aligned detectors on twelve deterministic 14-second Mono8 sequences at 320 × 240 and 25 frames per second. The image scales represent an untracked field at the celestial equator with roughly 3.75 μm pixels. The inputs vary seeing through common wobble amplitudes of 0.04, 0.30 and 0.65 pixels, with additional individual star motion, changes in star width and a masked foreground. Each sequence contains three injected trails. Entries are false candidates with compensation off → on.

| Equivalent focal length | Drift | Steady | Moderate | Rough |
| --- | --- | --- | --- | --- |
| 85 mm | 1.6 px/s | 0 → 0 | 0 → 0 | 117 → 0 |
| 200 mm | 3.9 px/s | 0 → 0 | 24 → 2 | 29 → 4 |
| 400 mm | 7.8 px/s | 28 → 0 | 28 → 4 | 28 → 8 |
| 800 mm | 15.5 px/s | 32 → 0 | 32 → 3 | 32 → 14 |

Across the twelve cases, false candidates went from 350 to 35 and the detector recovered 33 of 36 injected trails with compensation off and 36 of 36 with it on. The tracker averaged 0.07–0.08 ms per simulated frame on the development workstation. Additional tests covered losing and regaining the stars, a cadence of one frame per second at 15 pixels per second with isolated hot pixels, and a flash inside the mask when the reference is shifted. Settings and UI tests cover persistence and switching watches in Preview.

The Release build passed all 26 CTest suites and all four Windows desktop scenarios. The desktop Sky scenario enabled compensation in Preview, waited for the live drift readout, ran Auto-tune, and saved the synthetic meteor and lightning. The meteor metadata included the drift speed. Release packaging produced the ZIP and MSI, and the ZIP passed its dependency and launch checks.

The processed ESO La Silla wide-field time-lapse was used to exercise fallback with real imagery. Its 223 presentation frames gave only brief lock, in 1 frame in the horizon crop with an exclusion mask and 8 frames in a sky-only crop. A sustained raw long-lens replay or live run is still a field check. [ESO La Silla time-lapse](https://www.eso.org/public/videos/lasilla-skyfix1/)

### Review follow-up (2026-11-29)

A review of the first version found five problems. Each was measured before it was changed, and each change has its own commit.

1. **Raw colour cameras never locked.** The 10-pixel star templates fell below FeatureLock's smallest binned template on a raw Bayer mosaic, so every star was refused. The star search now works in whole 2 × 2 colour cells with 16-pixel templates. A template finds each star to about a pixel, and a Gaussian-windowed centroid gives its subpixel position. On a mosaic the centroid is measured separately in the four colour planes, each with its own background, and averaged, so channel gains drop out. With 2 × 2 binning alone, the raw colour replays registered with a spread of 0.13–0.34 px; with the centroid, 0.010–0.012 px in steady seeing, the same as mono (mono improved from 0.025–0.039 to 0.011–0.014 px). Before the change the RGGB replays locked on 0 of 350 frames.
2. **Sky that came into view could trigger on its next frame.** A reference pixel newly visible past the frame edge, out of the mask or in a recentering strip was seeded from one frame with zero variance and scored against the dark sky's noise floor. Each aligned pixel now has an age instead of a visible flag, in the same byte, and averages its first frames evenly for about a second (at least 5 frames) before it may trigger. Masked and just-seeded pixels have their own marker, so `event.txt`'s protected-pixel count again counts only active patches. With true motion fed in, the RGGB detector's floor was 59 false candidates over the 12 cases; this change took both replays to 0.
3. **Grace hold.** The tracker held the last shift for 0.5 s and searched where the stars had been one frame earlier, so at 15 px/s they moved 6–7 px past both the reference and the search window. A frame interval over 0.5 s skipped grace entirely. The search now uses the speed times the whole time since the last measurement. While holding, the shift moves on at the measured speed. Grace lasts the longer of 0.5 s and two frame intervals. The speed is kept through a loss, and its first measurements are averaged evenly before the 3-second average, so it is usable within a second of the first lock. A 0.4 s loss at 30 fps and a missed frame at 1 fps, both at 15 px/s, now coast with under 0.01 px error and keep the lock; both failed before.
4. **All stars were replaced at once every 2 s** (every frame on a slow watch), which fixed that frame's star wobble and noise into the reference. Each star now keeps the shift at which it was taken. About once a second at most two are replaced: first those that stopped matching or agreeing, then those about to leave the view, then the oldest past 6 s. A new star counts only after it has been measured against the others for at least 2 frames and 0.5 s. Each tile tries up to three stars, and a new set is first matched on the next frame. Measured over three minutes at 10 fps, largest 10 s change of the 1 s mean registration error, old → new: 400 mm rough seeing 0.438 → 0.068 px; the same with the field turning 4e-4 rad/s (the corners of a 1280-pixel frame at 1e-4 rad/s) 0.847 → 0.238 px; 85 mm moderate, turning, 0.194 → 0.173 px. Maximum star ages of 10 s and 15 s measured 0.062/0.258/0.180 and 0.056/0.284/0.276 px.
5. **Readouts.** The status bar shows the star drift state on a Sky watch. Turning star drift on no longer leaves the Moon's last stabilization text in the Detection panel, and candidates copy the drift speed with the rest of the stabilization context.

The replay's star field became an endless lattice that turns about the frame centre, so stars now also enter at the top. That raised the uncompensated counts. With all five changes, false candidates with compensation off → on:

| Equivalent focal length | Drift | Steady | Moderate | Rough |
| --- | --- | --- | --- | --- |
| 85 mm | 1.6 px/s | 0 → 0 | 0 → 0 | 119 → 0 |
| 200 mm | 3.9 px/s | 0 → 0 | 24 → 0 | 33 → 0 |
| 400 mm | 7.8 px/s | 34 → 0 | 34 → 0 | 36 → 0 |
| 800 mm | 15.5 px/s | 43 → 0 | 43 → 0 | 43 → 0 |

The raw RGGB rows give the same counts except 117 → 0 at 85 mm rough. In both, 33 of 36 trails were found with compensation off and 36 of 36 with it on. The tracker took 0.08–0.16 ms per 320 × 240 frame.

**Real cameras, synthetic stars.** `SeleneWatchProbe star-drift` replays a recording through the Fast sky detector with compensation off and on. Given a drift speed, it first adds a synthetic star field that drifts, wobbles and turns slowly, plus three marked trails: test data over the camera's own noise, hot pixels and colour mosaic. Dark frames were recorded with the caps on, at 100 ms: an ASI120MM Mini (Mono8, gain 80, 598 frames over 61 s, about 12 steady hot pixels) and a QHY5L-II-C (raw GRBG, gain 18, 145 frames over 37 s, about 31). Without stars, neither detector produced a candidate and the tracker never locked on the hot pixels. With stars:

| Camera | Drift | Off | On | Locked | Speed reported / true | Registration spread |
| --- | --- | --- | --- | --- | --- | --- |
| ASI120MM Mini | 7.8 px/s | 434, trails 3/3 | 0, trails 3/3 | 595 of 598 | 7.93 / 7.94 px/s | 0.056 px |
| ASI120MM Mini | 15.5 px/s | 330, trails 3/3 | 0, trails 3/3 | 595 of 598 | 15.77 / 15.78 px/s | 0.081 px |
| QHY5L-II-C | 7.8 px/s | 209, trails 2/2 | 0, trails 2/2 | 142 of 145 | 7.93 / 7.94 px/s | 0.062 px |
| QHY5L-II-C | 15.5 px/s | 132, trails 2/2 | 0, trails 2/2 | 142 of 145 | 15.77 / 15.78 px/s | 0.053 px |

A sustained replay or live run under real stars remains the field check in [features.md](features.md).

## Feature-55 — Lunar flash candidate records and light curves

Each localized automatic rise in the lunar flashes watch receives a candidate ID and an offline worksheet beside its clip. The nightly report links the worksheets. Each one carries the marked trigger frame, source timing, detector onset and trigger indices, station and instrument, and per-frame native-channel aperture measurements. Candidate and light curve CSV downloads can be joined by ID and channel. A saved worksheet retains the review, reference-star measurements and independent observation reference.

The aperture reaches two pixels beyond the farthest corner of the trigger box, with a minimum radius of three pixels. The background annulus scales with that radius. Detector coordinates refer to the native trigger frame. Bayer samples are measured separately by colour, and RGB recordings retain all three channels. Subtracting the pre-onset baseline gives flash excess. The worksheet reports background noise, optionally including excess shot noise from a supplied conversion gain. Marked tests, ceiling samples, apertures near an edge and gaps remain visible in the exports. Optional reference-star photometry yields magnitudes and propagated statistical errors when the inputs support them.

The worksheet distinguishes source timestamps, calibrated exposure bounds, a contiguous three-sigma photometric range around the trigger, and observer-reviewed endpoints. Lunar coordinates can be supplied from an independent solution or estimated on a small patch with three enclosing landmarks and a separate check point. A check residual and an observer-supplied uncertainty have distinct fields. Hardware timing, on-sky magnitude accuracy and lunar registration accuracy require independent field calibration. [Observer instructions](MANUAL.md#measuring-a-flash-for-another-station)

**Revision (30 November 2026 — simplified read-only report & photometry refinements):** After review, the manual review/timing/landmark/reference-star entry forms and HTML-cloning save path were removed so `flash-<n>.html` stays a lean, read-only, measured-only view of the marked trigger frame, interactive native-sample light curve (with zero/3σ/trigger guides, ±1σ error bars, gap breaks, and per-frame hover readout), measured summary table, and candidate/light-curve CSV exports for external calibration and cross-station comparison. The C++ photometry now uses a sigma-clipped annulus background estimator, tracks `aperture_at_ceiling` separately from `annulus_at_ceiling`, exports full sample-layout and camera/optics provenance (`significant_bits`, `bit_alignment`, `code_ceiling`, `sensor_adc_bits`, `sample_layout_policy`, `camera_serial`, `camera_offset`, `stabilization`, `arcsec_per_pixel`), computes empirical pre-onset temporal RMS and integrated 3σ excess alongside annulus noise, fixes multi-trigger `baseline_before_frame` ordering, and sorts `flash-*.html` links numerically in the nightly report.


**Revision (30 November 2026 — optional online lunar plate solve from aligned clip stack):** `writeFlashPhotometry` now builds an aligned mean stack of the clip's frames once per lunar flash clip (phase-correlation translation alignment referenced to the trigger frame, capped at 120 sampled frames and 1280 px longest side) and embeds two compact JPEG views (asinh+CLAHE earthshine enhancement and Gaussian-glow glare-flattened fallback) into `flash-<n>.html`. On explicit observer click (**Solve lunar position (SkySolver)**), the page queries `https://skysolver.app/api/v1/solve/moon` directly from the browser via CORS (`Access-Control-Allow-Origin: *`, no local proxy needed), maps the trigger pixel `(x, y)` through the returned orthographic view `(cx, cy, R, rho, par, lon0, lat0)` to selenographic latitude/longitude and nearest major named lunar landmark, checks fitted `scale_km_px` against configured `arcsec_per_pixel` to flag scale-mismatched false positives, overlays the yellow fitted limb, green crater labels, and magenta trigger crosshair for instant visual verification, supports optional drag-to-crop on the stack canvas for baffled/glare-heavy frames, and includes the solved fields in the candidate CSV export when run.


## Feature-56 — Live Lunar Atlas workspace

Dedicated **Lunar Atlas** workspace (`Workspace::LunarAtlas`) in the top Mode bar for live lunar identification on cameras and recorded SER/AVI streams.

- **Core geometry, catalog, stacker & motion tracker (`src/display/lunar_atlas.h/.cpp`):** Shares `buildMoonSolveStack` with `flash_photometry.cpp` (one implementation), parses SkySolver `/api/v1/solve/moon` orthographic views into native camera pixel coordinates, checks fitted scale against configured `arcsec_per_pixel`, bundles a curated ~190-feature public-domain IAU/USGS catalog (craters with diameters/depths/notes, maria, mountains/valleys/rilles, and Apollo/Luna/Surveyor/Chang'e/Chandrayaan landing sites), performs scale-aware filtering and screen-space label decluttering, and implements `LunarAtlasTracker` (phase-correlation slew/settle detection + direct-to-anchor live drift tracking so overlays stay locked to the Moon without cumulative drift error).
- **Async solver client & dedicated workspace UI (`src/ui/lunar_atlas_client.h/.cpp`, `src/ui/lunar_atlas_panel.h/.cpp`, `src/ui/mainwindow_atlas.cpp`, `src/ui/preview_widget.h/.cpp`):** Strictly opt-in (offline until the observer clicks **Identify Moon** or enables **Auto-identify when telescope settles** with a 7 s rate-limit cooldown). Submits the natural-stretch stack first and automatically falls back to enhanced earthshine CLAHE when dim. Draws foreshortened crater ellipses, dashed lunar limb, 15° lat/lon grid, lunar North arrow, color-coded haloed labels (dimmed while moving), live cursor `(lat, lon)` + local Sun altitude, and a Feature Info card with a clickable visible-features list.


## Feature-57 — Lunar Atlas tracking and settling

*Review recorded on 1 December 2026. Follow-up to Feature-56.* [Live Lunar Atlas workspace](#feature-56--live-lunar-atlas-workspace)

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

### Implementation and verification (1 December 2026)

- **Observer decisions confirmed:** 5-second steady tracking gate applies everywhere (both initial stream start and after a confirmed slew; auto-solve still runs only when **Auto-identify when telescope settles** is checked), and the previous solve reference stays in the background while stale labels are hidden during a sustained loss of match so returning to the same field after a passing cloud restores lock automatically without re-solving.
- **Immutable `phaseCorrelate` and stacker audit (`src/display/lunar_atlas.cpp`):** Routed all 4 `cv::phaseCorrelate` calls in `lunar_atlas.cpp` through `safePhaseCorrelate` (cloning both inputs before windowing), cloned `refGray` in `buildMoonSolveStack` when `alignScale == 1.0`, and rejected poorly aligned frames (`response < 0.05` or shift `>= 64 px`) instead of stacking them unaligned. Audited `src/timelapse/stack_processor.cpp` (confirmed safe: converts into fresh local temporaries on every call).
- **Seeing-calibrated motion thresholds:** Measured real lunar recordings with the uncorrupted reference (`Moon_171311.ser` at 0.34 km/px showed single-step seeing speeds up to 32.8 px/s with median 10.2 px/s, but windowed net speed over ~0.67 s stayed at median 3.3 px/s and max 9.0 px/s; `Moon_180548.avi` max 8.3 px/s; `FDS_moon_2.avi` max 2.0 px/s). `LunarAtlasTracker` now uses anchor-first tracking while `Locked` with a **30% per-axis displacement limit** (`kMaxAxisDriftFraction = 0.30`), requires 3 consecutive bad/out-of-bounds samples (`kConfirmSlewSamples = 3`) to confirm a slew and hide stale labels, uses windowed net speed (`kSteadySpeedPxPerSec = 14.0 px/s` over ~0.4–0.85 s) with 2 consecutive moving samples (`kConfirmMotionSamples = 2`) so isolated seeing wobbles do not reset the **5.0 s** countdown, buffers only steady frames (`stepSpeed <= 45 px/s`), restores lock on 2 consecutive strong background-anchor matches within 25% per axis (`kReacquireSamples = 2`), and matches newly finished solves against the current live frame in `anchorToSolvedFrame(solvedRef, currentLive)` before drawing labels.
- **UI & tests:** Both the toolbar and panel **Identify Moon** buttons obey `MainWindow::lunarAtlasCanIdentify()`, the panel shows `Settling… (X.X / 5.0 s)` progress, and stale overlays + cursor readouts hide immediately on confirmed slew or view change during solve. Verified in Release with `preview`, `dependency_rules`, `ui`, `guiding`, and `lunar_atlas` (10/10 pass, including 100-iteration optimal-DFT immutability check, isolated wobble resilience, 30% per-axis pan, passing-cloud recovery, solve-in-flight rejection, and 0 lock losses across 2 full ping-pong loops on real `Moon_171311.ser` at 3 anchor points).

### External tracking review (1 December 2026 at `b690271`)

*Reviewed on 1 December 2026 at `b690271`.* [Implementation and original review](implemented%20features.md#feature-57--lunar-atlas-tracking-and-settling)

The windowed correlation now works on copies in both the tracker and the solve stacker. The stacker also skips frames with weak matches or large shifts. The tracker checks the saved terrain before declaring a slew, keeps the old reference through a loss of match, and hides its labels after three bad anchor samples. In the same 30-second, real-time ping-pong replay used for the first review, the revised tracker stayed locked for all 1,051 samples across three simulated solve points, continuing past both reversals in each run. The earlier implementation stayed locked for 206 of those samples and differed by up to 41 native pixels from a fresh-reference comparison. The revised tracker agreed with that comparison at the precision recorded by the probe. [Windowed correlation and stacker](src/display/lunar_atlas.cpp#L102) · [Tracker](src/display/lunar_atlas.cpp#L1079)

#### Open findings

- **P2 — A solve can start on the first frame of a pan.** The five-second timer continues through a single moving sample, and the same sample can enter **Settled · ready** and request auto-identification even though it was excluded from the steady stack. In a direct tracker check, a 28 px jump at 5.000 s reported 36.1 px/s and requested an automatic solve from the earlier buffered field. A second 28 px jump at 5.128 s put it in **Moving**. Tolerate an isolated wobble by preserving elapsed progress, but require a new steady sample before enabling either identify button or spending an automatic solve attempt. [Settling state](src/display/lunar_atlas.cpp#L1173) · [Automatic solve admission](src/ui/mainwindow_atlas.cpp#L224)
- **P2 — Subpixel drift can accumulate without moving the drawn overlay.** The window compares each new shift with the last measured shift and advances that comparison value even when it skips the repaint. A steady 0.2 px per sample can therefore leave the drawing behind indefinitely while the coordinate readout follows the new position. Compare against the last shift actually rendered, and test that small steps add up to a redraw and keep the drawing and cursor readout in agreement. [Overlay update](src/ui/mainwindow_atlas.cpp#L168) · [Cursor readout](src/ui/mainwindow_atlas.cpp#L475)
- **P2 — A solve for different frame dimensions can be accepted at zero drift.** When a current frame is supplied and its dimensions differ from the solve reference, the comparison is skipped and the same success path used for the identical frame is taken. A 192 × 160 reference paired with a 256 × 160 current frame returned `matched=true`, correlation 1 and **Locked**. Reject geometry changes when applying an in-flight result. Keep the zero-shift success for an explicitly identical reference. [Result matching](src/display/lunar_atlas.cpp#L932)
- **P3 — Natural playback completion clears a valid Atlas overlay.** This is an existing Atlas integration issue. The stream cleanup preserves the overlay only for the reason `recording ended`, while the natural end handler calls it with the default `stopped`. That also discards a pending result, which matters more with the startup wait and a local solve that can take several seconds. Check a short recording that reaches the end during solving and one that reaches it after a valid solve. Define separately whether a clip shorter than the five-second startup gate can be solved from its final frame. [Cleanup](src/ui/mainwindow.cpp#L3863) · [Natural end handler](src/ui/mainwindow.cpp#L4257) · [Default argument](src/ui/mainwindow.h#L342)

#### Follow-up resolution (1 December 2026)

- **Observer decision:** Recordings shorter than the 5-second steady settling window keep **Identify Moon** disabled (strict 5-second rule).
- **Pan on 5.0 s boundary (`src/display/lunar_atlas.cpp`):** `LunarAtlasTracker` still preserves `steadySince_` across a single isolated moving sample, but requires `sampleSteady == true` (`!sampleMoving && stepSpeed <= kMaxSeeingJumpPxPerSec && stepCorr >= 0.06`) before transitioning into `ReadyToSolve` or setting `shouldAutoSolve`.
- **Subpixel drift accumulation (`src/ui/mainwindow.h`, `src/ui/mainwindow_atlas.cpp`):** Added `lunarAtlasRenderedDriftDx_` / `lunarAtlasRenderedDriftDy_` updated inside `updateLunarAtlasOverlay()` and compared against `upd.driftDx` / `upd.driftDy` (`>= 0.35 px`) so subpixel steps accumulate into timely overlay redraws matching the cursor readout.
- **Dimension-mismatch rejection (`src/display/lunar_atlas.cpp`):** `anchorToSolvedFrame(solvedRef, currentLive)` checks `currentLiveFrame && currentLiveFrame.get() != solvedRefFrame.get()` first and explicitly rejects mismatched dimensions (`matched = false`, resets anchor/state to `Settling`), keeping the zero-shift fast path only for identical frame pointers or omitted `currentLiveFrame`.
- **Natural playback completion (`src/ui/mainwindow.cpp`):** `onPlaybackEnded()` now calls `finishStream("recording ended")` so already-solved overlays and in-flight solves are preserved on natural end while `< 5 s` clips remain disabled.
- **Verification:** Regression tests added in `tests/lunar_atlas_tests.cpp` (`trackerReacquiresAnchorAndLimitsAutoSolveRetries` and `shortClipRemainsDisabledAndSubpixelDriftAccumulates`). All 27/27 Release CTest suites and `tests\gui_e2e_test.ps1` passed.

### Follow-up on Lunar Atlas tracking fixes (1 December 2026 at `01dd753`)

*Reviewed on 1 December 2026 at `01dd753`.* [Original findings and fixes](implemented%20features.md#feature-57--lunar-atlas-tracking-and-settling)

- The original 28 px jump at 5.000 s now leaves the tracker **Settling** with no automatic solve request. The next 28 px step enters **Moving**. A 192 × 160 solve reference paired with a 256 × 160 live frame now returns no match and leaves the tracker **Settling**. The window now compares live drift with the last shift sent to the overlay, so subpixel steps accumulate toward a redraw. [Steady-sample gate](src/display/lunar_atlas.cpp#L1267) · [Solve-reference geometry](src/display/lunar_atlas.cpp#L1004) · [Overlay update](src/ui/mainwindow_atlas.cpp#L221)
- On the original 30-second lunar ping-pong replay, the tracker stayed locked for all 353 samples after the middle simulated solve point. This included both playback reversals. [Locked tracking](src/display/lunar_atlas.cpp#L1152)
- A Windows Qt window replay verified the EOF fix with a steady 6.25 s recording. **Identify Moon** was pressed during playback and the successful local solve was retained when playback ended. [Natural end handler](src/ui/mainwindow.cpp#L4266) · [Solve completion](src/ui/mainwindow_atlas.cpp#L376)

#### Open finding

- **P2 — A new same-size recording can inherit the previous recording's lock and five-second wait.** The window preserves Atlas state at natural EOF and resets the preview on the next Start, but leaves the tracker, buffered frames and pending solve generation in place. In the same window, opening a second 0.75 s recording with mirrored terrain left **Identify Moon** enabled after 250 ms and at its EOF. The panel still reported **Locked** with the previous solve. Keep the EOF result for inspection, and clear the Atlas state and invalidate outstanding results when a new stream starts. Add an end-to-end regression that opens two recordings in the same window. The existing short-clip test starts with a fresh window and only covers that case. [Source start](src/ui/mainwindow.cpp#L3764) · [Choosing a recording](src/ui/mainwindow.cpp#L3905) · [Identify gate](src/ui/mainwindow_atlas.cpp#L129) · [Short-clip test](tests/lunar_atlas_tests.cpp#L1263)

#### Resolution (1 December 2026)

- **Source-boundary reset (`src/ui/mainwindow.cpp`):** `MainWindow::startStream()` now calls `clearLunarAtlas(false)` right alongside `ui_->previewWidget->clear()` and `latestFrame_.reset()`, keeping the previous recording's EOF overlay visible for inspection right up until a new stream starts, and resetting the tracker, buffered frames, overlay, and pending solve generation immediately on Start.
- **Verification:** Added a same-window two-recording end-to-end test in `tests/lunar_atlas_tests.cpp` (`followUpFixesSourceBoundaryStatusOnlineProvenanceAndCancellation`): opens a 6.4 s lunar SER, solves it, lets it reach natural EOF (verifying the overlay stays visible), then opens and starts a 0.73 s same-size mirrored SER in the same `MainWindow` and confirms the prior solve clears immediately and **Identify Moon** stays disabled at 250 ms and at EOF.


## Feature-58 — Local offline lunar plate solver (Lunar Atlas & flash reports)

*Implemented on 1 December 2026.* Follow-up to Feature-56 and Feature-57 adding a 100% offline local lunar plate solver directly inside SeleneWatch so observers at dark sites can identify lunar craters, coordinates, and impact flash locations with zero internet access and zero API rate limits.

### Architecture and bundled reference data

- **Public-domain NASA LRO/LOLA nearside reference maps (`data/lunar_atlas/`):** Derived from NASA's Scientific Visualization Studio CGI Moon Kit (`SVS 4720`, public domain):
  - `lunar_albedo.jpg` (`4778 × 4096` grayscale JPEG Q92, `4.84 MB`): nearside crop `lon ∈ [-105°, +105°]`, `lat ∈ [-90°, +90°]` from LROC WAC 8K (`lroc_color_poles_8k.tif`).
  - `lunar_dem.png` (`3360 × 2880` 16-bit unsigned grayscale PNG, `13.51 MB`): nearside crop from LOLA 16 px/deg DEM (`ldem_16_uint.tif`, 0.5 m/DN vertical scale).
  - `ATTRIBUTION.txt` documenting exact sources, projection bounds, and public-domain terms. Copied into build outputs by CMake and shipped under `data/lunar_atlas/` in release `.zip` and `.msi` packages; credited in `THIRD_PARTY_LICENSES.md` and **Help → Credits & Acknowledgements**.
- **Core ephemeris, orthographic renderer & feature matcher (`src/display/local_lunar_solver.h/.cpp`):**
  - Implements Meeus Chapters 47 & 53 lunar ephemeris (`computeLunarEphemeris`) for geocentric + optional topocentric sub-Earth libration (`lon0`, `lat0`), sub-solar point (`sunLon`, `sunLat`), Earth-Moon distance, km/arcsec scale, and phase.
  - Precomputes DEM surface slopes (`gradE`, `gradN`) once on map load, renders an orthographic synthetic Moon using a Lommel-Seeliger + Lambert lunar reflectance blend perturbed by local DEM slopes (plus an albedo-only mode for Full Moon, earthshine, and blind-date clips), and caches up to 4 rendered disks + OpenCV SIFT descriptors across consecutive solves in the same session.
  - Matches stacked camera frames via multi-scale OpenCV SIFT + FLANN Lowe ratio test + 2D similarity RANSAC (`cv::estimateAffinePartial2D`) across both normal (`+1`) and mirrored (`-1`) parities, verified by dense normalized cross-correlation (NCC) over overlapping lit pixels, returning the exact shared `LunarView` geometry (with optics-scale fast path when configured, blind multi-scale sweep, albedo+CLAHE fallback, and blind-phase sweep for legacy AVIs lacking UTC timestamps).
- **Live Lunar Atlas UI & recording exports (`src/ui/lunar_atlas_panel.h/.cpp`, `src/ui/mainwindow_atlas.cpp`, `src/display/lunar_atlas.cpp`):**
  - Adds a persisted **Solver** selector (`atlasSolverCombo`) with three modes: **Local (offline)** *(default)*, **Local → SkySolver fallback**, and **SkySolver (online)**.
  - Runs local stacking and solving off the GUI thread, falls back to SkySolver automatically only when **Local → SkySolver fallback** is chosen and local matching is unclear, and attributes the active solver accurately in `lunar_atlas.txt`, `lunar_atlas.json`, and the panel readout.
- **Offline lunar impact flash plate solving (`src/recording/flash_photometry.cpp`, `src/recording/flash_review.html`):**
  - Automatically runs `LocalLunarSolver` offline on real lunar flash clip stacks when writing `flash-<n>.html` and embeds `local_solve` in the page data so crater labels, limb circle, and trigger selenographic `(lat, lon)` / nearest landmark appear immediately offline, while retaining **Re-solve online (SkySolver)** as an optional online re-check/crop fallback.

### Verification

- Verified visually on real high-res close-ups (`Moon_171311.ser` at `0.341 km/px`, NCC `0.85`, Aristoteles/Eudoxus/Vallis Alpes aligned to crater rims; `Moon_180548.avi` at `0.592 km/px`, NCC `0.92`, Plato/Cassini/Aristillus/Autolycus/Archimedes aligned to crater rims) and blind-date earthshine (`FDS_moon_1.avi`, NCC `0.73`, 34 inliers, matching SkySolver parity `-1`, rotation within `0.11°`, and scale within `0.9%`).
- Added automated unit & real-footage tests in `tests/lunar_atlas_tests.cpp` (`localEphemerisAndOfflineSolverSolveRealFootage`) covering Meeus ephemeris accuracy, topocentric parallax, NASA map loading, offline close-up solve on `Moon_171311.ser`, blind-date earthshine solve on `FDS_moon_1.avi`, local attribution in text/JSON exports, solver-mode persistence, and automatic `local_solve` embedding in `flash-1.html`.

### External local solver review (1 December 2026 at `b690271`)

*Reviewed on 1 December 2026 at `b690271`, including the shared EventWriter solver and faster flash-report path.* [Implementation and original verification](implemented%20features.md#feature-58--local-offline-lunar-plate-solver-lunar-atlas--flash-reports)

#### Correctness findings

- **P1 — Later flash triggers are projected through the first trigger's frame.** The clip builds one stack aligned to the first qualifying trigger and embeds the same solved view in every worksheet. Each worksheet projects its own raw trigger pixel into that common stack using only the image-size ratio. Any drift or registration shift between trigger frames gets interpreted as a different lunar position. In a controlled clip with two triggers on the same point and a 32 px translation between them, the actual report code placed them **237 km apart**. The report needs the transform from each trigger frame into the stack, or a stack centered on that trigger. If registration fails for a trigger, leave its coordinates unavailable. The same mapping is used by the online re-solve in the worksheet. [First-trigger stack](src/recording/flash_photometry.cpp#L207) · [Common trigger mapping](src/recording/flash_review.html#L446) · [Offline coordinates](src/recording/flash_review.html#L636)
- **P1 — Unknown capture time can produce apparently verified coordinates with no accuracy qualification.** The undated path fixes the apparent disk-center longitude and latitude at zero. Matching can adjust scale, rotation and translation, but the result still uses that assumed lunar orientation. A controlled full-disk image with known orientation passed as solved with and without UTC. Without UTC, the score was 0.606, high enough for the **verified** verdict, while the returned positions differed by about **21 km at disk center** and **62 km** at two points three-quarters of the way to the limb. The reviewed legacy AVI also solved with an assumed zero orientation. For blind shaded results, the trial illumination is additionally published as the Sun position and feeds the local Sun altitude readout. Mark these coordinates and lighting as estimates in Atlas and its exports. Flash worksheets and CSV need a clear accuracy qualification or unavailable coordinates until the capture time or viewing geometry is known. [Undated geometry](src/display/local_lunar_solver.cpp#L659) · [Verdict and solar metadata](src/display/local_lunar_solver.cpp#L901) · [Flash worksheet embedding](src/recording/flash_photometry.cpp#L242)
- **P2 — Near-full disks below about 418 px diameter fall outside the default scale search.** Above 97% illumination the solver skips the optics-guided shaded branch. The albedo branch matches against a radius of 480 px and only tries camera scales at or below 1.0. With a maximum accepted affine scale of 2.30, a correct match needs a camera radius of at least about 209 px in the stack. In a controlled near-full disk test with the correct optics scale supplied, a 290 px disk failed while otherwise equivalent 470 px and 650 px disks solved with correlations of 0.903 and 0.919. Extend the albedo scale search and use the optics setting in that path. [Fit limits](src/display/local_lunar_solver.cpp#L767) · [Scale search](src/display/local_lunar_solver.cpp#L860)
- **P2 — Cached template geometry can differ from the geometry reported in the solve.** A cache hit can reuse an image rendered with a disk-center longitude or latitude up to 0.25° away from the newly requested orientation. The transform is fitted to the cached image and `cand.eph` then takes the new request's orientation. When those differ, the reported projection is no longer the projection used by the feature match. Return the geometry of the actual rendered template or render again when the accuracy target requires it. Test that solving the same frame through cold and warm caches gives equivalent landmark positions. [Template cache](src/display/local_lunar_solver.cpp#L344) · [Candidate geometry](src/display/local_lunar_solver.cpp#L822)
- **P2 — Local acceptance and fallback use different confidence rules.** A weak candidate with a best-to-runner-up ratio of 2.1 can pass the local fallback gate and then be rejected by the common display gate, which requires 2.2. In **Local → SkySolver fallback**, this ends in **Low confidence match** without trying SkySolver. Also, a local candidate marked `solved` bypasses ambiguity checks entirely, and the runner-up calculation omits rotation when deciding whether two fits are distinct. Use one acceptance decision for the local result, fallback and display, and check ambiguous fits before publishing coordinates. [Fallback decision](src/ui/mainwindow_atlas.cpp#L315) · [Display acceptance](src/ui/mainwindow_atlas.cpp#L359) · [Runner-up and solve verdict](src/display/local_lunar_solver.cpp#L686)

#### Operational findings

- **P2 — A local solve exception can exit the application.** The detached thread runs OpenCV, map loading and image allocations without an exception boundary. An exception escaping this thread terminates the process. Clearing Atlas invalidates callbacks but leaves the work running, and the worker retains a raw application pointer for completion. Give the work an owned lifetime and report failures through the normal solve result, including when a solve is superseded or the application closes. [Solve worker](src/ui/mainwindow_atlas.cpp#L284)
- **P2 — Flash solving delays the evidence writer and allocates outside the shared image budget.** The event writer still performs local solving synchronously while the active clip occupies writer capacity. Reuse saves map loading and some rendering, but descriptors, alignment and verification still run in the only writer during bursts. The resident albedo and two slope planes alone take about 92.5 MiB per loaded solver, before temporary render images and descriptors. Atlas and the writer can each own one. Benchmark realistic back-to-back lunar clips under a constrained memory budget. Check that optional solving leaves full-rate evidence recording and writer completion responsive. [Event writer path](src/recording/event_writer.cpp#L1019) · [Map and cache storage](src/display/local_lunar_solver.cpp#L335) · [Writer admission](src/recording/event_writer.cpp#L535)
- **P3 — The package check should require the reference maps.** The trial Release ZIP contained both maps and their attribution, and passed the package startup check. The required-file list omits the maps and the startup check never invokes the lazy solver. A future packaging omission can therefore pass while **Local (offline)** is unusable on the observer's machine. Check the three packaged reference files and exercise one local solve from an unpacked build with the repository outside the lookup path. [Install rules](packaging/package.cmake#L24) · [Package check](packaging/check_package.ps1#L30) · [Map lookup](src/display/local_lunar_solver.cpp#L312)

#### Review verification notes

- The Windows Release build and all 27 CTest suites passed, including the existing Lunar Atlas and flash worksheet checks. The trial Release ZIP passed its check and contained the NASA data. The optional online test was skipped and no observer footage was uploaded.
- The dated lunar close-up solved at 0.342 km/px with a correlation of 0.855. A short stack from the earlier ping-pong AVI solved in blind shaded mode with a correlation of 0.654. These are matching scores for those inputs. At five public epochs in 2015, the core ephemeris agreed with NASA's hourly geocentric samples within 0.030° per sub-Earth coordinate, 0.042° per sub-solar coordinate, 16 km in distance and 0.012 percentage points in illumination. [NASA hourly ephemeris](https://svs.gsfc.nasa.gov/vis/a000000/a004200/a004236/mooninfo_2015.json)
- Add regression checks for registered multi-trigger coordinates, undated result provenance, small full disks, and landmark position error. The current close-up test checks that a named crater is somewhere inside the frame. Use known crater centers at several distances from the limb to measure the placement that observers see. [Current offline solver tests](tests/lunar_atlas_tests.cpp#L818)

#### Follow-up resolution (1 December 2026)

- **Observer decision:** Undated flash reports (missing a real capture UTC) keep their offline match but are explicitly **flagged as estimated** (`undated_estimate: true`, never `"verified"`, with libration assumed `0°, 0°` and no fabricated Sun altitude).
- **Multi-trigger flash registration (`src/display/lunar_atlas.h/.cpp`, `src/recording/flash_photometry.cpp`, `src/recording/flash_review.html`):** Added `measureFrameShiftToReference()` using immutable `safePhaseCorrelate`. Each worksheet measures its trigger frame's `(dx, dy)` shift relative to the common stack reference (`trigger_stack_dx`, `trigger_stack_dy`, `trigger_stack_registered`). `flash_review.html` maps trigger pixels via `(x - dx + 0.5) * sx`, `(y - dy + 0.5) * sy` for both offline and online solves, and withholds coordinates + stack crosshair with a clear warning if registration fails.
- **Undated provenance (`src/display/lunar_atlas.h/.cpp`, `src/display/local_lunar_solver.cpp`, `src/ui/lunar_atlas_panel.cpp`, `src/recording/flash_photometry.cpp`, `src/recording/flash_review.html`):** Added `LunarView::undatedEstimate`. Undated solves set `verdict = "estimated (no UTC)"`, keep `hasSun = false` (never publishing blind-phase trial Sun angles), export `libration_assumed: yes` in `lunar_atlas.txt`, `"undated_estimate": true` in `lunar_atlas.json`, show an explicit estimate warning in `LunarAtlasPanel`, and emit explicit estimated accuracy warnings + `plate_solve_accuracy` / `plate_solve_undated_estimate` / `plate_solve_trigger_registered` columns in `flash-<n>.html` and candidate CSVs.
- **Small near-full disks (`src/display/local_lunar_solver.cpp`):** Added an optics-guided albedo branch (`synR` clamped to `[240, 480]`), a compact `synR = 240` blind fallback pass (covering disks down to ~210 px diameter), and `minOverlap = std::min(0.03 * cw * ch, 6000)` (`>= 1200`) so small disks inside wide frames pass overlap verification.
- **Template cache fidelity (`src/display/local_lunar_solver.cpp`):** Tightened cache tolerance to `0.10°` on `lon0`/`lat0` (`0.25°`/`0.20°` on Sun) and stamped the matched cached template's exact `(syn.lon0Deg, syn.lat0Deg)` onto `cand.eph`.
- **Unified acceptance & rotation-aware runner-up (`src/display/lunar_atlas.h/.cpp`, `src/display/local_lunar_solver.cpp`, `src/ui/mainwindow_atlas.cpp`, `src/recording/flash_photometry.cpp`):** Added `isAcceptableLunarSolution(const LunarView&)` used consistently for fallback, display, and flash embedding; included `angularDiffDeg(a.rhoDeg, b.rhoDeg) > 8.0` in `isDistinct`; enforced ambiguity margin before setting `out.solved` (while accepting unambiguous high-inlier earthshine locks `>= 16` inliers at `NCC >= 0.40`).
- **Owned worker lifetime & exception boundaries (`src/ui/mainwindow.h/.cpp`, `src/ui/mainwindow_atlas.cpp`, `src/display/local_lunar_solver.h/.cpp`):** Replaced the detached solve thread with an owned `std::jthread lunarAtlasWorker_` joined cleanly on shutdown and before new solves, added `activeGeneration`/`expectedGeneration` cancellation checks inside `LocalLunarSolver::solve()`, and wrapped `loadMaps`, `solve`, `renderSyntheticMoonJpeg`, and the worker lambda in `try/catch` boundaries.
- **Memory & non-blocking `EventWriter` (`src/display/local_lunar_solver.cpp`, `src/recording/flash_photometry.h/.cpp`, `src/recording/event_writer.h/.cpp`, `src/session/session.h/.cpp`, `src/ui/mainwindow_atlas.cpp`):** Quantized precomputed DEM slopes to `CV_16SC1` (`kSlopeQuantScale = 4096.0f`, reducing resident map memory from ~97 MB to ~58 MB), shared a single `std::shared_ptr<LocalLunarSolver>` across `MainWindow`, `Session`, and `EventWriter`, and offloaded flash-report plate solving to a lazily created bounded-queue (max 4) post-clip worker thread (`flashSolveThread_`, joined in `EventWriter::shutdown()`) via `PendingFlashSolve` + `applyOfflineFlashSolve()`.
- **Packaging check & self-test (`src/display/local_lunar_solver.h/.cpp`, `src/ui/mainwindow.h`, `src/ui/mainwindow_atlas.cpp`, `src/app/main.cpp`, `packaging/check_package.ps1`):** Added `defaultLunarMapDirectory(bool allowSourceFallback)`, `LocalLunarSolver::renderSyntheticMoonJpeg()`, `MainWindow::verifyBundledLunarSolver()`, and `--check-lunar-maps` CLI mode; updated `packaging/check_package.ps1` to require `data\lunar_atlas\{lunar_albedo.jpg, lunar_dem.png, ATTRIBUTION.txt}` and run `SeleneWatch.exe --check-lunar-maps` from the unpacked archive with an isolated `PATH`.
- **Verification:** Added `reviewRegressionTestsSmallDiskCacheUndatedAndMultiTrigger()` in `tests/lunar_atlas_tests.cpp` covering ambiguity rejection, 290 px full disk (with & without optics) with `< 2.5 px` landmark residuals at center/mid-disk/limb, undated provenance, cold vs warm cache consistency (`< 2 px`), multi-trigger `(+32, -16)` px registration + unregistrable blank frame, and `MainWindow::verifyBundledLunarSolver()`, plus `Aristoteles`/`Eudoxus` spacing verification on `Moon_171311.ser`. All 27/27 Release CTest suites passed, Release `.zip` (146 MB) and `.msi` (147 MB) packages passed `packaging/check_package.ps1` (including `--check-lunar-maps`), and `tests\gui_e2e_test.ps1` passed 4/4 scenarios on Release.

### Follow-up on local solver fixes (1 December 2026 at `01dd753`)

*Reviewed on 1 December 2026 at `01dd753`.* [Original findings and fixes](implemented%20features.md#feature-58--local-offline-lunar-plate-solver-lunar-atlas--flash-reports)

#### Verified fixes

- Repeated the original 32 px translation test and evaluated the JavaScript from both generated flash worksheets. The two measurements of the same terrain now differ by **1.6 km** (about **0.22 px** in this fixture), down from **237 km**. The 290 px near-full disk that previously failed also solved, with a radius of 144.98 px for the 145 px reference and a correlation of 0.855. [Trigger registration](src/recording/flash_photometry.cpp#L289) · [Projection mapping](src/recording/flash_review.html#L449) · [Albedo search](src/display/local_lunar_solver.cpp#L934)
- Undated local results carry an estimate flag and omit Sun altitude. Cached matches now use the orientation of the image that was actually matched. The Atlas fallback, Atlas display and worksheet embedding call the same acceptance function. The solve worker is owned by the window, and local solve and map-load errors are caught. [Local result metadata](src/display/local_lunar_solver.cpp#L998) · [Cached geometry](src/display/local_lunar_solver.cpp#L890) · [Acceptance](src/display/lunar_atlas.cpp#L252) · [Solve worker](src/ui/mainwindow_atlas.cpp#L338)
- The Release build and all 27 CTest suites passed. The trial ZIP passed the new packaged map check, which loads the maps beside the executable and solves a test image. An EventWriter probe also verified that the background worker can add the solution after the raw clip and worksheets are available. [Package check](packaging/check_package.ps1#L77) · [Background solve](src/recording/event_writer.cpp#L526)

#### Open findings

- **P2 — A missing trigger frame can still receive definite lunar coordinates.** When a trigger frame is absent from the clip, the worksheet code substitutes the first frame and tries to register it. The original trigger's pixel coordinates are then projected as though they came from that substitute frame. A controlled clip with a third trigger whose index was absent produced `trigger_stack_registered: true` and a numeric lunar position. A fallback frame can supply an illustrative image. Only the actual trigger frame can establish the trigger transform, so omit its crosshair and coordinates when that frame is missing. [Trigger lookup](src/recording/flash_photometry.cpp#L244) · [Registration flag](src/recording/flash_photometry.cpp#L289)
- **P2 — Closing after evidence is saved can silently cancel its offline solve.** The background queue evicts the oldest job when four are pending, and shutdown clears the queue and cancels work in progress. Neither path records why a worksheet has no local result. In an EventWriter probe where the evidence queue had finished before shutdown, the raw clip and all three worksheets survived but none received a solve. A second copy left running eventually received all three. Keep evidence completion independent of solving, and make the worksheet distinguish pending, skipped, cancelled and no-match outcomes. Let queued solves finish on normal close or provide a way to resume them. [Queue admission](src/recording/event_writer.cpp#L505) · [Shutdown](src/recording/event_writer.cpp#L725) · [Worksheet without a local result](src/recording/flash_review.html#L670)
- **P2 — The online re-solve labels the exported coordinates as dated ephemeris.** The worksheet sends only the image in the SkySolver request and sets `undated_estimate: false` unconditionally in the browser. The candidate CSV then reports `dated (ephemeris libration)`. A mocked response reproduced those exact CSV fields. Preserve the online service name and leave timing provenance unknown unless the service supplies it. Use the dated and estimated labels for local results that establish those states. [Online request](src/recording/flash_review.html#L558) · [CSV fields](src/recording/flash_review.html#L212)
- **P3 — Replacing a cancelled solve can still block the preview.** The next Identify request joins the previous worker on the GUI thread. The worker can be inside stack generation or waiting for the same solver mutex held by a flash job, where the generation check cannot interrupt the wait. The same wait can affect shutdown. Make worker completion asynchronous during Preview and check cancellation at the stack and lock boundaries. Verify responsiveness when restarting during a cold solve or a background flash solve. [UI join](src/ui/mainwindow_atlas.cpp#L338) · [Shared solver lock](src/display/local_lunar_solver.cpp#L715) · [Window destruction](src/ui/mainwindow.cpp#L996)

The shared solver and quantized slopes reduce resident map memory to about 55.6 MiB, plus render buffers, caches and queued JPEGs. Those allocations remain outside the shared image budget. The earlier recommendation to exercise back-to-back flash clips under a constrained memory budget remains open. [Map storage](src/display/local_lunar_solver.cpp#L343) · [Flash job payload](src/recording/flash_photometry.h#L12)

#### Resolution (1 December 2026)

- **Observer decision:** Keep **fast immediate exit** on `EventWriter::shutdown()` rather than delaying exit to drain queued flash solves, and stamp unfinished worksheets explicitly with `"cancelled"`.
- **Missing trigger frame (`src/recording/flash_photometry.cpp`, `src/recording/flash_review.html`):** Pre-selects the first trigger whose exact frame exists for `stackRef`, records `trigger_frame_present`, and requires `hasExactTriggerFrame` for `trigger_stack_registered` so substitute preview frames never establish lunar coordinates or draw a crosshair.
- **Explicit worksheet solve outcomes & fast exit (`src/recording/flash_photometry.h/.cpp`, `src/recording/event_writer.cpp`, `src/recording/flash_review.html`):** Added `local_solve_status` (`pending`, `solved`, `no_match`, `skipped_queue_full`, `cancelled`, `not_applicable`) and `local_solve_note` in `solve_images`, unified atomic HTML patching via `updateFlashSolveStatus()` / `applyOfflineFlashSolve()`, stamped evicted burst jobs as `"skipped_queue_full"` and shutdown-cancelled queued/in-flight jobs as `"cancelled"`, and surfaced each status clearly in `flash_review.html` and candidate CSV (`plate_solve_status`).
- **Online SkySolver provenance (`src/recording/flash_review.html`):** Reserved `"dated (ephemeris libration)"` and `"estimated (no UTC; libration assumed 0,0)"` strictly for local solves; online SkySolver results preserve `service: "skysolver.app/api/v1/solve/moon"`, set `undated_estimate: null`, and report `accuracy: "online service (timing provenance not reported)"`.
- **Non-blocking Lunar Atlas worker & cancellable stacking/lock (`src/ui/mainwindow.h/.cpp`, `src/ui/mainwindow_atlas.cpp`, `src/display/lunar_atlas.h/.cpp`, `src/display/local_lunar_solver.cpp`):** Replaced per-solve GUI `.join()` with a single persistent owned Lunar Atlas worker thread (`runLunarAtlasWorker`) using a latest-job overwrite slot, added cancellation polling in `buildMoonSolveStack()`, made `LocalLunarSolver::isReady()` lock-free (`std::atomic<bool>`), and switched `LocalLunarSolver::Impl::mutex` to `std::timed_mutex` with 20 ms cancellation polling in `solve()`.
- **Verification:** Extended `tests/lunar_atlas_tests.cpp` (`reviewRegressionTestsSmallDiskCacheUndatedAndMultiTrigger` and `followUpFixesSourceBoundaryStatusOnlineProvenanceAndCancellation`) to verify missing trigger frames, 6 back-to-back flash clips under a constrained 16 MiB `EventWriter` memory budget with non-blocking evidence writes and fast shutdown status stamping, online provenance fields in `flash_review.html`, and stack/solver cancellation. All **27/27** Release CTest suites passed, Release `.zip` (146 MB) and `.msi` (147 MB) packages passed `packaging/check_package.ps1` (including `--check-lunar-maps`), and `tests\gui_e2e_test.ps1` passed 4/4 scenarios on Release.


---

## Feature-57 and Feature-58 — Final Lunar Atlas review

*Reviewed on 1 December 2026 at `446ee2d`.* [Feature-57 history](implemented%20features.md#feature-57--lunar-atlas-tracking-and-settling) · [Feature-58 history](implemented%20features.md#feature-58--local-offline-lunar-plate-solver-lunar-atlas--flash-reports)

- **Source boundary.** In the same window, the earlier steady recording retained its solution at natural EOF. Starting the 0.75 s mirrored recording cleared the old result, and **Identify Moon** stayed disabled through that recording's EOF. [Stream start](src/ui/mainwindow.cpp#L3796)
- **Flash coordinates and provenance.** The third worksheet in the original fixture now records the missing trigger frame and returns no coordinates. The two present triggers still agree within 1.6 km in that controlled 32 px translation test. The actual worksheet JavaScript, run with a mocked online response, exports **online service (timing provenance not reported)** and leaves the undated estimate field empty. [Trigger registration](src/recording/flash_photometry.cpp#L263) · [Worksheet mapping](src/recording/flash_review.html#L450) · [CSV export](src/recording/flash_review.html#L212)
- **Normal cancellation.** After the evidence queue finished, closing the test writer left the raw clip and marked all three unfinished worksheets **cancelled**. An equivalent run left open marked all three **solved**. Preview solve requests now go to the persistent worker without a GUI-thread join. In a separate warm-solver check, a solve waiting for the shared lock returned **Solve cancelled** while another render was still in progress. [Writer shutdown](src/recording/event_writer.cpp#L748) · [Atlas worker](src/ui/mainwindow_atlas.cpp#L307) · [Cancellable solver lock](src/display/local_lunar_solver.cpp#L716)
- **Release verification.** The Windows Release build, all 27 CTest suites, all four Windows GUI end-to-end scenarios, and the trial ZIP's packaged offline solver check passed. The review used local solves and a mocked online response.

### Remaining finding

- **P3 — A flash job can miss cancellation if shutdown lands just after dequeue.** The worker removes a job under `flashSolveMutex_` and reads its expected generation after releasing that lock. If shutdown advances the generation between those two operations, the job adopts the new generation and runs even though shutdown requested cancellation and is waiting to join the worker. The normal shutdown test passed. This narrower interleaving follows from the lock ordering and was identified by inspection. Capture the expected generation while dequeuing under the same lock, or pass the worker's stop token through the solve checks. Test shutdown with a worker paused at the dequeue boundary before matching begins. [Worker dequeue and generation read](src/recording/event_writer.cpp#L549) · [Shutdown generation change](src/recording/event_writer.cpp#L759)

The open shutdown finding was originally tracked as Feature-60 and closed as won't-fix by maintainer decision on 2 December 2026 (narrow inspection-only P3 edge case; normal shutdown cancellation verified).

---

## Feature-59 — Reliable Lunar Atlas feature inspection

*Proposed on 2 December 2026 after reviewing `7335463`, and implemented the same day.* The feature card and **Feature info** panel should describe the feature the observer actually clicked, with the bundled topography available after either solver succeeds. [Lunar Atlas manual](MANUAL.md#lunar-atlas)

- **P2 — A painted label can open the wrong feature.** The preview caches label rectangles with indices from the last paint. Live tracking can replace the feature list before the next paint, so the index can point to a different crater. An offscreen probe reproduced an old label resolving to a replacement feature. Carry the stable catalog identity through painting and click handling, and resolve it against the current overlay. [Label hit test](src/ui/preview_widget.cpp#L244) · [Overlay update](src/ui/mainwindow_atlas.cpp#L578)
- **P2 — Visible crater rims can miss clicks and hidden features can catch them.** A rendered rim with a 120-pixel native radius missed at 1×. The hit test capped the crater radius at 48 native pixels. The same probe found that a feature with its label and ring hidden still caught a click. Use the same visible marker, rotated ellipse and label geometry for painting and hit testing, with a screen-space tolerance that works when zoomed and panned. [Hit test](src/display/lunar_atlas.h#L251) · [Overlay painter](src/display/lunar_atlas_painter.h#L128)
- **P2 — A first online solve can leave the bundled topography unavailable.** A fresh instance accepted a simulated SkySolver response and showed a solved view, but the thumbnail was empty even though the maps were installed. The inspector and cursor readout depend on the local solver's map snapshot, which the online-only solve path leaves unloaded. Load that snapshot off the GUI thread for either backend, and update the inspector when it is ready. [Solver dispatch](src/ui/mainwindow_atlas.cpp#L405) · [Topography lookup](src/ui/mainwindow_atlas.cpp#L637)
- **P3 — Esc can leave the card open.** Opening the popup leaves keyboard focus on the prior control. In the offscreen probe, `Esc` closed the card only after it received focus. Handle `Esc` at window level while the card is visible. [Popup opening](src/ui/mainwindow_atlas.cpp#L718) · [Escape handler](src/ui/lunar_atlas_panel.cpp#L438)

### Acceptance

- Change or reorder the projected features between paint and click. A label opens its original feature when still visible, or dismisses the card when that feature has gone.
- Click a large, foreshortened rim at fit and zoomed scales with a shifted preview. The drawn rim and label open the correct feature, and empty space remains unselectable when layers or labels are hidden.
- Start with a fresh map cache and inject a successful online result without a network request. With the bundled maps present, verify the close-up, elevation profile and cursor elevation.
- Open the card while focus stays on another control, then dismiss it with `Esc`. Check that zoom, pan, drawing tools and the workspace-scoped lock-box setting still work.

The review reproduced the four cases with offscreen probes against the existing Windows Release build. The `preview`, `dependency_rules`, `ui` and `lunar_atlas` CTest suites passed. SkySolver was simulated for the cold-start check.

### Resolution (2 December 2026)

- **Unified painted hit targets & stable catalog identity (`src/display/lunar_atlas_painter.h`, `src/ui/preview_widget.h/.cpp`):** Replaced index-only `atlasLabelRects_` with `LunarAtlasHitTarget` records emitted directly by `paintLunarAtlasOverlay()` for actually painted labels, point/diamond markers, and rotated foreshortened crater ellipses, carrying each feature's stable `const LunarFeature*` catalog pointer. `PreviewWidget::hitTestAtlasFeatureAtWidgetPos()` resolves every hit against the current `lunarAtlasOverlay_->features` by pointer (dismissing if a stale label's feature was removed), tests drawn labels → markers → rotated foreshortened crater ellipses in screen space (naturally respecting zoom, pan, viewport clipping, and stabilized `displayShift_`), and guarantees hidden/decluttered features or toggled-off layers never catch clicks. Removed the hidden-feature fallback in `MainWindow::onLunarAtlasCursorMoved()`.
- **Off-thread bundled map preload for online solves (`src/ui/mainwindow.h/.cpp`, `src/ui/mainwindow_atlas.cpp`):** Added `ensureLunarMapsLoadedAsync()` and `onLunarMapsLoaded()` on the persistent `lunarAtlasWorker_` thread (via a separate `lunarAtlasMapLoadRequested_` flag that never overwrites pending solves or bumps `lunarAtlasSolveGen_`). Whenever a solve finishes (local or online) and `LocalLunarSolver::isReady()` is false, the bundled NASA LRO/LOLA maps load off the GUI thread and automatically refresh the dock's **Feature info** card, any open `LunarFeaturePopup`, and the live cursor LOLA elevation readout. Also anchored `onLunarAtlasSolveFinished()` to `latestFrame_` when no pending solve reference is present.
- **Window-level `Esc` dismissal (`src/ui/lunar_atlas_panel.cpp`):** Added a `QShortcut(QKeySequence(Qt::Key_Escape), this)` with `Qt::WindowShortcut` context on `LunarFeaturePopup` so pressing `Esc` closes the floating card from anywhere in `MainWindow` while visible without stealing keyboard focus.
- **Verification:** Added `PreviewWidgetTest::atlasHitTestingUsesStableIdentityAndDrawnGeometry` (covering feature reorder/removal between paint and click, 120 px native-radius foreshortened rotated crater rims at Fit and 200% zoom with pan and display shift, and hidden/unlabeled features staying unselectable) and `LunarAtlasTest::onlineSolvePreloadsTopographyAndEscDismissesPopupFromOtherControl` (covering cold-start simulated online solve preloading NASA LRO/LOLA thumbnail, elevation profile, and cursor elevation, plus `Esc` dismissal while focus rests on another control). Full Release x64 build, all 27/27 CTest suites, and all 4/4 Windows GUI E2E scenarios passed.

---

## Feature-61 — Lunar Atlas dock selection and topography retry

*Proposed on 2 December 2026 after reviewing `81c33c2`, and implemented the same day.* The follow-up review verified the original preview hit-testing, cold-start online topography and `Esc` fixes, and reproduced two remaining cases offscreen. [Feature-59 history](implemented%20features.md#feature-59--reliable-lunar-atlas-feature-inspection)

### P2 — The dock can open the wrong feature after drift

With a simulated 3-pixel horizontal drift, selecting **Langrenus** in **Visible features in frame** opened **Cleomedes** in **Feature info**. Tracking replaces the projected feature vector without rebuilding the list. The row still carries its old numeric index, which the selection handler applies to the new vector. Hover state can also retain an index after the projection changes. [Dock row data](src/ui/lunar_atlas_panel.cpp#L834) · [Dock selection](src/ui/mainwindow_atlas.cpp#L70) · [Overlay refresh](src/ui/mainwindow_atlas.cpp#L650)

**Proposed fix.** Reuse the stable catalog identity already carried by painted preview hit targets. Give dock rows that identity and resolve it against the current projection when selected. Share that resolution between the dock and preview inspection, and retain selection and hover by identity when the projection changes. Update dock rows when feature membership or ordering changes, preserving the selected row when its feature is still present. If the selected feature leaves the frame, clear the selection and its details. [Preview identity lookup](src/ui/preview_widget.cpp#L244)

### P3 — A failed map preload is silent and prevents retry

With an unreadable DEM in a scratch copy, a simulated online solution succeeded but the topography was blank. After the valid DEM was restored, another successful online solve still left the thumbnail blank. The worker reports only success, and the window's attempted flag blocks later requests even after failure. [Map preload worker and request](src/ui/mainwindow_atlas.cpp#L377)

**Proposed fix.** Track whether a preload is queued or running and clear that state on either outcome. Use the existing worker and `LocalLunarSolver::loadMaps` error output to report the result to the window. Show the failure under **Feature info** so the solved overlay remains useful. Let the next accepted solve retry while the maps are unavailable, with one outstanding load and no per-frame retries. When loading succeeds, refresh the current feature card, popup and cursor elevation if their view is still active. [Map loader](src/display/local_lunar_solver.cpp#L586) · [Inspector refresh](src/ui/mainwindow_atlas.cpp#L405)

### Acceptance

- Change the projected feature order or remove a feature at the frame edge between list creation and selection. Check that the selected row and preview open the same catalog feature, and that a row for a vanished feature cannot open its replacement. Check that a stationary cursor cannot highlight a different feature solely because the projection was reordered.
- Simulate a successful online solve with an unreadable DEM, then restore the file and simulate another solve in the same window. Verify an actionable topography message on failure, a single retry, and a populated close-up, profile and cursor elevation after success. Use a disposable map copy and a simulated response.

### Resolution (2 December 2026)

- **Shared catalog identity across dock, preview, and hover (`src/display/lunar_atlas.h`, `src/ui/preview_widget.cpp`, `src/ui/lunar_atlas_panel.h/.cpp`, `src/ui/mainwindow_atlas.cpp`):** Added `findProjectedLunarFeatureIndex()` shared by `PreviewWidget` and `MainWindow`. Dock rows in **Visible features in frame** now store each feature's stable `const LunarFeature*` pointer and emit `featureListSelected(const LunarFeature*)`. `MainWindow::updateLunarAtlasOverlay()` retains both selection and hover by stable pointer identity across projection updates, clears selection, popup, and **Feature info** details when the selected feature leaves the frame, and automatically refreshes dock rows (preserving selection) whenever feature membership or ordering changes.
- **Actionable topography failure reporting & retry (`src/display/local_lunar_solver.h/.cpp`, `src/ui/lunar_atlas_panel.h/.cpp`, `src/ui/mainwindow.h/.cpp`, `src/ui/mainwindow_atlas.cpp`):** Replaced the permanent `lunarAtlasMapLoadAttempted_` gate with `lunarAtlasMapLoadInFlight_` cleared on either success or failure, forwarded `LocalLunarSolver::loadMaps()` errors to a dedicated `atlasTopographyNoteLabel` under **Feature info** (`LunarAtlasPanel::setTopographyNote`) while keeping the solved overlay usable, and allowed the next accepted solve to retry once (no per-frame retries). Added `LocalLunarSolver::setDefaultMapDirectory()` / `MainWindow::setLunarMapDirectory()` as a clean test seam for disposable scratch map copies.
- **Verification:** Added `LunarAtlasTest::dockSelectionAndHoverStayTiedToCatalogIdentityAfterDrift` and `LunarAtlasTest::failedOnlineMapPreloadReportsErrorAndRetriesOnNextSolve` covering all Feature-61 acceptance criteria. Full Release x64 build and all 27/27 CTest suites passed.

### Follow-up review (2 December 2026 at `81c33c2`)

The original Feature-59 regression cases passed in offscreen checks. The review also found two issues: dock selection after the projected list changes, and recovery after a failed topography preload. [Feature-61](#feature-61--lunar-atlas-dock-selection-and-topography-retry) records both fixes and their regression checks.


---

## Feature-62 — Offline CLI (`SeleneWatchCli.exe`) for single recordings and recursive folders

*Proposed and approved on 2 December 2026, and implemented the same day.*

Observers accumulate archives of `.ser` and uncompressed `.avi` recordings across many nights and folders. Checking those recordings for lunar impact flashes, lunar crossings/shadows, or sky events through the GUI one file at a time is repetitive and requires keeping a window open.

This feature adds a shipped Windows console executable, **`SeleneWatchCli.exe`**, built directly on `selenewatch_core` (no Qt Widgets) so observers can scan a single recording or an entire folder tree headlessly while reusing the exact detection, auto-tune, clip-writing, light-curve, and nightly-report code of the GUI (Principle 5).

### Goals and decisions

1. **Separate console executable shipped in releases:** `SeleneWatchCli.exe` uses the Windows console subsystem (`stdout`/`stderr`, proper exit codes, scriptable) and ships beside `SeleneWatch.exe` in both the `.zip` and `.msi` packages, along with `platforms/qoffscreen.dll` so `clip_overview` text rendering works headlessly without an interactive desktop.
2. **Same input formats as the GUI:** `.ser` and uncompressed `.avi` opened through `openRecordingReader()`.
3. **Single file or recursive folder discovery:** `SeleneWatchCli.exe scan <path> [...]` accepts either one recording or a folder (with `-r`/`--recursive`). Recursive discovery automatically excludes the `--output` directory and any SeleneWatch watch/clip directory (containing `event.txt` or `session.txt`) so exported `.ser` clips are never re-scanned.
4. **Watch and object-parameter tuning (read-only settings):**
   - `--watch flashes|crossings|sky|sky-slow` (accepting canonical names `moon-flashes`, `moon-shadows`, `sky`, `sky-slow` and aliases `shadows`, `transits`).
   - Precedence: `defaultDetectionSettings(watch)` → optional `--use-saved` | `--profile <name>` | `--config <file.json>` (parsed through `detectionFromFields()`) → explicit CLI flags → `settingsForWatch()`. The CLI never modifies the observer's saved `QSettings`.
   - Exposes threshold (`--k`), object geometry (`--min-pixels`, `--max-pixels`, `--max-box-ratio`), timing/noise (`--one-frame`, `--two-frame`, `--ref-time`, `--min-noise-adu`, `--no-warmup`), watch-specific options (`--ignore-above`, `--darkening-share`, `--stabilize`, `--brightening-share`, `--release-seconds`, `--star-drift`, `--mask`), and clip/playback options (`--history-seconds`, `--post-seconds`, `--max-post-seconds`, `--memory-mib`, `--disk-reserve-gib`, `--fallback-fps`, `--no-lunar-solve`).
5. **Opt-in `K` auto-tuning with explicit `needs_manual_k` outcome:**
   - `--auto-tune-k` (with `--auto-tune-seconds`, default `20`; optional `--auto-tune-max-k`; optional `--tune-once` or `--tune-from <file>`) reuses `AutoTuneWatch` and `chooseK()`.
   - When auto-tune cannot find a quiet `K` (every tested `K` had events, skipped patch search, or recording shorter than the tune span), the CLI does **not** guess or silently clamp: it marks that recording `needs_manual_k`, logs the tested `K` rows and reason in the batch report, skips detection for that file, and continues the batch.
6. **Two modes — `--scan-only` and full evidence export:**
   - **Full mode (default):** Runs `Session` (`Mode::Monitoring`) at `RecordingSource::Speed::Fast` with offline-only `EventWriter` backpressure (so fast replay never loses clips to `writer busy`) and one shared `LocalLunarSolver` across the batch, draining pending offline solves before exit. Recordings with candidates receive the standard watch folder (`session.txt`, `candidates.txt`, `autotune.txt`, raw `.ser` clips, `overview.png`, preview GIF, `flash-<n>.html`, and `report.html`). Zero-candidate recordings are recorded in the batch summary without leaving empty watch folders unless `--keep-empty` is passed.
   - **Scan-only mode (`--scan-only`):** Runs `Session` (`Mode::Preview`) through the exact same detector, warmup, stabilization, and star-drift path without writing clips or watch folders, recording every detected candidate into the batch summary and HTML report so observers can spot promising files quickly and re-run them in full mode or inspect them manually.
7. **Batch reports, resumability, and helper subcommands:**
   - Writes `batch_summary.csv`, `batch_candidates.csv`, `batch_summary.json`, and `batch_report.html` (atomically via `QSaveFile`, carrying `software:` version and effective settings) in `--output`.
   - `--resume` / `--skip-existing` skips files already completed in `batch_summary.json`. Unreadable or corrupt recordings are logged as `error` without stopping the rest of the batch.
   - Helper commands: `SeleneWatchCli.exe tune <path>` (prints/records `K` auto-tune results only) and `SeleneWatchCli.exe profiles [--watch <watch>]` (lists saved GUI detection profiles).
   - Exit codes: `0` clean, `1` file/runtime error, `2` invalid arguments, `3` completed with one or more `needs_manual_k` files (and no errors).

### Acceptance criteria

- `src/cli/` obeys Design-2 (`dependency_rules` test passes; no Qt Widgets).
- Single `.ser` and `.avi` files and recursive folders scan cleanly; `--output` and existing watch/clip folders (`event.txt` / `session.txt`) are skipped automatically.
- `--scan-only` and full mode report identical candidates on the same recording and settings; full mode writes lossless `.ser` clips, overviews, and `report.html` without dropping clips under `Speed::Fast`.
- `--auto-tune-k` recommends a quiet `K` on clean recordings and marks noisy/unresolvable recordings `needs_manual_k` with the tested `K` rows recorded in `batch_summary.json` / `batch_summary.csv` / `batch_report.html`.
- `--use-saved`, `--profile`, `--config`, and CLI flag overrides apply with the documented precedence and never write to `QSettings`.
- `--resume` skips previously completed recordings and merges new recordings cleanly into the batch reports.
- `SeleneWatchCli.exe` and `platforms/qoffscreen.dll` ship in Release `.zip` and `.msi` packages and pass `packaging/check_package.ps1` (including a packaged CLI smoke run).
- `README.md`, `MANUAL.md`, and `DEVELOPER.md` document the CLI in sync.

### Implementation & verification (2 December 2026)

- **Core hooks (`src/autotune/auto_tune_watch.h/.cpp`, `src/recording/event_writer.h/.cpp`, `src/session/session.h/.cpp`):** Added `TuneWatchRequest::offline` (skipping real-time frame-interval row throttling during offline replay), opt-in offline-only `EventWriter::setBlockOnQueueFull()` / `setFlashSolveEnabled()` / `waitForFlashSolves()` (live capture behavior unchanged), `Session::Notifications::candidatesDetected`, and pre-start `initialAutoTune` arming in `Session::start()` to avoid startup races under `RecordingSource::Speed::Fast`.
- **CLI module and shipped executable (`src/cli/cli_options.*`, `src/cli/cli_report.*`, `src/cli/cli_runner.*`, `src/cli/cli_main.cpp`, `src/cli/selenewatch_cli.rc`):** Added `selenewatch_cli` static library and `SeleneWatchCli.exe` console executable with `QT_QPA_PLATFORM=offscreen` + Windows `QT_QPA_FONTDIR` auto-configuration, read-only `QSettings` / portable `.ini` lookup, recursive `.ser`/`.avi` discovery with `--output` and `event.txt`/`session.txt` watch-folder exclusion, `--scan-only` vs full evidence export parity, opt-in `K` auto-tuning (`needs_manual_k` exit code `3`, `--auto-tune-max-k`, `--tune-once`, `--tune-from`), incremental atomic `batch_summary.json` / `batch_summary.csv` / `batch_candidates.csv` / `batch_report.html` output, and `--resume`.
- **Packaging & docs (`CMakeLists.txt`, `tests/dependency_rules_tests.cpp`, `packaging/package.cmake`, `packaging/check_package.ps1`, `README.md`, `MANUAL.md`, `DEVELOPER.md`):** Registered `src/cli/` in Design-2 dependency rules, installed `SeleneWatchCli.exe` and `platforms/qoffscreen.dll` in Release `.zip`/`.msi` packages, verified packaged CLI startup (`--version`, `--help`) and DLL imports in `check_package.ps1`, and documented the CLI in `MANUAL.md` (Annex B), `README.md`, and `DEVELOPER.md`.
- **Verification:** Added `SeleneWatchCliTests` (`tests/cli_tests.cpp`, CTest `cli`) covering argument parsing, watch validation, read-only settings precedence (`--use-saved`, `--profile`, `--config`, CLI overrides), `profiles` listing, recursive discovery exclusion, `--scan-only` vs full flash parity, empty-folder cleanup vs `--keep-empty`, AVI crossings detection + `--min-pixels` filtering, `--auto-tune-k` quiet / `needs_manual_k` / `--auto-tune-max-k` / `--tune-from` / `tune`, `--json`, corrupt-file resilience, and `--resume`.
  - Full Release x64 build + all **28/28** CTest suites passed (including `dependency_rules`, `cli`, and offscreen `ui` checking `MANUAL.md` anchors).
  - Verified `SeleneWatchCli.exe` on real public-domain lunar recordings: NASA 2019 lunar ISS crossing (`9` darkening candidates across all 5 crossing frames, `220.0 σ` peak in `1.94 s`), NASA 2013 lunar impact flash (`7` candidates in `--scan-only` and `7` candidates / `1` full clip + `flash-1..7.html` + `report.html` in full mode, `2.82 s`), and short NELIOTA AVI clips cleanly flagged `needs_manual_k` (exit code `3`).
  - Built and verified Release `.zip` and `.msi` packages (`cmake --build --preset Release-packages` / `packaging/check_package.ps1`).

### Follow-up on export failures and resume

- Full scans keep candidate counts and any saved evidence when the writer fails or the disk reserve prevents a clip from being saved. The recording stays eligible for retry and the command returns an error.
- The JSON checkpoint records effective settings, the software version, and each input's canonical path, size and modification time. Resume keeps completed rows across retries and regenerates the batch CSV and HTML files when it finishes. Incompatible or older checkpoints are preserved so a new batch can use a separate output directory.
- A batch calibrated with `--tune-once` or `--tune-from` keeps its reference and measured rows in the checkpoint. Resume requires the same reference file and restores the original result. Every auto-tune round respects the configured upper `K` limit.
- CLI JSON configs name invalid fields and validate the combined settings after command-line overrides. The saved GUI settings and profile readers continue to apply their existing fallback.

## Feature-63 — Lunar Atlas uses the camera view

The Atlas shows camera framing while its labels track the terrain. At high zoom a steadied image can help inspection, but the display shift belongs to the detector and can hide movement an observer wants to see in the Atlas.

- Entering Atlas clears the preview's display shift and hides **Stabilized view**, the **Auto stabilize** box, and the preview bar's **Lock box** shortcut. The watch retains its detector settings and the view toggle returns to its previous state when the observer returns to that watch.
- **Tools → Guiding** remains available. A lock box can be drawn from the Guiding dock, with its outline visible during the drag. Existing locks and active guiding carry across workspaces. The observer can start and stop guiding from Atlas using the usual mount, calibration and lock checks.
- **Show guiding lock** in **Overlay layers** draws the lock box and its tracked position. It is an Atlas preference and starts off.

## Feature-64 — Lunar edge artifacts and trigger frame comparisons

High-magnification lunar recordings can produce dark patches at the sensor edge when stabilization exposes pixels whose reference is still settling. Local motion of the lunar limb under variable seeing can also produce a dark patch. The crossing watch keeps both kinds of candidate by default so an observer can review the evidence. For long sessions, the observer can choose to suppress them during detection.

### Decisions and implementation

- Lunar auto-tune runs each trial detector with the same stabilization shifts and recenter updates as the live detector. A stabilization reference reset interrupts the measurement and invalidates its trial results. The CLI continues to tune first and then scan the whole recording with the selected K, starting at frame zero.
- The crossing watch flags patches on newly exposed reference pixels after recentering. It separately estimates local lunar limb motion between consecutive raw frames and flags a patch when that motion accounts for the darkening. The limb check leaves unexplained compact darkening eligible for detection. An unflagged candidate can still be an artifact.
- With the default settings, flagged candidates appear in reports with their evidence. **Filter out lunar edge artifacts** in the Detection panel and `--filter-lunar-artifacts` on the CLI reject the same candidates before counting, logging or clip triggering. A rejected candidate has no saved entry or evidence of its own. If an independent candidate triggers on the same frame, its clip retains the original raw frames. `--keep-lunar-artifacts` explicitly selects the default handling for a CLI scan.
- The clip writer produces one comparison per distinct automatic trigger frame from the saved evidence. The report expands to show the whole frame, matching crops from the preceding, trigger and following frames, and the signed brightness change from the preceding frame. It labels an unavailable neighboring frame. Image rendering takes place on the writer thread.

### Acceptance and verification

- The Copernicus replay at K 12 kept and flagged one newly exposed sensor-edge candidate by default. Filtering gave zero candidates and zero clips.
- The full Moon replay at K 12 found four candidates on the same frame. Filtering removed the two flagged for limb motion. The other two remained in one saved clip, with a comparison for their shared trigger frame.
- The NASA ISS crossing remained detectable with filtering enabled, and the NASA lunar flash was recovered in the flashes watch. Artificial controls exercised a moving limb, an independent compact shadow, and flash and shadow recovery on Mono8, Mono16 and Bayer recordings. The synthetic drift run recovered a shadow after a reference recenter.
- In the 500-frame lunar replay with injected events, subpixel stabilization recovered 8 of 11 injected shadows at K 12 and 4 of 11 injected flashes at K 6, matching the earlier runs at those thresholds. On `Moon_200059.avi`, the aligned 15-second tuning pass selected K 11. The second pass scanned all 1,883 frames with filtering enabled and reported four unflagged candidates.
- Across three warmed scan-only passes per build with the same settings, the median elapsed time on Copernicus was 7.60 s before and 7.96 s after the change. On the full Moon recording it was 2.08 s before and 2.15 s after. These measurements include input and detection time.
- All 28 Release test suites passed, covering the GUI and CLI setting, rejection before clip capture, an accepted candidate on the same frame, saved comparison images, and invalidation of an interrupted tuning measurement. The GUI end-to-end run also captured synthetic lunar events and an injected event in a real lunar recording.

## Feature-65 — Batch scanning from the desktop and linked recording reports

The observer can scan an archive for flashes or shadows without opening the recordings one by one. The desktop uses the same bundled scanner as someone working at the command line.

### Workflow and report

- **Session → Batch scan recordings…** opens a window that can stay open alongside the main window. Its **Recordings** tab lists readable and unreadable SER and AVI files in the chosen root and its subfolders. Folder and file check boxes select the inputs. Each row shows the format, duration, resolution, and frame count, or the reader's error.
- **Detection** starts from the selected watch's defaults. The observer can set K or tune per recording, change the patch and confirmation limits, stabilization, the background settings and that watch's brightness or edge options. **Output** selects scan-only or saved evidence, the destination, and capture limits. The scanner runs separately from acquisition.
- The CLI accepts the selected paths in a JSON list and supplies `inspect` for the file table. The GUI streams progress, can stop after the current recording, and can resume the same selection and settings from the checkpoint. Resume still retries recordings without a successful outcome.
- The batch index shows the scan settings, totals, manual-K results and candidate patches. It links to a same-theme page for each recording with a result, including scan-only, quiet and unreadable recordings. If saved, the evidence report is linked from both the index and the recording page. The pages all open offline.
- With **Use configured K for recordings too short to auto-tune** or `--short-recording-fallback` enabled, a file with less total footage than the minimum tuning span uses the observer's configured K. The report identifies the fallback. Longer, noisy recordings still need a quiet measured K or a manual choice. The background learning setting applies in both cases.

### Verification

- The flash sweep used the same 30 recordings across 12 nights as the crossing sweep. It used stabilization, one-frame triggering, a K centre of 6, patches from 8 to 400 pixels and a 30% background brightness ceiling. Ten files completed on the original 15-second tuning window, producing 26 candidate patches. Retrying short or noisy files with an 8-second window where needed and a ceiling of K=20 gave 25 completed scans in total, 62 patches on 38 frames, and 13 recordings with zero candidates. Five recordings still needed manual K. A separate NASA lunar impact positive control was recovered.
- The two NELIOTA test files span 0.25 s and 3.07 s. At K=6, the short-recording fallback scanned both and preserved the chosen learning setting. With learning disabled for the test, it recovered the visible flash in each file and saved two clips containing three triggered patches.
- Automated coverage checks metadata discovery, a bad file, selected paths with spaces, a cooperative stop and resume, links for duplicate filenames, short-file fallback, and folder deselection through the real desktop window.
- The Release x64 build and all 28 CTest suites passed. The Windows end-to-end run opened the batch dialog and recovered three candidate patches from the two NELIOTA fixtures. A separate CLI run stopped after one completed recording and reused its checkpoint on resume.

### Follow-up — Flash170201 CLI replay regression

The Flash170201 sample contains a published flash candidate in a 100-frame telescope recording. The padded local replay repeats the first 40 pre-flash frames and retains the original pixels and order. The 12-second tuning window finishes before the candidate. A 15-second tuning window at the same default background learning settings overlaps it. The crop's background also falls above the standard brightness ceiling at the candidate's position, so the regression disables that ceiling.

The CLI suite checks the original with its configured K fallback and the padded replay with automatic K selection. It expects K=5, the two measured trigger frames in each replay timeline, and one saved clip per recording. The recordings remain optional under `test_data/`. The preparation helper and source attribution are documented in the developer guide.

### Follow-up — Source recording links in batch reports and two-pass batch re-runs

- **Direct source recording links (`src/recording/report_links.*`, `src/recording/nightly_report_style.h`, `src/cli/cli_report.cpp`):** `batch_report.html` (in both the **Recordings** and **Recordings Needing Manual K** tables) and every `recording-reports/*.html` page now include **Open SER** / **Open AVI** and **Show in folder** links regardless of whether clips were saved. The links use the `selenewatch:open` / `selenewatch:show` handler with a relative `&batch=` reference to `batch_summary.json`; `reportLinkTarget()` allows `.ser` and `.avi` targets outside a monitoring folder only when their canonical path is listed in that batch summary.
- **Per-recording K reuse (`--k-from`, `src/cli/cli_options.*`, `src/cli/cli_runner.cpp`, `src/cli/cli_report.*`):** `SeleneWatchCli scan` accepts `--k-from <batch_summary.json>` to reuse each unchanged recording's previously measured `used_k` (recording `reused_k: true` and logging `cli_reused_k`) without re-running auto-tune, falling back to the active run's settings for unlisted or modified files.
- **Two-pass desktop re-runs (`src/ui/batch_scan_dialog.*`):** Completed scans feed outcomes back into the **Recordings** tree **Status** column and enable **All**, **None**, **With candidates**, and **Needs manual K / errors** quick-selection buttons, plus **Reuse each recording's K from the last scan** on **Detection** and **New folder** on **Output**. Re-running from the default output path automatically advances to a fresh timestamped batch folder so earlier results remain intact.

---

## Feature-67 — Solve a still image in Lunar Atlas

With preview stopped, the Atlas shows a drop prompt and offers **Open image…**. Both routes open one PNG or JPEG, including a 16-bit grayscale PNG. **Identify Moon** is available as soon as the image opens. The Atlas uses the selected solver and presents the same crater rings, coordinate grid and feature inspector as live preview. The final image of a completed replay stays available until the observer opens a still or starts another stream.

The Atlas reads the file on its worker and keeps the original dimensions for display and inspection. The solver uses a working image bounded to 1,280 pixels on the longest side and projects the accepted result back onto the full image. It uses the bundled LROC/LOLA maps and the same stretch and acceptance steps as live solving. An invalid replacement leaves the current image and overlay available. Replacing the image, editing capture UTC, starting preview or leaving the Atlas cancels outstanding still-image work. The image stays within the Atlas, outside acquisition, guiding and evidence writing.

**Capture UTC…** accepts an explicit capture date and time with a UTC offset or `Z`. The Atlas also reads this form of a PNG's `DATE-OBS` text. With unknown capture UTC, the local solver uses its undated mode and labels coordinates as estimated. Scale is fitted from the image without assuming the active camera's optical setup. Opening a still only displays it. The selected online mode or fallback can upload the prepared image after **Identify Moon** is pressed.

### Verification

- The offscreen Atlas test opens a 2,560 × 2,560 grayscale PNG through the chooser, solves it with embedded capture UTC and checks the full-size view. It covers drag-and-drop, a corrupt replacement, replacing the image or starting preview during a solve, and returning to the drop target on Stop.
- Four archival stills solved offline without capture UTC, including a full disk and two close-ups. The full disk took about two seconds and the close-ups took about 16 seconds each in Release on the test workstation. A separate Windows desktop check opened and solved a 5,748 × 3,475 stitched mosaic in about 12 seconds and inspected the projected overlay.
- The Release build, bundled map self-check, Lunar Atlas suite and Windows GUI end-to-end scenarios passed. The full run passed 27 of 28 CTest suites. The simulated calibration in `lostGuidingEndsTheSession` exceeded its 120-second limit in both the pre-feature Debug build and the updated Release build.

### Follow-up — TIFF and FITS still images

The same chooser and drop target accept single-page 8- and 16-bit grayscale or color TIFFs and primary mono or planar RGB FITS images. TIFF import uses the codec in the shipped OpenCV build. FITS import uses CFITSIO and reads the physical values after FITS scaling. It prepares the solve from float samples and builds a native-size display stretch. The Atlas uses `DATE-AVG` for the capture midpoint or falls back to `DATE-OBS` for the start when the time system is UTC. The existing time-lapse FITS reader retains its normalized sample range.

The automated checks solve a 16-bit TIFF and a float FITS, verify native dimensions, check rejection of a multi-page TIFF, preserve values outside the normalized stack range, and confirm that a non-UTC FITS time is left unknown.

The Windows app solved a 5,748 × 3,475 TIFF mosaic and a float FITS version of the same image offline in about 11 seconds each. The Windows GUI end-to-end scenarios passed. The ZIP package passed its contents, runtime dependencies, startup, and map checks. The WiX installer also built.

The Release test run passed 27 of 28 suites, including Lunar Atlas and time-lapse. The only failure was the previously reproduced simulated calibration timeout in `lostGuidingEndsTheSession`.

## Feature-68 — Fixed-camera time-lapses

**Time-lapse → Target preset → Fixed camera** is intended for sunsets, moving clouds, and other scenes filmed from a fixed position. It keeps the existing interval, burst selection, session stop conditions, stack previews, FITS files, optional raw SER bursts, and MP4, GIF or SER export. The preset combines multiple kept frames at their original coordinates and skips alignment across stacks. It ignores lunar anchor and guiding lock regions, keeps the full camera framing, and does not run the transit watch. The observer controls any attached mount's tracking and guiding independently.

The initial interval is five seconds and the capture window is one second. The burst keeps up to one frame and sharpening is off. Brightness matching, auto stretch and colour neutralization start off so the exported video retains the scene's changes in light and colour. Fixed-camera cadence, frame selection and sharpening choices are remembered separately. The FITS target and session log identify the preset as `fixed_camera`.

### Verification

- The time-lapse suite checks pixel coordinates for one-frame and multi-frame stacks, the brightness and capture UTC in the SER export, and the original samples and UTC in the optional raw bursts. It also replays the archived Moon and planet recordings.
- All 28 CTest suites passed. The Windows desktop test selected **Fixed camera**, captured stacks, exported MP4 and rebuilt it through **Re-sharpen**, then switched to **Moon** to replay a lunar recording.

---

## Feature-70 — Zoomed crop export for animated GIFs (and video) in Re-sharpen

*Proposed on 10 December 2026 following Saturn + Titan time-lapse re-processing.*

On small planetary targets (such as Saturn and its moons occupying ~150×100 pixels inside a 1280×960 sensor) or individual lunar craters, a full-frame animated GIF is either tiny and hard to see or bloated with empty black sky. Observers want to zoom into the preview to the exact framing they like, draw a crop box around the planet/moons or crater, and export a clean zoomed animated GIF directly.

### Recommended architecture (direct from `sharpened/*.fits`, not dependent on SER export)

Rather than requiring an extra post-SER conversion step, run zoomed-crop GIF export directly inside **Re-sharpen & rebuild time-lapse** (`5. Export (MP4 / GIF / SER)`):
- **Higher precision & less disk use:** Exporting from linear float `sharpened/*.fits` avoids writing a large intermediate `.ser` file and applies tone-mapping, dual-region stretching, and brightness levelling at full 32-bit float precision before scaling and 2-pass FFmpeg palette quantization.
- **Fast iteration:** Paired with **Rebuild video only (reuse `sharpened/`)**, adjusting the crop box, zoom scale, or frame rate re-generates a zoomed GIF in ~1–2 seconds without re-aligning or re-sharpening.
- **Evidence preserved:** Full-frame `stacks/*.fits`, `sharpened/*.fits`, and optional `timelapse.ser` always remain untouched full-frame evidence; the export crop applies only to the derivative GIF (and optionally MP4 if chosen).

### Proposed work

1. **Interactive export crop & zoom controls in `ResharpenDialog` (`5. Export`)** ([src/ui/resharpen_dialog.cpp](src/ui/resharpen_dialog.cpp)):
   - Add **Draw export crop** (drags a crop rectangle on the synchronized preview at any zoom level, using re-aligned coordinates when Re-align is active), **Use current view** (one-click crop to the currently visible zoomed viewport), and **Clear crop**.
   - Display the export crop box distinctly on the preview (for example, a clean dashed border with an `Export crop` legend entry, never baked into exported pixels) along with its pixel dimensions (`W×H px`).
   - Add an output **Zoom / scale** selector for cropped exports (`1×`, `2×`, `3×`, `4×`, or fit-to-width such as `640 px`) with choice of crisp upscaling (`Lanczos` default, or `Nearest` for pixel-exact inspection), and a **Quick export GIF** action (or checkbox scope: apply crop to `GIF only` vs `MP4 & GIF`).
2. **Cropped & scaled export pipeline** ([src/timelapse/timelapse_settings.h](src/timelapse/timelapse_settings.h), [src/timelapse/video_exporter.cpp](src/timelapse/video_exporter.cpp)):
   - Add optional `exportCrop` (`std::optional<QRect>`), `exportScale` (`double`, default `1.0`), and `cropGifOnly` (`bool`) to `VideoToneSettings` (persisted in `sharpening_profile.json` for reproducibility).
   - Compute auto-stretch, brightness levelling, and dual-region target masks on the full valid overlap first so cropping tight around a planet + moon never shifts the sky-floor estimate or white point, then crop to `exportCrop` (intersected with valid overlap when `Crop to valid overlap` is enabled) and scale before encoding the 2-pass palette GIF (and MP4 when selected).
3. **Optional future reuse for event SER clips:** Share the same cropped-and-scaled FFmpeg GIF helper so a future "Export zoomed GIF…" action from clip review can reuse one implementation without duplicating encoding logic.

### Validation and acceptance

- Unit test in `tests/timelapse_tests.cpp` verifying that exporting a zoomed `200×120` crop at `3×` scale produces a `600×360` animated GIF with consistent tone-mapping (unchanged sky floor / planet white point compared to full-frame export) while keeping `sharpened/*.fits` and `timelapse.ser` full-frame.
- UI test in `tests/ui_tests.cpp` verifying **Draw export crop**, **Use current view**, **Clear crop**, and `Rebuild video only` GIF regeneration.
- Real-data check on a Saturn + Titan time-lapse producing a crisp, lightweight zoomed looping GIF showing Saturn, rings, and Titan.

### Implementation and verification

- **Draw export crop** uses the After preview at any zoom. **Use current view** captures its visible pixels. The controls save a full-FITS rectangle that follows the output coordinate system after alignment. GIF is the default crop scope and MP4 can be included. Existing overlap rules still apply to SER.
- The scaling choices are 1× through 4× and fit to 640 pixels wide. Lanczos is the default and Nearest preserves pixel boundaries. Cropped exports support up to 4096 pixels per side. The selected rectangle, scale, filter and scope are saved in the run profile.
- The exporter uses the original processing area to set black and white levels, match brightness and build the target mask. It applies the crop and resize to the tone-mapped float pixels before quantizing the result for FFmpeg.
- Automated tests compare the zoomed pixels with the corresponding part of the full-frame tone map, verify a 600 × 360 GIF and cropped MP4, and check original FITS bytes and SER output. The offscreen dialog test draws at 400%, uses the current view, clears a crop and rebuilds a GIF from existing FITS stacks. All 28 CTest suites and the Windows desktop end-to-end checks passed.
- An archived Saturn and Titan session produced a 660 × 376 looping GIF from a 165 × 94 pixel crop. The GIF contains 35 frames, plays at 12 fps and is 501120 bytes. Saturn's ring and Titan are visible. This replay used the saved sharpness filter and dual-region tone settings.

### Code review notes (10 December 2026 — commit `b39b139`)

Core architecture is clean and preserves evidence integrity: brightness statistics, auto-stretch, dual-region masks, FITS stacks, and SER framing remain full-overlap while float cropping and Lanczos/Nearest scaling run immediately before 8-bit conversion and FFmpeg encoding, with `preserveGifSize` keeping exact cropped GIF dimensions.

Verified locally on Release-x64 with `preview`, `dependency_rules`, `timelapse` CTest suites (3/3 passed) and offscreen `SeleneWatchUiTests` (`timelapsePanelAndResharpenWorkflow`, `resharpenWaveletsAsinhAndDualRegionControls` passed). Full desktop GUI E2E and the remaining 25 CTest suites were not re-run during this review.

Actionable follow-up items:

1. **Medium — Default format checkboxes silently ignore a drawn export crop and show a misleading status readout** (`src/ui/resharpen_dialog.cpp:1131-1134`, `src/ui/resharpen_dialog.cpp:2358-2391`, `src/timelapse/video_exporter.cpp:253-256`):
   - `writeMp4_` and `writeGif_` are connected to `updateExportCropControls()`, but `updateExportCropControls()` never inspects `tone.writeGif` or `tone.writeMp4`. With the dialog's defaults (`MP4` checked, `GIF` unchecked, `Apply crop to` = `GIF only`), drawing a crop or clicking **Use current view** displays `W × H px crop → …` as if cropped output will be produced, yet **Re-generate time-lapse** succeeds while writing only a full-frame MP4 and no GIF (`cropMp4` and `cropGif` are both `false`). The same misleading readout appears when only `SER` is checked.
   - **Follow-up:** Inspect `tone.writeGif` and `tone.writeMp4` in `updateExportCropControls()` so the readout clearly prompts the user when no selected format uses the crop (e.g., tick **GIF** or switch **Apply crop to** to **MP4 and GIF**), and/or auto-tick **GIF** when the user draws a crop while no cropped format is active. Also display only the dimensions of formats actually selected for export.
2. **Medium — Reusable named profiles persist the session-specific `exportCrop` rectangle and overwrite an active crop on load** (`src/ui/resharpen_dialog.cpp:1288-1316`, `src/ui/resharpen_dialog.cpp:1452`, `src/timelapse/timelapse_settings.cpp:290-295`; compare `src/ui/timelapse_panel.cpp:416`):
   - `saveProfileBtn_` saves `prof.video = currentTone()` verbatim into the global saved-profile list, embedding pixel coordinates from that recording's framing. `TimelapsePanel::settings()` already strips `exportCrop` for live capture, but applying that saved profile in `ResharpenDialog` on another session crops empty sky (if the target moved) or fails export (if the new session uses a smaller ROI). Conversely, applying any saved profile without an `exportCrop` silently clears an export crop the user just drew on the current session.
   - **Follow-up:** Keep `exportCrop` in each output folder's `sharpening_profile.json` for run reproducibility, but clear `prof.video.exportCrop.reset()` when saving a reusable named profile and preserve the current session's `exportCrop_` when loading a named profile from `profileCombo_`.
3. **Medium — `onApplyAll()` does not pre-validate `exportCrop` before creating output folders or running full re-alignment and sharpening** (`src/ui/resharpen_dialog.cpp:2571-2625`, `src/timelapse/video_exporter.cpp:253-262`, `src/timelapse/video_exporter.cpp:426-439`, `511-592`):
   - Unlike `FeatureBox` and manual dual-region validation in `onApplyAll()`, an invalid or oversized crop+scale (`> 4096 px`, e.g., **Use current view** at Fit zoom on a 1280×960 stack at `4×`) still allows clicking **Re-generate time-lapse**. `resharpenTimelapseSession()` creates a timestamped output folder, writes `sharpening_profile.json`, and in non-rebuild mode re-aligns and sharpens every stack before `exportTimelapseFromFits()` fails, wasting time and leaving an incomplete output folder on disk.
   - **Follow-up:** Validate `croppedVideoFraming()` in `onApplyAll()` (when `cropMp4 || cropGif`) before launching the worker, and check framing bounds in `resharpenTimelapseSession()` before creating the output directory when not re-aligning (and check the `4096 px` side cap up front even when re-aligning).
4. **Low — Custom `exportScale_` items accumulate across sessions in one dialog instance** (`src/ui/resharpen_dialog.cpp:1453-1461`):
   - Loading a `sharpening_profile.json` with a non-default `exportWidth` or `exportScale` appends a custom item to `exportScale_` that is never removed when switching sessions.
   - **Follow-up:** Restore `exportScale_` to its standard items before appending any profile-specific scale entry.

### Review follow-up

- The crop readout lists the dimensions of each enabled cropped format. With no matching format enabled, it says which format or crop scope to select.
- Named profiles store reusable export settings and preserve the current session's crop when applied. Legacy rectangles in named profiles are ignored. The per-run JSON still stores the rectangle for reproducibility. The scale list shows the standard choices and at most one profile-specific choice.
- The dialog and exporter share the processing bounds and the per-format framing calculations. Re-sharpen and Rebuild check known invalid selections before creating a result folder. When re-alignment will set a new valid overlap, early checks use the full native bounds and the exporter validates the final size. An overlap that starts one pixel inward can retain the final column of an odd-width frame.
- Automated checks cover GIF-only scope with MP4 or SER selected, applying current and legacy named profiles, custom scale replacement, rejection before writing a folder, and odd-width bounds. The archived Saturn and Titan replay reproduced the previous 660 × 376 GIF byte for byte.
- All 28 CTest suites and the Windows desktop end-to-end checks passed during the follow-up. The final Release build also passed the focused crop and Re-sharpen tests after the odd-width refinement.

### Follow-up — Capture, processing, and MP4 quality (10 December 2026)

- Capture writes the original 32-bit FITS stacks, optional raw SER bursts, and the capture log. The stack cadence and alignment still follow the Moon, Planet, or Fixed camera preset. Stopping finishes the capture and saves the common overlap. Sharpening, export formats, and playback frame rate belong to **Process time-lapse…** on the capture panel and in **Results**. The first processing run starts with zero sharpening and writes into its own folder. Open a previous processing run to rebuild a video from its saved FITS files.
- **Draw export crop** records the box on **After** and its dimensions at the current zoom. The rectangle stays in FITS coordinates and the export dimensions stay fixed while zooming and panning. A later overlap can trim the crop at the same magnification. GIF uses the captured dimensions and MP4 rounds down to even dimensions. **Use current view** and **Zoom / scale** were removed. The run profile saves the crop and its size, and profiles with an earlier scale or fit width still load.
- **MP4 quality** offers **Medium**, **High**, and **Very high**. Medium uses the previous encoder settings. High and Very high preserve more detail with a finer quantizer and more frequent keyframes. The processing profile records the choice. GIF keeps its existing palette settings.
- On a 660 × 376 Saturn and Titan crop with 35 frames at 12 fps, the MP4s were 37,755 bytes at Medium, 42,401 at High, and 53,391 at Very high. Peak signal-to-noise ratio against the frames sent to the encoder was 60.53, 61.37, and 62.29 dB respectively. The GIF matched its previous export byte for byte. Windows desktop testing exercised capture, export and rebuild, and checked that processing preserved the captured FITS file.

## Feature-72 — Camera-fixed masks for sensor defects in Flashes and Shadows

### Question and decision (10 December 2026)

The maintainer asked whether the sky's mask could also serve the **Flashes** and **Shadows** watches. The detector already applied a mask in every watch; `settingsForWatch()` cleared it outside Sky, the panel refused shapes there, and only the sky watches saved one. The open point was the mask's frame of reference. On the Moon the image moves on the sensor, and with **Stabilize detection** the detector measures in a reference frame that follows the Moon. A mask indexed in that reference frame belonged to neither the camera nor the Moon: a shape drawn on the preview landed offset by the drift since the reference was taken, and `recenterReference()` moved the reference but not the mask.

The maintainer decided that the Moon's mask is **camera-fixed**, for sensor defects (a flickering pixel cluster, a dust shadow, a reflection). A Moon-fixed mask for lunar features was not wanted; **Ignore brighter than** already follows the sunlit side, and a glare margin is Feature-69's item 3.

### What was built

- **Detector** ([src/detection/flash_detector.cpp](src/detection/flash_detector.cpp)): the mask is tested through the shifted view, as the sky's star alignment already did (`ShiftedView::samplesMaskedPixel`). A reference pixel is left out while any camera pixel it reads is masked: one pixel for an integer shift, up to four for a sub-pixel shift. Without a shift this is the old per-pixel test, so the sky watches behave as before. The noise-floor sample, the patch search and the **Excluded mask** overlay use the same test. Masked pixels keep learning, as in the sky, so clearing the mask during a run leaves no stale background.
- **Settings** ([src/detection/target_defaults.h](src/detection/target_defaults.h), [src/settings/watch_settings.cpp](src/settings/watch_settings.cpp), [src/settings/detection_profiles.cpp](src/settings/detection_profiles.cpp)): every watch keeps and saves its own mask (`mask` in its detection group). **Flashes** and **Shadows** do not share one. Named profiles can include the mask for any watch.
- **Window** ([src/ui/detection_panel.cpp](src/ui/detection_panel.cpp), [src/ui/mainwindow.cpp](src/ui/mainwindow.cpp)): the **Draw mask** / **Clear** row moved out of the sky group and shows for every watch, with help naming what the watch leaves out. The **Mask** button above the preview shows in the Flashes, Shadows and Sky workspaces and not in Time-lapse or Lunar Atlas; leaving for those turns drawing off. **Include horizon mask** in the profile dialog became **Include mask** for every watch. The preview already drew mask shapes in camera pixels, shifted with the image under **Stabilized view**, so it needed no change; clip overviews already measure in camera pixels.
- **CLI** ([src/cli/cli_options.cpp](src/cli/cli_options.cpp)): `--mask`, a config file's `mask` and a profile's mask apply to every watch. `--brightening-share`, `--release-seconds` and `--star-drift` stay sky-only.
- **Documentation**: MANUAL section [Masking sensor defects](MANUAL.md#masking-sensor-defects), **Mask** rows in the Shadows and Flash control tables, the CLI option table, a startup tip, and the detector's description in PROJECT_DESCRIPTION.md.

### Validation

- `detection`: a new test, `aMaskStaysOnItsCameraPixelsWhenStabilized`, runs a Flashes detector with **Stabilize detection** at a 6 px integer shift and a 6.5 px sub-pixel shift. A 4 × 4 defect flaring +80 ADU on camera pixels inside a 6 × 6 mask never fires. The **Excluded mask** overlay marks that camera pixel and leaves the pixel 6 px to its left watched. A flash beside the mask fires at its camera position. With the old reference-indexed mask the defect fired, because the mask sat 6 px off the defect.
- `watch_settings`: each of the four watches saves and reads back a mask of its own, and named profiles store a mask for every watch.
- `ui`: drawing a mask in **Flashes** saves it under the flashes' settings, and **Shadows** starts with none. The preview's **Mask** button shows in **Flashes**, and leaving for **Time-lapse** hides it and turns drawing off. Every startup tip, including the new one, resolves to its MANUAL anchor.
- `cli`: `--mask` is accepted for `flashes` and `crossings` and reaches the detection settings.
- Debug-x64 build with `-j 2` (a packaged SeleneWatch was open on the desktop, so `out\build\release` was not touched and the GUI end-to-end test was not run). `dependency_rules`, `watch_settings`, `detection`, `overview`, `sky`, `darkening`, `auto_tune`, `sky_extras` and `cli` pass. In `ui`, every function passes except `lostGuidingEndsTheSession`, which also fails intermittently at HEAD without this change (1 of 3 runs there). It times out restarting guiding during Monitoring, a path the mask does not reach.
- Not yet checked: a real camera with a defect at the telescope (see [Field validation](features.md#field-validation)), the Release suite and the GUI end-to-end test.
- Follow-up, same day: the `lostGuidingEndsTheSession` failure was not flakiness. Since Feature-66, a pulse sent just before **Stop guiding** is followed to its end, up to the 3 s maximum pulse, and **Start guiding** stays disabled meanwhile. The test clicked Start after a fixed 1.5 s, so the click was ignored whenever the last correction was long, which is often the case with the slow simulated mount in Debug. A trace of `GuideStatus.pulseInFlight` showed it still set at the click in every failing run. The test now waits for **Start guiding** to be enabled before clicking.

## Feature-74 — The earthshine's histogram in Auto-tune, and an outline that leaves the glare out

### Request and decision (10 December 2026)

While the 2026.12-02 release was being prepared, the maintainer asked for a local histogram of the area Auto-tune measures for impact flashes (the observer's box, or the area grown from it), with its statistics, shown with the earthshine controls. They also sent a screenshot of a recording in which Auto-tune's purple outline had wrapped round the whole crescent: it had taken the glare halo in the sky for earthshine. The maintainer decided to hold the release and ship both in 2026.12-02, with the histogram in the Auto-tune window (not over the preview, so it never covers the image and works at any zoom). Feature-73, a Measure box for every mode, stays proposed.

### The cause

`findEarthshine` grew the area over 8 × 8 cells whose mean lay between sky + 0.5 and sky + 3 times the box's contrast over the sky, the sky being the darkest cells' level. Optics scatter the saturated crescent's light into a halo that falls off with distance. At some distance the halo is as bright as the earthshine, so a ring of halo cells, joined to the earthshine at the limb, passed the test all round the crescent. On the maintainer's recording (512 × 512, 16 bits, box 150, 200, 70 × 150) the old rule grew 1391 cells, including 58,176 pixels to the right of the crescent's leftmost saturated column.

### What was built

- **Earthshine area** ([src/autotune/auto_tune.cpp](src/autotune/auto_tune.cpp), `findEarthshine`): cells that are saturated or brighter than the earthshine band are "bright". A two-pass chamfer transform gives each cell's distance to them, in cells. For each whole-cell distance the floor is the 10th percentile of the other cells' means (from rings of at least 8 cells), never rising farther out, and nearer rings take the first filled ring's floor. The box's contrast is the median of its cells' means above their floor. A cell joins when its mean above its floor is 0.5 to 3 times that contrast, and its floor (sky plus glare) is at most half the contrast above the sky, which keeps out the glare zone beside the crescent. Without bright cells the floor is the sky, which is the old rule. A box no brighter than its floor, or whose area would be smaller than the box because it is in the glare, measures the box alone and says why: "The box is in the glare beside the sunlit side: draw it farther from the crescent."
- **One sampling for both readings** (`sampleArea`, `measureBrightness`, `areaHistogram` in [src/autotune/auto_tune.h](src/autotune/auto_tune.h)): the histogram reads the very samples the level is measured from (at most about 16384, spread over the area), so its median is the level auto-tune reports. It also gives the 5th and 95th percentiles, the shares at 0 and at the maximum code, and 100 bins from 0 to the larger of 1.5 times the aim's top and 1.1 times the 99.5th percentile.
- **Window** ([src/ui/auto_tune_panel.cpp](src/ui/auto_tune_panel.cpp), [src/ui/mainwindow_autotune.cpp](src/ui/mainwindow_autotune.cpp)): under **Draw earthshine box** and **Measure only my box**, a histogram with the 3–10% aim shaded and the median marked, and a line of statistics. On the maintainer's recording it reads: "The earthshine area: median 4.9 % of full scale, in the aim (3-10 %). Middle 90 %: 0.0 % to 7.3 %. At 0: 15.9 %. Saturated: 0.0 %. 19392 samples. Pixels at 0 hide the noise: raise the Offset." (The observer's box alone is at 3.9 %; 23 % of its pixels, and 79 % of the dark sky, are at 0 in that recording, so its black level clips.) The Offset advice uses the same 0.1 % threshold as Auto-tune's verdict. It names "Your box" when only the box is measured. It refreshes from the latest frame at most every 300 ms, and at once when the box or its mode changes, and it is hidden outside impact flashes or without a box. The plot class moved out of the Histogram panel into [src/ui/histogram_plot.h](src/ui/histogram_plot.h), with an optional shaded band and marker, so both panels paint the same way.
- **Documentation**: MANUAL section 1.7 (step for the earthshine) and the Flashes chapter's step 2, and the 2026.12-02 release notes.

### Validation

- `auto_tune`:
  - `theEarthshineAreaLeavesTheGlareHaloOut`: a synthetic 320 × 240 crescent with earthshine at 16, sky at 4 and a halo of 150·exp(−d/16). The area is over 90% earthshine and under 5% sky, and holds over 85% of the earthshine clear of the glare. Its level is the earthshine's 16/255. With the old rule it held 8780 sky pixels of 27,456.
  - `aRealCrescentsGlareHaloIsLeftOut`: the maintainer's recording, kept locally as `test_data/earthshine_crescent_glare.ser` and skipped where absent. No pixel of the area lies right of the crescent's leftmost saturated column. With the old rule 58,176 did.
  - `theAreaHistogramShowsTheMeasuredSamples`: the histogram's median, sample count and share at 0 equal `measureBrightness` on the same area; the bins count every sample; a saturated frame's bins reach full scale; an empty area gives none.
  - `theEarthshineAreaGrowsFromTheBox` and `aTightCropMeasuresTheBoxAlone` pass unchanged.
- `ui`: `autoTuneOutlinesTheEarthshineBox` checks that the box's histogram and statistics show, and that the fake camera's 41% is "above the aim (3-10 %)". `autoTuneOnARealCrescentShowsTheEarthshineHistogram` replays the recording, draws the observer's box, and finds an earthshine area whose median is in the aim, with the advice to raise the Offset. `everyControlHasHelp` and `everyControlFitsOnASmallLaptopScreen` pass.
- Not yet checked: live at the telescope.

### Correction (11 December 2026)

The maintainer identified the source of the test file. It is not an observing recording. It was made from one image series of the Danish Meteorological Institute's earthshine telescope at Mauna Loa: Peter Thejll, Hans Gleisner and Chris Flynn, *Lunar images using Earthshine telescopes*, Mendeley Data, 2016, [doi:10.17632/67tyxkj4sh.1](https://doi.org/10.17632/67tyxkj4sh.1), CC0 1.0. The series is 100 frames of 0.117 s, 2012-04-27 20:50:22 UTC. In the original frames nothing is at 0 or saturated: the sky is at the 396-count bias and the earthshine about 3 counts above it. The test file stretches the levels until the crescent saturates and replays the frames at 30 fps. The pixels at 0 described above come from that stretch, not from the camera's black level. The glare halo is the telescope's own scattered light, made visible by the stretch. [DEVELOPER.md](DEVELOPER.md#earthshine-crescent-with-glare-feature-74) describes the file.

## Feature-76 — Enhanced flash detection (experimental)

Add an opt-in matched-filter check for small lunar flashes, off by default. Keep the existing detector and its K setting. A qualifying fit can admit a compact patch with too few pixels above K. Both methods share the learned background, mask, brightness ceiling, camera alignment, upper size and shape limits, confirmation, recording, reference hold and rearming. Confirm a single event when both methods pass. Keep standard detection available on raw Bayer data and when the optional search runs out of budget.

The Flashes panel and desktop batch scanner expose the switch and a separate minimum score, initially 20. The watch and named profiles retain both. The CLI accepts `--enhanced-flashes`, `--no-enhanced-flashes` and `--min-flash-score`. Auto-tune leaves the score fixed. Record the method and qualifying fit score and FWHM with the trigger's peak sigma, and identify limited searches separately from source drops. Shadows and Sky retain their existing decisions.

The initial offline comparison at 14 showed additional peaks on unmodified recordings. The maintainer chose to offer the more conservative score of 20 as an adjustable starting point, with the option explicitly experimental. Verify high-frame-rate cost, ordinary detections, shared confirmation, clip pixels and timestamps. See [measurements and limitations](docs/matched-flashes.md). Live false-alarm rates remain unverified.

## Feature-77 — Processing load and frame rate

While reviewing the cost of Feature-76 at high frame rates, the maintainer asked for a visible indication when SeleneWatch spends too much time processing frames to keep up with the input. Cover all watches, with and without alignment and enhanced fits. Preserve the original pixels, timestamps, drop counts and detection settings.

Show **Processing** in the status bar alongside the existing messages. Keep received FPS and frame counts visible independently. A hover gives mean and 95th percentile frame times, alignment, detection, enhanced fits, time-lapse and remaining synchronous work, plus limited search counts. The local phone page carries the current reading and warning. Background saving, drawing the interface and decoding input are outside the measured frame callback.

Compare work with the scheduled frame interval for synthetic input and real-time playback. Show **Behind** when processing exceeds that budget and the elapsed time exceeds schedule by more than 3%. For live cameras estimate how much of the observed interval is occupied, mark the estimate with **~**, and show increases of the camera drop counter separately. A slow connection, exposure changes or camera-side limits can affect delivery. Fast playback has no target rate and shows mean time only.

Use five seconds of completed intervals, with a minimum of three for slow exposures and a cap of 8,192 samples. Wait for one second of measurements and at least three intervals. Indicate **High** at 75% and **Near limit** at 90%. Clear each level five percentage points lower to limit repeated warnings. Expire stale readouts and restart measurement at discontinuities and source changes. No detector thresholds are changed and no frames are skipped to reduce load.

Write near-limit start and end times in host UTC in the monitoring session record. Include totals per monitoring interval so the nightly report can combine them by time and frame count, show the peak rolling load and time near capacity, and retain separate counts for frame gaps, reported camera drops and limited searches. Omit unavailable measurements in older reports.

Check threshold crossings, recovery, slow exposures, stale data, camera counter resets, replay speed changes, the remote status snapshot, nightly report and synthetic desktop Preview. Compare accelerated replay against the existing busy-field result. Confirm sustained performance and actual SDK telemetry at the telescope separately.

## Feature-79 — Fewer false flash candidates on an earthlit crescent

*Implemented, and moved here from `features.md` on 14 December 2026, when the maintainer confirmed it complete: items 1 to 6 are built and validated; the star mode was dropped and the automatic short exposure for a saturated limb stays manual, both by the maintainer's decision. The text below is the section as it stood in `features.md`.*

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
- The margin applies to **Ignore brighter than** only, not to drawn mask shapes, and it is shown in the mask overlay. It takes over [Feature-69](features.md#feature-69--earthshine-guiding-stabilisation-and-glare-edge-protection-with-an-overexposed-sunlit-limb) proposed work item 3.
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

## Feature-75 — The clip overview reads the detector's own patches

*Implemented, and moved here from `features.md` on 14 December 2026, when the maintainer confirmed it complete: items 1 to 6 of the decision are built, tested and checked on the 13–14 December sky and Moon clips. The text below is the section as it stood in `features.md`.*

*Proposed on 11 December 2026, after a test-blip session on an earthshine replay, for the release after 2026.12-02. Decided and implemented on 14 December 2026: see [Decision and implementation](#decision-and-implementation-14-december-2026).*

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

### What the report did before, by group (14 December 2026)

Before deciding, the groups of two real nights were traced to the measurement that decided each clip: the Geminids sky session of 13–14 December (ASI120MM Mini, 1280 × 960, 30 ms, gain 100; 293 clips) and the Moon session of 13 December (100 clips).

| Decided by | Sky | Moon |
|---|---|---|
| Moving: the detector's triggers lie along a line | 39 | 4 |
| Moving: the overview's run moved (fewer than three triggers) | 5 | 4 |
| Brief: triggers within 0.2 s, overview run short and still | 237 | 79 |
| Other: triggers spread out | 12 | 12 |
| Other: overview run longer than brief | 0 | 1 |

- All five sky clips that the overview's run made Moving were meteors the detector triggered on once or twice and then followed without triggering again, for example the bright Geminid at 01:39:04 (2 triggers; 34 frames, 528 px in 1.1 s). The triggers alone could not have made them Moving.
- Of the four Moon clips that the run made Moving, one was a real crossing (16:34:39; 1 trigger; 51 frames, 880 px). The other three were shimmer at the crescent's horns: the run linked the trigger to activity nearby that the detector never followed.
- Eight sky clips grouped Brief had a trigger patch at least 15 px long on one frame, for example a 6 × 30 px line at 00:06:17. Nothing said so.

### Decision and implementation, 14 December 2026

The maintainer chose to keep the best of both: what the detector followed decides; the overview's picture stays, and its own measurement is reported beside the detector's but does not decide.

1. **The detector's patches, frame by frame.** For each analysed frame `FlashDetector` lists its passing patches (`PatchRecord`): peak and box on the sensor, the centre of the patch's pixels in its reference coordinates (fixed to the Moon when detection is stabilized, to the stars when their drift is followed), pixel count, peak σ, length along the long axis and how many times longer than wide, whether it triggered, and a track number. A patch that continues one on the frame before, by the detector's own adjacency rule, takes that patch's track. The strongest 16 a frame are kept and the rest counted. Only passing patches are recorded: the patches the ceiling, the margin or the mask leave out never appear.
2. **Kept with the frames.** `EventCapture` keeps each frame's patches while the ring holds the frame, and a clip takes those of all its frames (`EventClip::patches`), the history before a trigger included. The records are small (at most 16 a frame) and are not charged to the memory budget.
3. **Written to `event.txt`.** A `patch_records:` line, then one `patch:` line per patch with `frame_index`, `after_s` (seconds from the first trigger), `track`, `peak`, `centre`, `box`, `pixels`, `peak_sigma`, `length_px`, `elongation` and `triggered`. They are measurements made at capture, so the report and the command-line tools group the clip again without the live detector and without opening the SER.
4. **The group.** For each patch trigger the light the detector followed is the track of the patch at the trigger's peak. A clip is **Moving** when its triggers lie along a line, as before, or when a followed light was seen on three or more frames and its centres pass the same line fit (`straightTrack`, with the Moon's stricter rules on the Moon). **Brief** needs every trigger within 0.2 s and no followed light lasting longer. The facts say *followed on N frames over T*, the line and the speed, and *a streak L px long on one frame* for a light on one frame at least 10 px long and three times longer than wide.
5. **The overview.** The strip's first, peak and last frames and its crop centres follow the light the detector followed through the clip's strongest patch, so the strip always shows what triggered; the animation uses the same frames. The colour map of everything that changed is unchanged. The overview's own run is still measured and written on the `overview:` line, and the facts add *the overview saw activity on N frames over T, moving D px*.
6. **Older clips.** A clip without a `patch_records:` line (saved before this change) is grouped exactly as before, from its triggers and the overview's run.

Answers to the open questions: the records are written to `event.txt` (yes, as measurements); only passing patches are kept; a **Save now** clip during Monitoring has records like any other clip (Save now is not available in Preview).

### Validation, 14 December 2026

- **Tests.** `sky_extras`: `whatTheDetectorFollowedDecidesTheGroup` (a trigger the overview's run grew from stays Brief, and the same clip without records is Moving as before; one trigger followed for ten frames is Moving at its speed within 10 %; a light followed in one place for a second is Other; on the stabilized Moon a light that drifts on the sensor with the Moon but keeps its centre is not Moving; a one-frame line is a streak, a round spot is not; a 3 px creep is no track under either rules) and `theDetectorFollowsALightIntoTheClipAndTheReport` (a light at 2 px a frame triggers once; its 20 frames are recorded under one track, only for the clip's frames; `event.txt` has 20 `patch:` lines and *followed on 20 frames over 0.633 s along a straight line … at 60 px/s*; the nightly report regenerated from the text says the same; with the patch lines removed it falls back to the overview's run).
- **Real data, rescanned with the command-line scanner into scratch output** (the observing folders were only read). 84 sky clips (every non-Brief clip, those with a patch of 15 px or more, and 20 Brief at random) gave 91 clips; 42 Moon clips at their own K gave 63. Each clip was grouped by a report regenerated from its `event.txt`, with and without its `patch:` lines:
  - **sky:** 90 of 91 clips kept their group. All five meteors stayed Moving, now from the detector, with speeds within 1 % of the overview's (for example the 01:39:04 Geminid: *followed on 33 frames over 1.1 s along a straight line … at 480 px/s*). One continuation clip at the end of a 20 s satellite crossing went from Moving (the run moved 7 px) to Brief (followed on 2 frames). All 8 long one-frame patches now say *a streak 14–31 px long on one frame*.
  - **Moon** (the live settings: no glare margin, ceiling 0.15): 59 of 63 clips kept their group. The 16:34:39 crossing is Moving (*followed on 50 frames over 1.6 s along a straight line … at 525 px/s*); without the records this rescan made it Other, because its three triggers do not lie on a line. None of the three horn clips is Moving; in this rescan, which triggered differently from the live run, the old rules did not make them Moving either. One horn trigger elsewhere went from Moving (the run moved 21 px over 4 frames) to Brief (the detector saw one frame). One clip of 6 triggers within 0.134 s went from Other (the run moved 6 px) to Brief (followed on 2 frames). One went from Brief to Other: the detector followed a patch near its two triggers for 9 frames (0.267 s), which the overview saw on 1 frame.

### Feature-75 and Feature-79 · Review follow-up, 14 December 2026

**Feature-75.** The trigger carries its track number through a clip split. A Sky continuation can follow the same light even though the triggering frame was saved in the preceding clip. A missing expected track no longer counts as proof of a brief event. Reference resets leave the track counter running. The detector accumulates recentring steps so both trigger motion and patch motion use positions relative to the same reference. The report retains sensor coordinates for locating a trigger.

In a test with three synthetic flashes at a fixed lunar position and a reference recentre, sensor positions 21, 36 and 51 px gave 21 px on all three frames. Adding 15 px/s of actual motion gave Moving at 15 px/s. A separate replay of the 11 Sky clips that reached their duration limit on 13–14 December forced one-second limits. All 113 resulting continuations found a matching track. These are replay splits, not counts from the original watch.

**Feature-79.** Each trigger shows its saved flash assessment beside the time. The Show filter includes unclassified flashes. A bright cluster can trigger even when the surrounding pixels dim. The report tests the net light on the trigger frame using the same threshold as on its neighbours. If the check fails, it reports positive and net excess and leaves the trigger unclassified. Missing neighbours cannot establish a single-frame sensor hit. None of these checks changes candidate admission.

Rechecked the 161 recorded trigger locations in the 100 lunar clips of 13 December against their original mono frames without a seeing width. Six were too near the frame edge to measure. None of the other 155 had zero net excess. Two fell below threshold (467 vs 593.04 ADU and 56 vs 74.13 ADU). Only these two assessments changed, both from possible sensor hit to unclassified. The comparison went from 1 strong, 47 possible sensor hits and 113 unclassified to 1, 45 and 115 respectively. These are review labels, not identifications. The original clips and journals were left intact.

**Comparison with the earlier validation.** Regenerating the 100 clip groups with and without the recorded stabilization shifts changed one Moving group to Other. Both known crossings stayed Moving. The earlier count of zero strong flashes and one sensor hit above did not reproduce in this trigger-by-trigger check. At 16:47:15.686 UTC the spot check measured 1515 and 78 ADU and 0.78 px of local drift on the crossing. It earned a strong label in both versions even though the 13-trigger event was Moving at 616 px/s. Reading this trigger again through SerReader confirmed the spot measurements. The spot test and the event track remain independent. Check the wider track before interpreting a strong label. A future change could check whether the specific trigger belongs to a moving track, preserving unrelated flashes within the same clip.

### Feature-79 · Individual flashes on a moving track, 14 December 2026

**Decision.** A Moon flash that fits a moving track takes the **moving track** assessment ahead of its local spot assessment. **Moving** remains the event group. The label describes measured motion and does not identify the object. An independent flash in the same event can still be a strong candidate.

**Evidence.** Use the existing lunar straight-line fit, including its checks for separate places and steady progress. For each point retained by the fit, check both its distance across the line and its distance along the line from the predicted position at that time. Each distance must be within the larger of 3 px and 5% of the fitted length. A track through patches followed by the detector can also establish motion if the patch at the triggering frame and sensor peak passes the same check. A moving overview alone cannot assign this label. With too little evidence to fit a track, the existing local assessment stands.

**Saving and review.** New clips save `spot_label=moving_track` and retain the brightness and sharpness measurements. The nightly report checks the positions and times in the clip and the combined event, including older clips. The trigger badge, Show filter, ordering and sensor-hit fold use the same assessment. Regeneration leaves the original metadata, observations and journal intact.

**Verification.** Rebuilt reports from copies of the 100 lunar clips' metadata from 13 December. All 13 triggers on 12 frames of the 616 px/s crossing matched, including 16:47:15.686 UTC. The other four Moving events lacked individual matches in the original metadata. With the earlier mono spot recheck supplied to the copies, the 161 triggers gave 13 moving track, 45 possible sensor hits, 103 unclassified and zero strong candidates. The original metadata alone supplied no local spot labels. The event counts stayed at 79 Brief, 16 Other and 5 Moving.

A synthetic mixed clip kept an independent strong candidate 30 px off the line alongside five track matches. Moving that stray 80 px off the line prevented the existing group fit from establishing a track in this six-trigger example. All local assessments then stood. This change uses the existing fit and leaves its acceptance rules unchanged. A spot on the line at the wrong time failed the individual check. A single trigger followed over 20 frames saved the track label in Moon mode. A separate two-clip report check matched all four lunar flashes, including the last one alone in the second clip. The corresponding Sky and lunar darkening reports kept their event group without assigning flash labels.

## Feature-80 — Only keep meteors on the Fast sky watch

Approved 15 December 2026. The maintainer asked for an optional checkbox with a meteor icon and help, to keep objects moving quickly across at least two consecutive frames, reject single high-energy hits and slow crossings, and use the original frames around an uncertain trigger to look for faint signal along its streak. Preserve detection sensitivity while capture continues. The first milestone was read-only analysis on the previous night's sky watch, with examples of Geminids from the Moving group.

### Decisions and implementation

- **Only keep meteors** starts off, applies only to Fast sky, resets on leaving that watch or restarting, and is fixed while monitoring. It is separate from exposure, the triggering threshold and the detection profiles. Monitoring and candidate logging are unchanged. The watch, clip and candidate records identify the opt-in.
- Two successive source frames can establish motion even if only one fired. Use the existing sky fit and patch history on the whole clip and individual tracks, including clips labelled Brief. Test for at least 2 pixels of advance between consecutive measurements. A two-point track also needs elongation, continuity and a plausible step for its size. The starting fast threshold is 0.05 frame widths/s and the slow threshold is 0.02 widths/s. With an image scale, 3 degrees/s is also sufficient for speed, and a slow rejection must be at most 1 degree/s as well. A slow fit must last at least one second and account for the whole path. These rules select candidates.
- For a single isolated patch, read a small region from five SER frames. Estimate background three frames either side, estimate noise from local median absolute deviation, and derive the axis from the positive difference at the trigger. Integrate clipped samples along the projected line on the two adjacent frames, in either direction with up to three pixels of lateral tolerance. A single bright pixel cannot confirm continuation. Retain weak corroboration and disagreement with the overview for review. Avoid discarding ambiguous, mixed, untracked, incomplete or gapped evidence.
- A single background worker accepts only newly saved Fast sky clips after the writer closes the files and logs the outcome. Busy or failed analysis preserves the recording. Keep manual and marked clips. Save the decision and reason in meteor.txt before removing a confidently rejected event.ser. Keep the candidate journal, event.txt and previews. Continuous recordings are outside this policy. The nightly report lists the actual removals separately and shows the reasons. See the [evidence decision](PROJECT_DESCRIPTION.md#4-evidence-rules).
- The read-only --meteor-review gallery and live worker use the same classifier. [Replay measurements and fixtures](docs/sky-replay-20261214.md) document 271 clips and eight local test cases. The read-only pass would remove 141 SER files totalling 61.71 GiB. It kept the 47 faster Moving clips and found three additional likely tracks in Brief. The original watch was left intact. Further validation on independent nights and other cameras remains field work.

## Feature-81 — Faint light around lunar flash triggers

Approved 15 December 2026 after a second pass of a crescent watch. The observer asked to inspect two frames on either side for a weak bump, compare the images and highlight promising flashes after recording. A single exposure can contain a real flash. Keep the assessment reversible and retain every video, including moving objects.

- New flash worksheets show three frames on either side, local noise readings, the expected position, two aligned averages excluding the trigger and ordinary and high background examples. Report a rise or decay without requiring a precursor. Keep the earlier checks for optical shape, repeated pixels, simultaneous spots, motion and glare.
- The nightly report can isolate high-confidence events. Match both checks on the same trigger. A bright neighbour alone cannot establish an impact. Stronger independent confirmation would require a second observation.
- In the 13 December replay, 56 available clips held 87 triggers. Four were too near the frame edge for the new measurement. The three weak cases identified in the earlier investigation were found again. One had a rise and fade. None qualified as high confidence. The remaining footage was unavailable except for one additional edge trigger seen in an overlapping clip. The thresholds remain provisional.

## Feature-83 — Lunar flash report filters and browser Back

Approved 15 December 2026. After following Flash evidence and going Back, the browser could show the selected category while the report displayed every event. Restore the selected view, its results, expanded measurements and page position together.

- Replace the lunar flash category list and confidence checkbox with five counted buttons. Start with **All events**. Offer **High confidence**, **Review neighbouring light**, **Moving objects** and **Other events**. Preserve the individual assessments and warnings in the report.
- Show a crossing once whether motion was measured for the event, fitted to a trigger or both. Preserve a separate flash in the same event in the relevant flash selection. Keep events with neighbouring light visible even if a sensor warning would otherwise fold them away.
- A trigger marks the start of a detection. A light followed across many frames can have just one trigger. This change affects report presentation only and retains all original evidence.

## Feature-82 — Polar alignment start and site mismatch diagnostics

*Proposed on 15 December 2026 after a live polar-alignment setup walkthrough.*

The live run's **Already settled at the planned first field · skip the home slew** checkbox creates a second start mode that is easy to confuse with confirming pole home. The home-start preflight groups the hour-angle and first-field checks into one vague warning, and the site-mismatch warning gives no coordinates. Make the live start unambiguous and show the actual and expected values for failed checks.

### Start live runs from pole home only

- Remove **Already settled at the planned first field · skip the home slew** and the live start-at-View-1 path that bypasses departure from pole home.
- Remove the planner's **Use mount position** action and its associated help text; that action exists to set up the removed start-at-View-1 path. Keep choosing View 1 from the plan.
- A live run can proceed only after the mount is at pole home and the observer confirms it against the existing picture. Keep the connection, tracking, site, UTC, route, independent-stop, mount-limit and per-slew approval checks. The first approved move is always from home to planned View 1.
- If the mount is not at pole home, or the driver cannot provide the readings needed to check it, block the run and say to put the mount at home or resolve the driver-readout problem. Do not silently fall back to starting at View 1.
- Leave the simulator workflow unchanged.

### Separate the observing window from mount travel

*Observer feedback, 15 December 2026.* A balcony can have an excellent view of three star fields while a building hides the pole. The observer uses the excluded zones to choose fields. At present [polarDeparture](src/sky/polar_alignment.cpp) checks the saved sky opening from the pole onwards, including possible combinations of axis movements. [PolarSequence::poll](src/session/polar_sequence.cpp) can also stop a slew on the same grounds. Removing the alternative start at View 1 alone would leave this observer unable to start.

- Use the **observing window** (azimuth range, lower and upper edges, blocked sectors and margin) to choose and check the fields used for exposures. Check the planned views, each actual settled field before a solve or retry, and the final field through the adjustment period. Use the same rule for suggested turns and live checks.
- Pole home is a starting position. No star image is needed there. Allow home outside the observing window and allow passage through hidden sky between views. An optical obstruction alone should neither prevent departure nor stop a move in progress.
- Keep independent motion checks throughout each move, including the home departure. Preserve the Sun, altitude, meridian, pier side, tracking, driver, time and stop protections. Keep the observer's confirmation of physical clearance, mount limits and approval for each slew. A sky map cannot establish clearance for the telescope or its cables.
- Keep any explicit no-travel restriction binding for the whole route. Existing profiles have a single obstruction map. Before changing how an existing map is used, explain the difference and let the observer confirm its entries describe visibility only. Retain the current route restrictions for unconfirmed maps. Never silently discard a restriction the observer relied on for travel.

### Suggest the entire sequence automatically

*Observer feedback, 15 December 2026.* The initial fields can be poorly placed and raise a possible flip warning. [The planner](src/ui/horizon_dialog.cpp) starts at azimuth 90°, altitude 45°. [Widest clear turn](src/sky/polar_alignment.cpp) searches turn sizes and directions from that fixed first field. The geometric route checks can pass before [the guide thread](src/guiding/guider.cpp) asks the driver about a flip at dispatch.

- Default to **Recommended views**. Choose View 1, direction and equal RA steps together for the selected three or five views. Find a useful plan as soon as the site and observing window are available. Show it as provisional until checked against a fresh mount reading. Offer **Find another plan** and keep manual editing under **Adjust views**. Preserve deliberate edits and never silently switch a plan after approval.
- Reject candidates that cannot depart from the reported home position, cross the meridian, violate a motion limit or put an exposure outside the observing window. Include expected tracking during departure, moves, settling, solving and final adjustment. Allow time for delays. Preserve the existing checks for minimum spacing and a usable final field.
- Prefer a comfortable margin from the meridian and field boundaries, useful altitude and good measurement geometry. Favour a shorter departure when plans are otherwise comparable. A smaller turn with room to spare can beat the widest possible turn. Reuse the same checks for automatic and manual plans. Describe the choice in plain words and show the closest approach to the meridian under **Details**.
- For a German equatorial mount, ask the connected driver for the predicted pointing state of shortlisted destinations through the guide thread. Compare against the current state before presenting a live recommendation. [ASCOM DestinationSideOfPier](https://ascom-standards.org/help/html/M_ASCOM_DeviceInterface_ITelescopeV4_DestinationSideOfPier.htm) predicts a slew made now. Recheck with the actual target and fresh readings before each move. Treat an unavailable prediction separately from a predicted flip. Neither permits a live slew. If time or a changed reading invalidates the plan, stop and offer a new plan for approval. Explain the limiting view or travel check if no candidate works.

### Guide the observer through one start sequence

1. **Review recommended views.** Show the three or five numbered targets on the chart. Label home separately. If the pole is hidden, show a neutral note, *Home is outside the observing window. The first exposure is at View 1.* If a target is hidden, name it and offer an action such as *View 2 is behind a blocked sector. Find another plan.*
2. **Check readiness.** Show separate results for the planned views, mount at home, site and clock, equipment and motion checks. Give the next action beside the failing check. Reserve *Fix the start position* for a position problem. Keep the readings available under **Details**. Show the observer what still needs visual confirmation, including the home picture, without implying they must see stars at home.
3. **Approve the move.** Name the action **Slew from home to View 1**. After arrival show *Settling*, *Taking exposure* and *Solving View 1* as they happen. Keep **STOP** visible and name the next destination on each approval.

### Explain home-start checks

- **Check home** is a proposed read-only action. Let the observer confirm the picture even when the driver reports a discrepancy. On confirmation, refresh the mount readings automatically. Offer **Check again** after a correction. Visual confirmation alone cannot clear a failed driver check, authorise a slew or change the mount's coordinates.
- The observer asked about synchronising the mount at home. At the celestial pole the sight line alone cannot determine RA axis orientation. [ASCOM coordinate Sync and FindHome](https://ascom-standards.org/newdocs/telescope.html) are different operations. One changes the coordinate reference and the other can move the mount. Keep both out of this workflow. If the mount needs initialisation, explain which reading to check in its controller. Any driver-specific home operation would need a separate design and approval.
- Label **Mount**, **Planned view** and **Camera solve** separately. Show RA in hours, minutes and seconds with degrees alongside, and declination in degrees. Include the coordinate system and timestamp in Details. Compare sky positions at a common time in a common frame using angular separation. Keep that discrepancy separate from a mechanical axis movement warning. For a turn, show expected and observed signed RA change and declination change. Handle 24-hour wrap.
- If a previously valid home reading has drifted out of tolerance during tracking, show the earlier and current hour angle and elapsed time. Do not infer the cause from a single reading. Keep a copyable summary of the failed check and its readings for troubleshooting.

- Replace the combined **Check the home hour angle and first field** warning with a specific diagnosis. If the home hour angle fails, show the mount's LST and RA, the computed wrapped hour angle, and the expected ±90° with its 1° tolerance; identify the acceptable range that was missed.
- If View 1 fails its bounds, show its planned azimuth and altitude beside the allowed values: azimuth 0–360°, altitude at least 15° and below 90°. Identify the failed value; report both failures if both apply.
- Keep other home-position checks distinct rather than reporting them as an hour-angle or first-field failure.

### Explain a site mismatch

- When the mount's ASCOM-reported site differs from the saved site, identify the problem as a site-coordinate mismatch and show both latitude/longitude pairs: **Saved site** and **Mount (ASCOM)**.
- Show north/south and east/west explicitly, use east-positive longitude, display enough decimal precision to make the comparison clear, and include each coordinate's absolute difference and the 0.05° tolerance. State which coordinate exceeded it.
- Distinguish a real mismatch from unavailable or invalid mount coordinates; do not present invalid values as a normal site difference. Keep the separate clock warning separate.
- Use the same diagnostic in live readiness checks and during the run, so the user sees the actual values wherever the comparison fails.

### Acceptance

- The live dialog has no start-at-View-1 checkbox or bypass path. Starting from confirmed pole home always performs the planned home-to-View-1 departure with the existing approval and stop protections.
- With scripted driver readings and a fixed clock, find a usable plan when the default first field fails, when the widest turn is marginal, and when the driver predicts a flip despite clear geometric checks. Cover three and five views, both hemispheres, a delay that invalidates a plan, an unavailable prediction and no viable plan. Suggestions and rechecks send no movement commands. A changed prediction before dispatch prevents the slew.
- Test equal RA expressed in hours and degrees, wrap across midnight, tracking drift while waiting at home, a failed read and an actual turn discrepancy. Checking the picture or refreshing home must never send Sync, FindHome or a slew. An unresolved mismatch keeps movement disabled.
- The planner no longer offers **Use mount position** for the removed start mode; the manual and architecture description explain the home-only live start.
- With a scripted mount and a visibility-only map, cover a hidden pole with all views visible, a narrow hidden sector crossed only in transit, a blocked target and a final field that drifts behind an edge. Verify that a confirmed visible target can be reached from hidden home and that a hidden settled field never starts an exposure.
- Extend the existing [home route tests](tests/setup_turn_tests.cpp) to distinguish visibility-only maps from unconfirmed maps and explicit travel restrictions. Verify that a prohibited route sends no command, and that a stop request or driver failure during motion still stops the sequence. Check that the planner and the live assistant agree and explain the actual blocker.
- A failed home hour-angle or View 1 bounds check reports the actual reading, the expected range, and which check failed. Tests cover hour angles inside/outside the ±90° ±1° acceptance range and View 1 at/beyond its altitude bounds.
- Tests cover a matching site, a difference at and beyond the 0.05° boundary on each axis, longitude sign errors, and invalid or unavailable mount coordinates. The mismatch diagnostic names the failing coordinate and includes the saved and mount values, deltas and tolerance.


### Additions approved 17 December 2026

After a review of the whole assistant, the maintainer approved these additions to Feature-82:

- **Home check stays valid while tracking at home.** `poleHomeProblem` accepts pole home at rest: declination within 0.1° of the pole and an hour angle within 1° of ±90°. Against an earlier verified home reading, `homeProblem` also accepts an hour angle that has followed sidereal tracking (15.041°/h) since then within 1°, at the pole and on the same connection, pier side and coordinate system. The same rule is used by the planner, by live preflight (`checkedPolarDeparture`) and by the guide thread at departure: `PolarSequence` carries the verified reading and `requestSetupDeparture` accepts the same drift. `PolarDeparture::homeTracked` reports when only the drift rule accepted the reading. The live window says that the hour angle followed sidereal tracking since the home check at a stated UTC time; a reading that does not follow that curve fails and shows the earlier reading, elapsed time and the hour angle sidereal tracking would give (±1°). A failed reading no longer clears a ticked confirmation; it disables the action. The prediction query is rebuilt from each fresh reading so the read-only driver check follows the same drift. A refresh clears the old home reference so the next readings are verified anew.
- **One readiness checklist in the planner.** Camera, Plate solving, Mount, Home position, Observing site and Planned views, each with a green, red or grey dot. The camera, solver and mount rows keep their existing text and buttons. The site row compares the saved and mount coordinates. The home row shows the confirmed hour angle, with the tracking note when it applies, or the specific diagnosis. The planned-views row shows the route or the first blocker. The messages match the live window.
- **Visibility-only action beside the failure.** When the map hides pole home or the route and the map is not visibility-only, the plan offers **My map is visibility only…**. It explains the difference in plain words and, on confirmation, ticks the plain-worded checkbox **Allow the telescope to move through hidden sky (this map is about what the camera can see)** on the Obstructions tab. Existing four- and six-element maps keep restricting travel until the observer confirms this.
- **Home on the chart.** The chart marks **Home** with a ring and draws a dashed line from home to View 1, so the departure is visible, including in a hidden part of a visibility-only map. The chart subtitle says so.
- **Simpler confirmations in the live window.** The combined home and focus checkbox becomes **The mount is physically at pole home, as in the picture.** Ticking it reads the mount again; **Check home again** does the same. The two overlapping safety checkboxes become one: **I checked the full travel of both axes, the clearance to stop, the independent stop and the active mount limits. I will supervise.** It unlocks when the live checks pass. Focus stays with the plate-solver readiness.
- **Plans explain themselves.** The recommendation reads for example *Plan 1 of 4 · 3 views · 20° west per turn · altitude 38° to 47° · nearest planned field is 18.0° from the meridian.* The button reads **Recommended views** before the first plan and when manual views are active, and **Find another plan (1 of 4)** for ranked alternatives; it cycles through them. A plan rejected by the driver's flip prediction is named in the line, for example *Skipped plan 1: View 1 would cause a meridian flip. Choose another plan.*
- **Site mismatch actions.** Beside the mismatch row, **Copy saved coordinates** copies the saved latitude and longitude in decimal degrees, east positive, with six decimals. **Use mount's coordinates** is enabled only when the mount values are valid; it asks first, then emits `siteFromMountRequested`. MainWindow copies the site's obstruction map to the updated site key and saves the site coordinates. Nothing is written to the mount. Invalid or unavailable mount coordinates are reported separately from a real mismatch. Home and View 1 failure messages end with the action: return the mount to pole home on the controller, then press Check home again.
- **Finishing the adjustment.** After three solves within the goal the knob window shows a closing summary: the alignment is within the goal, and the observer should return the mount to pole home on the controller before a new run and calibrate guiding again. **Measure again** closes the window with `PolarAlignmentDialog::kMeasureAgain`; MainWindow then opens a new supervised run with the same plan. The live window's site line uses the same coordinate format as the planner.
- **Deferred.** Merging the plan, run and adjustment windows into one window is left for a separate proposal; the three dialogs, their progress strip and their ownership are unchanged.

### Implementation and validation (17 December 2026)

Implemented in the code listed under the sections above: [polar_turn](src/mounts/polar_turn.cpp), [polar_alignment](src/sky/polar_alignment.cpp), [polar_sequence](src/session/polar_sequence.cpp), [guider](src/guiding/guider.cpp), [horizon_dialog](src/ui/horizon_dialog.cpp), [polar_sequence_dialog](src/ui/polar_sequence_dialog.cpp), [polar_alignment_dialog](src/ui/polar_alignment_dialog.cpp) and [mainwindow](src/ui/mainwindow.cpp). Codex wrote the first working implementation; Claude Code finished it with the additions above, the remaining tests and documentation.

Validation:
- Debug build and the offscreen CTest suite: all 32 tests passed (1323 s). After the last test additions, the modified suites (`horizon`, `polar_alignment`, `setup_turn`, `plate_solve` and `dependency_rules`) were rebuilt and passed again.
- New tests: `homeAndSiteChecks`, `trackedHome`, `liveDepartureAfterDrift`, `departureDiagnostics` and `visibilityOnlyChecks` in `setup_turn_tests`; `recommendedViews`, `livePreflight` and `alignmentDone` in `polar_alignment_tests`; `assistantChecks` in `horizon_tests`. Existing tests were updated for the removed start-at-View-1 mode and the renamed live controls.
- Not run: the Release build and the real-window GUI end-to-end test. A SeleneWatch instance was running from the observer's Desktop package (possible observing run), so only the Debug build and offscreen tests were used. The EQMOD simulator cases are opt-in and were not run. No physical mount was used. Field validation is listed in [features.md](features.md#field-validation).

## Feature-86 — Reports: one top-level report, every finding one click from its evidence

*Proposed on 17 December 2026 from the observer's review of the overnight reports. It changes the report pages, their links and their presentation only; every measurement, image and recording stays as it is.*

### Where the depth is today

- **Nightly report** (`report.html`, for Moon, Moon / Sun shadows, Sky and the time-lapse transit watch). It has sections — Setup & configuration, Coverage, Events, Guiding, Time-lapse, Recordings, Source files — and one card per event. A card's details sit in folds (triggers & measurements, Frame comparisons, Play preview, flash links) and its links leave for single files (Overview, Difference image, Clip metadata, comparison images, Open SER). A flash event's full evidence is a second page, `flash-N.html`, with its own sections (Trigger frame, Flash evidence, Light curve, Lunar position, Measured summary) and a back-link "← Nightly report"; the card links to that page twice (the sheet, and `#evidence`).
- **Batch scan** (`batch_report.html`). The top page lists recordings; a recording's name opens `recording-reports/<id>.html`, which holds the recording's table, auto-tune rows and candidates table and links "Open evidence report" to the watch's `report.html`, which then holds the event cards. The findings and their pictures are three pages down, with "Back to batch report" links to climb up again.
- **Meteor review** is a standalone gallery whose cards link to `00_overview.png`, `event.txt` and `event.ser` only.
- **Links that leave the report.** The overview picture and the file links open in a new tab (`target="_blank" rel="noopener"`), but the frame-comparison images, the `#evidence` sheet link, the "← Nightly report" link and the meteor-review links open in the same tab, so the reader loses the report.

### The rule

1. **One top-level report per run**, the page the app opens or the observer double-clicks today: a monitoring session's `report.html` (any watch, including the time-lapse transit watch), a CLI batch's `batch_report.html`, or a meteor-review page. Nothing that holds findings exists only below another page.
2. **Every finding is a card on that page** with the same anatomy in every report type: title and time, group badge and tags, the overview picture, a row of thumbnails, the measurements and the direct links.
3. **Every item of evidence is one click from the card and opens in a new tab.** The top report stays in its tab; the reader never has to navigate back. In-page anchors (section menu, filters, jumps to a card) stay in the same tab. Every link to another page or file gets `target="_blank" rel="noopener"` from one shared helper; `selenewatch:open` / `selenewatch:show` links keep opening the file in its program as today.
4. **At most one level down.** Level 1 is the top report. Level 2 is a clip file (overview, baseline, peak, difference, a frame comparison, the preview GIF), the clip's SER or metadata, a flash candidate worksheet (`flash-N.html`), or a recording's evidence report. Nothing at level 2 leads to a third page; the flash worksheet's sections are anchors within itself.

### The finding card

The same arrangement everywhere (Moon flashes, Moon / Sun shadows, Sky, time-lapse transit watch, meteor review, batch recordings):

- **Overview:** the card's picture opens the full `00_overview.png` in a new tab, as now. Beside it the facts, group badge and tags, as now.
- **Thumbnails:** a row of small previews with captions, each a direct link to that item in a new tab: Overview · Baseline (`01_baseline.png`) · Event peak (`02_event_peak.png`) · Difference (`03_diff_annotated.png`) · one for each frame comparison (`comparison-<frame>.png`, captioned with its frame) · Preview GIF (`04_event_preview.gif`, played in the new tab) · Flash candidate (`flash-1.html`, and its sections) · any other per-clip evidence page. An item whose file does not exist is left out. Each trigger row links to its own comparison image (by its trigger frame index) and to the worksheet's trigger anchor. When a clip has many comparisons, the first six are shown as thumbnails and the rest follow inside the card (an inline expander, not another page).
- **Links line:** Overview · Open SER · Show in folder · Clip metadata · Difference image · the flash candidate pages and their `#evidence` and `#lightcurve` anchors — one row, all new tabs.
- **Measurements:** the trigger list stays in the card (folded as today), with the context that is now only in `event.txt`: the stabilizer shift at the trigger, whether it fell in a mount correction, and the detector's threshold and pass (standard or Enhanced shadows motion). Artifact tags ("Newly exposed strip", "Enhanced shadow (motion)", the new frame-edge tag of Feature-85) are shown as tags.
- **Thumbnails are display copies.** Generate them at report write time beside the clips (`thumbs/`, longest side about 320 px, a few tens of KB each) so a 49-event night does not load tens of MB of overviews; they are derived display files, never replacing or altering the originals, and their alt text says "preview". The originals stay linked as today.

### Additional information on the top report

- **Findings index** before the cards: one compact table of all events — time (UTC), group badge, strongest σ, pixels, triggers, clips, tags — each row jumping to its card in the same tab. The existing filter row, group filters and event-time ruler stay, and the selected filter and position are kept in the address hash so refresh and Back restore them (as Feature-83 did for the flash filters).
- **Evidence summary** on each card: what was saved for the clip — frames, duration, complete or partial, and the list of files with their sizes — so a reader knows what exists before clicking.
- **Coverage** stays at the top; the ruler keeps linking to cards, and the monitoring gaps and pause reasons stay listed beside it.
- **Per-trigger picture:** the comparison thumbnails and the trigger rows are tied by frame index, so each trigger in a multi-trigger event has its own picture one click away.

### Batch report

- `batch_report.html` becomes the top-level report for a scan. Settings and summary stay at the top; then one section per recording with its status, frames, K, auto-tune rows and — in full mode, where clips exist — its finding cards with the same overview and thumbnails as the nightly report. A recording's "Open evidence report" link and its source-file links stay on its row, opened in new tabs.
- `recording-reports/<id>.html` is no longer a step to reach findings: either removed, or kept only as a compact recording-details page linked directly from the batch report (new tab). The batch's "Detected candidates" table and the per-recording table stop duplicating each other; in full mode the cards carry the findings.
- No "Back to batch report" is needed when the batch report remains in its tab.

### Flash candidate worksheets and meteor review

- `flash-N.html` stays one self-contained page. Its sections stay anchors (Trigger frame, Flash evidence, Light curve, Lunar position, Measured summary), and the card's thumbnails and links reach each of them directly in a new tab. The "← Nightly report" link, if kept for a worksheet opened directly from disk, opens the report in a new tab too.
- The meteor review uses the same card and thumbnail layout (overview, thumbnail, decision and measurements, links to overview, SER, metadata, GIF); its groups and counts stay.

### What does not change

All evidence files and their formats; the detector and its settings; the report file names and locations (`report.html`, `batch_report.html`, `flash-N.html`, `recording-reports/`); the offline, network-free pages; the filters, GIF toggles, `selenewatch:` links, measurements and warnings already in the reports.

### Acceptance

- A test over generated reports of every type (Moon flashes, Moon / Sun shadows, Sky, transit watch, batch full and scan-only, meteor review) asserts that every `<a href>` that is not an in-page `#anchor` has `target="_blank"` and `rel="noopener"`.
- On a Moon-flash and a shadows night, each event card shows the overview and one thumbnail per existing evidence image (baseline, peak, difference, each comparison, preview, flash candidate), each opening that item in a new tab; the comparison images and sheet anchors no longer open in the report's tab.
- From `batch_report.html`, every finding's overview and each of its evidence items is reachable in one click (new tab); `recording-reports/<id>.html` is not needed to reach a finding or its evidence.
- A flash candidate worksheet opened from a card's thumbnail shows the linked section; its back link, when present, opens the nightly report in a new tab.
- The meteor review shows the same card and thumbnail structure.
- A large night (49 events, 49 clips) loads with generated thumbnails; report size and load time are measured before and after (target: HTML under 5 MB, thumbnails lazy-loaded, under 60 KB each).
- No measurement, file link, filter, GIF control or `selenewatch:` link present before is missing after.

### Implementation and validation (18 December 2026)

Implemented in the report generators. A new shared module [report_cards](src/recording/report_cards.cpp) (header [report_cards.h](src/recording/report_cards.h)) holds the one implementation of clip grouping into events, thumbnail generation, the evidence summary and file list, the links line, per-trigger context and links, the findings index, the finding card and the gallery ordering/folding. `nightly_report.cpp`, `cli_report.cpp` and `meteor_filter.cpp` all use it. `event_metadata` records the ledger's frame count and first frame time for the evidence summary. [nightly_report_style.h](src/recording/nightly_report_style.h) holds the shared card CSS, the new-tab link helpers (now also on `selenewatch:` links and the batch open links) and the hash state script.

- **Thumbnails:** JPEG display copies at most 320 px on the longest side (quality lowered when needed to stay under 60 KB), generated at report-write time as `thumbs/<clip>__<stem>.jpg` in the watch folder for the nightly and batch reports (a strip crop of `00_overview.png` when the card shows the crop row; the marked trigger frame extracted from each `flash-*.html` worksheet) and as `<report-stem>_thumbs/` beside the meteor review page, so the replay stays read-only and never writes inside the watch. Existing thumbnails newer than their source are reused. Originals are never altered; cards and thumbnails link the originals. A missing or undecodable source is skipped, and a failed thumbnail falls back to the original file.
- **Cards:** the overview picture opens the full `00_overview.png` in a new tab; its displayed image is the thumbnail. The thumbnail row has Overview, Baseline, Event peak, Difference, the first six frame comparisons, Preview and each Flash worksheet; further comparisons sit inside **More frame comparisons**. The links line keeps Overview, Open SER, Show in folder, Clip metadata and Difference image, plus each worksheet's numbered chip and `trigger`, `evidence`, `curve`, `position` and `summary` anchors. Trigger rows link to their own `Frame N picture` comparison and `Flash sheet N` trigger anchor, and show the event.txt context line (threshold, standard or Enhanced shadows motion pass, stabilizer shift and state, mount correction yes/no). Artifact labels stay in the card tags with the other event tags. The evidence summary gives frames, duration, before/after counts, completeness, SER size, and the clip's files with sizes. Multi-clip events open their clip list and keep each clip's evidence.
- **Observer decision:** after reviewing the prototype the observer asked to remove the page-wide **Play all GIFs** button; it is gone. Each card keeps **▶ Play GIF** and brief events still play by themselves when there are few. The acceptance note "no GIF control missing" is therefore met by keeping the per-card control, not the removed global one.
- **Findings index and state:** the index table lists Event, Time (UTC), group badge, strongest σ, pixels, triggers, clips and tags; its links and the event-time ruler jump to the card in the same tab, open a folded sensor-hit group when needed and reset the filter. The selected view, open details and scroll position are kept in the address hash (`#view=…&y=…&open=…`), so refresh and Back restore them offline. In-page anchors stay in the tab; every other link carries `target="_blank" rel="noopener"`.
- **Batch report:** `batch_report.html` is the top-level report. Settings and summary stay at the top, followed by one section per recording with status, format, span, frames, K, auto-tune rows, source links, **Open evidence report** and **Recording details**, then — when its watch folder has clips — the recording's findings index and finding cards (same module as the nightly report, with per-recording anchor prefixes). In scan-only mode (or when no clips exist) the recording's candidate table is shown there. The global duplicate **Detected Candidates** table is gone. `recording-reports/<id>.html` is kept only as a compact recording-details page (metadata, source links, auto-tune rows) linked directly from the batch report in a new tab.
- **Flash worksheets and meteor review:** the worksheet's `← Nightly report` back link opens the report in a new tab, and its in-page section anchors stay in the tab. The meteor review uses the same cards, evidence summary, thumbnails and links (overview, SER, metadata, difference, GIF), with the same decision groups and counts.

Validation (18 December 2026, Release scratch build `out/build/feature86`):

- Test suites: `manual_capture` 25 passed (new `reportCardsShowThumbnailsEvidenceAndNewTabLinks` covering Moon flashes, shadows, sky and transit reports, thumbnails, originals unchanged, flash worksheet back link and the all-links-in-new-tabs rule; `flashWorksheetMeasuresTheNativeFrames` extended with the back link and link rule); `cli` 28 passed (new assertions in `scanOnlyAndFullModeFlashParity` for full-mode batch cards, thumbnails, one-click evidence and scan-only candidate rows, and in `batchReportLinksSourceFilesAndKFromReusesPriorK` for the link rule on batch and recording pages); `sky_extras` 31 passed (new `meteorReviewUsesTheFindingCardLayout`); `session_record` report tests, `sky` `linkedSkyClipsDoNotRepeatTheirHistory`, `lunar_atlas` `reviewRegressionTestsSmallDiskCacheUndatedAndMultiTrigger`, and `ui` batch report tests (`batchScansOnlyTheSelectedRecordings`, `batchRerunsCandidatesWithReusedKAndFreshFolder`) passed. `SkyExtrasTest::theDetectorFollowsALightIntoTheClipAndTheReport` and all report tests in `manual_capture` passed unchanged.
- Real session `session-20261216-160350-191` (110 events, 111 clips, 194 worksheets): first generation 18.4 s, second 0.6 s with cached thumbnails; `report.html` 953,881 bytes (under 5 MB); 880 thumbnails, 3.87 MB total, 1.9–16.5 KB each (under 60 KB); 990 lazy-loaded thumbnail images, all present; 0 non-anchor links without `target="_blank" rel="noopener"`; all 967 non-anchor hrefs of the previous report still present. 110 cards, 110 index rows (two jumps each), 96 sensor-hit events folded. The previous report is kept in local scratch `out/session-reports-backup/`.
- Transit watch `20261216-184356-436/transits` (49 events, 49 clips): 5.9 s first generation; `report.html` 353,027 bytes (previous 174,455); 345 thumbnails, 3.02 MB total, 3.3–16.7 KB each; 394 lazy-loaded thumbnail images present; 0 bad links; all 300 old hrefs still present; 49 cards and index rows; kind filters Brief 35 / Other 12 / Moving 2 preserved. Previous report backed up in the same scratch folder.
- Headless Chrome on the Moon report: `#view=review` restored to *10 of 110 events* with the Review button pressed and the folded group hidden; clicking Review wrote `#view=review…` and showed 10 of 110; clicking an index row reset to All events, showed 110, scrolled and kept the state hash; the card's GIF toggle played the preview; no page errors.
- Documentation updated: README (report navigation and flash evidence wording), MANUAL (findings index and card anatomy, trigger context, new-tab links, removed Play all GIFs, worksheet back link, `thumbs/` in the output folder, batch outputs), DEVELOPER (report cards, state hash, meteor review read-only thumbnails).
- Not run: full `Debug-x64` / `Release-x64` preset builds, the packaging presets and the real-window GUI end-to-end test (another agent was editing the time-lapse code in the same tree; all work was verified in a separate Release build directory).

## Feature-87 — Time-lapse quality graph, absolute quality filter, automatic blur size and alignment exclusion zone

*Requested by the observer on 18 December 2026 for **Process time-lapse**. Four additions to the processing dialog: a graph of the quality of the stacks, an absolute quality filter with a draggable line on that graph, per-stack automatic deconvolution blur size to match the best stack's sharpness, and an exclusion zone for automatic multi-point alignment where a moving shadow can throw off control points.*

### What was built

1. **Quality graph.** In **1. Frames & alignment**, a new plot (`StackQualityPlot`) draws each stack's saved `QUALSCOR` quality score in stack order. Kept stacks are filled teal, dropped stacks open red, the highest-quality stack is ringed gold, the selected stack is outlined and a manual override is drawn as a diamond. Clicking a point selects that stack in the stack list and preview. The plot follows the active filter, overrides, stack selection and theme (including Red night vision), and shows "No stacks loaded" when there are none. It uses the same stack-level scores that existing filters use and works on existing and future sessions.
2. **Absolute quality filter.** **Quality filter** gains **Minimum quality (absolute)**. A **Q ≥** value box sets the threshold and the graph shows it as a dashed draggable line labelled `Q ≥ <threshold> · <excluded> of <n> excluded`; dragging the line updates the threshold and the excluded count as it moves. The line can reach the padded graph edges, so dragging to the bottom keeps every stack and dragging to the top drops every stack below the threshold. The shared `evaluateStackQualityFilter` decision applies the threshold (`quality >= threshold`, inclusive) identically in preview and export, keeps manual per-stack overrides and the existing safety that always keeps the sharpest stack. The mode is saved as `absolute_minimum` with `minQualityAbsolute` in the run profile; profiles without them keep their earlier behaviour.
3. **Automatic deconvolution blur size.** Under **Deconvolution**, **Match the best stack's sharpness (auto blur size per stack)** (Gaussian and Moffat blurs only) keeps the observer's **Blur size** for the highest-quality stack and chooses each other stack's blur size between 0.3 and 8 px so its sharpened detail comes as close as possible to the best stack's sharpened detail. The target is measured on a detail-rich padded comparison area of the best stack (inner side up to 192 px, 24 px padding) after the observer's sharpening, using brightness-normalized Laplacian detail. The search samples a geometric grid of blur sizes and refines locally to within 2% of the target detail, reporting the chosen size, whether the target was reached, or why matching was unavailable (deconvolution off, star-image blur, stack size mismatch, too little detail). The preview shows the best stack's blur size, each stack's chosen size (or that only the closest match was found), or the unavailable reason; the preview and export use the same functions and the same per-stack sizes. A processing run writes the chosen sizes to `auto_blur_sizes.txt` beside the processed stacks, with the reference line marked `best stack, your blur size`, and marks closest matches or failures. The checkbox is saved as `matchBestBlurSize` in the profile.
4. **Alignment exclusion zone.** In **Auto multi-point (rigid, Moon)** mode, **Draw exclusion zone** lets the observer drag a box on the **Before** preview (drawn in orange, at least 8 × 8 px, labelled **Exclusion zone** on both previews); **Clear** removes it. Candidate control points whose template patch overlaps the zone are skipped. The zone is passed through the preview re-alignment cache key and the shared `RealignOptions` to the export, including the exporter's unsharpened-stack reader. It does not change the alignment reference. The row is hidden and its tools disabled outside Auto multi-point mode, and the zone is cleared when a new session opens.

### Files

- [timelapse_settings.h](src/timelapse/timelapse_settings.h), [timelapse_settings.cpp](src/timelapse/timelapse_settings.cpp): `QualityFilterMode::AbsoluteMinimum`, `SharpeningSettings::matchBestBlurSize`, `VideoToneSettings::minQualityAbsolute`, validation and profile JSON.
- [video_exporter.h](src/timelapse/video_exporter.h), [video_exporter.cpp](src/timelapse/video_exporter.cpp): absolute branch in `evaluateStackQualityFilter`; `RealignOptions::exclusionZone`; per-stack auto blur in `resharpenTimelapseSession` and the `auto_blur_sizes.txt` sidecar.
- [stack_processor.h](src/timelapse/stack_processor.h), [stack_processor.cpp](src/timelapse/stack_processor.cpp): optional `exclusionZone` in `realignStackToReference`; `AutoBlurTarget`, `prepareAutoBlurTarget`, `AutoBlurMatch`, `matchDeconvolutionBlurSize` and their crop/detail helpers.
- [stack_quality_plot.h](src/ui/widgets/stack_quality_plot.h), [stack_quality_plot.cpp](src/ui/widgets/stack_quality_plot.cpp): the new quality plot widget, with threshold dragging and stack-click signals.
- [resharpen_dialog.h](src/ui/resharpen_dialog.h), [resharpen_dialog.cpp](src/ui/resharpen_dialog.cpp): quality graph and absolute threshold controls, automatic blur checkbox and status text with preview cache, exclusion zone drawing/clearing/overlay and cache invalidation, export options.
- [CMakeLists.txt](CMakeLists.txt): adds the plot widget to `selenewatch_ui`.
- [timelapse_tests.cpp](tests/timelapse_tests.cpp), [ui_tests.cpp](tests/ui_tests.cpp): new tests below.
- Documentation: MANUAL (quality graph and absolute filter, exclusion zone, automatic blur size and sidecar), README (processing summary), DEVELOPER (Feature-87 implementation).

### Validation (18 December 2026)

- **New core tests** (all passed): `absoluteQualityFilterAndProfileRoundTrip` (inclusive threshold, overrides, keep-sharpest safety, profile JSON round trip and legacy defaults, negative threshold invalid); `realignExclusionZoneSkipsShadowArea` (zone skips control points, alignment stays accurate on a known warp, whole-frame zone falls back, FeatureBox unaffected); `autoBlurMatchesBestStackSharpness` (reference keeps base, blurrier stack picks larger blur size and gets closer, deterministic, sharper stack picks smaller, very blurry stack clamps to 8 px, Moffat works, off/star-image/mismatched stack refused); `resharpenSessionWritesAutoBlurSizes` (processing run writes reference and per-stack blur sizes to `auto_blur_sizes.txt`, blurrier stack picks a larger size, saved profile keeps `matchBestBlurSize`).
- **New UI test** `resharpenQualityGraphAutoBlurAndExclusion` passed: absolute filter visibility, dragging the threshold line updates the threshold and excluded counts, typed thresholds and keep-sharpest safety, graph mode switch hides the line; checking automatic blur shows best-stack and per-stack status with a larger blur size for the blurrier stack, switching stacks restores it; exclusion zone drawing, clear state, labels and FeatureBox hiding/disabling; existing dialog RAM/probe sharing test passed.
- **Debug suites:** full build and CTest 34 suites; 33 passed, including `timelapse` (63 pass, 1 skipped for missing `SELENEWATCH_SHARPEN_FITS`), `ui`, `preview`, `manual_capture`, `cli`, `sky_extras`, `session_record`. The only failure was `dependency_rules` reporting undocumented structs: my `AutoBlurMatch` documentation was corrected, and the pre-existing missing comment on `FilteredClip` in `src/recording/report_cards.h` was added; `dependency_rules` then passed 5/5.
- **Release suites:** `Release-x64` build succeeded; full CTest ran 33/34 passed, with only the same pre-existing `dependency_rules` failure for `FilteredClip`; after adding that missing comment, `dependency_rules` passed 5/5 in both Debug and Release. The Feature-87 `timelapse` and `ui` tests passed in Release as well.
- **Real Windows GUI E2E:** `tests/gui_e2e_test.ps1` passed in PowerShell 7 (`pwsh`) with isolated settings and temporary output: synthetic Moon, Sky, Fixed camera time-lapse + processing + rebuild, and real lunar recording stages; screenshots inspected in `out/gui-e2e/` (including `04_process_timelapse.png` and `05_real_moon_timelapse.png`). (The script uses `Get-FileHash`, which the installed Windows PowerShell 5.1 did not expose, so run it with `pwsh`.)

## Feature-88 — Event cards, a page per event, the flash light curve in C++, and no meteor review

*Requested by the observer on 18 December 2026, for every report type (Moon flashes, Moon / Sun shadows, Sky, the time-lapse transit watch and the CLI batch report). The design was settled over several mock-ups: first collapsible sections under a large overview, then one card per row, then compact cards side by side. Opening the **Triggers & evidence** section of a compact card changed the whole page's layout, so the evidence moved to a separate page per event, opening in a new tab. The observer also asked that the trigger images use the full-resolution comparisons, that the flash worksheet be shown prominently, that its light curve sit on its own line at a small size, that the worksheet's headline numbers be computed in C++ rather than in the page, and that the review functions be removed from the report: "the report should show an automatic assessment if possible", and the observer keeps an event by copying its folder.*

### Decisions

1. **Compact cards in a responsive grid.** The report is a grid of cards (columns at least 400 px wide; the page uses up to `min(96vw, 2300px)`), so two or more events fit in a row depending on the screen. Each card always shows the full overview, as a copy at most 640 px on its longer side and 200 KB. Clicking it opens the full overview in a new tab.
2. **Play GIF on the card.** **▶ Play GIF** swaps the overview for the clip's preview GIF in place, and **■ Stop GIF** restores it. The report no longer starts the GIFs of brief events by itself, since in place they would hide the overview.
3. **A page per event.** **Event details ↗** opens `events/event-NNNN.html` in a new tab. The page has the overview and the event's facts at the top, then collapsible sections. **‹ Previous event** and **Next event ›** (and the ← → keys) follow the report's order, and **← Observing report** (or **← Batch report**) returns to the report.
4. **Triggers grouped by frame with the full-resolution comparison.** In **Triggers & evidence**, each trigger frame shows its comparison picture at full size (scaled by the browser if needed), captioned "Frame F · n triggers", and below it each trigger's measurements. A darkening trigger shows its fall in ADU, and a large-change trigger the share of the unmasked pixels that changed. A flash trigger is followed by its worksheet panel.
5. **A prominent flash worksheet panel.** Each worksheet gets a panel with the worksheet's image, a 3× view around the aperture, four headline numbers (peak SNR, peak excess with its uncertainty, 3σ photometric range, integrated 3σ excess), the flash support, the neighbour frames, the quality flags, the lunar position and the 3σ range. A small light curve (360 × 80 px) sits on its own line, with the zero line, the 3σ line and the trigger frame marked. The worksheet itself keeps every detail; the panel links to it and to its evidence, light curve, lunar position and measured summary sections.
6. **The light curve and headline numbers computed once, in C++.** The worksheet page used to compute the baseline, excess, 3σ range, peak and integrated excess in JavaScript, so the report could not show them. They now come from one C++ implementation, written into the worksheet when it is saved; the worksheet page displays the stored values. The report reads them, or computes them the same way for a worksheet saved before this change.
7. **The meteor review removed.** The `--meteor-review` command and its gallery are removed. The live **Only keep meteors** filter keeps the same classifier, and the report shows its decisions; the classifier's `Review` decision (still written so in `event.txt`) is shown as *Uncertain*. The offline gallery's only use was to try the filter on a past night before trusting it live (the [14 December replay](docs/sky-replay-20261214.md) and the Feature-80 field validation item). The observer decided on 18 December that the live filter is what matters and that nothing else needs the offline tool; the field validation item now uses the report's **Filtered clips and reasons** instead.

### What was built

- **Cards** (`writeEventCard`): overview link, hidden GIF source, title and **▶ Play GIF**, group badge and facts, a tags line, and a summary line: "N triggers on F frames · strongest X σ · K flash worksheets", the recording facts (frames, duration, completion), and for flash events the best worksheet peak SNR. A multi-clip event says "N clips, t1 – t2 UTC". **Event details ↗**, and for a single-clip event **Open SER · Show in folder · Clip metadata**.
- **Event pages** (`writeEventPages`): the navigation bar, the header (overview, title, facts, tags, summary, quick links, **▶ Play GIF**), and the sections **Meteor filter** (sky), **Pictures (n)** (baseline, event peak, difference, comparisons without a trigger, preview), **Triggers & evidence**, **Motion** (when the event is Moving or a trigger lies on the moving track), **Recording** (the clip's facts) and **All files** (a SER or AVI is named but not linked). An event of several clips has one part per clip, "Clip at … UTC". Pages left over from an earlier report are removed. Links to the evidence open in a new tab, except the page's own navigation.
- **Report order** (`galleryBlocks`): a flash report is one block; other reports go by group (Brief, Wide, Other, Moving) and rank (Strong, Plain, Sensor hit), as the cards already were; the event pages follow the same order.
- **Worksheet digest:** the panel's numbers are cached in `thumbs/<clip>__flash-N.json` and refreshed when the worksheet is newer; the worksheet's picture is copied to `thumbs/<clip>__flash-N_page.jpg` (720 px).
- **Light curve** ([flash_light_curve.h](src/recording/flash_light_curve.h), [flash_light_curve.cpp](src/recording/flash_light_curve.cpp)): `flashCurve` ported from the worksheet's `calculate`, `measuredRange` and `candidate`, in the same order of summation. The pre-onset baseline is the mean of the frames before the onset whose aperture is below the ceiling (none for a continuation clip); the excess variance is σ²·(1 − 2/n for a baseline frame) + Σσ²/n²; a frame passes at ≥ 3σ when it is not at the edge and σ > 0; the 3σ range grows from the trigger frame and stops at a gap (a frame-number jump or a change in the source's drop count); the peak is the largest excess in the range, or in the whole clip when there is none. `flash_photometry` stores `photometry` in the worksheet data: the rule, `gap_before` for each frame, and per channel the baseline, its frame count and temporal RMS, the excess, σ and SNR arrays, the range, the peak, its basis and temporal SNR, the integrated excess and the ceiling and gap flags. The worksheet page's light-curve and candidate CSV files are unchanged; the candidate CSV leaves the stored `photometry` out.
- **Shadows:** a darkening trigger shows its fall in ADU; thresholds are printed rounded (15.3 σ, not 15.300000000000001 σ).
- **Removed:** the strip of thumbnails and inline pictures on the report's cards and their CSS, the automatic GIFs of brief events, `writeMeteorReview` and `--meteor-review`.

### Files

- [report_cards.h](src/recording/report_cards.h), [report_cards.cpp](src/recording/report_cards.cpp): cards, event pages, worksheet digest and panel, report order; `Gallery::uncertain` replaces `review`; `Assets` gains `reportPath` and `reportName`.
- [nightly_report.cpp](src/recording/nightly_report.cpp), [cli_report.cpp](src/cli/cli_report.cpp): write the event pages; "Meteor filter · X likely · Y uncertain, kept · …".
- [nightly_report_style.h](src/recording/nightly_report_style.h): grid, card, event page and worksheet panel CSS; `reportCardJs` for **Play GIF**.
- [flash_light_curve.h](src/recording/flash_light_curve.h), [flash_light_curve.cpp](src/recording/flash_light_curve.cpp) (new), [flash_photometry.cpp](src/recording/flash_photometry.cpp), [flash_review.html](src/recording/flash_review.html), [CMakeLists.txt](CMakeLists.txt).
- [meteor_filter.h](src/recording/meteor_filter.h), [meteor_filter.cpp](src/recording/meteor_filter.cpp), [main.cpp](src/app/main.cpp): the meteor review removed; [event_metadata.h](src/recording/event_metadata.h) comment.
- Tests: [manual_capture_tests.cpp](tests/manual_capture_tests.cpp) (new `flashLightCurveGivesTheHeadlineNumbers`; the report tests read the report with its event pages), [sky_extras_tests.cpp](tests/sky_extras_tests.cpp) (`meteorReviewUsesTheFindingCardLayout` replaced by `eventCardLinksToItsEventPage`), [session_record_tests.cpp](tests/session_record_tests.cpp), [cli_tests.cpp](tests/cli_tests.cpp).
- Documentation: MANUAL (finding an event and its evidence, the output folders `events/` and `thumbs/`, the flash worksheet, the meteor filter, the CLI outputs), README (report summary), DEVELOPER (Feature-88 report pages, the light curve, the meteor filter section replacing Meteor review), [sky-replay-20261214.md](docs/sky-replay-20261214.md), and the Feature-80 field validation item in [features.md](features.md).

### Validation (18 December 2026)

- **New tests** (passed): `flashLightCurveGivesTheHeadlineNumbers` (a known flash on a flat baseline, a frame-number gap and a drop-count gap that stop the range, a saturated aperture, a frame below 3σ, the image edge, a continuation clip with no baseline, a missing channel, and the stored round trip); `eventCardLinksToItsEventPage` (card, overview copy under 200 KB, GIF source, details link, page navigation, pictures, the full-size comparison, new-tab evidence links, stale page removed). The worksheet test checks the stored photometry.
- **Debug suites** (an observing session was running from a packaged build, so Debug only, `-j 2`): full build; CTest without `e2e` and `desktop`, 34 suites, run in batches because memory was short. 33 passed; `timelapse` failed once under parallel load, then passed on its own (63 passed, 1 skipped) and on a CTest rerun. Its failing check was not captured; this feature does not change time-lapse code. `manual_capture` 26/26, `sky_extras` 31/31, `session_record` 28/28, `cli` 28/28, `dependency_rules` 5/5.
- **The C++ light curve against the old page script:** on all 194 worksheets of the 16 December Moon watch, the light-curve and candidate CSV files made by the previous worksheet page from the frame data and by the new page from the stored values were byte-identical (194 channels, 182 with a 3σ range). A rebuilt worksheet opened in headless Edge shows the stored numbers.
- **Real sessions** (copies in a scratch folder, the SER files hard-linked and only read; the originals untouched): the 16 December Moon flash watch (111 clips, 194 worksheets rebuilt with `SeleneWatchFlashReplay`, 110 events and pages), the 14 December Fast sky watch (271 clips, 209 events and pages) and the 16 December transit watch (49 events and pages), reported with `SeleneWatch --nightly-report`. Headless Edge screenshots checked the cards in the grid, a flash event page with its worksheet panels, a sky event page with **Motion** and parts per clip, and a shadows page with the fall in ADU. These reports name the observer and site and were kept local.
- **Not run:** a Release build and the desktop GUI E2E test, because of the observing session.

## Feature-89 — In-app SER recording viewer and animated GIF export from reports

*Requested by the observer on 18 December 2026: from a report, open a SER recording in SeleneWatch instead of (or beside) the configured Windows program, play it with brightness levels and an asinh stretch, zoom with the mouse wheel and drag to pan like the time-lapse processing previews, draw a crop rectangle at the current zoom, select start and stop frames intuitively, and export an animated GIF.*

### Decisions

- **Report link:** add **Open in SeleneWatch** beside the existing **Open SER**; the external Open SER link continues to open the configured Windows program. The viewer opens only SER files (the observer noted SeleneWatch generates SER files); AVI report links get no viewer option.
- **GIF output:** the Export GIF… button opens a Save dialog suggesting `<stem>_clip.gif` beside the recording; the observer chooses the final path. The source SER and report files are never changed.
- **Tone and crop:** the viewer reuses the time-lapse processing preview widget (`PreviewWidget`) for wheel zoom, drag pan and the Fit / 100 / 200 / 400% controls; the crop is recorded with its frame rectangle and its screen size at the zoom at which it was drawn, like the time-lapse Export crop.
- **Playback:** played at the SER frame rate capped at 30 fps for viewing; Loop selected frames repeats the Start–End range. The timeline is a custom two-handle range bar; Start/End spin boxes and Set start/Set end offer precise and one-click choices.

### What was built

- **Report link** `selenewatch:view?file=…` in [report_links](src/recording/report_links.cpp): accepted only for an existing `.ser` file inside a watch folder (or listed in a batch summary for batch links). `main.cpp --open-link` opens `ClipViewerDialog` directly (without the main window) for View links; Open and Show keep their existing external behavior. **Open in SeleneWatch** is added on report cards, event pages, flash worksheet navigation/files, nightly continuous recordings, and CLI batch SER recording rows.
- **Tone mapping** in `stack_processor`: `toneMapFrameToImage` converts a raw mono, RGB or Bayer `Frame` into an 8-bit Grayscale8/RGB888 image using the same Gamma or colour-preserving Lupton Asinh formula as time-lapse processing, with optional crop and Lanczos output size; `resolveFrameAutoStretchLevels` derives normalized black/white levels from the first frame's 0.1–99.9% sample range.
- **Viewer dialog** `ClipViewerDialog` in [clip_viewer_dialog](src/ui/clip_viewer_dialog.cpp): opens the SER with `SerReader` and reads frames on demand; displays the current frame through `PreviewWidget`; Play/Pause, frame stepping, timeline seeking and Loop selected frames; Start/End range spin boxes (1-based), Set start/Set end and the two-handle `ClipTimeline` ([clip_timeline](src/ui/widgets/clip_timeline.cpp)); Auto stretch black/white, manual Black/White level with sliders, Gamma or Asinh (colour-preserving) stretch curve with Gamma/Asinh controls; Draw GIF crop/Clear with live size/magnification readout and below-100% or changed-zoom warnings; GIF frame rate (default from the recording rate, capped at 30) and Export GIF… Save dialog.
- **GIF exporter** `exportSerClipGif` in [clip_gif](src/timelapse/clip_gif.cpp): reads only the selected zero-based frame range from the SER, applies the current stretch and crop/output size, and streams the frames to FFmpeg through `encodeStreamWithFfmpeg` as a looping palette-optimized GIF. A cropped GIF keeps its drawn size; an uncropped GIF is limited to 800 px wide. Invalid ranges, non-SER paths and missing FFmpeg return an error and do not leave a target GIF.
- **Documentation:** MANUAL (report links, recording viewer controls, crop/GIF behavior, batch links), README (report summary), DEVELOPER (Feature-89 architecture), and this record.

### Files

- [report_links.h](src/recording/report_links.h), [report_links.cpp](src/recording/report_links.cpp): `ReportLinkAction::View`, SER-only validation.
- [nightly_report_style.h](src/recording/nightly_report_style.h), [nightly_report.cpp](src/recording/nightly_report.cpp), [report_cards.cpp](src/recording/report_cards.cpp), [flash_photometry.cpp](src/recording/flash_photometry.cpp), [cli_report.cpp](src/cli/cli_report.cpp): Open in SeleneWatch links and updated hints.
- [main.cpp](src/app/main.cpp): view links open the standalone viewer.
- [stack_processor.h](src/timelapse/stack_processor.h), [stack_processor.cpp](src/timelapse/stack_processor.cpp): `toneMapFrameToImage`, `resolveFrameAutoStretchLevels`, `frameToLinearMat`.
- [clip_gif.h](src/timelapse/clip_gif.h), [clip_gif.cpp](src/timelapse/clip_gif.cpp): SER frame-range GIF exporter.
- [clip_viewer_dialog.h](src/ui/clip_viewer_dialog.h), [clip_viewer_dialog.cpp](src/ui/clip_viewer_dialog.cpp), [clip_timeline.h](src/ui/widgets/clip_timeline.h), [clip_timeline.cpp](src/ui/widgets/clip_timeline.cpp): viewer dialog and timeline widget.
- [CMakeLists.txt](CMakeLists.txt): new sources.
- Tests: [timelapse_tests.cpp](tests/timelapse_tests.cpp) (`clipViewerToneMappingAndGifExport`), [ui_tests.cpp](tests/ui_tests.cpp) (`clipViewerPlaysStretchesCropsAndExportsGif`), [manual_capture_tests.cpp](tests/manual_capture_tests.cpp) (view link validation and report link output), [cli_tests.cpp](tests/cli_tests.cpp) (batch Open in SeleneWatch).

### Validation (18 December 2026)

- **New core test** `clipViewerToneMappingAndGifExport` passed: grayscale black/white clamping, Gamma brightening, Asinh differing from Gamma, crop and output scaling, RGB colour-preserving Asinh, auto stretch levels, GIF export of a selected 2-frame range with crop/output size (GIF signature, size 80 × 48), source SER bytes unchanged, and invalid range rejected without output.
- **New UI test** `clipViewerPlaysStretchesCropsAndExportsGif` passed: playback advances and pauses, frame stepping, dragging the timeline end handle, Auto stretch enabling/disabling manual levels, Asinh curve showing the Asinh field and changing the image, 200% zoom, drawing a 20 × 12 crop yielding a 40 × 24 GIF at 200%, Set start/Set end range selection, GIF export with crop verified by QImageReader, and Clear crop restoring whole-frame status.
- **Report tests:** `manual_capture` 26/26 (including new `view` validation for watch and batch links, SER accepted, AVI rejected, card/event-page Open in SeleneWatch links), `cli` selected report tests passed, `sky_extras` `eventCardLinksToItsEventPage` passed, `dependency_rules` 5/5.
- **Full Debug suite:** full build and CTest 34/34 suites passed (including `timelapse`, `ui`, `manual_capture`, `cli`, `sky_extras`, `session_record`, `preview` and `dependency_rules`).
- **Not run:** Release build, Release CTest and the desktop GUI E2E, because an observing run was active from a packaged build while this work was verified (Debug offscreen only, `-j 2`).

## Feature-90 — Flash evidence: aligned background-removed and lunar-surface rows with shared stretches

*Requested by the observer on 18 December 2026: in the flash evidence worksheet the before, trigger and after tiles were each stretched on their own and looked very different at the same place on the Moon. After a demo on two real events, the observer chose both rows: **Aligned background + shared ±7σ** and **Aligned surface, shared stretch**, each with a title and an explanation, and keeping the existing background comparison (the means) below.*

### Decisions

- **Two titled rows with explanations**, each showing the seven 17 × 17 pixel tiles around the expected position (−3, −2, −1, Trigger, +1, +2, +3):
  1. **Aligned background removed · shared ±7σ stretch:** each frame is bilinearly aligned to the trigger frame, then the median of the aligned control frames and the ring sky are removed. All seven tiles share the same ±7σ noise scale (`7 × noise`), so brightness changes compare directly and out-of-range values clip at white or black.
  2. **Aligned lunar surface · shared stretch:** the same aligned 17 × 17 raw pixels before background removal, shown with one shared ADU display range derived from the six quiet neighbour frames (0.5–99.5% quantiles plus 5% padding), so the same lunar features look alike in the quiet frames and a bright flash clips to white.
- **Keep the means below:** the **Compare with the background** row stays below the two new rows with Mean before, Mean after, Typical control and Highest control, now at the aligned residual and the same shared ±7σ scale as the first row, with the two three-frame averages still excluding the trigger.
- **Measurements stay unchanged:** the Feature-81 photometric measurement (fixed-sensor control background, noise, fitted amplitudes, σ values, exceed counts and support) keeps its original definition and values, so stored support, verdicts and confidence are unaffected. Alignment and shared stretches affect only the displayed residual tiles, surface tiles, before/after stacks and control examples.
- **Fallback:** if the seven sequence-frame alignments are unreliable or exceed 4 px, the worksheet keeps fixed sensor positions and labels the tiles accordingly. Control frames whose shift fails individually fall back to zero shift. Older stored worksheets without surface fields say those tiles were not stored.

### What was built

- **Aligned evidence in [flash_neighbours.cpp](src/recording/flash_neighbours.cpp):** bilinear frame sampling (`frameAt`), aligned patch extraction (`alignedPatch`), aligned background subtraction with ring sky (`subtractBackground`, `alignedResidual`) and the unchanged fixed-sensor photometric path (`residual`). When aligned, the function measures the shifts of the control frames, builds their aligned median background, and stores aligned background-removed residuals in `sequence[].tile`, `before`, `after` and `examples`. It also stores the seven aligned raw tiles in `surface` and their shared display limits in `surfaceLow` and `surfaceHigh`. The photometric background, `noise`, `sigma`, `exceed`, `support`, `bump` and `fading` keep the Feature-81 values.
- **Worksheet in [flash_review.html](src/recording/flash_review.html):** the single strip is replaced by two titled rows with explanatory notes (`#residualNote`, `#surfaceNote`) and strips (`#flashStrip`, `#surfaceStrip`), followed by the kept **Compare with the background** heading, note, strip and scale/control notes. The script uses the shared residual stretch for sequence, means and examples and the shared quiet-frame stretch for surface tiles, explains the shared scales, and adjusts wording when alignment is unavailable. Older worksheets without `surface` remain readable with a note.
- **Documentation:** MANUAL (Flash evidence section with the two rows and kept comparison), README (flash evidence summary), DEVELOPER (Lunar flash evidence algorithm and fields), and this record.

### Files

- [flash_neighbours.h](src/recording/flash_neighbours.h), [flash_neighbours.cpp](src/recording/flash_neighbours.cpp): aligned control background, aligned residual/surface tiles, shared surface range, preserved measurement path.
- [flash_review.html](src/recording/flash_review.html): two titled evidence rows, shared stretches, notes and kept background comparison.
- Tests: [session_record_tests.cpp](tests/session_record_tests.cpp) (surface row shape and shared range), [manual_capture_tests.cpp](tests/manual_capture_tests.cpp) (worksheet titles and kept comparison row).
- Documentation: [MANUAL.md](MANUAL.md), [README.md](README.md), [DEVELOPER.md](DEVELOPER.md), and this record.

### Validation (18–19 December 2026)

- **Core test:** `flashNeighboursFollowTheMoonAndExcludeTheTrigger` in the `session_record` suite passed, including the new assertions that `surface` has seven 289-pixel tiles and `surfaceHigh > surfaceLow`.
- **Worksheet tests:** `manual_capture` 26/26 passed, including the titles of both new rows and the kept **Compare with the background** heading.
- **Real event replay:** a scratch copy of the real clip `20261218-204049-465` (SER hard-linked and only read; original untouched) rebuilt with `SeleneWatchFlashReplay`. The original and rebuilt worksheets had the same noise (0.47) and identical σ values for all seven frames (1.54, 1.90, 1.93, 195.14, 21.23, 3.60, 1.94), with unchanged shifts; the shared surface range was 32.4–45.5 ADU. A headless Edge screenshot of the rebuilt worksheet confirmed the two titled rows and explanations, the kept background comparison row below, and the aligned tiles rendering as intended.
- **Full Debug suite:** full Debug build and CTest 34/34 suites passed offscreen (1394 s total; `session_record` 19 s, `manual_capture` 4 s, `ui` 360 s, `cli` 284 s).
- **Not run:** Release build, Release CTest and the desktop GUI E2E, because an observing run started from the packaged build during this validation pass (Debug offscreen only).


## Feature-91 — Time-lapse processing: adjustable automatic alignment points, After histogram and removal of automatic blur matching

*Requested by the observer on 19 December 2026 for **Process time-lapse**: add controls for the spacing and rectangle size of the automatic alignment points and show where they fall on the Before image; remove the deconvolution option that tried to match the best stack's sharpness because it did not work reliably; and add a histogram below the After image that follows processing, stretching and brightening changes.*

### What was built

- **Automatic alignment point controls (Auto multi-point).** In **1. Frames & alignment**, the Auto multi-point mode now has **Point spacing (px)** and **Rectangle size (px)** spin boxes with **Auto** (0) as the default. **Point spacing** sets the approximate distance between grid control points in reference pixels; small values are capped at 120 points per stack. **Rectangle size** sets the side of the square template patch around each point (8–256 px; odd values round down to an even number; large values are limited to fit the frame). **Auto** keeps the existing adaptive grid (about six across by five down on a large frame, four or five on a smaller one) and 32–64 px patches, so earlier results are unchanged. The two controls are shown only in Auto multi-point mode and are disabled while an export runs.
- **Alignment points drawn on the previews.** The control points chosen on the reference stack are drawn as green rectangles with centre dots on the **Before** preview when the reference stack is shown (the default), and in the preview's legend as **Alignment points (N)**. When another stack is selected, its matched control-point patches are drawn on **Before** and the reference patches on **After**. The exclusion zone is still shown and labelled separately. Changing spacing, rectangle size, the reference stack or the exclusion zone recomputes the points and the alignment preview.
- **Removed automatic blur matching.** The **Match the best stack's sharpness (auto blur size per stack)** checkbox and its status text are gone, along with the preview cache and per-stack matching code, the `prepareAutoBlurTarget` / `matchDeconvolutionBlurSize` functions, `SharpeningSettings::matchBestBlurSize` and the `auto_blur_sizes.txt` sidecar. Old profiles that still carry the `matchBestBlurSize` key load normally because unknown profile JSON keys are ignored. The remaining deconvolution controls (blur shape, size, limb measurement, iterations, regularisation, deringing) are unchanged.
- **After histogram.** A new **After histogram** group sits directly below the **After** preview. It plots a 256-bin histogram of the displayed After image from 0 to 255 (mono or colour luminance) and shows the shares of pixels at 0 and 255 and the median brightness. It updates with every change to sharpening, stretching, brightness levelling, gamma/asinh, dual-region settings, re-alignment or stack selection, and shows **No preview** when no stack is loaded.

### Files

- [stack_processor.h](src/timelapse/stack_processor.h), [stack_processor.cpp](src/timelapse/stack_processor.cpp): `selectAutoPoints` internal selector shared by `realignStackToReference` and the new `autoMultiPointControlPoints`; new optional `pointSpacing` / `pointRectangleSize` parameters; `SessionAlignResult::sourceControlPoints`; removed `AutoBlurTarget`, `prepareAutoBlurTarget`, `AutoBlurMatch`, `matchDeconvolutionBlurSize` and their detail helpers.
- [timelapse_settings.h](src/timelapse/timelapse_settings.h), [timelapse_settings.cpp](src/timelapse/timelapse_settings.cpp): removed `matchBestBlurSize` serialization while still ignoring the old JSON key.
- [video_exporter.h](src/timelapse/video_exporter.h), [video_exporter.cpp](src/timelapse/video_exporter.cpp): `RealignOptions::autoPointSpacing` and `autoPointRectangleSize` passed to preview and export re-alignment; removed automatic per-stack blur-size search and `auto_blur_sizes.txt`.
- [preview_widget.h](src/ui/preview_widget.h), [preview_widget.cpp](src/ui/preview_widget.cpp): `setControlPoints` overlay and legend entry, `controlPoints()` accessor.
- [histogram_plot.h](src/ui/histogram_plot.h): `histogram()` accessor for the displayed histogram.
- [resharpen_dialog.h](src/ui/resharpen_dialog.h), [resharpen_dialog.cpp](src/ui/resharpen_dialog.cpp): spacing/rectangle spin boxes, point overlay and cache, removal of the automatic blur UI/cache, After histogram box and displayed-image histogram calculation.
- [timelapse_tests.cpp](tests/timelapse_tests.cpp), [ui_tests.cpp](tests/ui_tests.cpp): new and updated tests; removed automatic blur tests.
- Documentation: README (processing summary), MANUAL (Auto multi-point controls and preview points, After histogram, removed blur option and `auto_blur_sizes.txt`), DEVELOPER (Feature-87 paragraph updated; Feature-91 architecture paragraph added).

### Validation (19 December 2026)

- **Core tests:** `timelapse` full Debug suite: 63 passed, 1 skipped (the opt-in `sharpeningTimesOnARealStackIfGiven` needs `SELENEWATCH_SHARPEN_FITS`). New `autoMultiPointControlPointOptions` verified automatic patch size, explicit rectangle size (including odd rounding), spacing (sparse and 120-point cap), exclusion-zone skipping, alignment accuracy with custom spacing/size (`shift`, `rotation`), and matched source control-point rectangles for both rotation and shift-only fits. `realignStacksFeatureBoxAndAutoMultiPoint` now also runs an export with custom spacing and rectangle size. `absoluteQualityFilterAndProfileRoundTrip` still loads a legacy profile containing `matchBestBlurSize` and the earlier quality-filter defaults.
- **UI tests:** `resharpenQualityGraphAlignmentPointsAndHistogram` passed (controls visible only in Auto multi-point mode, overlay points on Before/After, rectangle size and spacing updates, per-stack matched points, exclusion-zone skipping, Feature-box clearing the overlay, After histogram below the After image and changing with gamma); existing resharpen tests (`resharpenWaveletsAsinhAndDualRegionControls`, `resharpenDialogSharesFitsBoundsRamAndProbesOffGuiThread`, `resharpenCancelWhileChoosingReference`) passed. `dependency_rules` passed 5/5.
- **Full Debug suite:** full Debug build (77/77 targets) and CTest 34/34 suites passed offscreen in 659.61 s (`timelapse` 21.76 s, `ui` 344.79 s, `cli` 268.77 s, `dependency_rules` 0.34 s).
- **Build and environment:** Debug build only (`-j 2`), with offscreen tests, because an observing run from the packaged Desktop build was active. Release build, Release CTest and the real-window GUI end-to-end test were not run.


## Feature-92 — Flash classification: sensor hits by shape, sharpness without a width, light-curve shape, one trigger per clip cut, per-trigger counts and lines across the watch

*Requested by the observer on 19 December 2026, after running a colleague's simulated lunar impact video (`Many_flashes_lunar_faint_bg_B12_flash_on_surface_seeing.avi`, 75 injected flashes, report of session 20261218-204037-338) through SeleneWatch: "when we characterize something as a sensor hit, usually it means it has a very, very high sigma, like most of the pixels are really saturated ... I think we do not see [that] on the low sigma faint simulated lunar impacts that we detect." Claude went through the report and proposed six changes; the observer asked for all of them, then for the report to be regenerated with the old one kept.*

### What the report showed (evidence)

- **Sensor hits.** 19 of the 74 detected triggers were labelled *looks like a sensor hit*. All 19 were injected flashes. Their only reason was *the same sensor pixel fired N times earlier*: the simulator reuses five positions every 20 s on a Moon that does not move on the sensor. They had 5–7% of their light in one pixel and 5.7–16.2 σ, and sharpness was not tested (`point_width: not known`). In the real Moon watch of 16 December 2026 (limb width 7.99 px, limit 7%), all 168 sensor hits were *sharper than a point of light tonight*: median 33% of the light in one pixel (6–77%), median 44.5 σ; 105 of them also had a streak or several spots.
- **Strong without a flash's light curve.** The one trigger that was no injected flash (frame 3699, (236, 246), 2 px at 5.58 σ) was a *strong candidate*: its light rose and fell over ten frames (40, 44, 48, 55, 57, 57, 57, 49, 45, 40 ADU). From flash 23 on, bright two-frame fading flashes lost *strong* only because their pixel had fired before.
- **Clip cuts.** Seven flashes (frames 780, 1380, … 4380) fell on the frame where a clip reached its 10 s maximum. The full clip judged each with no following frame (*adjacent frame unavailable*, unclassified); the next clip carried the same flash as a continuation, which is not spot-checked. The report showed 81 triggers for 74 detections.
- **Contradicting tags.** Each event was one clip of about eleven unrelated flashes, and its tags were the union of every trigger's: event 6 listed *strong candidate*, *looks like a sensor hit*, *no clear neighbouring light*, *review neighbouring light*, *limited flash evidence* and *unclassified*, with the detection method names. The selections counted events (High confidence 2, Review 5, Moving 1).
- **Moving depended on clip cuts.** Flashes 73–75, three triggers 1 s apart on a line, were a moving track; flashes 66–70, five on a line, evenly timed, were not, because the line had to carry most of its clip's triggers.

### What was built

1. **Sensor hits by shape** ([spot_checks](src/recording/spot_checks.cpp)). `judgeSpot` calls a one-frame spot (both neighbours checked) a sensor hit only when its shape is one a point of light from the sky cannot have: sharper than the sharpness limit, or a streak (elongation ≥ 2). Another spot on the same frame and `pixel_fired_before` are reported as facts and are no reason on their own; the repeat no longer keeps a flash from *strong* either. `checkSpot` also counts the 5 × 5 box pixels at full scale on the trigger frame (`SpotCheck::saturatedPixels`, `spot_saturated_px` in `event.txt`, *N pixels at full scale* in the facts): a supporting fact, not a rule, because a bright real flash can saturate and a faint hit need not.
2. **Sharpness without a width.** `sharpnessLimit` always gives a limit on a Moon clip: with tonight's width as before (`kWidthAllowance` × width, or the diffraction floor); without it, the diffraction limit when aperture, focal length and pixel size are entered, otherwise `kNarrowestPointPixels` = 1 px, which puts at most 58% of a point's light in one pixel (a hot pixel puts 60% or more). `SharpnessLimit::widthKnown` says which; the facts name the basis (*no sharper than a point of light 1 px wide (no seeing width)*, *sharper than the telescope can focus a point of light …*). `point_width:` now records the limit in every case (`not known; limit_fwhm_px=1.00 limit_peak_share=0.580 limit=one_pixel`). `judgeSpot` takes the `SharpnessLimit`.
3. **Strong needs a flash's light curve.** A strong candidate must be brightest on its first or second lit frame (`kMaxRisingFrames` = 1: the second when the flash began late in the first exposure). Light that rises for longer is reported as *brightening over N frames before its peak* and is not strong. On the real 13 December limb clip 20261213-161908-366 this removes the horn trigger that `CliTests::moon20261213Replay` kept as a known wrong *strong* (509, 1244, 1690, 921, 625, 305 ADU), so that expected failure is gone.
4. **A flash on the frame that fills a clip starts the next clip** ([event_capture](src/capture/event_capture.cpp)). On the Moon (clips that start with their own history), when a new candidate appears on the frame at which the open clip reaches **Maximum after trigger** or its memory allowance, the open clip is handed off without that frame and the next clip starts with the flash as its own first trigger, whose history holds the frame and which goes on to the frames after it (`fullReason`, `manualTailOpen`, `manualContinuation`). The next clip still records `continuesClipTriggeredAt`, and an open manual save is carried over as before. A light that keeps firing without a new candidate continues as before. Sky clips are unchanged.
5. **Per-trigger counts and views** ([report_cards](src/recording/report_cards.cpp), [nightly_report](src/recording/nightly_report.cpp)). `tagsOf` keeps only what the clip shows as a whole (test signal, partial, frame gap, sensor and detector warnings, manual save, guide pulse), without spot labels, worksheet tags or the detection method. `verdictLines` counts the event's flash triggers on the card, the event page and the findings index: *12 flash triggers: 1 strong candidate · 4 look like sensor hits · 7 unclassified; 2 repeat at one place* and *Flash worksheets: 1 high-confidence candidate · 5 review neighbouring light*. `viewOf` gives each flash trigger one view (moving track; high; review; other, or moving in a Moving event) and `setFlashViews` puts an event in every view one of its triggers is in, with `viewTriggers`; each selection button shows its events and then its triggers (*High confidence 2 3 triggers*). A strong flash where the same sensor pixel fired before (*repeats at one place*, a new per-trigger tag) is reviewed, not high confidence. An all-sensor-hit event stays out of the fold when one of its triggers is in High confidence, Review or Moving.
6. **Lines of triggers across the watch** ([clip_groups](src/recording/clip_groups.cpp)). `triggerLines` looks at every brightening trigger given, across clips: each pair up to 10 s apart sets a steady motion, the line goes out from them while the next trigger along it (within `kTrackJitter`, 3 px, of the motion) follows within 10 s, and Feature-79's lunar track rules (`fitStraightLine`: 15 px long, three separate places, steady, every member matched) decide. The longest lines are kept first and a trigger joins one line. The facts give the count, ends, speed, spacing, duration and whether the detector passed light on the line in the recorded frames between them (from every clip's patch records). `markTriggerLines` runs it over every flash trigger of a Moon watch except those that look like sensor hits; each member takes the *moving track* label and the line's facts (*On one line across the watch: …*), its event lists the line (*Along one line across the watch: … (K of them in this event)*), and the event page adds *Its own spot check: …* wherever the report changed a trigger's label. Watches of more than 5000 such triggers are not searched.

### Decisions

- The repeat at one sensor pixel is reported and keeps a flash out of High confidence, but does not decide its label. On a real night with drift the same sensor pixel is a different place on the Moon, and a hot pixel is caught by its sharpness.
- Saturation is a reported fact, not a rule. Peak σ is not used: the injected 200 DN flashes reached 112 σ while being point-like.
- The one-pixel floor is used only without a width and without the optics; an undersampled system whose flashes are narrower than 1 px should enter its pixel size or measure the limb.
- The line search uses the same lunar track rules as a clip's track, applied to triggers only, so it stays within the measured positions and times. In the simulated video every five consecutive flashes lie on one row 11.4 px apart, 1 s apart, in time order: exactly what a satellite glinting once a second does, so those rows are reported as moving tracks.

### Files

- [spot_checks.h](src/recording/spot_checks.h), [spot_checks.cpp](src/recording/spot_checks.cpp): `saturatedPixels`, `kMaxRisingFrames`, `kNarrowestPointPixels`, `SharpnessLimit::widthKnown`, `judgeSpot(…, const SharpnessLimit&)`.
- [event_writer.cpp](src/recording/event_writer.cpp): `point_width:` limit in every case, `spot_saturated_px`.
- [event_capture.h](src/capture/event_capture.h), [event_capture.cpp](src/capture/event_capture.cpp): the split before a full Moon clip's frame with a new candidate.
- [clip_groups.h](src/recording/clip_groups.h), [clip_groups.cpp](src/recording/clip_groups.cpp): `TriggerLine`, `triggerLines`.
- [event_metadata.h](src/recording/event_metadata.h): `Clip::spotNotes`.
- [report_cards.h](src/recording/report_cards.h), [report_cards.cpp](src/recording/report_cards.cpp): `Event::viewTriggers`, `Event::lines`, `viewOf`, `setFlashViews`, `verdictLines`, `markTriggerLines`, repeat in `flashTag`, `tagsOf` without labels or methods, trigger notes, fold rule.
- [nightly_report.cpp](src/recording/nightly_report.cpp), [nightly_report_style.h](src/recording/nightly_report_style.h): trigger counts on the selection buttons, `.verdicts` style.
- Tests: [session_record_tests.cpp](tests/session_record_tests.cpp), [core_tests.cpp](tests/core_tests.cpp), [manual_capture_tests.cpp](tests/manual_capture_tests.cpp), [cli_tests.cpp](tests/cli_tests.cpp).
- Documentation: README (flash report paragraph), MANUAL (what the frames show, the four labels and *repeats at one place*, the counts, the selections, sharpness without a width), DEVELOPER (Feature-79 paragraph, high confidence, Feature-83 paragraph).

### Validation (19 December 2026)

- **Unit tests:** `SessionRecordTests::aSpotIsMeasuredOnTheFramesAroundIt` (rewritten: a repeat keeps *strong*; a peak on the second lit frame is strong; light rising over three frames is unclassified with *brightening over 3 frames before its peak*; another spot or a repeat alone is no sensor hit; the one-pixel floor at 58%; a hot pixel is a sensor hit under the floor; two full-scale pixels counted; the diffraction-only phrases) and `injectedFlashesByTheGlareAreNeverSensorHits` passed. New `EventCaptureTest::aFlashOnTheFrameThatFillsAClipStartsTheNext` passed (a flash every 20 frames; the 16th, at frame 305, fills the clip: the first clip ends at frame 304 with 15 triggers, the next starts with frame 305 as its own first trigger after history, 16 candidates in all). `ManualCaptureTests::reportAssociatesEachLabelWithItsTrigger` updated (`data-tags="other"`, the verdict line) and new `reportFindsLinesAcrossClipsAndCountsTriggers` passed (three clips one second apart on one line, a repeat strong flash elsewhere: the line facts, three *On one line* notes, *Its own spot check*, button counts *All events 3 4 triggers*, *Review 1 1 trigger*, *Moving 3 3 triggers*, `data-views='review moving'`, the repeat tag). `CliTests::moon20261213Replay` no longer expects the horn trigger to fail; a CLI replay of 20261213-161908-366 showed its facts *light at that place on 6 consecutive frames (509, 1244, 1690, 921, 625, 305 ADU); brightening over 2 frames before its peak*.
- **Full Debug suite:** Debug build and CTest 34/34 suites passed offscreen in 666.87 s (`cli` 274.46 s, `session_record` 17.82 s). After the last two edits (one `repeatsAtOnePlace` helper for `flashTag`, and the fold rule), the Debug build and `manual_capture` and `display_capture` passed again.
- **Simulated video, replayed** with the Debug `SeleneWatchCli` and the settings of session 20261218-204037-338 (σ 5.5, 2–345 pixels, one frame, reference 2.05 s, noise floor 0.5 ADU, box ratio 30.34, ignore above 0.25, the session's mask, enhanced flashes at score 20, stabilised, history 5 s, after 3 s, maximum 10 s): 4621 frames, 74 candidates, 8 clips in 314.68 s. The CLI run has no site or telescope entries (the original had the site and 80 mm / 600 mm, no pixel size), so neither run had a diffraction limit. Against the injection log: 73 of 75 flashes detected, as before (flashes 1 and 2 at frames 60 and 120 missed). 74 trigger lines, no continuation, none written twice (before: 81 lines for 74 detections). Each flash's own spot label, before → after: strong 19 → 49, unclassified 33 → 21 (all one lit frame, both neighbours below the threshold), sensor hit 19 → 0, moving track 2 → 3. The one trigger that was no injected flash (frame 3699) went from strong to unclassified, with *brightening over 4 frames before its peak*. `point_width: not known; limit_fwhm_px=1.00 limit_peak_share=0.579 limit=one_pixel`. In the report, 15 lines across the watch (one of 3 triggers, fourteen of 5, each a simulator row 11–12 px/s, 1.0 s apart) put 73 of the 74 triggers on moving tracks; the selections read All events 8 (74 triggers), High confidence 0, Review neighbouring light 1 (the frame-3699 trigger), Moving objects 8 (73), Other 0. Before: High confidence 2, Review 5, Moving 1 events.
- **Real night:** the report of the 16 December 2026 Moon watch (session-20261216-160350-191, 110 events, 194 flash triggers) rebuilt from a copy without recordings: the line search found one line, 4 triggers over 0.167 s at 1.60°/s, in an event that was already a moving track, and changed no trigger's label. High confidence 0, Review 10 and Moving 3 events, as before; Other 103 events (98 before), because an event with a reviewed trigger and an ordinary one is now in both.
- **Not run:** Release build, Release CTest and the desktop GUI E2E, because a packaged SeleneWatch was running and might be observing (Debug, `-j 2`, offscreen only).

## Tracker review · 21 December 2026

The maintainer reviewed these items after field use. The original sections follow in full, including earlier status statements, proposals, measurements and acceptance criteria. The decisions here supersede their earlier open status. Closing a proposal or a field check does not imply every proposed change shipped or every experiment was performed.

- **Feature-27, partial closure.** Nightly review (item 3) is implemented and the field follow-up is closed. The two remaining UI changes stay in [features.md](features.md).
- **Feature-66, closed.** Approved items 1–6 and 10 were implemented. Items 7–9 and 11 remain deferred. The original hardware caveats still apply.
- **Feature-69, closed after field use.** The maintainer reports good lock on the limb of the disc. Feature-79 took over the glare margin. No further changes to lock selection or stabilisation are requested.
- **Feature-76, follow-up closed.** The maintainer is satisfied with detector behaviour so far. The earlier comparisons retain their stated limits. The shadow defects in Feature-85 remain open.
- **Feature-84, closed after review.** The maintainer is satisfied with the sharpening results. The remaining AstroSurface comparison, named starting points and Release timing are no longer required for closure.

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

## Field checks closed · 21 December 2026

The maintainer retired these checks after field use. The table preserves the original questions. In particular, closing the Auto-tune checks records a decision to stop pursuing those tests. The maintainer found automatic camera adjustment unreliable and the suggested K of little use. Feature-73 revisits the useful measurements.

| Session | Feature | Original check |
| --- | --- | --- |
| Camera indoors | Feature-26 | Auto-tune's gain step and the readback check after **Apply**. |
| Camera indoors | Feature-30 | The ZWO and QHY report their pixel size, so the flash width needs only the focal length. |
| Moon, earthshine | Feature-27 | A representative earthshine recording: the next lunar validation milestone, which the rows below share. |
| Moon, earthshine | Feature-9 | Faint limit and false-candidate rate on earthshine, the sunlit limb and the terminator; whether one K serves both halves of the Moon. |
| Moon, earthshine | Feature-26 | On a replay: the suggested K stays quiet over a known span, and marked test flashes are recovered (Done-when 3). |
| Moon, earthshine | Feature-30 | The suggested minimum patch and the footprint on real earthshine. |
| Moon, earthshine | Feature-72 | A camera with a real flickering pixel cluster or dust shadow: a small mask over it stops its candidates in **Flashes** and **Shadows**, with **Stabilize detection** on while the Moon drifts, and a flash or shadow beside it is still caught. |
| Moon, earthshine | Feature-31 | The flashes watch with **Ignore brighter than** leaves out the sunlit side and keeps the earthshine. |
| Moon, earthshine | Feature-34 | **Tune camera** on a real camera: the rounds it takes, the dark rounds, and the gain chosen by noise; ideally with a camera that has a high-conversion-gain mode. |
| Moon, any phase | Feature-12 | The observer reviews the overviews of real lunar clips. |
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
| Any session | Feature-47 | **Status on your phone** at the telescope: the Windows firewall's question, the QR code read by the phone's camera, the page over Wi-Fi through a night (lock lost, clips, the session's end), `<name>.local` on the observer's phones, and Tailscale away from home. |
| Overnight | Feature-18 | A Moon and a planet time-lapse at the telescope. |

## Feature-73 — Measure brightness and seeing from the main window

**Revised proposal, 21 December 2026.** On real nights the maintainer found the earthshine level and limb measurement useful. Automatic exposure and gain adjustment worked poorly and the suggested sensitivity K added little. The goal is to keep the measurements close to the image while the observer chooses the settings. [Original area and phase proposal](https://github.com/ppissias/SeleneWatch/blob/23bd1d98e88bf707cffd44a52ae187a27a327c96/features.md#feature-73--measure-an-area-a-histogram-for-a-box-you-draw-and-the-moons-phase)

### Measure an area

Put a **Measure** icon beside the preview drawing tools. Open a small panel with **Area** and **Seeing**. In live view or replay, draw a rectangle or click around an irregular patch and double-click to close the polygon. For example, trace the earthlit terrain between the bright crescent and the sky. Show the outline, let the observer redraw or clear it, and measure exactly the selected pixels. Start with a camera-fixed selection. Clear it when the source or frame geometry changes.

- Give the selection its own live histogram. Keep the whole-frame histogram visible. Use the original samples before display stretch, zoom or debayering. Report the median in ADU and percent of full scale, the middle 90% range, sample count and percentages at zero and saturation. Show no reading for an empty selection.
- Shade the existing guides where useful. For flashes show the earthshine median against 3–10%, for shadows the bright end (99.9th percentile) against 60–80%, and for sky the median against 8–30%. For Atlas and time-lapse show clipping. The observer adjusts exposure and gain manually.
- Reuse the preview's polygon interaction, [area measurements](src/autotune/auto_tune.h) and [histogram plot](src/ui/histogram_plot.h). Keep the selection separate from camera ROI, the detector mask, lock and saved evidence. Do not change the area automatically. Consider optional earthshine expansion only if observers still use it.

### Measure seeing

Keep **Measure on the Moon's limb** for mono frames, including a separate optional limb box, accepted edge marks, measurement quality and time. Measure a clean, unsaturated lit limb before increasing exposure for earthshine. Show the estimated point width in pixels and its angular equivalent when the image scale is known. Explain that focus and optics also broaden the edge. Flag unusable measurements and invalidate stale results after source or scale changes.

Keep **Estimate from typical seeing** with the optics and binning readout, **Off**, and minimum patch advice. Preserve the selected width and its origin in the session and flash reports for the sensor-hit check. Measuring the image must never adjust the camera, sensitivity or mount.

### How to retire desktop Auto-tune

1. Move the readouts first. Compare identical areas and limb frames with the current tools. Keep measurement available during Monitoring without changing capture settings.
2. Keep manual K, **Would trigger** and marked test flashes accessible without the wizard. Check the effect of minimum patch advice on a known test flash. Keep the sky exposure follower, detector, batch scanning, CLI tuning and existing profiles working independently.
3. After field comparison and a decision on removal, retire the desktop **Tune camera** and K **Watch / Apply** steps and remove the redundant window. Remove only code without remaining callers. Update help, shortcuts, manuals and tests together. Keep the earlier Moon phase display idea separate from this change.

**Acceptance.** Compare a polygon and rectangle against known native pixels on mono, 16-bit and Bayer frames, including clipped selections. Confirm that stretch and zoom leave the values unchanged, the whole-frame plot stays available and detection masks, clips and timestamps are unaffected. Check a real crescent, a poor limb, unknown image scale and the resulting flash report. Verify the panel fits a small laptop at 125% scaling.

### Implementation, 21 December 2026

**Measure** opens beside the drawing tools. The Area tab counts all selected camera samples, including raw Bayer samples, on a worker. It redraws the guide when the watch changes. The Seeing tab retains the optional limb box, accepted edge marks, measurement time, optics, estimated width and minimum patch advice. A source or frame layout change clears the measured area and limb result. A change of image scale invalidates the measured width. A typed seeing estimate uses the current scale.

The maintainer requested full implementation after the field review. This retires the desktop camera and K wizard. Manual K, marked test flashes, the sky exposure follower and offline K tuning remain available. Automatic area expansion and a phase display are outside this change.

Verified using known pixel values, a recorded crescent, simulated limbs, a marked flash saved from 12-bit replay, a 125% layout check and the Windows desktop workflow. The live telescope comparison remains on the field checklist.

---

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

### Maintainer's decisions, 22 December 2026

1. **Target program:** test with Windows' default media player.
2. **Colour cameras:** convert to colour. The raw mosaic stays as a second choice, because ALFI is described as accepting only monochrome AVI.
3. **Reduction to 8 bits:** the full range by default, with the viewer's levels as a choice.
4. **Splitting:** do not split. The 1 GB advice is from about 2008. This replaces section 4 and the split items under Acceptance.

### Implementation, 22 December 2026

**Export AVI…** is in the recording viewer as specified, with these differences:

- **One file of any length.** Up to 1 GB it is plain AVI 1.0 with an `idx1` index. A longer file continues in OpenDML parts, since AVI 1.0 cannot address more than about 2 GB.
- **Grey as 24-bit by default.** Windows Media Foundation opened 8-bit grey AVIs but could not render a frame from them. The same happened with an 8-bit AVI from FFmpeg and one from FireCapture, so it is the format and not the file. The 24-bit form holds each grey value three times and is three times larger. **8-bit grey (smaller)** is a choice.
- The CSV has no AVI part column, since there is one file.

Checked by tests: pixels read back identical for mono, raw mosaic and RGB, with row padding; 10-, 12-, 14- and 16-bit samples, low- and high-aligned, within rounding of the exact value with one mapping for a bright and a ten times fainter frame; colour from a GRBG mosaic; frame ranges, a time gap, an undated SER, cancelling, and an existing AVI held open by another program. The disk space check has no test of its own.

Checked on real recordings: every frame of the 8-bit ones was identical, up to 2.5 GB. Windows Media Foundation decoded a frame near the end of a NASA impact recording, a 16-bit earthshine recording, and files of 1.3 GB and 2.5 GB. Windows Media Player showed the NASA recording and the 2.5 GB file the right way up. Opening the files in ALFI and LunarScan, and a real colour recording, remain on the field checklist.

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

### Implementation, 21–22 December 2026 (experimental)

Implemented end-to-end across C++ (src/collab/, src/detection/flash_spot_fit.h, src/recording/collab_hold_store.*, src/recording/collab_recovery_checker.*, src/ui/collab_dialog.*, src/ui/collab_moon_map.*) and standalone pure Go (server/, CGO_ENABLED=0 with modernc.org/sqlite), marked **(experimental)** in the app UI (**Watch together (experimental)…** / **Session → Watch lunar flashes together (experimental)…**) and documentation:

- **Normative specification & server:** [COLLABORATIVE_WATCHING.md](COLLABORATIVE_WATCHING.md), [docs/collab-protocol-v1.md](docs/collab-protocol-v1.md), [server/openapi.yaml](server/openapi.yaml), and [server/testdata/vectors/v1_conformance.json](server/testdata/vectors/v1_conformance.json). Bundled SeleneWatchServer.exe supports persistent SQLite (default) or in-memory storage, single-use invites, out-of-band verification codes, host approval/rejection/revocation, stale-notice quota isolation, 120 s TTL clamping, 410 Gone cursor expiry, event_link updates, unpruned server_audit.jsonl, and GET /v1/groups/{id}/export. Optional external cloudflared Quick Tunnel is detected on PATH and never bundled.
- **Pre-solve & instant reporting:** Added **Determine Lunar Coordinates** (with live **Overlay** toggle and 3-way **Solver**: **Local only**, **Local -> SkySolver fallback**, **SkySolver only**) and dark-side earthshine solver improvements (saturated-crescent masking, vertical striping suppression on the solver copy, glare flattening, and dark-limb fallback). While locked in **Flashes**, stations publish instant solved reports (~0.1–0.5 s after onset) without waiting for clip close.
- **C++ collab_cache/ scratch disk holds & 4-guard recovery:** **Recover** mode activates (ccepts_notices: true) only while Monitoring **Moon Flashes** with **Determine Lunar Coordinates** locked. Overlapping notices share one hold up to 15 s; cancelling the last notice deletes its hold immediately; holds respect **Cache cap** (default 5.0 GiB) and **Disk reserve** and clean up automatically on stop or exit. Prompted checks search **Window ±** (default 1.00 s, narrowing to ±0.25 s when calibrated) with shared 9×9 PSF fitting, trials-corrected floor, quiet before/after control windows, and fixed-sensor-pixel drift rejection, promoting qualifying raw frames into events/ marked collab_origin:.
- **Live GUI, local 6-node Test Lab & offline reports:** CollabDialog provides **Live Events** (bundled NASA nearside lunar map with real phase/earthshine and confirmation tiers), **Server (Host)**, **Client**, and **Test Lab** (SeleneWatchTestNode.exe 6-node demo fleet with scenario injectors and network pause/resume). Offline Host (collab/host/ or collab/test-runs/) and Client (collab/client/, including **Feedback Received on My Submitted Observations** and nightly eport.html summary link) HTML/CSV/JSON reports are generated automatically without copying videos or leaking bearer tokens.

Checked by automated tests: Go collab_server conformance suite (golden vectors, quota isolation, TTL clamping, 410 Gone, revocation, audit export), C++ collab suite (JSON codecs, live server/host/client handshake, 6-node test fleet, session logging/reports with zero leaked tokens, raw SER scratch hold round-trip, faint Gaussian recovery, quiet negative, 1-px cosmic-ray and hot-pixel rejection), and live notice-burst & 7-node randomized simulation. **Waiting for a real multi-site night at separate telescopes** (tracked in eatures.md under Field validation).

---

## Feature-27 — Sensitivity trace and capture status

*Moved here on 24 December 2026, when both changes were built.*

**Two UI changes remain.** Nightly review is implemented and field follow-up closed on 21 December 2026. [Original proposal and nightly review](#feature-27--detector-tuning-capture-status-and-nightly-review)

### 1. Explain what the sensitivity trace measures

Correct the [slider help](src/ui/detection_panel.cpp) and trace label. The ten-second trace shows the strongest pixel change in noise units. A single pixel can cross K while the patch or confirmation checks reject it. Point observers to **Would trigger** for the detector's decision and a marked test flash to check recovery.

### 2. Say what is being saved

An observer can press **Record** in Preview and see “capture OFF” above a running recording readout. Name the two activities explicitly. For example, while a SER is being written in Preview, show **Automatic event clips off · Continuous recording on**. In Monitoring, show whether automatic clips are armed and whether a continuous recording is also running. Keep recording failures visible. [Mode banner](src/ui/mainwindow.cpp) · [Observing modes](MANUAL.md)

### Acceptance

- In Preview, use an isolated above-K pixel that fails the configured minimum patch size. The trace shows the peak and the detector reports no candidate. The quick start and in-app help explain both readings consistently.
- Exercise Preview and Monitoring with continuous recording both on and off. In each combination the banner correctly names both activities, including after recording stops or fails.

### As built (24 December 2026)

- **The trace.** Its label is now `Strongest pixel (sigma, rise), last 10 s, log scale`, or `fall` in the shadows' watch. The help of the slider and of the trace says that both show one pixel, that one pixel beyond K is not an event yet, and that **Would trigger** is the detector's decision. It points to a marked test signal as the check. The tip about the slider marks and the two watch chapters of the manual say the same.
- **What is being saved.** The mode badge says **Event clips off** in Preview and **Event clips on** in Monitoring, and adds the running recording as before. Its help always names both: `Automatic event clips off · Continuous recording on.` In a window too narrow for the whole badge it shows a short form (`PREVIEW`, `MONITORING · ● REC`, `Recording failed`) instead of a text that is cut off. The readout of the detection panel says `Would trigger — event clips off` instead of "capture OFF".
- **Failures.** A continuous recording that the drive ends (too slow, below the reserve, or an error while writing) now shows as **Recording failed** in the badge until the next recording or start, with the reason in its help. Before, only the message line told it, for a few seconds. The status "Recording failed" was also used when the log of events could not be written; that is now **Storage error**.
- **Checks.** `onePixelBeyondKIsShownButIsNoCandidate` gives the detector one pixel far above K with a minimum patch of 4: the trace shows it, the readout says `1 px, needs 4`, and there is no candidate. `theBadgeNamesEventClipsAndTheRecording` goes through Preview and Monitoring with a recording on and off, after a stop, and after a recording that the disk reserve ended.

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

### 4. Report bug: Lock coverage reads 0.0% when guiding is locked (fixed)

*Fixed on 24 December 2026. The report now compares with the names that guiding writes, and so does the test, which had the same wrong names in its sample log. The same mistake hid the row **Lock losses**, which counted none on any night; it now counts each time the lock was lost and a search began.*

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

### As built (24 December 2026)

*Built at the maintainer's request, who left the open values to the measurements. All 49 clips were replayed frame by frame first. The numbers are in [shadow-motion.md](docs/shadow-motion.md#the-night-of-16-december-2026-feature-85).*

**What the frames showed.** The 140 triggers at the edge have one cause: those pixels had been in view only a few times, so their noise was not known and an ordinary change counted as 20 to 40 times the noise. The 46 on the ground were always the edge of a crater's shadow that the seeing had moved by a pixel or two. Nothing was in front of the Moon.

1. **Edge of the view.** Not a fixed band of one or two rows, as proposed, but the cause. The detector counts for how many frames each pixel has been in view. A pixel is not searched before five, is *newly exposed* until it has about a second, and is forgotten at the same pace when it leaves the view. A darkening a few pixels inside the edge still triggers. This changed one thing for watches that keep the artifacts: a strip that has just appeared can trigger from its fifth frame on, not from its first.
2. **The filter is on by default** for the Moon's shadows. Settings saved earlier keep what they had. When artifacts are kept, the report says so above the events, with the number of labelled patches and the name of the setting. The filter now covers moved ground as well (the next point), with the label **Moving ground** when they are kept.
3. **Moved ground.** The thresholds of the motion check stayed at K = 6 and 6 pixels, because raising them loses faint crossings and does not address the cause. Instead a patch counts only when at least a quarter of the smallest patch is darker than all the learned ground within three pixels. The motion check always applies this, the standard check with the filter.
   - **Moving group.** With fewer than five frames, each step must fit the track's speed within 25%, plus half a box for what shows only in part. Four triggers are not required, since a real crossing can have three.
4. Done before, see above.
5. **Report.** A trigger of the motion check shows its three frames and the speed. Every trigger shows how far the picture moved since the frame before, and the sensor offset. The clip record has the new fields `shift_step`, `path_px_s` and `ground_motion`; the batch results have `ground_motion`.

**Measured.** The replay of the 49 clips gives 4 triggers with the artifacts kept, the ones of the standard check, and none with the filter. The acceptance list expected those 4 to stay; they are moved ground too, so the filter leaves them out. Of 180 crossings drawn into three recordings, the standard check finds 77 as before, and with the motion check 116, five fewer than before. The real ISS crossings are found on the same frames as before.

**Checks.** `theViewsEdgeIsKnownOnlyAfterEnoughFrames`, `groundMovedByTheSeeingIsNotAShadow`, the flickers of 16 December in `consecutiveClipsOfOneCrossingAreOneEvent`, the new default and old settings in the settings and window tests, and the new fields in the report test.

**Still open.** The limits were chosen on these recordings. A whole watch with the filter on is listed under the field checks.

## Feature-99 — Lunar distance, apparent size and atmospheric flattening in reports

*Proposed by the observer on 23 December 2026 after noticing that the Moon's apparent disc shrank by a few pixels across a two-hour lunar time-lapse (`20261216-184356-436`). Specification only. No code has been changed.*

### Why it happens and why it is worth showing

During a lunar observing session of one to several hours, the Moon's apparent size changes measurably for three real physical reasons:

1. **Earth's rotation (topocentric distance).** As the Moon rises or sets, the observer on Earth's surface rotates up to several thousand kilometres closer to or further from the Moon.
2. **Lunar orbital motion (geocentric distance).** The Moon slowly approaches perigee or recedes toward apogee along its elliptical orbit.
3. **Differential atmospheric refraction.** As the Moon's altitude changes, Earth's atmosphere flattens the lunar disc along the vertical (altitude) axis more strongly near the horizon than high in the sky.

For example, calculated offline for the observer's 1h 53m time-lapse on 16 December 2026 (`18:43:56Z → 20:37:11Z`, Glyfada `37.865° N, 23.755° E`, `1.289″/px`, altitude `35.2° → 16.0°`):

| Effect | Physical change | Apparent change across the full lunar diameter |
| --- | ---: | ---: |
| Earth's rotation (topocentric distance) | `+1,928 km` further | `−7.04 px` (isotropic) |
| Moon's orbit (geocentric distance) | `−416 km` closer | `+1.50 px` (isotropic) |
| **Net true distance change** (`388,964 → 390,476 km`) | **`+1,511 km` further** | **`−5.53 px`** (`1429.5 → 1424.0 px` full disc) |
| Differential atmospheric refraction (`35.2° → 16.0°`) | vertical squeeze `1.58″ → 6.47″` | **`−3.79 px`** extra (vertical axis only) |

Showing what physically happened to the Moon during the observer's own night—and comparing the offline calculation against what the camera actually recorded—turns a subtle geometric drift into an engaging, educational observation result.

### Part 1. Offline lunar geometry calculation (`src/sky/`)

SeleneWatch already computes lunar direction, horizontal parallax, topocentric altitude (`moonDirection`) and Saemundsson atmospheric refraction (`refractionDegrees`) offline in `src/sky/sky_schedule.cpp`.

- Add a pure, offline core function in `src/sky/` (no network, no new third-party dependencies) extending `moonDirection` with standard Meeus Ch. 47 geocentric distance terms (accurate to ~10 km, or < 0.05 px across the full Moon) and exact topocentric distance from site latitude, longitude, elevation (`site_height_m`) and capture UTC.
- For a given site and start/end UTC, compute:
  - Start and end Moon topocentric altitude and azimuth.
  - Start and end geocentric and topocentric distance (km), with the net change split cleanly into **Earth's rotation** and **lunar orbit**.
  - Start and end apparent angular diameter (arcseconds) and percentage change (horizontal / isotropic from distance, and vertical including differential Saemundsson refraction under standard atmosphere).
  - Predicted change in **pixels** across the full lunar diameter (and across the frame) whenever image scale (`″/px`) is known.
- When capture UTC or site coordinates are missing, omit the ephemeris calculation cleanly rather than guessing.

### Part 2. Time-lapse offline HTML report (with predicted vs measured comparison and images)

Today `src/timelapse/` writes `timelapse.txt` and `sharpening_profile.json`, but no HTML report.

- Generate a self-contained offline `report.html` in processed lunar time-lapse folders (using the same dark/light style conventions as SeleneWatch's existing nightly reports), leaving original `stacks/` completely untouched.
- Include:
  - Session overview (capture window, stacks kept/dropped, exposure/gain, alignment and sharpening summary, links to MP4/GIF/SER).
  - **The Moon during this time-lapse:** the offline ephemeris numbers above, plus **Measured from stacks** (isotropic scale change and directional stretch/flattening measured between early and late kept stacks) shown **side by side** with the prediction.
  - Visual comparison images derived from start and end stacks (for example, side-by-side start vs end thumbnails or an offline toggle/blink comparison highlighting the measured size/flattening change and shadow progression).
- Always label **Calculated (from site and UTC)** and **Measured (from images)** separately, so stale or missing optics metadata (focal length / pixel size) never corrupts the astronomical numbers.

### Part 3. Moon flashes and Moon shadows nightly reports (`report.html`)

- Add a compact **The Moon during this watch** section to Moon flashes and Moon shadows nightly reports whenever valid capture UTC and site coordinates exist in `session.txt` / clips.
- Always show the offline ephemeris summary (altitude change, topocentric distance change split into Earth's rotation vs orbit, apparent angular diameter change, and vertical refraction flattening; plus predicted pixels when scale is known).
- When a watch also has usable start and end lunar plate solves (or locked coordinate frames spanning enough time), optionally show the measured change and start/end preview thumbnails alongside the prediction.

### Open decisions for the maintainer

1. **Time-lapse report generation:** Write `report.html` automatically during **Process time-lapse** (with an **Open report** button) or also right after live time-lapse capture finishes?
2. **Comparison visual style:** Side-by-side start vs end images with scale annotations, an interactive offline start/end blink toggle (like existing report cards), or both?
3. **Image scale source:** When a lunar plate solve is available, prefer its measured scale over the site's entered focal length/pixel size (and warn if they disagree)?
4. **Short watches:** Minimum duration (for example, 15–20 minutes) below which the report shows only a compact snapshot (distance and altitude) instead of a start-to-end change comparison.

### Acceptance

- Unit tests verify the offline distance, angular diameter and differential refraction calculations against independent ephemeris reference values (JPL Horizons / Astropy) for rising and setting Moons, both hemispheres, and perigee/apogee conditions (within ~20 km and 0.1 px).
- Tested on `20261216-184356-436`: the generated time-lapse `report.html` opens offline, shows predicted vs measured shrinkage and vertical flattening with start/end comparison images, and never modifies `stacks/`.
- Tested on Moon flashes and Moon shadows nightly reports for dated + site, undated, and missing-site sessions, with clean fallback and no unintended private-path leaks.
- Works completely offline; `MANUAL.md` updated.

### As built (24 December 2026)

*Built at the maintainer's request, who left the four open decisions to the assistant. They are listed first, so that they can be changed.*

**Decisions.**

1. **When the report is written:** with every run of **Process time-lapse**, also with **Rebuild video only**. After the capture alone nothing is written, because the choice of stacks is made in the processing. **Open report** is a button of the window and of the message at the end.
2. **Pictures:** both. The first and the last picture stand side by side, and **Blink**, **First** and **Last** show them in the same place. Each has a scale bar and an arrow that points up to the zenith.
3. **Scale:** the scale from matching a stack with the lunar maps is used. The report warns when the entered optics are more than 5% away, and names the focal length that fits.
4. **Short watches:** below 15 minutes the table has the values of the start only.

**Part 1.** `moon_position` in `sky/` is now the only lunar theory in the program. The plate solver and the end of a session had one each, of different accuracy; both use the new one. On ten dates and three public observatories the distance is within 13 km of JPL Horizons, the part from the turning Earth within 1 km, the size within 0.07″ and the height within 0.007°.

**Part 2.** The example table above was calculated with the entered scale of 1.289″ per pixel. Matching the pictures with the lunar maps gives 0.546″, so with its pixels the telescope had a focal length of about 1,416 mm that night, not the 600 mm that were entered. The disk was 3,374 pixels wide, and the changes in pixels are larger than the table says. The distances and angles in the table are right.

| 18:44 to 20:37 UTC, whole disk | Calculated | Measured in 59 stacks |
| --- | ---: | ---: |
| Width (level) | −0.39 %, −13.1 px | −0.41 ± 0.02 %, −14.0 ± 0.7 px |
| Height (top to bottom) | −0.69 %, −23.4 px | −0.74 ± 0.05 %, −25.0 ± 1.8 px |

The measurement compares the original stacks with the sharpest one from the middle of the time-lapse. The change of the Moon's face (libration) moves the ground by more than the change of size, so it is calculated and taken out. Ground near the terminator and near the limb is left out. The measurement adds about 7 seconds.

**Part 3.** The nightly reports of Moon watches, including the shadows watch between the bursts, have the section **The Moon during this watch**. The optional measurement in these reports was not built: a watch keeps clips, not regular pictures of its start and end. Its pixels come from the entered focal length and pixel size, and the report says so.

**Checks.** `theMoonsDistanceAndSizeAgreeWithHorizons` and `whatChangedBetweenTwoMoonsHasItsCauses` compare with Horizons: both hemispheres, rising and setting, near perigee and apogee. The new suite `moon_report` draws a night in which the Moon shrinks and flattens by other amounts than the calculated ones; the measurement returns the drawn ones within 0.03 %. It also checks a wrong focal length, a processed folder as the source, no site, no date, another target, unchanged stacks, and that the page names no folder, observer or site.

**Still open.** One real night was measured. Another one, with the whole disk in the picture, is listed under the field checks.
