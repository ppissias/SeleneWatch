# SeleneWatch Lunar Flash Collaboration Protocol (Experimental, `v1-draft`)

**Status:** **Experimental** (`v1-draft`, 21 December 2026) — provisional until validated in a live multi-observer pilot.
**License:** BSD-2-Clause (same as SeleneWatch).
**Companion files:** [COLLABORATIVE_WATCHING.md](../COLLABORATIVE_WATCHING.md) (full architecture & handling guide) · [server/openapi.yaml](../server/openapi.yaml) · [server/testdata/vectors/v1_conformance.json](../server/testdata/vectors/v1_conformance.json) · [clients/python](../clients/python/README.md) (a client in Python to start from)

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
| `POST /v1/groups` | None (or server host key) | Create the private group of this server with closing UTC; returns `group_id` and `host_token`. A server holds one group: a second one gets `409`, also after the first has closed. |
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
- `409 Conflict`: Reused `observation_id` (or `(station_id, event_id)` for `check`) with a **different** payload. The error `group_exists` means that this server already has its group.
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
  - `peak_sigma` is the strength in the sender's own measure. Stations, and the searches of one station, measure it in different ways. It is information only: clients **SHOULD NOT** rank or reject a flash by it.
- **`check`**: `{type, event_id, result, ...}`
  - `result`: `"supporting_signal"`, `"checked_negative"`, `"inconclusive"`, or `"unable_to_check"`.
  - Supporting/negative checks include `checked_start_utc`, `checked_end_utc`, `valid_frames`, `dropped_frames_in_window`, `exposure_ms`, `search_radius_km`, `trials_tested`, `peak_sigma`, `limit_sigma`, `control_max_sigma`, plus optional local ADU counts and `aperture_mm`. `exposure_ms` is the checking station's own. `search_radius_km` is the radius really searched. A measured sigma of `0` **MUST** be sent, because a missing value means "not measured". `supporting_signal` also includes `peak_utc` and `offset_km`, the measured distance on the Moon between the reported place and the spot found (never the sender's uncertainty). `inconclusive` and `unable_to_check` include `reason`. A check that searched no frames **MUST NOT** include search times.
- **`event_link`** *(server-emitted update only)*: `{type: "event_link", event_id, related_event_ids, ambiguous}` — emitted whenever a later report retroactively links or flags an earlier event.
- **`member_joined`**, **`member_revoked`**, **`group_closed`** *(server-emitted updates only)*: `{type: "member_joined", station_id, nickname, site_group, role, aperture_mm}`, `{type: "member_revoked", station_id}` and `{type: "group_closed", group_id}`: the host has let a station in, has removed one, or has ended the watch.

Clients **MUST** ignore message types that they do not know, so that later versions can add some.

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
4. **Immediate revocation:** `DELETE /v1/groups/{id}/members/{station}` marks the station revoked and immediately closes any open long-poll for that station with `403`. The station leaves `roster`. Its reports and checks stay in their events with the station's `nickname` and `site_group`: the server **MUST** add both to every check in `/v1/snapshot` and in the export, from its own record of the station. A client that cannot tell the site of a check would count it as one from another site.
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

1. **Rule 1 — One flash, one copy:** Save the frames around every announced or reported flash as a copy of their own under `collab_cache/`, with the leases `(sender_station_id, observation_id)`. A second lease may share a copy only when the copy already covers all the frames that its check needs; never merge or extend copies. `notice_cancel`, and the end of a check that found nothing, remove the lease, and the last lease deletes the copy at once. After a find, keep the copy until the clip is saved, or until Monitoring stops when it cannot be saved. Otherwise a hard cap of 120 s applies (even offline).
2. **Rule 2 — Symmetric ambiguity & duplicate-check suppression:** Apply `event_link` updates to existing event cards. Before starting a prompted search on event `E`, if the station already independently reported or checked any event in `E.related_event_ids`, skip the duplicate search.
3. **Rule 3 — Defer `check` while local solve is pending/queued:** If a remote `report` arrives whose `capture_utc` matches an active local pending solve (or queued outbound local `report`), defer the check until the local solve finishes (if solved: publish independent `report`, cancel check; if failed: run check on the saved local clip). Event-card tallies **MUST** exclude stations present in `reports` from `checks` counts (keeping any earlier check only in audit history).
4. **Rule 4 — Drop stale queued notices:** Drop unsent `notice` and `notice_cancel` messages from the outbound retry queue once `now - capture_utc` exceeds the RAM-ring horizon (~7–10 s), so solved `report` messages are never delayed behind dead notices after an outage.
5. **Rule 5 — Skip offline history on `/v1/snapshot`:** After a `410` catch-up or fresh join, run prompted checks only for snapshot events whose frames actually exist locally (live **7–10 s RAM ring**, existing scratch hold, or active continuous `Record` file). Do not post `unable_to_check` storms for past events.
6. **Rule 6 — Prefer your own evidence:** When this station has reported the flash itself, it does not check it. Its own `events/` clip is the evidence, and the temporary copy is deleted.
7. **Rule 7 — Post-window wait for immediate reports:** When a station with a pre-solved tracked lunar map posts an immediate `report` (0.25–1.5 s, no prior `notice`), recovery partners **MUST** defer photometry until `now >= max(required_end + clock_latency_pad, required_end + local_readout_latency)`, where `required_end = capture_utc + half_win + post_control_span` (typically 2.3–3.2 s after `capture_utc`). Save the frames when the report **arrives**, not when the check starts: a fast camera can have lost the flash from memory by then. Answer `checked_negative` only when the whole search time is covered by frames.

### Sub-Threshold False-Positive Guard (`recover`)
A `supporting_signal` **MUST** pass all four checks: PSF-matched `fitSpot` scoring, trials-corrected threshold (`trials_tested`, target $\alpha \approx 0.5\%$), empirical off-time control windows (beating worst control by $\ge 1.3\times$; elevated seeing controls report `inconclusive`), and fixed-sensor-pixel drift rejection ($\ge 2\text{ px}$ drift). A `check` **MUST NEVER** trigger another `check`.

---

## 6. Conformance Vectors

Both `go test ./server/...` and SeleneWatch's C++ collaboration tests execute the 12 golden vectors in [server/testdata/vectors/v1_conformance.json](../server/testdata/vectors/v1_conformance.json) against [server/openapi.yaml](../server/openapi.yaml). The tests of the [Python client](../clients/python/README.md) send the matching vectors to a real server.

---

## 7. Example Interactions (Informative)

These diagrams show typical exchanges between the nodes. They are examples: sections 2–5 are the rules.

- Stations never talk to each other directly. Everything goes through the server.
- Every station and the host keep one `GET /v1/updates?after=<N>` open. A dashed arrow marked **update** is the server's answer to that waiting request. The client handles it and at once asks again with the new `next_cursor`. These repeated requests are not drawn.
- An accepted message goes to every station, including its sender. The diagrams show only the updates that matter to the example.
- `notice`, `notice_cancel`, `report` and `check` are sent with `POST /v1/messages`. The two numbers in a `report` are the latitude and longitude in degrees.
- Only the important fields are shown. Names, times and numbers are made up or taken from the conformance vectors.

### 7.1 Joining a Group

The verification code travels outside the protocol, for example by phone. This is how the host knows who is asking to join.

```mermaid
sequenceDiagram
    participant H as Host
    participant S as Server
    participant A as Station A

    H->>S: POST /v1/groups {name, closes_utc}
    S-->>H: 200 {group_id, host_token}
    H->>S: POST /v1/groups/{id}/invites
    S-->>H: 200 {invite_code, expires_utc}
    H-)A: Invite code (outside the protocol)

    A->>S: POST /v1/joins<br/>{invite_code, nickname, site_group, role: "recover"}
    S-->>A: 200 {join_id, verification_code, pending_token}
    A-)H: Verification code (outside the protocol)
    A->>S: GET /v1/join (pending token)
    S-->>A: 200 {status: "pending"}

    H->>S: GET /v1/groups/{id}/joins
    S-->>H: 200 {joins: [nickname, role, verification_code, ...]}
    Note over H: Both codes are the same
    H->>S: POST /v1/joins/{join_id}/approve<br/>{approved: true, role: "recover"}
    S-->>H: 200

    A->>S: GET /v1/join (pending token)
    S-->>A: 200 {status: "approved", station_id, station_token}
    A->>S: GET /v1/snapshot (station token)
    S-->>A: 200 {cursor: 41, group, roster, active_notices, events}
    A->>S: PUT /v1/presence<br/>{status: "monitoring", accepts_notices: true}
    S-->>A: 200

    loop Until the watch ends
        A->>S: GET /v1/updates?after=N (first 41, then next_cursor)
        S-->>A: 200 {updates, next_cursor} at once, or empty after 25 s
    end
```

### 7.2 Two Stations Report a Flash, a Third Checks Its Frames

A and B know where they look on the Moon, so they report at once, without a `notice`. C did not detect the flash, but finds it in its own frames.

```mermaid
sequenceDiagram
    participant A as Station A<br/>(recover, Athens)
    participant B as Station B<br/>(compare, Thessaloniki)
    participant S as Server
    participant C as Station C<br/>(recover, Patras)

    Note over A,C: Flash on the Moon at 21:32:10.1 UTC
    A->>S: report {observation_id: "a-1", 12.30, -8.40}
    Note over S: No event fits: create event 1001
    S-->>A: 200 {event_id: "1001"}
    S-->>C: update 42: report from A, event 1001
    Note over C: Save the frames around the flash now,<br/>before they leave memory (Rules 1 and 7)

    B->>S: report {observation_id: "b-1", 12.31, -8.42}
    Note over S: Agrees with every report in 1001: join it
    S-->>B: 200 {event_id: "1001"}
    S-->>A: update 43: report from B, event 1001
    S-->>C: update 43: report from B, event 1001
    Note over A: Reported it itself:<br/>no check (Rule 6)

    Note over C: Wait until the frames after the flash<br/>are in too (Rule 7), then search
    C->>S: check {event_id: "1001", result: "supporting_signal", ...}
    S-->>C: 200 {event_id: "1001"}
    S-->>A: update 44: check from C
    S-->>B: update 44: check from C
    Note over A,C: Event 1001: two independent reports and one supporting check.<br/>A check never starts another check.
```

### 7.3 Early Notice While the Position Is Being Solved

A sees a flash but does not know yet where it is on the Moon. The `notice` asks the partners to keep their frames in the meantime.

```mermaid
sequenceDiagram
    participant A as Station A
    participant S as Server
    participant C as Station C<br/>(recover)

    Note over A: Possible flash, position not known yet
    A->>S: notice {observation_id: "a-7", capture_utc, expires_utc}
    S-->>A: 200 {observation_id: "a-7"}
    S-->>C: update 51: notice from A
    Note over C: Save the frames around capture_utc<br/>with the lease (A, a-7)
    Note over A: Solve the position

    alt Position found
        A->>S: report {observation_id: "a-7", ...}
        S-->>A: 200 {event_id: "1002"}
        S-->>C: update 52: report from A, event 1002
        Note over C: Search the saved frames:<br/>nothing found
        C->>S: check {event_id: "1002", result: "checked_negative", ...}
        S-->>C: 200 {event_id: "1002"}
        S-->>A: update 53: check from C
        Note over C: Remove the lease, delete the copy
    else No position, or not a flash
        A->>S: notice_cancel {observation_id: "a-7", reason: "solve_failed"}
        S-->>A: 200 {observation_id: "a-7"}
        S-->>C: update 52: notice_cancel from A
        Note over C: Remove the lease, delete the copy
    else A is not heard from again
        Note over C: Delete the copy after at most 120 s
    end
```

### 7.4 A Report Arrives While the Partner Is Still Solving

B saw the same flash, but A is faster. B waits for its own result, because an independent report is worth more than a check (Rule 3).

```mermaid
sequenceDiagram
    participant A as Station A
    participant S as Server
    participant B as Station B<br/>(recover)

    Note over A,B: Both detect the same flash
    B->>S: notice {observation_id: "b-4", ...}
    S-->>B: 200 {observation_id: "b-4"}
    Note over B: Solve the position
    A->>S: report {observation_id: "a-9", ...}
    S-->>A: 200 {event_id: "1003"}
    S-->>B: update 62: report from A, event 1003
    Note over B: Same moment as my own flash:<br/>hold the check back

    alt B finds its position
        B->>S: report {observation_id: "b-4", ...}
        S-->>B: 200 {event_id: "1003"}
        Note over B: Drop the check
    else B finds no position
        B->>S: notice_cancel {observation_id: "b-4", reason: "solve_failed"}
        S-->>B: 200 {observation_id: "b-4"}
        Note over B: Search my own frames<br/>at A's position
        B->>S: check {event_id: "1003", result, ...}
        S-->>B: 200 {event_id: "1003"}
    end
```

### 7.5 Reports That Agree Only in Part

This is the vector `nontransitive_clique_and_event_link`. The three reports have the same time, and two of them agree when they are at most 18 km apart. A and B are 10.3 km apart, and so are B and C, but A and C are 20.6 km apart.

```mermaid
sequenceDiagram
    participant A as Station A
    participant B as Station B
    participant C as Station C
    participant S as Server
    participant D as Station D<br/>(recover)

    A->>S: report {observation_id: "a-nt", 0.00, 0.00}
    S-->>A: 200 {event_id: "1004"}
    S-->>D: update 71: report from A, event 1004
    B->>S: report {observation_id: "b-nt", 0.00, 0.34}
    S-->>B: 200 {event_id: "1004"}
    S-->>D: update 72: report from B, event 1004
    D->>S: check {event_id: "1004", ...}
    S-->>D: 200 {event_id: "1004"}

    C->>S: report {observation_id: "c-nt", 0.00, 0.68}
    Note over S: Agrees with B but not with A:<br/>create event 1005 and link both events
    S-->>C: 200 {event_id: "1005", ambiguous: true,<br/>related_event_ids: ["1004"]}
    S-->>D: update 74: report from C, event 1005, related to 1004
    S-->>D: update 75: event_link {event_id: "1004",<br/>related_event_ids: ["1005"], ambiguous: true}
    Note over D: Mark both events as ambiguous.<br/>1004 is already checked:<br/>do not check 1005 (Rule 2)
```

### 7.6 Lost Connection, Retry and Catching Up

The server stored the report, but A never got the answer. A sends exactly the same message again, and the server counts it once.

```mermaid
sequenceDiagram
    participant A as Station A
    participant S as Server

    A->>S: report {observation_id: "a-12", ...}
    Note over S: Stored in event 1006, update 81
    S--xA: 200 {event_id: "1006"} is lost
    Note over A: Offline. Local recording goes on.<br/>Keep the report, drop old notices (Rule 4).

    A->>S: the identical report again
    S-->>A: 200 {event_id: "1006"}, no new update

    A->>S: GET /v1/updates?after=80
    alt The server still has the updates after 80
        S-->>A: 200 {updates: [81, 82, 83], next_cursor: 83}
    else They are no longer kept
        S-->>A: 410 Gone
        A->>S: GET /v1/snapshot
        S-->>A: 200 {cursor: 640, roster, active_notices, events}
        Note over A: Check only events whose frames<br/>still exist here (Rule 5)
    end
    A->>S: GET /v1/updates?after=(the new cursor)
```

The same `observation_id` with a **different** payload gets `409 Conflict` instead.
