# Collaborative Lunar Flash Watching (Experimental — Feature-93)

**Status:** **Experimental.** Implemented in software and tested with automated CTest suites, Go conformance tests, and a local 6-node simulator fleet. **Waiting for a real multi-site night at separate telescopes.**  
**License:** BSD-2-Clause (original SeleneWatch C++ and Go code).  
**Normative wire specification:** [docs/collab-protocol-v1.md](docs/collab-protocol-v1.md) · [server/openapi.yaml](server/openapi.yaml) · [server/testdata/vectors/v1_conformance.json](server/testdata/vectors/v1_conformance.json)  
**Observer quick-start:** [MANUAL.md — Watch lunar flashes together (experimental)](MANUAL.md#watch-lunar-flashes-together-experimental) · [How flashes are found](FLASH_DETECTION.md)

This guide explains how SeleneWatch's collaborative watching protocol (`/v1`) works end to end: roles, authentication, message types, server-side event matching, client-side disk holds and 4-guard recovery checks, hosting, session logs, offline reports, and testing.

---

## 1. Design Goals and Evidence Guarantees

A single-site brightness spike on the Moon's dark side is only a candidate; a lunar impact flash is normally confirmed when at least two independent telescopes at separate locations record it at the same time and lunar position.

Every piece of the collaborative subsystem follows four strict rules:

1. **Opt-in networking:** Nothing connects automatically. You start a local host server or join a watch group only when you click **Start Hosting** or **Join Group**.
2. **Evidence stays untouched on disk:** Raw video frames (`event.ser`, `recording.ser`) and `events/` folders are never uploaded, modified, or copied into collaboration folders. Reports link read-only to existing local clips.
3. **Minimal shared metadata:** Exact GPS coordinates, camera serial numbers, invite codes, and bearer tokens are never broadcast, logged to JSONL audit files, or written into HTML reports. Participants identify their location only with a coarse `site_group` tag (for example `site-east`).
4. **Zero blocking on the frame path:** Network I/O, scratch-SER writing, and recovery photometry all run on separate background threads or the Qt event loop. A network outage, `403`, `429`, or server crash never interrupts local capture.

---

## 2. Roles and Conformance Levels

A watch group has one **Host** (group administrator) and any number of approved **Stations**.

| Role (`role`) | Conformance Level | What it does |
| --- | :---: | --- |
| `follow` | 0 | Read-only live lunar map, roster, and history of the group (`GET /v1/snapshot`, `GET /v1/updates`, `PUT /v1/presence`). Cannot publish messages. |
| `compare` | 1 | Level 0 + publishes solved flash `report` messages (`POST /v1/messages`) with idempotent retries. Never spills scratch holds or sends recovery `check`s. |
| `recover` | 2 | Level 1 + publishes `notice` / `notice_cancel` when coordinates are unlocked, spills unmodified raw frames to `collab_cache/` on incoming notices, and runs 4-guard recovery `check` photometry. |
| Host | *(host credential)* | Creates the group, issues expiring single-use invite codes, approves or rejects pending joins after verifying the short code out-of-band, revokes stations, exports the unpruned audit timeline, and closes the group. The host's own telescope joins as an ordinary station. |

**When `accepts_notices` is true:** In the main SeleneWatch desktop client, `PUT /v1/presence` advertises `accepts_notices: true` **only** when all three hold:
- the station is live in **Recover** mode,
- **Moon Flashes** Monitoring is actively running, and
- **Determine Lunar Coordinates** is locked (valid `LockedLunarSolve`).

Otherwise `accepts_notices` is `false` and no scratch holds or recovery checks run.

---

## 3. Session and Authentication Lifecycle

1. **Create group (Host):** `POST /v1/groups` returns `group_id` and a bearer `host_token`.
2. **Issue single-use invite (Host):** `POST /v1/groups/{id}/invites` creates one expiring single-use invite code (`expires_minutes`, optional private label).
3. **Request join (Observer):** `POST /v1/joins` submits the invite code, `nickname`, coarse `site_group`, requested `role`, and optional `aperture_mm`. The server returns `join_id`, a short `verification_code`, and a `pending_token`.
4. **Approve out-of-band (Host):** The observer reads or messages the short `verification_code` to the host. `GET /v1/groups/{id}/joins` lists pending requests; `POST /v1/joins/{id}/approve` approves (with granted `role`) or rejects.
5. **Poll for approval & sync (Observer):** `GET /v1/join` (with `pending_token`) returns `station_id` and `station_token` once approved. The client immediately fetches `GET /v1/snapshot` and enters the `GET /v1/updates?after=<cursor>` long-poll loop.
6. **Heartbeats:** Stations send `PUT /v1/presence` periodically (`status`, `accepts_notices`, `aperture_mm`). Presence expires after ~90 s without heartbeats.
7. **Long-poll & resync:** Each `GET /v1/updates?after=<N>` waits up to 25 s (staying safely under typical 100 s reverse-proxy timeouts). If `N` fell behind the server's retained update window, the server returns `410 Gone` and the client reloads `GET /v1/snapshot`. Network failures retry with capped exponential backoff.
8. **Revocation & close:** `DELETE /v1/groups/{id}/members/{station}` immediately wakes any active long-poll for that station with `403 Forbidden`. `POST /v1/groups/{id}/close` closes the group against further joins or publishes.

Every authenticated request sends `Authorization: Bearer <token>`. Tokens are never placed in URLs, JSONL logs, or HTML reports.

---

## 4. Wire Protocol (`/v1`) and Server Matching Rules

The complete normative specification lives in [docs/collab-protocol-v1.md](docs/collab-protocol-v1.md) and [server/openapi.yaml](server/openapi.yaml).

**Taking part with another program:** [clients/python](clients/python/README.md) is a client in one Python file, with examples for the three roles and a group watch on one PC to try it with (Feature-101).

### 4.1 Endpoints

| Endpoint | Auth | Purpose |
| --- | --- | --- |
| `GET /v1/health` | None | Liveness probe (`{"ok":true,"version":"1.0.0-draft"}`). |
| `POST /v1/groups` | None | Create the private watch group of this server with closing UTC. A second one gets `409` (`group_exists`). |
| `POST /v1/groups/{id}/close` | Host | Close the watch group cleanly. |
| `POST /v1/groups/{id}/invites` | Host | Create one expiring single-use invite code. |
| `POST /v1/joins` | None (invite in body) | Request to join; returns `verification_code` and `pending_token`. |
| `GET /v1/join` | Pending token | Poll approval status (`pending`, `approved`, `rejected`). |
| `GET /v1/groups/{id}/joins` | Host | List pending join approvals. |
| `POST /v1/joins/{id}/approve` | Host | Approve (with role) or reject a pending join. |
| `DELETE /v1/groups/{id}/members/{station}` | Host | Revoke a station immediately (`403` on active long-polls). |
| `PUT /v1/presence` | Station | Update online status, `accepts_notices`, and `aperture_mm`. |
| `POST /v1/messages` | Station (`compare`/`recover`) | Publish `notice`, `notice_cancel`, `report`, or `check`. |
| `GET /v1/snapshot` | Station or Host | Atomic snapshot (`cursor`, `group`, `roster`, `active_notices`, `events`). |
| `GET /v1/updates?after=<N>` | Station or Host | Long-poll updates (`> N`) or `410 Gone` if expired. |
| `GET /v1/groups/{id}/export` | Host | Export complete group metadata, roster (no tokens), events, and unpruned `audit_log` timeline. |

### 4.2 Message Types

All timestamps use RFC 3339 / ISO-8601 UTC with milliseconds. Selenographic coordinates use degrees (`latitude_deg` North positive, `longitude_deg` East positive).

- **`notice`**: early frame-hold request sent while an unlocked station runs a post-clip plate solve (`observation_id`, `capture_utc`, `exposure_ms`, `time_error_ms`, `expires_utc`).
- **`notice_cancel`**: releases partners' scratch hold lease early if the local trigger is rejected or fails to solve (`observation_id`, `reason`).
- **`report`**: solved lunar flash detection (`observation_id`, `capture_utc`, `time_basis`, `exposure_ms`, `duration_ms`, `frame_count`, `time_error_ms`, `latitude_deg`, `longitude_deg`, `position_error_km` as ~95% radius, `peak_sigma`).
- **`check`**: recovery photometry result from a `recover` station (`event_id`, `result` in `supporting_signal` / `checked_negative` / `inconclusive` / `unable_to_check`, window bounds, frame/drop counts, `trials_tested`, `peak_sigma`, `limit_sigma`, `control_max_sigma`, optional `peak_utc`, `aperture_mm`, `reason`). A `check` never triggers another `check`.
- **`event_link`** *(server-emitted only)*: retroactively updates `related_event_ids` and `ambiguous: true` on earlier events inside the same transaction when a new report creates a non-transitive link.

### 4.3 Grouping, Idempotency, and Rate Limits

- **Transactional idempotency:** Every `POST /v1/messages` executes in one SQLite write transaction. `notice`, `notice_cancel`, and `report` deduplicate by `(station_id, type, observation_id)`; `check` deduplicates by `(station_id, event_id)`. An identical retry returns `200` with the original acknowledgement; a conflicting payload returns `409 Conflict`.
- **Pairwise report matching:** Two reports match when both hold:
  - **Time gap** between `[capture_utc, capture_utc + duration_ms]` intervals `<= max(base_tol, time_error_A + time_error_B)`, where `base_tol = 0.85 s` if either report uses `host_arrival_estimated` and `0.10 s` if both are calibrated.
  - **Lunar great-circle distance** (`R = 1737.4 km`) `<= min(65 km, pos_error_A + pos_error_B + 6 km)`.
- **Strict all-members clique grouping:** A report joins an existing event only if it matches **every** independent report already in that event. If multiple events qualify, the server picks the smallest mean normalized distance `mean(Δt / 0.5 s + d_km / 15 km)` (tie-break: lowest `event_id`). Partial/ambiguous overlaps stay separate with symmetric `related_event_ids` and `ambiguous: true`.
- **Stale notice protection & isolated quotas:**
  - Client side: `CollabClient::postNotice()` drops outbound notices older than **9 s** before hitting the wire.
  - Server side: notices older than **12 s** return `200 {"ignored": "capture_too_old_for_ram_ring"}` without broadcasting and are capped separately (**30 / 60 s** default) so they never consume the fresh notice quota (**12 / 60 s** default). Solved `report` messages are never blocked by notice rate limits. `expires_utc` is clamped to at most `server_now + 120 s`.

### 4.4 Event Confirmation Tiers

| Tier | Condition | Map / Badge Meaning |
| --- | --- | --- |
| **Confirmed (N sites)** | Two or more distinct `site_group`s submitted independent `report`s | Emerald — multi-site candidate confirmation |
| **+Recovery** | One reporting site plus at least one effective other-site `supporting_signal` check | Cyan — faint sub-threshold corroboration |
| **Co-located** | Multiple `report`s, all sharing one `site_group` (no other-site support) | Amber — could be a local glint or aircraft |
| **Checked negative** | One reporting station, and at least one other station looked and found nothing | Blue on the map, grey in the reports |
| **Single-site** | One reporting station, and nobody has looked with a clear result yet | Blue — awaiting corroboration |
| **Ambiguous** *(flag)* | Proximity overlap with another separate event (`related_event_ids` non-empty) | Dashed amber link — requires human review |

A station that submitted an independent `report` for an event is excluded from that event's effective `checks` tally (self-check exclusion).

---

## 5. Station Handling: Reporting, Disk Holds, and 4-Guard Recovery

### 5.1 Immediate vs. Delayed Reporting

- **When Determine Lunar Coordinates is locked (recommended):** Once a brief flash episode finishes (~0.1–0.5 s), SeleneWatch unprojects the peak pixel using the locked `LunarView`, live cumulative stabilization drift, and onset-time libration, and sends a full solved `report` immediately — no prior `notice` needed.
- **After Start monitoring, and after a cloud:** a camera is opened again, or the stabilization has lost the Moon. The coordinates are then looked for once more, without a click, as soon as the stabilization holds the Moon (Feature-137). There is one try. Until the coordinates are there, and when the try fails, the station works as unlocked.
- **When unlocked (fallback):** SeleneWatch sends an early `notice` on candidate onset, waits for the clip's post-clip plate solve, and then sends either the solved `report` (reusing the same `observation_id`) or `notice_cancel` if the solve fails or the place is not on the Moon. Each moment of a clip has its own notice and report: triggers that follow each other within 0.5 s are one moment, and its strongest flash is reported. The clip is solved once, and the shift between its frames gives the place of every flash in it.
- **A find of the faint search (Feature-126)** goes the same two ways, but about 1.5–2 s after the flash at 25–30 fps, because the search needs 40 frames after it. `capture_utc` is the first lit frame, `frame_count` the lit frames, and `peak_sigma` the score of the search. A moment that the live detection has already announced or reported is not sent again. When the observer leaves the group, the station first waits until the search has seen the last frames. A flash from before the end is still sent; a flash after it is not. A find that is decided early, because Monitoring or the recording ended with fewer than 27 frames after it, is not sent either (`FaintFind::endedAfter`): the search cannot see then whether the light stays or flickers.
- **When the connection is lost:** `CollabClient` keeps a `report` or `check` that becomes ready, and sends it when the connection returns. One that was on its way is tried again, up to 5 times while there is a connection, and is otherwise kept too. The server counts the same message once. Nothing is kept for later when the group has closed, the host has removed the station, or the watch ends. Kept messages are in memory only. A `notice` is never kept: it helps only at once.
- **What partners sent meanwhile:** after the connection returns, the station loads the snapshot, so that everything is shown at once, and then asks for the updates after the last one that it handled (`/v1/updates?after=<cursor>`). Notices, cancellations and reports that it missed are handled as if they had just arrived, so a missed flash is checked while its frames are still in memory (at most 10 s). Otherwise the result is `unable_to_check`. When the server no longer has the missed updates (`410`), the station goes on from the snapshot without checking them.

### 5.2 Scratch Disk Holds (`CollabHoldStore`, `<output>/collab_cache/`)

Active only in **Recover** mode while Monitoring **Moon Flashes** with **Determine Lunar Coordinates** locked:

- **The last seconds in memory:** Recent frames stay in memory for at most **10 s**, shared with the rest of the program, together with their stabilization shift. They may take a quarter of the **RAM ceiling**. At the default 2 GiB that is 10 s of a 1280 × 960, 8-bit, 30 fps camera, and about 2 s of a 1920 × 1080, 16-bit, 60 fps one. The frames of a flash whose report comes 2 s after it need about 5 s with the normal search window. When the memory is shorter, the **Client** tab says so and names the **RAM ceiling**.
- **One flash, one copy:** Every notice, and every report without a notice, at once saves the unmodified raw frames around the flash to `<output>/collab_cache/hold-<n>/hold.ser`: `halfWin + 1.5 s` on each side, and 0.5 s more to spare. A notice or report that needs only frames which an existing copy covers shares it, as with two partners who saw the same flash. Otherwise it gets its own copy. Copies are never merged or extended.
- **A check always reads the copy.** The exact frame times, the drift, the marks and the camera's dropped-frame count stay in memory beside it, so nothing is rounded. Only a small square of each frame is kept during the search. Full frames are loaded only for a clip that is saved.
- **The capture comes first.** The camera's thread never waits for the disk. Frames that wait to be written count as frames in memory. Recover gives up its copy when its memory is full, when the capture needs the memory, or when more than half of a continuous recording's allowance waits for the disk.
- **When a copy is deleted:** when the check ends without a find, on `notice_cancel`, or when this station reports the flash itself, unless another partner's flash still needs it. After a find it stays until the clip is on the disk. If the clip cannot be saved, it stays until Monitoring stops. Without any of this it expires **120 s** after it was last asked for.
- **Limits:** **Cache cap** (default **5.0 GiB**, range `0.5–50.0 GiB`) and **Disk reserve** are checked with the expected size before a copy is opened, and again while it is written. Copies left by an earlier run are deleted at the start.
- **Raw colour cameras:** Recover is off, `accepts_notices` is `false`, and no frames are kept, because a search between the pixels would mix the colours.

### 5.3 Four-Guard Recovery Check (`CollabRecoveryChecker`)

When a partner `report` arrives on a ready `Recover` station:

1. **Duplicate suppression (Rules 2 and 3):** Skip if this station already reported or checked `event_id` or any event in `related_event_ids`. This is looked at again just before the search and before its result is sent. While a report of this station from within 2 s of the flash is unanswered, or a clip from then is being solved, the check waits, at most **60 s**.
2. **Post-window wait (Rule 7):** Defer fresh immediate reports until `capture_utc + halfWin + controlSpan (1.5 s) + 0.5 s` so symmetric post-event frames finish arriving.
3. **Search radius:** the partner's stated position error plus our own, between 6 and 35 km and between 4 and 20 pixels. Ours is the one that our reports state: four of our pixels, and at least 4 km. It is an estimate, not a measurement of the solve.
4. **Search half-window (`halfWin`):** Configurable **Window ±** (`0.5–2.0 s`, default **1.0 s**); narrows automatically to **±0.25 s** when both stations report calibrated timing.
5. **Lunar-aligned inverse-mapped photometry:** Projects `(lon, lat)` into each frame using `(cumDx - baseDx, cumDy - baseDy)`. Builds per-pixel median and robust `1.4826 × MAD` noise from **control frames only** (never smoothing the raw target frames).

Frames with a test flash (**Inject blip**, or drawn by a synthetic scene) are left out of the search and of the quiet frames. If one falls inside the search, a flash that was not found is `inconclusive` (`test_flash_in_window`) instead of `checked_negative`.

`checked_negative` needs frames of the place during the whole search time, without a hole longer than 0.1 s or three frames. Otherwise the answer is `unable_to_check` (`frames_missing_in_window`). Other reasons for `unable_to_check` are `frames_expired_before_report`, `frames_not_kept`, `insufficient_frames`, `not_enough_memory`, `recording_needs_the_disk`, `disk_too_slow`, `disk_reserve`, `cache_limit`, `disk_write_failed`, `temporary_copy_unreadable`, `check_failed`, `raw_bayer_unsupported` and `outside_fov`.

A check belongs to one group watch and one monitoring run. When either ends, waiting checks and late results are dropped, and `client_session.jsonl` gets a `local_check_dropped` line with the reason. **Stop monitoring** therefore waits for running checks and announced flashes, at most 60 s.

The result says what was really done: the times of the first and last frame searched, the radius after the limit of 20 pixels, this station's exposure, the frames searched and dropped, and `offset_km`, the measured distance between the reported place and the spot found. A measured value of 0 is sent. When nothing could be searched, only the reason is sent.

A **`supporting_signal`** check must pass all four guards:

1. **PSF-matched spot fit (`fitFlashSpot`):** Shared 9×9 weighted least-squares fitter ([src/detection/flash_spot_fit.h](src/detection/flash_spot_fit.h)) projecting out local background offset, linear slopes, and sub-pixel shift derivatives, testing 2D Gaussian templates (FWHM 2–4 px) against single-pixel impulses.
2. **Trials-corrected threshold:** Scales `limit_sigma` to `trials_tested` (independent PSF patches × target frames) for a target false-alarm rate `α = 0.005`, clamped to **3.5–5.2σ**. The shape test of guard 1 subtracts the noise that must be left over in its 81 pixels, and the noise of the quiet frames is corrected for the smoothing of reading between their pixels. Guard 1 also wants at least 5 of the 9 central pixels above 2.5 times the noise, so near the limit it still decides first: in real frames the weakest spots found scored 5.1–5.5σ.
3. **Off-time control windows:** Runs the identical scorer across all control frames (`control_max_sigma`). If `control_max_sigma >= limit_sigma` (for example boiling seeing or passing cloud), returns **`inconclusive` (`elevated_control_noise`)**. Otherwise requires `peak_sigma >= 1.3 × control_max_sigma`. A spot above the limit and above the strongest quiet frame, but by less than that, is `inconclusive`.
4. **Hot pixel guard:** a hot pixel stays on the sensor while the Moon moves. In the quiet frames that have moved at least 2 px from the frame of the flash, the same sensor pixel must not be `>= 3.0σ` above its 5×5 surrounding ring in half of them or more; otherwise the answer is `checked_negative` (`fixed_sensor_pixel_rejected`). With fewer than four such frames nothing is rejected, because a small bright feature of the Moon would look the same.

A `supporting_signal` saves the unmodified raw frames, up to 2 s before and after the peak, in `<output>/events/moon/session-<UTC>/clips/` with `collab_origin: recovery event_id=<id> station=<st> result=<result>` recorded in `event.txt`. Such a clip follows the settings of its watch, including **Disk reserve**. It never leads to a report of its own, because it is not a second observation. A spot that passes the limit and is stronger than everything in the quiet frames, but not clearly enough, is saved in the same way and stays `inconclusive`: this station keeps the evidence, and the group gets no confirmation.

### 5.4 Playback and Test Video Sources

Replayed SER/AVI recordings are allowed in `Recover` mode for local two-window testing. When replaying or lacking absolute timestamps, wire `capture_utc` and the live hold index use wall-clock UTC so stations align in real time, while raw SER timestamps remain untouched and lunar libration is still computed from the frame's source date. Client reports clearly display a **TEST / PLAYBACK SESSION** banner.

---

## 6. Hosting, Networking, and Persistence

- **Local Go server (`SeleneWatchServer.exe`):** Standalone pure-Go (`CGO_ENABLED=0`) executable with embedded SQLite (`modernc.org/sqlite`).
- **One address of this PC:** The host chooses `127.0.0.1` (default: this PC, or a tunnel that runs on it) or another IPv4 address of the PC, and a port (default 8787). The server listens on that address only. When the address is gone or the port is in use, hosting does not start and says why. The Test Lab uses `127.0.0.1` with any free port.
- **Observers outside the network:** The host sets up a VPN, a tunnel or a forwarded port outside SeleneWatch. The server speaks plain HTTP, so a forwarded port alone is not encrypted. See [Which address to use](MANUAL.md#which-address-to-use).
- **One server, one group:** SeleneWatch starts a new server with a new database for each group. A server that already has a group refuses another one, also after the first has closed.
- **Database default:** Persistent `server.sqlite` inside `<output>/collab/host/host-YYYYMMDD-HHMMSS/` (configurable to **In-memory (fast)**).
- **Server audit log:** Append-only `-audit-log` JSONL file (`server_audit.jsonl`) recording group, join, approval, presence transitions, notice, report, link, tier, and check events without any bearer tokens or invite codes.
- **Unpruned host export:** `GET /v1/groups/{id}/export` (host token required; `403` for stations) returns the full event summary, roster (no tokens), and unpruned chronological `audit_log` timeline even after cursor rotation.

---

## 7. Session Logs, Offline Reports, and Folder Layout

No raw videos are ever copied into `collab/`. All reports are self-contained offline HTML (with embedded lunar map PNG snapshots) plus CSV/JSON exports.

```text
<output folder>/
    collab/
        host/host-YYYYMMDD-HHMMSS/        Host runs (Start Hosting)
            server.sqlite                 persistent group DB (when SQLite file selected)
            server_audit.jsonl            unpruned server audit timeline (no tokens)
            host_session.jsonl            host UI session log (no tokens)
            group_summary.json            counts + metadata + optional server_export
            events.csv                    one row per grouped event
            observations.csv              every report & check (effective flag included)
            group_report.html             offline group report + event dossiers + map
        test-runs/host-YYYYMMDD-HHMMSS/   Demo fleet host runs (marked SIMULATED; no videos)
        client/watch-YYYYMMDD-HHMMSS-<group>/  Always saved for client sessions
            client_session.jsonl          local context + session events (no tokens); a report is `local_report_made`, then `local_report_acked` or `local_message_not_sent`, with `local_message_waits_for_connection` before it if there was no connection
            evidence_index.json           event -> local clip / FOV mapping
            my_evidence.csv               buckets + feedback summary columns
            client_report.html            4 evidence buckets + partner feedback section
    collab_cache/hold-<n>/                Temporary copies for Recover (deleted after each check)
        hold.ser
    events/moon/session-<UTC start>/
        collab_summary.json               Sidecar linking the nightly report.html
```

**Client report (`client_report.html`) sections:**
1. **Confirmed / Corroborated Hits With My Evidence**
2. **Group Hits Inside My FOV — Inspect Manually** (with the expected `(x, y)` pixel). A flash that this station checked and did not see is listed here too, with that result.
3. **My Single-Site & Co-Located Detections**
4. **Outside My FOV / Offline / Unchecked**
5. **Feedback Received on My Submitted Observations** — every confirming partner report (nickname, aperture, site, Δt ms, distance km, coordinates, time basis, peak σ) and every recovery check (`supporting_signal`, `checked_negative`, `inconclusive`, `unable_to_check` with σ, limit, control max, aperture, and reason) for every observation you submitted.

**My Reports That Did Not Reach the Group** follows when there are any: flashes that were solved after the group was closed, or while the connection was lost.

**What counts as evidence.** Only a report, or a check with `supporting_signal`, puts an event under *My Evidence*. The other check results keep their own words. `my_evidence.csv`, the HTML page and `collab_summary.json` use the same rules, and none of them counts this station as its own partner. A clip saved by a recovery check is linked by the event's ID; any other clip is linked by its number to the reports of the flashes in it.

**Inside my field.** The expected pixel needs the locked lunar coordinates and the shift of the image at the time of the flash. While stabilization runs, SeleneWatch keeps that shift once a second for the last 12 hours, so a later lock can still place an earlier flash. When stabilization has found a new reference since then, or held no image at that time, the answer stays `unknown`.

**When reports are written.** Once, when the watch ends: on **Close Group**, **Stop Server**, **Disconnect**, removal by the host, or when SeleneWatch closes. A lost connection does not end a watch.

1. New detections stop belonging to the watch. A brief flash that is still being measured is sent.
2. SeleneWatch waits up to 60 s for flash clips that had already begun, their lunar solves, recovery checks and their clips, and reports not yet received by the server. **Finish Now** ends the wait.
3. A host who also observes finishes the station's own watch first. The host then closes the group, loads the server's timeline (at most 15 s), and writes the group report.
4. **Stop Server** keeps the server running for 2 more seconds, so that waiting observers learn that the group is closed.

A report that was written before everything had finished says what is missing. **Open Report** only opens the saved file. For every monitoring run that took part, SeleneWatch writes `collab_summary.json` so the nightly `report.html` displays a **Collaborative Watch** summary card, matched-clips table, and footer link; the report of a run that has already ended is written again.

---

## 8. Testing, Simulation, and Current Status

- **Group watch scenario (`SeleneWatchScenario`):** plays a short watch with a real server and three or six real SeleneWatch windows, each with a simulated telescope and camera: a normal night, or one with lost connections, a crash, a removed station and a stopped server. It compares the drawn flashes with every message, clip and report. See [DEVELOPER.md](DEVELOPER.md#the-group-watch-scenario).
- **Local Test Lab (`SeleneWatchTestNode.exe`):** Launches real local simulator processes speaking HTTP `/v1` against your local `SeleneWatchServer.exe`, including a one-click **6-node demo fleet** across `follow`, `compare`, and `recover` roles (with realistic jitter, optional random background detections, network pause/resume, and coordinated bright/faint/dual/co-located flash injection). `SeleneWatchTestNode.exe` writes zero files itself; host logs from the demo fleet go to `collab/test-runs/` and are flagged as simulated.
- **Automated suites:**
  - `collab_server` (`go test -count=1 ./...`): 7 golden conformance vectors, stale-notice rate-limit isolation, TTL clamping, `410 Gone` cursor expiry, revocation, unpruned audit export, and test-node hold merging / span cap / cancel / overlap cleanup tests.
  - `collab_python` (`clients/python/tests`): the Python client with a real server and with a server that gives wrong answers: joining, the matching vectors, lost connections, missed updates, and which flashes a station checks.
  - `collab` (`SeleneWatchCollabTests`): JSON codecs and Rule 4 self-check exclusion, live server host/client workflow, live test-node fleet + Moon map across all 3 UI themes, Option-A immediate flash report confirmation, end-to-end Host/Client logging + nightly report + partner feedback verification (zero leaked bearer tokens), and `diskHoldAndRecoveryCheckPipeline()` covering raw `hold.ser` round-trip, drifting faint Gaussian flash recovery, quiet `checked_negative`, 1-pixel cosmic-ray rejection, fixed-sensor hot-pixel rejection, notice merging/immediate cancel deletion, and unlocked refusal.
  - `collab_recover` (`SeleneWatchCollabRecoverTests`): which frames are kept for a partner's flash with five cameras, a slow or full disk and little memory, and what the search says about missing frames, uncertain spots, bright features and hot pixels (drawn frames).
  - `collab_station` (`SeleneWatchCollabStationTests`): what the **My Station** tab shows for every step of an own and a partner's flash, several flashes at once, dropped checks, messages that are not sent, a lost connection, the highlights and the filter.
  - `collab_client` (`SeleneWatchCollabClientTests`): late, repeated and invalid answers of the server, which messages are sent again, which are kept while the connection is lost, and what is done with messages that were missed meanwhile.
  - `collab_end_*` (`SeleneWatchCollabEndTests`): every way in which a watch can end for an observer, a host and a host who also observes, with a real server; flashes, checks and clips that finish just before, during and after the wait; failed saves; what each check result means in the report; links in folders with an apostrophe; checks that wait for an own report or belong to another group or run (`collab_end_checks`); and, with the real window, **Stop monitoring** during a check and a test flash followed by a drawn flash in a recording (`collab_end_window`).
- **Not yet tested:** A real multi-observer night with separate telescopes running over the internet.
