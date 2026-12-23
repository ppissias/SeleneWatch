# SeleneWatch Lunar Flash Collaboration Protocol (Experimental, `v1-draft`)

**Status:** **Experimental** (`v1-draft`, 21 December 2026) — provisional until validated in a live multi-observer pilot.
**License:** BSD-2-Clause (same as SeleneWatch).
**Companion files:** [COLLABORATIVE_WATCHING.md](../COLLABORATIVE_WATCHING.md) (full architecture & handling guide) · [server/openapi.yaml](../server/openapi.yaml) · [server/testdata/vectors/v1_conformance.json](../server/testdata/vectors/v1_conformance.json)

The key words **MUST**, **SHOULD**, and **MAY** in this document are to be interpreted as described in RFC 2119.

---

## 1. Roles and Tiered Conformance Levels

A private observing group has one **host** (organiser) and any number of approved **stations**.

| Level | Role (`role`) | Capabilities | Typical Effort |
| :---: | --- | --- | --- |
| **0** | `follow` | Read roster, live events, and updates (`GET /snapshot`, `GET /updates`, `PUT /presence`). Cannot publish observations. | ~40 lines |
| **1** | `compare` | Level 0 + publish solved `report` messages (`POST /messages`) with idempotent retries. Never spills scratch holds or sends `check`. | ~120 lines |
| **2** | `recover` | Level 1 + publish/consume `notice`, `notice_cancel`, disk-spilled scratch holds, post-window wait, and `check` photometry. | Full recovery client |
| Host | *(host credential)* | Create group, issue single-use invites, approve/reject pending joins after verifying the code out-of-band, revoke members, close group. The host's own telescope joins as an ordinary station. | Host UI / CLI |

---

## 2. Transport, Authentication, and Endpoints

- Base path: `/v1` over HTTPS (or `http://127.0.0.1` for local testing / tunnel origin).
- After join or group creation, every authenticated call **MUST** pass `Authorization: Bearer <token>`. Clients **MUST NOT** put tokens in URLs or logs.
- Clients **MUST** ignore unknown JSON fields on all responses and update payloads so v1.x additions stay backwards compatible.
- Server long-poll waits (`GET /v1/updates`) **MUST** return within **25–30 s** even when idle (safe under reverse-proxy timeouts such as Cloudflare's 100 s limit).

| Endpoint | Auth | Purpose |
| --- | --- | --- |
| `GET /v1/health` | None | Liveness check (`{"ok":true,"version":"1.0.0-draft"}`). |
| `POST /v1/groups` | None (or server host key) | Create a private group with closing UTC; returns `group_id` and `host_token`. |
| `POST /v1/groups/{id}/close` | Host | Close the group and reject further publishes. |
| `POST /v1/groups/{id}/invites` | Host | Issue one expiring, single-use invitation code. |
| `POST /v1/joins` | None (invite in body) | Submit invite, `nickname`, `site_group`, `role`, optional `aperture_mm`. Returns `join_id`, short `verification_code`, and `pending_token`. |
| `GET /v1/join` | Pending token | Poll approval status (`pending`, `approved` with `station_id` + `station_token`, or `rejected`). |
| `GET /v1/groups/{id}/joins` | Host | List pending join requests and their verification codes. |
| `POST /v1/joins/{id}/approve` | Host | Approve (with granted `role`) or reject (`approved: false`) a join request. |
| `DELETE /v1/groups/{id}/members/{station}` | Host | Revoke a station's access immediately (`403` on active long-polls and all later calls). |
| `PUT /v1/presence` | Station | Refresh online heartbeat (`status`, `accepts_notices`, optional `aperture_mm`). Heartbeats expire after ~90 s. |
| `POST /v1/messages` | Station (`compare`/`recover`) | Publish one `notice`, `notice_cancel`, `report`, or `check`. |
| `GET /v1/snapshot` | Station or Host | Atomic read returning current `cursor`, `group`, `roster`, `active_notices`, and `events`. |
| `GET /v1/updates?after=<N>` | Station or Host | Long-poll up to 25–30 s for updates with sequence `> N`. Returns `updates` and `next_cursor`, or `410 Gone` if `N` expired. |
| `GET /v1/groups/{id}/export` | Host | Export complete group metadata, roster (no tokens), events, and unpruned chronological `audit_log` timeline. |

### Status Codes
- `200 OK`: Accepted (including idempotent retries and ignored stale notices).
- `400 Bad Request`: Malformed JSON or out-of-range fields.
- `403 Forbidden`: Invalid/revoked token, wrong group, or `follow` station attempting to publish. The error `group_closed` means that the group has ended instead: every message after the host closed it, and every invite, join request or approval after that or after `closes_utc`. `closes_utc` does not end a running watch.
- `404 Not Found`: Unknown group, invite, join, or `event_id`.
- `409 Conflict`: Reused `observation_id` (or `(station_id, event_id)` for `check`) with a **different** payload.
- `410 Gone`: Requested `after` cursor fell behind the server's retained update log; client **MUST** reload `GET /v1/snapshot`.
- `429 Too Many Requests`: Per-station rate limit exceeded (clients drop rate-limited `notice` messages rather than head-of-line blocking solved `report`s).
- `503 Service Unavailable`: Server shutting down or tunnel unavailable.

---

## 3. Message Types and Field Semantics

All timestamps **MUST** use RFC 3339 / ISO-8601 UTC with fractional seconds (e.g. `2026-12-21T21:14:08.342Z`). Lunar coordinates are selenographic degrees: `latitude_deg` in `[-90, 90]` (North positive) and `longitude_deg` in `[-180, 180]` (East positive).

- **`notice`**: `{type, observation_id, capture_utc, exposure_ms, time_error_ms, expires_utc}` — early frame-hold request while local lunar solving runs.
- **`notice_cancel`**: `{type, observation_id, reason}` — releases partners' scratch lease early when local solving fails or trigger is rejected.
- **`report`**: `{type, observation_id, capture_utc, time_basis, exposure_ms, duration_ms, frame_count, time_error_ms, latitude_deg, longitude_deg, position_error_km, peak_sigma}`
  - `time_basis`: `"gps_midpoint"`, `"calibrated_midpoint"`, or `"host_arrival_estimated"` (uncalibrated USB/readout latency).
  - `position_error_km` **MUST** represent a **~95% confidence surface radius** (roughly $2.45\sigma$ in 2D, not $1\sigma$) so multi-station bright flashes do not falsely split under the strict all-members clique rule.
- **`check`**: `{type, event_id, result, ...}`
  - `result`: `"supporting_signal"`, `"checked_negative"`, `"inconclusive"`, or `"unable_to_check"`.
  - Supporting/negative checks include `checked_start_utc`, `checked_end_utc`, `valid_frames`, `dropped_frames_in_window`, `exposure_ms`, `search_radius_km`, `trials_tested`, `peak_sigma`, `limit_sigma`, `control_max_sigma`, plus optional local ADU counts and `aperture_mm`. `exposure_ms` is the checking station's own. `search_radius_km` is the radius really searched. A measured sigma of `0` **MUST** be sent, because a missing value means "not measured". `supporting_signal` also includes `peak_utc` and `offset_km`, the measured distance on the Moon between the reported place and the spot found (never the sender's uncertainty). `inconclusive` and `unable_to_check` include `reason`. A check that searched no frames **MUST NOT** include search times.
- **`event_link`** *(server-emitted update only)*: `{type: "event_link", event_id, related_event_ids, ambiguous}` — emitted whenever a later report retroactively links or flags an earlier event.

---

## 4. Server Normative Behaviour

1. **Transactional writes & idempotency:** Every `POST /v1/messages` runs in one SQLite write transaction.
   - Deduplicate `notice`, `notice_cancel`, and `report` by `(station_id, type, observation_id)`.
   - Deduplicate `check` by `(station_id, event_id)`.
   - An identical retry **MUST** return `200` with the original acknowledgement; a conflicting payload **MUST** return `409`.
2. **Stale notice filter & TTL clamp (Rule 4):**
   - If `server_now - notice.capture_utc > 12 s`, the server **MUST** return `200 {"ok": true, "observation_id": ..., "ignored": "capture_too_old_for_ram_ring"}` without broadcasting. Ignored stale notices use a separate abuse rate cap (default 30 / 60 s) so they cannot starve a station's fresh notice quota.
   - The server **MUST** clamp `notice.expires_utc` to at most `server_now + 120 s` before storing or broadcasting.
   - The server **MUST** enforce a per-station fresh notice rate limit (default 12 fresh notices / 60 s, returning `429`). Solved `report` messages are never blocked by notice rate limiting.
3. **Pairwise agreement & strict clique grouping:**
   - Two reports $A$ and $B$ agree iff:
     - **Time gap** between `[capture_utc, capture_utc + duration_ms]` intervals is `<= max(base_tol, time_error_A + time_error_B)`, where `base_tol = 0.85 s` if either report uses `host_arrival_estimated` and `0.10 s` if both are calibrated.
     - **Great-circle lunar distance** ($R_{\text{Moon}} = 1737.4\text{ km}$) is `<= min(65 km, pos_error_A + pos_error_B + 6 km)`.
   - A new report joins an existing event only if it agrees with **every** independent report already in that event (strict all-members clique).
   - If multiple events qualify, pick the smallest mean normalized distance $\text{mean}(\Delta t / 0.5\text{ s} + d_{\text{km}} / 15\text{ km})$, breaking ties by lowest `event_id`.
   - **Rule 2 (`event_link` updates):** Whenever a report matches multiple events or partially agrees with an existing event without joining it, mark all linked events `ambiguous: true`, record symmetric `related_event_ids`, and append an `event_link` update for **every previously created event** whose link set changed—inside the same write transaction.
4. **Immediate revocation:** `DELETE /v1/groups/{id}/members/{station}` marks the station revoked and immediately closes any open long-poll for that station with `403`.
5. **Cursor retention:** The update log retains a bounded window (e.g., last 500 updates or 10 min; configurable for testing). Any `GET /v1/updates?after=N` where `N + 1 < oldest_retained_cursor` **MUST** return `410 Gone`.

---

## 5. Client Node State Machine and Normative Behaviour

```mermaid
stateDiagram-v2
    [*] --> JOINING_PENDING : POST /joins
    JOINING_PENDING --> RESYNC_SNAPSHOT : Approved (GET /join)
    RESYNC_SNAPSHOT --> ONLINE_POLLING : 200 OK (cursor + events)
    RESYNC_SNAPSHOT --> RECONNECTING_BACKOFF : 503 / network error
    ONLINE_POLLING --> LONG_POLL_WAITING : GET /updates?after=N
    LONG_POLL_WAITING --> ONLINE_POLLING : 200 OK (batch or 25s timeout)
    LONG_POLL_WAITING --> RESYNC_SNAPSHOT : 410 Gone (cursor expired)
    LONG_POLL_WAITING --> RECONNECTING_BACKOFF : 503 / network error
    RECONNECTING_BACKOFF --> LONG_POLL_WAITING : Backoff timer elapsed
    LONG_POLL_WAITING --> REVOKED : 403 Forbidden
    ONLINE_POLLING --> CLOSED : Group closed / Leave
```

Local evidence capture (`events/` and continuous `Record`) **MUST** remain completely unaffected by network outages, `403`, `429`, or server restarts.

### Seven Hardened Client Rules (Verified by 7-Node, 50-Seed Simulation)

1. **Rule 1 — Ref-counted merged scratch holds:** Index `collab_cache/` scratch SER holds by UTC span with a lease set of `(sender_station_id, observation_id)`. Overlapping notices merge into the active hold and extend its `end_utc` up to a hard maximum span cap (e.g., 15 s) before rolling over to a new scratch file. Receiving `notice_cancel` removes that lease across all holds and deletes the scratch file immediately once its lease set is empty (freeing scratch disk immediately on false alarms). Checking a solved `report` removes that lease across all holds and keeps a brief simultaneous-flash grace window (~30–35 s after `capture_utc`) when the last lease ends, always bounded by the hard 120 s cap (even offline).
2. **Rule 2 — Symmetric ambiguity & duplicate-check suppression:** Apply `event_link` updates to existing event cards. Before starting a prompted search on event `E`, if the station already independently reported or checked any event in `E.related_event_ids`, skip the duplicate search.
3. **Rule 3 — Defer `check` while local solve is pending/queued:** If a remote `report` arrives whose `capture_utc` matches an active local pending solve (or queued outbound local `report`), defer the check until the local solve finishes (if solved: publish independent `report`, cancel check; if failed: run check on the saved local clip). Event-card tallies **MUST** exclude stations present in `reports` from `checks` counts (keeping any earlier check only in audit history).
4. **Rule 4 — Drop stale queued notices:** Drop unsent `notice` and `notice_cancel` messages from the outbound retry queue once `now - capture_utc` exceeds the RAM-ring horizon (~7–10 s), so solved `report` messages are never delayed behind dead notices after an outage.
5. **Rule 5 — Skip offline history on `/v1/snapshot`:** After a `410` catch-up or fresh join, run prompted checks only for snapshot events whose frames actually exist locally (live **7–10 s RAM ring**, existing scratch hold, or active continuous `Record` file). Do not post `unable_to_check` storms for past events.
6. **Rule 6 — Reuse active/recent local clips:** Before spilling a `notice` window to `collab_cache/`, check if an active or recently saved local `events/` clip (or continuous `Record`) already covers `[capture_utc - 1.5 s, capture_utc + 1.5 s]`; if so, skip the redundant scratch spill and read directly from that immutable clip if a simultaneous flash occurs in that span.
7. **Rule 7 — Post-window wait for immediate reports:** When a station with a pre-solved tracked lunar map posts an immediate `report` (0.25–1.5 s, no prior `notice`), recovery partners **MUST** defer photometry until `now >= max(required_end + clock_latency_pad, required_end + local_readout_latency)`, where `required_end = capture_utc + half_win + post_control_span` (typically 2.3–3.2 s after `capture_utc`). Keeping the live RAM ring at **7–10 s** allows the full symmetric pre/post window to remain in RAM with zero scratch disk spill.

### Sub-Threshold False-Positive Guard (`recover`)
A `supporting_signal` **MUST** pass all four checks: PSF-matched `fitSpot` scoring, trials-corrected threshold (`trials_tested`, target $\alpha \approx 0.5\%$), empirical off-time control windows (beating worst control by $\ge 1.3\times$; elevated seeing controls report `inconclusive`), and fixed-sensor-pixel drift rejection ($\ge 2\text{ px}$ drift). A `check` **MUST NEVER** trigger another `check`.

---

## 6. Conformance Vectors

Both `go test ./server/...` and SeleneWatch's C++ collaboration tests execute the 12 golden vectors in [server/testdata/vectors/v1_conformance.json](../server/testdata/vectors/v1_conformance.json) against [server/openapi.yaml](../server/openapi.yaml).
