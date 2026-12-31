# SeleneWatch — Project Description and Architecture

> **Status:** Working architecture, revised December 2026 through Feature-116 (ZWO, QHY, Player One and ToupTek camera adapters, continuous/scheduled recording, guiding, Sky mode and clip overviews implemented; live camera, mount and lunar/sky observing checks remain open). This document holds the goals, the rules every feature must respect, and the overall structure. Where a feature conflicts with a rule here, either the feature changes or the rule is revised on purpose and the reason is written down. [ZWO bench checks](docs/zwo-validation.md), [open features](features.md), [implemented feature history](implemented%20features.md)

## 1. Project Overview

**SeleneWatch** is a native desktop application — a **Sky, Moon & Planetary Monitor** — for continuously observing the night sky, the Moon, and the planets using a camera on a telescope or a fixed lens. Its goal is to help observers capture, review, and document short-lived transient phenomena and time-lapses that would otherwise be easy to miss.

The application monitors a high-resolution, high-frame-rate image stream, analyses incoming frames in near real time, and automatically preserves lossless evidence around candidate events: meteors, lightning, satellites, aircraft, and aurora/airglow in the sky; shadows and transits across the Moon (or Sun); and **lunar transient phenomena**, especially brief meteoroid impact flashes on the Moon's dark side. It captures, aligns, and stacks lunar and planetary time-lapses. After capture, the observer can sharpen and export the saved stacks. It can also lock onto a lunar surface feature or planetary disk to guide an ASCOM mount directly through the main camera.

SeleneWatch aims to make prolonged observation practical: users start a session, let the system monitor continuously, and later inspect a structured nightly report and manageable collection of candidate clips rather than manually reviewing hours of raw recordings.

## 2. Main Goals

- **Continuous acquisition:** Receive frames from cameras of many vendors, at the highest practical resolution and frame rate for the selected hardware and configuration.
- **Real-time monitoring:** Analyse every frame, with detection designed to keep pace with acquisition.
- **RAM-based history:** Keep a configurable ring buffer of recent frames in memory, so frames from *before* a detection are still available.
- **Event-triggered recording:** When a candidate is detected, preserve frames from before the trigger and continue for a configurable post-event interval.
- **Lossless evidence:** Write pixel values exactly as the source delivered them, at their native bit depth (8, 12, or 16 bits).
- **Timing fit for comparison:** Give every frame an index and a UTC time with a documented accuracy, so a candidate can be compared with another observer's record.
- **Measured sensitivity:** Inject known test signals into real data so the faintest detectable event of a session is a measured number, not a guess.
- **Multiple event types:** Start with flash detection and keep a path toward transits, occultations, and moving objects.
- **Reviewable evidence:** Save each candidate with the metadata needed to inspect, judge, and share it.
- **A stable field:** Lock on a lunar feature, show how far it has drifted, and on request correct the mount with small guide pulses, so a long session stays on its target and the record shows every correction.
- **Usable desktop interface:** Live preview with display stretch, camera and session controls, detection status, and later an event browser.
- **Testability without hardware:** Run the same pipeline on synthetic streams and on recorded SER or AVI files, and close the guiding loop on a simulated mount.

An automatic detection is a **candidate**, not a verified lunar event. Confirming an impact flash normally requires an independent second observation (another telescope or another site) at the same time and place on the Moon. SeleneWatch's job is to make sure nothing real is lost and that each candidate carries enough information for that comparison.

## 3. Events of Interest and What They Imply

| Event | Typical duration | Frames at 25–60 fps | Predictable? | How it is captured |
| --- | --- | --- | --- | --- |
| Lunar impact flash | Tens of ms; rare bright ones longer | Often 1–3, rarely more than 5 | No | Triggered clip |
| Meteor in Earth's atmosphere crossing the field | 0.1–1 s | 3–60 | No | Triggered clip; also a false-positive class for flashes |
| Satellite or ISS transit | 0.3–3 s (ISS about 0.5 s near zenith) | 10–180 | Yes, from orbital predictions | Triggered clip or continuous recording |
| Aircraft, birds, bats | 0.1–5 s | 3–300 | No | Triggered clip; a false-positive class for flashes |
| Lunar occultation of a star (disappearance or reappearance) | The step itself is tens of ms; a baseline of seconds is needed around it | Hundreds to thousands | Yes | Continuous recording around the predicted time |
| Grazing occultation, planetary occultation | 1–3 minutes | Thousands | Yes | Continuous recording |
| A star hidden by an asteroid | Fractions of a second to about a minute; a few minutes are recorded around the prediction | Hundreds to thousands | Yes | Continuous recording in Preview, with the clock checked before and after (Feature-144) |

Consequences for the design:

1. **A triggered clip covers events up to a few seconds.** A transit is detected after it has entered the field, so the pre-trigger history must be seconds, not frames. Starting point: 2–5 s before and at least 3 s after the trigger. The ring buffer is therefore sized in seconds and capped by a RAM limit (Feature-5).
2. **A flash can occupy a single frame.** The trigger must be able to fire on one frame. A missed flash is not recoverable; an extra candidate costs one review (Feature-9).
3. **Predicted events are recorded on demand, not by trigger.** Minutes of data do not belong in a RAM ring. A continuous recording mode streams straight to disk (Section 7).
4. **The observer is also a detector.** A manual "save now" that keeps the current ring is the cheapest way to preserve something the observer saw and the detector did not.
5. **The Moon does not stay in the field by itself.** A mount's lunar rate follows the mean motion in right ascension only. The motion in declination reaches about a quarter of an arcsecond per second, half the Moon's diameter in an hour, and mount errors add to it. A session of hours needs the drift measured and corrected, and every correction moves the image under the detector, so corrections are few, slow, and recorded (Feature-8).

## 4. Evidence Rules

These rules protect the scientific value of what SeleneWatch records. Every feature must respect them. Breaking one needs an explicit, recorded decision.

1. **Raw pixels are not altered between the source and the evidence file.** Display stretch, debayering, registration, and detection work on copies or on derived data. The only exception is an injected test signal (rule 6). The code enforces this by ownership: a frame is read-only from the moment it is published (Section 6, Frame ownership).
2. **Samples are stored as delivered.** No rescaling and no truncation to 8 bits. A frame records its storage format, interpreted sample width and alignment. A source with a verified packing contract can declare 12 high or low bits in a 16-bit word. A source without that contract conservatively interprets all 16 delivered bits and records the advertised sensor ADC depth separately. The connected ASI120MM Mini has zero low four bits at bin 1 but meaningful lower bits at bin 2; a fixed ZWO 12-bit shift would be incorrect. Sampled zero bits alone do not prove padding. A colour sensor's raw Bayer mosaic is stored as raw data with its pattern, and is debayered only for display.
3. **Evidence formats are lossless, and evidence is not written through the preview path.** SER holds clips and recordings. PNG (8- or 16-bit) is lossless and is acceptable for a few preview images and for today's Mono8 clips. JPEG and video codecs never hold evidence. The conversion that writes a file is separate from the conversion that feeds the screen. A preview shift or stretch must never be the code path that writes a frame to disk. The window has `frameToPreviewImage`; the writer has its own conversion beside the writer code (Feature-7).
4. **Every frame carries its index and its time.** The index comes from the source (the camera's frame counter where one exists). Each frame has a UTC time and a monotonic time. A gap in the index is a dropped frame, and gaps inside a clip are written into its metadata. A flash can fall into a gap; the record must say so.
5. **The detector never stops looking.** While a clip is being collected or written, frames are still analysed. During Monitoring, a second candidate either extends the open clip or starts a new one. If memory or the writer cannot take it, it is still logged with its frame index, time, and measured values. Every Monitoring candidate, saved or not, appears in the session's candidate log, so the record shows what was seen and what was kept. Preview is an explicit tuning state with capture OFF: it shows the same detector's diagnostic decisions without creating clips or candidate records. Camera changes invalidate its reference/history and suppress threshold feedback during estimated settling. This scope distinction is deliberate: tuning feedback must not be mistaken for an observation record.
6. **Test signals are marked.** Any frame changed by an injected signal is marked, per frame, and the clip says it contains a test. A clip without that mark is data.
7. **A written clip is not rewritten.** Review decisions (kept, discarded, classified) are stored beside the clip, not inside it. A write ends with an explicit completion marker, so a clip without one is known to be partial. A clip folder is never reused, even when the same recording is played twice.
8. **A clip describes itself.** Each clip records at least:
   - software version (Git commit) and source (camera model and serial, or file path);
   - frame size, storage format, significant bits, Bayer pattern if any;
   - exposure, gain, offset, binning, ROI, and frame-rate setting, where the source reports them;
   - per frame: index, UTC time, and any test mark; and dropped-frame gaps;
   - what the time means and where it came from (Section 5);
   - detector name, the parameters in force, the measured values that fired, and the onset and trigger frames;
   - the guiding state, the field offset, and the mount corrections inside the clip (rule 9);
   - observer site (latitude, longitude, height) and instrument, once they are configured.
9. **Mount corrections are recorded.** While observing, SeleneWatch moves the telescope only by guide pulses, which end by themselves. The one exception is setup, never during a session: supervised polar alignment (Feature-78) slews an ASCOM equatorial mount between star fields, and **Go to…** (Features 129 and 143) slews it to the Moon, a planet or the star of an occultation. The observer approves each slew; in **Go to…** one approval also covers one Sync and up to three short corrections on the same side of the pier. Each pulse is logged with its time, direction, and duration. A clip lists the pulses inside its span, and a candidate that fires during a pulse or its settle time says so. Such a candidate is still saved; the mark tells the reviewer that the image was moving. Guiding never changes pixel data.

**Feature-64 decision.** The observer can opt in to rejecting compact crossing patches in newly exposed stabilized strips or patches explained by lunar-limb motion. Rejected patches never become Monitoring candidates and therefore do not create a journal entry or initiate a clip. Frames saved for other candidates or continuous recording remain original evidence. Since Feature-85 this is the default for the Moon's shadows, and the rejection also covers ground that the seeing moved. Settings saved earlier are left as they were. A report made with the filter off says so above its events.

**Feature-80 decision, 15 December 2026.** The observer may explicitly opt into automatic retention decisions for new Fast sky clips. Evidence rules 5 and 7 still require uninterrupted capture, a complete candidate journal and immutable clip contents. After the writer closes a complete clip and records its outcome, a separate worker can commit a review in `meteor.txt` and then remove only that clip's `event.ser` on a confident rejection. This is a whole-file retention decision. No pixels, frame times, gaps, trigger entries or existing metadata are rewritten. Keep previews and the decision for audit. Preserve uncertain cases, manual saves, test signals and continuous recordings. No offline replay removes evidence.

**Changed on 31 December 2026.** With **Only keep meteors**, only likely meteors keep their video. A clip that was checked and shows no fast track loses its `event.ser`, also when the reason is not certain. A clip that could not be checked keeps it: missing frames, an early end, a wide brightening, unreadable data or a busy worker. Everything else in the decision above stays.

**Feature-106 decision, 25 December 2026.** For a recording that is played or batch scanned, the observer may choose that clips are saved without `event.ser`. The recording already holds those frames unchanged, so it stays the original evidence, and the clip's `event.txt` names the recording and the first and last frame. This is never applied to a live camera, to a recording played in a loop, or to frames that a test signal changed: those clips always keep their frames. Clips have their video unless the observer turns it off. The detector's journal and every measurement stay the same, and nothing that was already saved is removed. The faint search has no recordings of its own beside the clips since [Feature-126](implemented%20features.md#feature-126--faint-finds-like-all-other-finds), so the same choice holds for all its finds.

## 5. Time Model

A candidate impact flash is only useful if its time can be compared with someone else's. Timing therefore needs a written meaning, not just a number.

- **Two clocks per frame.** `Frame` already carries `timestamp` (UTC from the system clock, with `timestampKnown` false when a replayed file has no absolute UTC start time) and `steadyTimestamp` (monotonic). UTC is for the record. The monotonic clock measures live elapsed intervals, including ring retention, clip collection, stabilization and frame jitter. Replay uses the recording's cadence. A host UTC correction changes the recorded UTC readings and is logged as a timing-quality event. When replaying an undated recording (`timestampKnown` is false), output folder names use the host UTC time when written (`recorded_at_utc` in `recording.txt`), text logs report `unknown` capture UTC with relative offsets, and SER files anchor `DateTime`/`DateTime_UTC`/trailer at `recorded_at_utc` with `;undated` in the `Observer` field so external SER players keep the source frame rate while `SerReader` continues to treat absolute capture UTC as unknown.
- **Each source defines what its time means.** For a camera, the host's arrival time is not the start of the exposure; readout and transfer add a delay that is roughly constant for one configuration. The source documents which instant it reports, and the clip records it. For a recording, the frame time is the time stored in the file, not the time it was played back. A looped playback is a test mode: it shifts each later lap by the loop's length (or advances monotonically across forward-and-back ping-pong playback in continuous test loops), and its clips say so (Feature-6, Feature-53). For the synthetic source, it is the generation time.
- **Absolute accuracy depends on the PC clock.** Windows' default time synchronisation is not designed for millisecond accuracy, and an unsynchronised clock can drift far further. SeleneWatch does not set the clock. It records what it can find out about the clock's synchronisation and the frame-interval jitter it measures, so a reader knows how far to trust the time.
- **A precise time reference is a later option.** A GPS reference gives millisecond-level absolute time, which multi-site confirmation of short flashes ultimately needs. It can come from a PPS signal, a GPS-timed video inserter, or a camera with a built-in GPS receiver that stamps each exposure (QHY's GPS models do this). A camera adapter that has such a time reports it as the frame time and says so (see Camera support). It is not part of the current plan: the cameras in hand are not expected to have GPS, and the path cannot be tested without one that does. Nothing in the time model prevents it. Each source already states what its frame time means, and a GPS time would be one more answer to that question.

## 6. Architecture

The application is a **processing core** with a **Qt Widgets interface**. The core (sources, ring, detection, clip assembly, writing, guiding) does not depend on Qt UI classes and can be tested without a window.

```text
  SyntheticFrameSource   Recording (SER, AVI)  Cameras (ZWO, QHY, Player One, ...)
            |                     |                         |
            +---------------------+-------------------------+
                                  |
                     frame source (one narrow type,
                     introduced with Feature-6)
                                  |  source thread: one writable frame
                                  v
                     Session: test signal, then PUBLISH
                     (the frame is read-only from here on)
                                  |
          +-----------------------+---------------------------+
          |                       |                           |
     EventCapture          latest frame, one slot      latest frame, one slot
          |                       |                           |
   +------+----------+            v                           v
   |      |          |        GUI thread                 Guide thread
  ring  detector   clips      preview,                   FeatureLock, Guider
   |                 |        controls, status                |
   |                 v                                        v
   |            EventWriter  <---- guide log lines ----   mount adapter
   |          (writer thread)                           (ASCOM, simulated)
   |                 |
   +-- shared -------+--> events/<UTC stamp>/, candidates.txt, guiding.txt
       frames
```

`Session` owns the frame path. It applies a requested test blip before publication, then gives the same read-only frame to the preview and the capture. The window selects the source, sends requests, and reads notifications and counters.

`Session` also owns Stopped / Preview / Monitoring state. Preview is the default and keeps acquisition, bounded history and analysis active with capture disabled. Monitoring enables both automatic clips and explicit Save now. Mode requests cross on the source thread before a frame or after a camera read returns without one. Leaving Monitoring hands off the current available clip before Preview camera edits are allowed. The writer drains immutable jobs independently. Camera adapters queue live controls for their workers and publish readback snapshots under a mutex. The camera SDKs lack settings identifiers for individual frames, so Monitoring starts with a fresh open/readback and an empty history and reference. Synthetic and recorded sources retain valid same-configuration history and reference and reconfirm ongoing patches on entry. [Preview and Monitoring](docs/preview-monitoring.md)

Switching watches in Preview sends the selected detector and capture settings together at that same source boundary. The source stays open. The detector reference and ring reset for the new watch. Measure keeps its camera-fixed area and updates the brightness guide.

Feature-54 adds optional star-drift compensation to both Sky watches. The source-thread tracker finds several unmasked stars with the existing feature matcher and measures each one's sub-pixel position with a windowed centroid, averaged over the four colour planes on a raw mosaic. Each star keeps the shift at which it was taken; a few are replaced at a time and a new one counts only after it has been measured against the others, so the reference neither steps nor wanders. Through a brief loss the shift continues at the measured speed. The detector applies the measured sub-pixel shift to its comparison, and a reference pixel that comes into view learns its own mean and noise for about a second before it may trigger. The horizon mask belongs to the camera coordinates, including the samples used for interpolation. A failed lock returns to the ordinary Sky detector with a fresh reference. Published and saved frames retain their original bytes.

The Moon time-lapse has an optional best-effort transit watch on its existing stream. `Session` reuses the shadows detector and clip writer when the burst collector and stack worker are idle. It releases the detector's history and working buffers at burst admission. A collecting or saving clip can delay a due burst within a five-second grace interval and the available cadence. The writer acknowledges completion asynchronously. `transits/session.txt` records the watch's pauses and resumes, and the usual evidence and candidate rules apply during its active intervals.

### Frame ownership

One rule covers every frame: **one writer, then many readers.**

- A source takes a writable frame from its `FramePool`, fills it, and hands it on as the only owner.
- The `Session` may add a test signal to it (Evidence rule 6). Then it publishes the frame as a `FramePtr`, a shared pointer to a constant `Frame`. From that point nobody can change it, which is how Evidence rule 1 is held in code and not only by convention.
- The ring, a clip, the preview, and the guider each hold pointers. Collecting a clip copies pointers, not pixels. Clips that overlap share frames.
- When the last pointer is dropped, the pixel buffer returns to the pool. A warm stream allocates no pixel buffer per frame.
- One shared image/analysis allocation budget follows pixels until their last owner releases them, including frames from old sources still held by the writer. Numeric detector arrays, maps, differences and application-created preview images share it. History, collection and active/queued writing also have byte allowances. Their policy is in [Feature-5 validation](docs/feature-5-validation.md). This is a payload ceiling, not process RSS: metadata, Qt caches, indices, codec workspaces and allocator overhead are additional.

This was chosen in Feature-7 over copying the ring at each trigger, and over protecting ring slots from overwrite. Its reasons are recorded there.

### Camera support

SeleneWatch is meant to work with many cameras, not one vendor. Each camera family is an **adapter** behind the same frame source type. Nothing outside an adapter depends on a vendor's types or behaviour.

- **Native SDKs.** Planetary and lunar cameras are driven through their vendors' SDKs, because those are the paths that deliver high frame rates. Generic still-image interfaces such as ASCOM are built around single exposures and are not suited to high-rate video. Implemented families cover ZWO ASI, QHYCCD (Feature-10), Player One, and ToupTek-based cameras (Feature-16); industrial cameras (for example Basler or FLIR through their SDKs or GenICam) remain a future direction as observers need them.
- **Optional at build time.** Each adapter builds against its SDK declarations when enabled in CMake. Builds without camera SDKs support synthetic and recorded sources. SDKs stay outside the repository. License and packaging details are recorded in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
- **Adapters report what the camera can do.** Supported formats and bit depths, where the significant bits sit in a 16-bit word, whether there is a hardware frame counter, and what the frame time means (host arrival, exposure start, or a GPS-stamped exposure). Evidence rules 2 and 4 depend on those answers, so an adapter that cannot give one says so rather than guessing.
- **Mono and colour sensors are both supported.** A colour camera's raw Bayer mosaic is stored as it arrives, with its pattern (Evidence rule 2). It is debayered only for the screen. The trigger compares each pixel with its own history and runs on the mosaic unchanged. The feature lock bins a mosaic 2×2 before matching. Nothing else knows whether the sensor is mono or colour.
- **Adapters share behaviour, not code for its own sake.** A common base or helper appears when two adapters need the same logic.

The ZWO adapter is implemented in `cameras/`. Only `zwo_sdk.cpp` includes the SDK header. `ZwoApi` is the boundary used by both the SDK and deterministic tests, and `ZwoSource` owns the camera lifecycle, configuration, readbacks and acquisition worker. Discovery is disabled while streaming. Changes to format, binning and ROI restart Preview. RAW8/RAW16 enter the shared frame path directly with SDK dark subtraction and flip disabled. Raw colour binning beyond 1 awaits Bayer geometry validation.

The ASI SDK provides cumulative losses but no per-exposure frame ID. Published indices are delivery ordinal plus the last observed SDK drop count; gap placement is approximate because of SDK buffering. Each frame records that cumulative count, UTC immediately after `ASIGetVideoData`, and the accompanying host steady time. A telemetry error or counter reset preserves the received frame with unknown loss telemetry, then ends acquisition visibly. Actual unplug and hour-long lunar acceptance remain open. [ZWO validation](docs/zwo-validation.md) records the Mini's bench rates, injection recovery and deliberately induced SDK losses.

`QhySource` uses a private SDK binding that loads the user's installed x64 DLL on demand. The shared pool charges the full SDK-sized buffer and the source publishes checked native image bytes. The camera ID is recorded separately from the unknown serial. The SDK provides neither a loss count nor exposure timestamps through this binding, so the source reports delivery ordinals and host arrival time. The adapter commands bin 1 and checks the delivered geometry. QHY and ZWO share the settings editor, Bayer-phase helper and diagnostic runner. Each source owns its own camera lifecycle and telemetry. [QHY integration and validation](docs/qhy-development.md)

`PlayerOneSource` and `ToupTekSource` (Feature-16) follow the same header-only build and on-demand DLL pattern through `cameras/vendor_runtime`, discovering the user's installed x64 DLL (or checking N.I.N.A., 64-bit SharpCap, and for ToupTek the ASCOM driver folder) without shipping vendor binaries. Player One reports frame losses and supports mono binning (averaged); ToupTek uses bin 1, even ROI, and the camera's own frame counter for dropped-frame tracking.

### Threads and ownership

| Thread | Owns and runs | Must never |
| --- | --- | --- |
| Source thread | Acquisition, the test signal, publication, ring push, detection, clip assembly (`EventCapture`) | Wait on disk, on the GUI, or on the mount |
| Writer thread | All disk writes: finished clips, the candidate log, the guide log. Its own bounded queue | Touch the ring; block the thread that submits |
| Faint search thread (Feature-100) | The search for faint flashes and its `faint/` folder, at low priority, behind a queue of four frames. It asks for a clip of each find (Feature-104, Feature-126); the source thread answers, and the window tells the group | Hold up a camera: it skips frames and counts them |
| GUI thread | Preview conversion, optional native sample histogram, controls, status | Sit on the frame path; the preview takes the latest frame and skips the rest |
| Guide thread (Feature-8) | The lock template, shift measurements, the guiding decision, and the mount connection | Sit on the frame path; it takes the latest frame and skips the rest |

**Several cores for one picture (Feature-130).** `FlashDetector` and `FaintFlashSearch` divide a large picture into up to eight bands of rows (`core/row_bands.h`). The threads of the system's pool work on them, and the thread that owns the search works too and waits until all bands are done. Each band writes only its own rows and keeps its finds to itself; the owner puts them together from top to bottom. So nobody else ever sees unfinished state, and the result is the same as from one pass. The detection uses at most half of the computer's threads, the faint search a quarter, at its own low priority.

Each piece of mutable state has one owner. `Session` touches `EventCapture` on the source thread, or while that thread is joined or not yet started. Threads meet through published read-only frames, the one-slot mailboxes for the preview and the guider, the test-blip request slot, and the writer's queue. Results travel to the window as notifications. Nothing on the frame path waits for the window or reads state the window keeps.

`FlashDetector` owns its running mean and variance. It works in native sample units, uses a robust difference-noise floor, and finds compact 8-connected patches above the observer's sigma threshold. The observer's mask is fixed to the camera in every watch (Feature-72: the horizon in the sky, sensor defects on the Moon). Under a stabilization shift, a reference pixel is left out while it samples a masked camera pixel. Masked pixels keep learning, so clearing the mask leaves no stale background behind. Passing patch boxes plus one pixel hold their reference; background elsewhere keeps learning even while a clip is open. Separate patches have independent persistence and every new candidate is recorded. Adjacent/overlapping patches inherit firing across merges/splits. Capture retains the measured pre-update difference before the detector learns from that frame. This revises the original whole-frame hold after the [sustained-activity checks](docs/reference-and-manual-validation.md). Settings travel through a mutex-protected request copied before each frame; each trigger keeps the values it used. At preview rate, the source sends the frame and its immutable measurements/map together in one packet. The GUI never reads mutable detector buffers. Noise/sigma maps and annotated differences are derived display data. Numeric arrays, the protection mask, and display payload count against the shared Feature-5 ceiling. Optional overlay refusal leaves detection running; failure to admit a required source/model allocation stops the stream visibly and hands off the available clip.

### Overload policy

- The ring takes every frame.
- Playback from a file analyses every frame; it may run slower than real time, never skip.
- Live, if detection cannot keep pace, the shortfall is counted and shown. Frames are still buffered and still recorded. Silent skipping is not allowed.
- If detection becomes too expensive for the source thread, it moves to its own thread behind a bounded queue. That move happens when a measurement shows the need, not before. With 6 to 9 megapixels it was too expensive for one core. Sharing the picture between several cores was enough (Feature-130), so it stays on the source thread.
- The writer's queue is bounded. A clip that does not fit is dropped and its candidates are logged as not saved. The source thread never waits for the writer.
- One clip that fails to write is one failed clip, and the writer goes on. A writer that can no longer write the session's record is a session state the window keeps showing. Detection continues either way.

### Polar alignment

Feature-78 uses the site's visibility plan and three or five fresh Preview solves before observing. After the observer approves each one, the mount makes two or four turns about the right ascension axis; then the observer adjusts the base while fresh solves of the last view show the remaining error. SeleneWatch estimates the polar axis from the measured sky directions and checks image rotation. Local pressure and temperature model refraction for the measured fields. The target is the geometric pole. A fresh solved centre and the predicted tracking rotation determine both knob changes. In five-view mode two additional solves check the fitted small circle. After the final view the same solver repeats serially. Only a reduced display image and candidate peaks accompany the latest solution for the star projection. The model uncertainty describes sensitivity to centre noise only. Starting a measurement clears the guide lock and calibration. The estimated exposure midpoint is local to the calculation and leaves source timestamps, frame bytes and drop records intact.

The polar alignment tool shares the Guiding connection. Only the guide thread talks to the driver. The manual mode, in which the observer turned the mount, and the offline rehearsal were removed on 14 December 2026 in favour of the supervised automatic run. Feature-82 (17 December 2026) chooses View 1, direction and turn size together, asks the driver read-only for destination pier predictions, and starts live runs from confirmed pole home only. The obstruction map says what hides the sky from the camera and selects observing fields: every planned and settled exposure field is checked. It does not limit travel. Pole home and moves between views may pass through hidden sky, and the observer checks the mechanical clearance (maintainer, 23 December 2026).

The mount may stand up to 15° crooked (Feature-125, maintainer, 28 December 2026). Up to 5° the views are followed by the knobs. Above that there are two steps: two views and their image angles give the axis well enough to turn the whole tripod, with new numbers from each further image, and then a new run measures for the knobs. Above 15° the run ends and says how to turn the mount.

Feature-78 permits one assistant to command the initial departure from pole home, relative RA turns and abort, with the maintainer's approval of 13 December 2026: supervised live alignment on an ASCOM equatorial mount connected in Guiding. For practice the same run drives a mount simulator. Every slew needs its own approval, and a run always departs from pole home. A verified home reading accepts an hour angle that has followed sidereal tracking while waiting. [PolarSequence](src/session/polar_sequence.h) combines the sky plan with fresh position checks and one solve request per settled field. A driver chosen in Guiding offers these commands only when it reports an equatorial alignment mode, and each command must name the current connection number, so a reconnect invalidates every approval. Guiding, observing, remote control and the CLI cannot reach them. Sync, park and slews back to home remain disabled. Any change to that boundary requires separate approval.

**Go to… (Features 129 and 143)** is the second window that may slew, approved on 28 and 31 December 2026. [GotoRun](src/session/goto_run.h) solves one picture of the stars, computes the way to the Moon, a planet or a chosen star ([target_aim](src/sky/target_aim.h)), and after one approval sends one Sync, slews, solves again and corrects. The Sync is the only command that changes what the mount believes. It is sent once in a run, never close to the pole, and read back; if the mount refuses it, nothing moves. Unlike the polar alignment the slew may leave the present side of the pier; the driver's prediction is shown first and asked again just before each slew. It refuses when the Sun is up or the target is below 10°. How far a mount may be off is left to the mount; above 10° the window warns. It uses the same connection number, the same single abort with a check of the standstill, and the same guide thread. Until somebody has tried it, it is switched off for real mounts too.

### Mount guiding

The guider measures where a locked lunar feature is, and corrects the mount when it has drifted out of a tolerance box (Feature-8). Three things constrain it.

- **It disturbs the detector, so it does little.** A correction moves the image under the detector's reference. Corrections are rare, slower than the seeing, and logged. Guiding holds the field; it does not sharpen the image.
- **It moves hardware, so it cannot run away.** Only guide pulses are sent. A pulse ends by itself, so a crash leaves nothing moving. No pulse is sent on a weak match, a lost lock, or a mount that is slewing, parked, or not tracking. Guiding that has no effect stops itself.
- **The end of a session (Feature-32).** One more command exists: stopping the mount's tracking, sent only when a session ends by itself and the observer chose it beforehand. It stops motion, so the rule above holds: nothing SeleneWatch sends can leave the mount moving. Outside supervised polar alignment and **Go to…**, SeleneWatch never slews, and it never parks or starts tracking. Guiding that stops by itself (a safety stop, or a lock not found again within the observer's grace period) ends a guided session, since nobody is there to lock again.
- **Each mount family is an adapter**, like a camera. ASCOM is the first, reached through late-bound COM with no code in the repository, and optional at build time. A simulated mount is the second implementation and the test seam.

The measured field shift is also what registration needs later. It is recorded from the start so that the detector's reference can use it when that is built.

### Scaling the evidence path

Until Feature-7 a trigger copied the whole ring. At 640×480 Mono8 that was 46 MB, and it was fine. At camera sizes it would not be:

| Frame and rate | Raw data rate | 5 s of history |
| --- | --- | --- |
| 640×480 Mono8, 30 fps | 9.2 MB/s | 46 MB |
| 1920×1080 Mono8, 60 fps | 124 MB/s | 0.62 GB |
| 1920×1080 Mono16, 60 fps | 249 MB/s | 1.24 GB |
| 3840×2160 Mono16, 30 fps | 498 MB/s | 2.49 GB |

Copying 1.2 GB doubles the memory and holds the ring lock for the whole copy, which stalls acquisition. Feature-7 removed the copy: frames are shared (Frame ownership, above), and a trigger copies pointers.

What remains is the writer's speed. Frames that wait for the writer stay in RAM, so a slow writer turns into memory. PNG encoding of large 16-bit frames is far slower than the data rates in the table. The SER writer of Feature-6 is what makes camera sizes practical, and the share of RAM given to waiting clips is set from its measured rate (Feature-5).

The same table bounds continuous recording. The upper rows need an SSD. The writer measures and shows its write rate. When the disk falls behind or fills up, recording stops cleanly and says so; it never corrupts a file or drops frames silently.

## 7. Recording Modes

| Mode | Started by | Contents | Output |
| --- | --- | --- | --- |
| Triggered clip | The detector | Pre-trigger ring history plus post-trigger frames | `events/<UTC stamp>/` |
| Manual save | The observer ("save now") | Current ring plus a short post interval | `events/<UTC stamp>/`, marked manual |
| Continuous recording | The observer (start/stop), for predicted events | Every frame until stopped | One SER file per recording |

Detection keeps running during a continuous recording. A candidate found during it is still written as a clip and also refers to the recording's frame index.

Manual save is implemented across synthetic, recorded, and camera sources. Save now marks the latest source frame and extends the current clip or starts one from the ring while detection continues. Host request UTC and the applied source UTC/index are distinct, and manual marks remain identifiable through partial endings, continuation, and refusal.

Continuous recording is implemented (Feature-14), by the Record button or a schedule by UTC frame time. Recordings started during Monitoring go under the session's `recordings/<UTC stamp>/` folder, and recordings started in Preview go under `<output folder>/recordings/<UTC stamp>/`, with their own writer thread and queue that stop with a reason rather than drop a frame.

Alongside the clips, `candidates.txt` keeps each candidate's time, frames, and measured values (Evidence rule 5). When the writer consumes a finished clip job, it flushes a pending line before writing pixels and appends the saved/not-saved outcome afterwards, associated by a record ID. An interrupted write can leave a pending line without an outcome. An open clip and jobs still waiting in RAM can be lost in a crash; the journal is not an immediate durable record of the trigger. Clips can overlap in time; that is accepted, because losing frames is worse than storing some twice. In memory the overlapping frames are shared; on disk they are written twice.

While a feature lock is held, `guiding.txt` keeps the measured field offset once a second and every guide pulse sent to the mount (Evidence rule 9). That file belongs to a watch. A recording in Preview gets a `guiding.txt` of its own beside the video, with the state and the last pulse at its start, then the pulses, the calibration and what happened to the mount, but without the offsets.

All outputs live under a single configurable **Output folder** (**Settings → Output folder…**, defaulting to `<user folder>/SeleneWatch/`): `events/moon/` and `events/sky/` (one folder per monitoring session with its clips, journals, and `report.html`), `recordings/`, `timelapses/`, and (when experimental collaborative watching is used) `collab/` logs/reports and auto-cleaned `collab_cache/` scratch holds.

## 8. Intended Runtime Workflow

1. The observer selects a source (camera, recording, or synthetic) and configures the session: exposure, gain, ROI, trigger parameters, site.
2. **Start preview** begins acquisition, bounded history and live detection feedback with capture OFF. Supported camera controls can be tuned live; layout changes restart Preview. The camera and Detection panels are visible together.
3. Optionally, the observer locks on a lunar feature and watches the drift readout. With a mount connected and calibrated, guiding can be turned on to hold the field.
4. The detector analyses every frame and shows its noise, peak, and pass/fail state live.
5. Optionally, the observer injects a test signal to measure the session's faint limit.
6. **Start monitoring** fixes the camera settings and enables event capture. For cameras this establishes a fresh acquisition/reference boundary, so tuning frames are excluded. A candidate starts a clip; the clip is collected and written without stopping acquisition or detection.
7. **Stop monitoring** finishes the available clip and returns to Preview while acquisition continues. Save now and Record (continuous recording, also by a schedule for predicted events) are enabled during Monitoring. **Stop stream** ends acquisition and closes the camera.
8. Afterwards, the observer reviews, classifies, keeps, discards, or exports candidates.

## 9. Technology Choices

| Area | Choice | Notes |
| --- | --- | --- |
| Language | **C++20** (+ optional **Go 1.27+** for `server/`) | Native performance, memory control, camera SDK access; standalone pure-Go (`CGO_ENABLED=0`) `/v1` collaboration server with `modernc.org/sqlite`. |
| Desktop GUI | **Qt 6 Widgets** (+ **Qt 6 Network**) | LGPLv3, linked dynamically. Qt 6 is required; there is no Qt 5 path. `Qt6::Network` serves startup release checks, opt-in SkySolver, the local phone status page (`remote/`), and the opt-in collaboration client (`collab/`). |
| Development environment | **Visual Studio 2026 + MSVC** | Built with `/W4 /permissive- /utf-8`. |
| Build system | **CMake + Ninja** | Presets in `CMakePresets.json` / `CMakeUserPresets.json`. |
| Testing | **Qt Test + CTest** (+ Go `go test`) | 50 CTest suites covering core, detection, sky/polar, time-lapse, Lunar Atlas, CLI, camera fakes, offscreen UI, and collaboration server/client conformance. |
| Image & video processing | **Plain C++ loops + OpenCV 4.14.0 + CFITSIO 4.7.0 + FFmpeg 9.0 (LGPL)** | Real-time detection and feature lock stay in plain C++ loops. OpenCV (Apache-2.0) powers time-lapse demosaicing, alignment, sharpening, and offline lunar plate solving; CFITSIO handles 32-bit float FITS stacks and stills; external LGPLv3 FFmpeg encodes MP4 and GIF outputs. |
| Evidence files | **SER & uncompressed AVI, written and read by SeleneWatch** | Built-in SER v3 reader/writer and uncompressed AVI 1.0 / OpenDML 2.0 reader/writer (`AviReader`, `AviWriter`); PNG through Qt for overview/preview images. |
| Recorded input | **SER and uncompressed AVI, both with SeleneWatch's own readers** | Uncompressed AVI is lossless and is what planetary capture programs write. A compressed AVI is refused with its codec shown. |
| Cameras | **Native vendor SDKs, one adapter per family** | ZWO ASI (`ASICamera2`, shipped), QHYCCD, Player One, and ToupTek-based families (observer-installed runtimes). SDKs stay out of the repository and are optional at build time (Section 6, Camera support). |
| Mount | **ASCOM through late-bound COM** | Guide pulses and end-of-session tracking stop during observing; supervised per-slew movement only inside the polar alignment assistant (Feature-78) and **Go to…** (Features 129 and 143). No ASCOM code is copied or linked. Optional at build time; a simulated mount serves the tests. |
| Feature lock | **Plain C++ loops** | Normalised cross-correlation of a small template in a small window, a few times a second. |
| Version control | **Git** | |

### SER details that affect correctness

- The header is 178 bytes, followed by the frames and an optional trailer of one 64-bit time per frame.
- Trailer times are UTC in 100 ns ticks since 0001-01-01 (the .NET epoch). This is not Windows `FILETIME`, which counts from 1601.
- The header's `LittleEndian` field is used inverted in practice: capture software writes 0 for little-endian data, and SER Player, PIPP, and Siril read it that way, although the specification's wording says the opposite. SeleneWatch writes 0 for its little-endian data and reads files the way those tools do.
- `PixelDepthPerPlane` is specified as the number of significant bits, but it cannot be relied on. The observer's FireCapture recordings store 12-bit data in the top bits of the word with `PixelDepthPerPlane` set to 16. For foreign/legacy files the reader retains its existing inference from the low bits of the first frames. The writer preserves the word layout: low-aligned 9–15-bit samples name that depth; high-aligned samples and full RAW16 camera words name 16. Both use two bytes. Significant bits and alignment are also recorded in the sidecar. Both 12-bit layouts and the Mini's RAW8/RAW16 files have been checked in Siril. SharpCap/QHY-specific samples remain open (Evidence rule 2).
- New SeleneWatch files put a compact sample interpretation in the standard 40-byte Observer text field, for example `SeleneWatch;layout=16L`, `SeleneWatch;undated;layout=8L`, or `SeleneWatch TEST DATA;layout=12H`. This preserves the declared live processing units (and whether an undated replay's SER trailer was anchored at save time only to preserve source frame intervals) on replay even when every sampled low bit happens to be zero. The reader validates that declaration against storage depth instead of inferring padding. Test marking survives when a later frame makes the clip test data. Native payload and UTC trailer are unchanged, and independent readers can ignore this text. Existing written clips are never rewritten.
- Checked on the observer's own files (FireCapture 2.x, November 2026): `LittleEndian` is 0 and the data is little-endian, which confirms the inverted use; every file has a trailer in UT; and the header's local `DateTime` also holds UT, so only `DateTime_UTC` and the trailer are used for time when reading. When writing, `SerWriter` populates both `DateTime` (offset 162) and `DateTime_UTC` (offset 170) with the UTC start ticks (matching FireCapture), because the SER v3 specification treats `DateTime <= 0` as "no timestamps and no trailer", causing SER Player and other tools to ignore the trailer and fall back to a default frame rate.
- "12-bit data in the top bits" is nearly but not exactly true of the observer's 16-bit file. In about half its frames one sample has bit 3 set, a half-step between two 12-bit levels, probably from the camera's defect-pixel correction. The reader therefore records 13 significant bits. It records the bits the data uses, never fewer, so no later step can drop a bit that carries data (Feature-6, Part A).
- Every written file is checked by reading it back in the tests, and by opening it in SER Player, PIPP, or Siril before a release.

## 10. Key Engineering Considerations

- **Throughput and backpressure:** Acquisition, analysis, preview, and writing run at different speeds. Queues are bounded and overload is visible (Section 6).
- **Memory budget:** The ring is sized in seconds, and one RAM limit covers every live frame: the ring, the open clip, and the clips waiting for the writer. Pixel buffers are recycled through a pool; a warm stream does not allocate one per frame.
- **False positives:** Expect noise, hot pixels, cosmic-ray hits on the sensor, satellite glints, meteors, aircraft, birds, seeing, cloud, tracking drift, and the mount corrections themselves. The trigger measures noise per pixel from the frames themselves, because the sunlit limb and the earthshine differ by far more than any single threshold allows; test injection measures what is left.
- **Event integrity:** A trigger must not lose the frames that motivated it, and detection must not go blind while a clip is busy (Evidence rule 5). Tests cover overlapping candidates, long events, write failures, a full disk, and a stop in the middle of a clip.
- **Failure at thread boundaries:** An exception on the source thread is caught at the top of that thread, reported to the window, and ends that thread cleanly. Recovery is not attempted inside the per-frame loop. The writer catches per clip, so one bad clip does not end the session's record (Feature-7). A mount call that hangs stalls the guide thread only.
- **Mount safety:** Guiding is off at every start until the observer turns it on. The one exception is guiding that the observer's own agent turned on in a setup that the observer asked for: it goes on after the observer's start (Feature-119). Only bounded guide pulses are sent, only on a trusted measurement, and only to a mount that reports it is tracking. Guiding that stops for a safety reason is not resumed without the observer (Feature-8).
- **Extensibility:** New sources and detectors are added without changes to the GUI's frame path. A shared interface is introduced when a second implementation exists, not before.
- **Observability:** Show the acquisition rate, buffer occupancy and the memory of all live frames, detector noise and peak, dropped frames, overload count, writer backlog, write rate, and the lock score, field offset, and guiding state.

No fixed resolution, frame rate, buffer duration, or performance guarantee is promised. Targets are set from measurements on real hardware.

## 11. Code Organization

All application code is under `src/`, one folder per job (Design-2, 22 November 2026). Release packaging lives in `packaging/`: the install rules and package settings, the check run on every package, the release script, and the Qt notices shipped with a release ([DEVELOPER.md](DEVELOPER.md), *Building a release*). Tests are in `tests/`, manual probes in `tools/`.

The release number (`YYYY.MM-NN`, set once in `CMakeLists.txt`) and the Git revision are generated into `selenewatch_version.h` at build time and recorded on every `event.txt` and `recording.txt`, so each piece of evidence names the program that wrote it.

A directory is introduced when several files share one job and the dependency direction is clear. Feature-6 introduced `sources/` and `recording/`. Feature-10 introduced `cameras/` for the ZWO and QHY SDK boundaries, frame sources and shared raw-layout helper. Feature-16 added Player One and ToupTek there, and `cameras/vendor_runtime` for loading a vendor DLL the observer installs (QHY, Player One, ToupTek). The window sees each camera family through `CameraFamilyPanel` (`ui/cameras/camera_family_panel.h`): its Source entry, discovery, requested settings, the source it makes, readbacks and live controls. Each family is one implementation, and the window names none of them. Design-2 moved the remaining root files into folders by job:

```text
SeleneWatch/
├── CMakeLists.txt
├── src/
│   ├── app/         # main.cpp and the Windows resource script
│   ├── ui/          # The window, its docks and dialogs; ui/cameras/ and ui/widgets/
│   ├── collab/      # Opt-in /v1 collaborative flash watching client, logger, and process managers
│   ├── remote/      # Local read-only phone status page server and QR code generator link; the local pipe of the observer's agent
│   ├── cli/         # Headless batch scanner (SeleneWatchCli.exe)
│   ├── session/     # Session: the frame path from source to capture, preview, and guider
│   ├── settings/    # What is saved between launches
│   ├── timelapse/   # Lunar and planetary time-lapses, sky time-lapse, viewer GIF/AVI export
│   ├── guiding/     # Feature lock, guider, calibration
│   ├── mounts/      # One adapter per mount family, and the simulated mount
│   ├── simulation/  # The simulated camera: the Moon, the air and the sensor
│   ├── autotune/    # Area/brightness statistics; noise level for K, live and batch
│   ├── sky/         # Sun and Moon times, exposure follower, plate solving, polar alignment, limb PSF
│   ├── cameras/     # One adapter per camera family, each optional at build time
│   ├── sources/     # Synthetic and recording sources
│   ├── recording/   # SER/AVI I/O, metadata, clip overviews, photometry, collab holds/checks, reports, FFmpeg
│   ├── capture/     # Ring buffer, event capture, clip assembly
│   ├── detection/   # Candidate detection, shared PSF spot fitter, settings and defaults
│   ├── display/     # Frames to screen images, Lunar Atlas projection, offline NASA lunar solver
│   └── core/        # Frame, FramePool, and other shared plain types
├── server/          # Optional standalone Go /v1 collaboration server, test-node CLI, OpenAPI & vectors
├── data/            # Bundled public-domain NASA LRO/LOLA nearside lunar reference maps
├── tests/
├── tools/
├── packaging/
└── docs/
```

Dependencies point one way, down this list: `ui` depends on everything below it; nothing below depends on the window or Qt Widgets. The recording writer uses Qt Gui's image and painting classes for display previews. `guiding` depends on `mounts`, `recording` (the guide log goes through the event writer) and `core`, and not on `capture` or `detection`; the detector and the capture do not know that a mount exists. The allowed dependencies of each folder are listed in [DEVELOPER.md](DEVELOPER.md), *Code organization*, and checked by the `dependency_rules` test.

`selenewatch_core` is a static library shared by the application, processing tests, and manual recording probe. It has no Qt Widgets dependency. `selenewatch_ui` contains the window, preview widget, and detection panel and is shared by the application and window tests. Qt itself remains dynamically linked. Tests no longer list core sources a second time.

## 12. Development Stages

| Stage | Content | Feature | State |
| --- | --- | --- | --- |
| 1 | Bootstrap: Qt Widgets / CMake application, Git, conventions | — | Done |
| 2 | Preview and synthetic source, frame-rate diagnostics | Feature-2 | Done |
| 3 | RAM ring buffer and memory readout (the source interface was deferred until a second source existed) | Feature-3 | Done |
| 4 | First detector and event capture | Feature-4 | Done |
| 5 | **An evidence-safe core.** Shared frames, detection on every frame, a writer that owns its backlog, a candidate log, and a file conversion separate from the preview | Feature-7 | Done |
| 6 | **Recordings in, SER out.** The source type, `Session`, `StreamInfo`, Mono16 frames, playback of SER and uncompressed AVI recordings (whole or looped), the injected test signal, and the SER clip writer | Feature-6 | Done |
| 7 | **A measured trigger.** Per-pixel noise, live controls, overlays, and measurements on the observer's recordings | Feature-9 | Implemented; field calibration partial |
| 8 | **Seeing the faint side.** Display stretch, Bayer colour, source-time windows and a shared image/analysis byte ceiling | Feature-5 | Implemented; real-earthshine display check pending |
| 9 | **First light.** The ZWO adapter, then the QHY adapter, camera controls, the dropped-frame record, and manual save | Feature-10 | Both adapters and manual save implemented. QHY hardware and observing checks pending. |
| 10 | **A stable field.** (A) feature lock and drift readout; (B) the guiding loop on a simulated mount; (C) the ASCOM mount adapter | Feature-8 | Built; a real mount under the Moon is pending |
| — | **An overview of every clip.** One picture per clip: what changed, where, when, and the clip's flags | Feature-12 | Built; review of real clips pending |
| — | **Watching the sky.** A second target with its own settings: large brightenings, release of slow drifters, a detection mask, linked clips without repeated history, and a disk reserve for both targets | Feature-11 | Built; a night outside done |
| — | **A trigger for darkening.** Dark patches and large darkenings, for transits in front of the sunlit Moon; off by default after measurement on recordings. Since Feature-31 it is the shadows watch, which since Feature-45 looks only for falls | Feature-13, Feature-31, Feature-45 | Built; a real transit pending |
| — | **Sky extras.** Watching from dusk to dawn by the Sun's altitude (the dusk start was removed in Feature-32), an exposure that follows the sky, a suggested kind for each clip (replaced by measured groups in Feature-46), polygon masks | Feature-15 | Built; a night outside done |
| — | **Two ways to watch the sky, and a time-lapse beside the slow one.** Fast events at up to 40 ms and slow, faint light at up to 2 s, each with its own detection, capture and follower settings; a frame every 30 or 60 s kept losslessly and in an MP4 built as the night goes | Feature-35, Feature-36 | Built; a night outside pending |
| — | **The end of a session.** One Ends setting for Monitoring and time-lapses (local time, duration, dawn, the Moon's altitude); keep or stop the mount's tracking at every end by itself; lost guiding ends the session | Feature-32 | Built; a real mount at a scheduled end pending |
| — | **A morning page and a phone page.** The nightly report groups clips by what was measured (brief, moving, wide, other), shows one crossing's clips as one event and opens a clip's SER in the observer's own player; a read-only status page for a phone on the local network, found with a QR code | Feature-46, Feature-47 | Built; a real report link in a browser and the page on a phone at the telescope are pending |
| — | **Player One and ToupTek cameras** (ToupTek also for cameras it makes for other brands), with the observer's own vendor DLL | Feature-16 | Built and checked with deterministic camera tests and runtime DLL loading; physical cameras pending |
| 11 | **The full session record.** Continuous recording, the time model, complete clip metadata | Feature-14 | Built; a predicted transit recorded with a schedule is pending |
| — | **Time-lapses, processing & export.** Burst stacking to 32-bit FITS, lunar anchor alignment, fixed-camera preset, idle-gap transit watch, deconvolution, six-layer wavelets, quality graph, tile alignment with alignment points and exclusion zones, After histogram, MP4/GIF/SER export | Feature-18, 37, 68, 70, 84, 87, 91, 96 | Built; Moon and Saturn time-lapses captured at the telescope |
| — | **Stabilized detection & enhanced detectors.** Sub-pixel detection stabilization, lunar edge-artifact filter, enhanced shadow motion and enhanced flash PSF fitting (experimental), star-drift compensation, optional meteor-only filter | Feature-50, 54, 76, 80 | Built and tested on real/NASA/synthetic recordings; live telescope earthshine & transit checks pending |
| — | **Lunar Atlas & offline plate solving.** Offline NASA LRO/LOLA orthographic solver (dated and undated), live drift tracking, still-image inspection, Flashes **Determine Lunar Coordinates** pre-solve + live overlay + 3-way solver selector, **Flash Analysis** photometry pages (`flash-<n>.html`) | Feature-55, 63, 67 | Built and tested on real lunar recordings; live earthshine pre-solve lock check pending |
| — | **Batch scanning, CLI, Measure & recording viewer.** Desktop batch scanner, `SeleneWatchCli.exe`, preview **Measure** (Area & Seeing), finding-card reports with event pages, in-app SER viewer with GIF and uncompressed AVI export | Feature-62, 65, 73, 79, 81, 86, 89, 90, 92, 94 | Built and tested; ALFI/LunarScan & real colour AVI check pending |
| — | **Polar alignment assistant.** Local ASTAP/Watney star-field solving, site obstructions, recommended views, supervised per-slew ASCOM alignment, live knob-adjustment feedback | Feature-78, 82 | Built and tested on a scripted mount and mount simulators; switched off in releases until it has been tried on a physical mount |
| — | **Watch lunar flashes together (experimental).** Opt-in `/v1` private group protocol, bundled pure-Go `SeleneWatchServer.exe`, Follow/Compare/Recover roles, `collab_cache/` scratch holds & 4-guard recovery, live lunar map, 6-node test fleet, Host/Client/nightly reports | Feature-93 | Built and tested in software & 6-node simulation; real multi-site night pending |
| 12 | **Later.** Alt-azimuth guiding, Moon acquisition after polar alignment, additional camera families as observers bring hardware | Feature-71, 78 (stage 5) | Planned |

Each stage ends with something that can be used or measured, and one feature is one stage.

The order follows three rules.

1. **Safety before data.** Feature-7 came first because it removed two ways real data could be lost or damaged: the blind period (Evidence rule 5) and evidence written through the preview conversion (Evidence rule 3), which the 16-bit frames of Feature-6 would otherwise trigger. It also settled frame ownership, which every later stage builds on.
2. **Real data before hardware.** The observer has years of lunar recordings. Stages 6 and 7 run them through the path and measure the trigger on them. The trigger is the part of the design most likely to be wrong, so it meets real data before a camera adapter is written and before a night at the telescope depends on it. The SER reader and writer are built together in Stage 6, because each is the other's test.
3. **Nothing arrives before it can be used.** The camera comes after SER clips and the display stretch. Without the first, a 16-bit clip would be written as hundreds of slow PNG files. Without the second, the earthshine side cannot be seen on the screen. Guiding comes after the camera it needs.

What can move: Stage 8 moves ahead of Stage 7 if the recordings are too dark to work with under a fixed shift. Parts A and B of Stage 10 need no hardware and can run alongside Stages 7 to 9. Manual save can be built any time after Stage 5. The order of the remaining stages may change with hardware availability and measurements.

## 13. Open Decisions

- **Time reference:** PC clock with recorded synchronisation state only, or also a GPS reference (including GPS-stamping cameras), and when.
- **Overlapping candidates for long events:** Feature-7 extends the open clip up to a cap and starts another when the cap is reached. Whether transits need a different rule is decided with the transit detector.
- **Writer speed at camera scale:** frame ownership is decided (shared frames, Feature-7). How much RAM waiting clips may hold, and whether the SER writer keeps pace with the largest frames, is decided by measurement in Feature-5.
- **QHY hardware and redistribution.** Verify native layout, controls, getters, stop and reconnect behavior on the physical camera. Loss counts stay unknown until the adapter can establish them. The current integration loads the user's DLL. Bundling QHY components would require verifying their redistribution terms. [QHY integration and validation](docs/qhy-development.md)
- **Guiding on real mounts:** whether the lock template needs refreshing over a session, whether pulses disturb the detector enough to justify tracking-rate offsets, and how to serve alt-azimuth mounts (Feature-8, Open decisions).
- **Field shift in the detector:** The [reference/rearming follow-up](docs/reference-and-manual-validation.md) replaces whole-frame holds with local patch protection and independent patch persistence. Repeated registration controls now have fewer aligned passing frames on mare/terminator/rim; RGB remains persistently active. Registration stays outside the application. Complete-recording recovery remains position/threshold dependent and partly saturation-limited; longer unclipped earthshine/bright-limb comparisons remain necessary before choosing observing settings or claiming one K serves both halves of the Moon.
- **Clip metadata format:** one machine-readable format that is still easy to read by eye (today `event.txt`; Feature-6 shows a proposed `event_summary.json`). Decided once, for all clips, before the full session record stage.
- **Camera-specific sample packing:** The Mini's lower-bit checks support retaining the full RAW16 word, with ADC depth separate. New SeleneWatch SER files declare that interpretation explicitly. SharpCap/QHY-specific samples and camera-specific colour binning still need validation.
- **Storage location** once there is a settings page.

## 14. Architecture Is Deliberately Revisable

This architecture is a working proposal, not a fixed contract. It will change through prototyping, measurement, observing experience, and scientific and technical feedback. We should be prepared to revise:

- component and directory boundaries;
- threading, queueing, ownership, and ring-buffer strategies;
- image-processing libraries;
- event detection and recording approaches;
- storage formats, metadata, and export mechanisms;
- GUI layout and workflow;
- implementation priorities and supported camera SDKs and mount interfaces.

The evidence rules in Section 4 change only by an explicit, recorded decision. Everything else is guided by **reliable evidence capture, simplicity, testability, maintainability, and measured performance**. Record important decisions and their trade-offs in the feature files as the project matures.

---

*SeleneWatch — project description, revised November 2026.*
