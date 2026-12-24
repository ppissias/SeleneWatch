"""Join a SeleneWatch group watch ("Watch together") from Python.

One file, only the Python standard library, Python 3.10 or newer. Copy it into
your program or install it with pip. README.md beside it has a quick start, and
docs/collab-protocol-v1.md in the SeleneWatch repository has the rules of the
protocol.

    request = request_join(url, invite_code, nickname="Athens 8 inch",
                           site_group="athens", role="compare", aperture_mm=200)
    print("Tell the host this code:", request.verification_code)
    station = request.wait()

    with station:
        station.send_report(observation_id="flash-1", capture_utc=..., ...)
        for update in station.updates():
            print(update.type, update.nickname, update.message)

What is here:

- request_join, JoinRequest   ask to join a group and wait for the host's answer
- Station                     stay connected, send messages, receive updates
- Update                      something that happened in the group
- Host                        open and run a group (SeleneWatch does this for you)

Station does its network work in two background threads. Its methods can be
called from any thread and never wait for the network, so a camera loop or a
window is not held up.

SPDX-License-Identifier: BSD-2-Clause
"""

from __future__ import annotations

import http.client
import json
import logging
import math
import queue
import re
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from concurrent.futures import Future
from dataclasses import dataclass, field
from datetime import datetime, timedelta, timezone
from typing import Any, Iterator

__version__ = "0.1.0"
__all__ = [
    "CollabError", "Refused", "Unreachable",
    "request_join", "JoinRequest", "Station", "Update", "Host",
    "parse_utc", "frames_ready_utc",
]

log = logging.getLogger("selenewatch_collab")

ROLES = ("follow", "compare", "recover")
TIME_BASES = ("gps_midpoint", "calibrated_midpoint", "host_arrival_estimated")
CHECK_RESULTS = ("supporting_signal", "checked_negative", "inconclusive", "unable_to_check")
CHECK_FIELDS = (
    "reason", "checked_start_utc", "checked_end_utc", "peak_utc", "offset_km", "valid_frames",
    "dropped_frames_in_window", "exposure_ms", "search_radius_km", "trials_tested", "peak_sigma",
    "limit_sigma", "control_max_sigma", "peak_excess_adu", "noise_adu", "detection_limit_adu", "aperture_mm")
STATUSES = ("ready", "monitoring", "paused")
ENDED = ("closed", "removed", "stopped")

# The server answers a waiting request after 25 to 30 s.
_LONG_POLL_TIMEOUT_S = 35.0
_REQUEST_TIMEOUT_S = 10.0
# The server shows a station as offline 90 s after its last sign of life.
_PRESENCE_INTERVAL_S = 20.0
_MAX_BACKOFF_S = 8.0
# Partners keep their last frames in memory for about 10 s. An older notice
# cannot help them any more (rule 4 of the protocol).
_NOTICE_MAX_AGE_S = 9.0
_NOTICE_LIFETIME_S = 120.0
# Two flashes this close in time can be the same one (rule 3).
_SAME_MOMENT_S = 2.0


# --- Errors -----------------------------------------------------------------

class CollabError(Exception):
    """Base class of the errors of this module."""


class Unreachable(CollabError):
    """No valid answer from the server. Trying again later can help."""


class Refused(CollabError):
    """The server said no. Sending the same thing again does not help."""

    def __init__(self, status: int, error: str, detail: str = "") -> None:
        super().__init__(f"{error} ({status})" + (f": {detail}" if detail else ""))
        self.status = status
        self.error = error


# --- Times ------------------------------------------------------------------

def parse_utc(text: str) -> datetime:
    """Read a time of the protocol, for example 2026-12-21T21:14:08.342Z."""
    match = re.fullmatch(r"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)(?:\.(\d+))?(Z|[+-]\d\d:\d\d)", text.strip())
    if not match:
        raise ValueError(f"not a UTC time of the protocol: {text!r}")
    seconds, fraction, zone = match.groups()
    micros = (fraction or "0")[:6].ljust(6, "0")
    return datetime.fromisoformat(f"{seconds}.{micros}{'+00:00' if zone == 'Z' else zone}").astimezone(timezone.utc)


def _utc_text(moment: datetime, name: str) -> str:
    if not isinstance(moment, datetime) or moment.tzinfo is None:
        raise ValueError(f"{name} must be a datetime with a time zone, for example datetime.now(timezone.utc)")
    return moment.astimezone(timezone.utc).isoformat(timespec="milliseconds").replace("+00:00", "Z")


def _now() -> datetime:
    return datetime.now(timezone.utc)


def frames_ready_utc(capture_utc: datetime, half_window_s: float = 1.0, camera_delay_s: float = 0.0) -> datetime:
    """When the frames for a check of this flash are complete (rule 7).

    A check needs the search window and 1.5 s of quiet frames after it, and at
    least 0.5 s to spare for clocks and a slow camera.
    """
    return capture_utc + timedelta(seconds=half_window_s + 1.5 + max(0.5, camera_delay_s))


# --- One request ------------------------------------------------------------

class _NoRedirect(urllib.request.HTTPRedirectHandler):
    # A redirect would send the station's key to another address.
    def redirect_request(self, *args: Any, **kwargs: Any) -> None:
        return None


_opener = urllib.request.build_opener(_NoRedirect)


def _request(base_url: str, method: str, path: str, expect: str, token: str = "",
             body: dict | None = None, timeout: float = _REQUEST_TIMEOUT_S) -> dict:
    """Send one request and return the server's JSON answer.

    `expect` is a field that the answer must have. Some networks and tunnels
    answer with a web page of their own, which is not the server's answer.
    """
    headers = {"Accept": "application/json", "User-Agent": f"selenewatch-collab-python/{__version__}"}
    data = None
    if body is not None:
        headers["Content-Type"] = "application/json"
        data = json.dumps(body, allow_nan=False).encode()
    if token:
        headers["Authorization"] = f"Bearer {token}"
    request = urllib.request.Request(base_url + path, data=data, headers=headers, method=method)
    try:
        with _opener.open(request, timeout=timeout) as response:
            status, raw = response.status, response.read()
    except urllib.error.HTTPError as error:
        with error:
            status = error.code
            try:
                raw = error.read()
            except OSError:
                raw = b""
    except (OSError, http.client.HTTPException) as error:
        raise Unreachable(f"no connection to {base_url}: {error}") from error
    try:
        answer = json.loads(raw)
    except ValueError:
        answer = None
    if not isinstance(answer, dict):
        raise Unreachable(f"HTTP {status} from {base_url}, but not from a SeleneWatch server")
    if status == 200 and expect in answer:
        return answer
    if "error" in answer and 400 <= status < 500:
        raise Refused(status, str(answer["error"]), str(answer.get("detail", "")))
    raise Unreachable(f"HTTP {status} from {base_url}")


def _clean_url(url: str) -> str:
    url = url.strip().rstrip("/")
    parts = urllib.parse.urlsplit(url)
    if parts.scheme not in ("http", "https") or not parts.hostname:
        raise ValueError(f"the server URL must begin with https:// or http://, not {url!r}")
    return url


# --- Joining ----------------------------------------------------------------

def request_join(url: str, invite_code: str, *, nickname: str, site_group: str,
                 role: str = "compare", aperture_mm: int = 0) -> JoinRequest:
    """Ask to join a group with the host's single-use invite code.

    role         "follow" only listens, "compare" also reports flashes, and
                 "recover" also looks for its partners' flashes in its own frames.
    site_group   A rough place such as a city, never exact coordinates. Two
                 telescopes at one place use the same one, because they cannot
                 confirm each other.
    """
    _check_choice("role", role, ROLES)
    base_url = _clean_url(url)
    answer = _request(base_url, "POST", "/v1/joins", "pending_token", body={
        "invite_code": invite_code.strip(), "nickname": _check_text("nickname", nickname.strip(), 40),
        "site_group": _check_text("site_group", site_group.strip(), 60),
        "role": role, "aperture_mm": int(_check_number("aperture_mm", aperture_mm, least=0, most=5000))})
    return JoinRequest(base_url, answer["verification_code"], answer["pending_token"], int(aperture_mm))


@dataclass
class JoinRequest:
    """A request that waits for the host.

    Tell the host `verification_code` by phone or chat. It shows the host that
    the request is really yours.
    """

    url: str
    verification_code: str
    _pending_token: str = field(repr=False)
    _aperture_mm: int = 0

    def poll(self) -> Station | None:
        """Ask once: the Station after the host's approval, None while waiting.

        Raises Refused when the host has said no.
        """
        answer = _request(self.url, "GET", "/v1/join", "status", self._pending_token)
        if answer["status"] == "rejected":
            raise Refused(403, "rejected", "the host did not accept this station")
        if answer["status"] != "approved":
            return None
        return Station(self.url, answer["station_token"], answer["station_id"],
                       role=answer.get("role", "follow"), aperture_mm=self._aperture_mm)

    def wait(self, timeout_s: float | None = None) -> Station:
        """Wait until the host has answered."""
        end = None if timeout_s is None else time.monotonic() + timeout_s
        while end is None or time.monotonic() < end:
            try:
                station = self.poll()
                if station:
                    return station
            except Unreachable as error:
                log.warning("still waiting for the host: %s", error)
            time.sleep(1.0)
        raise TimeoutError("the host has not answered yet")


# --- Taking part ------------------------------------------------------------

@dataclass(frozen=True)
class Update:
    """Something that happened in the group, in the order of the server.

    type      what it is, and what `message` holds:

              "notice"          a partner may have seen a flash; its position follows
              "notice_cancel"   nothing follows after all
              "report"          a flash with its position; `event_id` is its number
              "check"           what a partner found in its own frames of `event_id`
              "event_link"      `event_id` can be the same flash as `related_event_ids`
              "member_joined", "member_revoked", "group_closed"
              "snapshot"        everything so far: `group`, `roster`, `events`. Comes
                                first, and again if updates were missed
              "connection"      `state` of this station's connection has changed

              Later versions of the server can add types. Ignore those you do not know.
    own       this station sent it. The server sends every message to everyone.
    """

    type: str
    message: dict
    station_id: str = ""
    nickname: str = ""
    site_group: str = ""
    event_id: str = ""
    related_event_ids: tuple[str, ...] = ()
    ambiguous: bool = False
    server_utc: str = ""
    own: bool = False


@dataclass
class _Outgoing:
    message: dict
    answer: Future
    # A notice helps only at once. Without a connection it is dropped after this.
    useless_after: datetime | None = None
    not_before: float = 0.0
    attempts: int = 0



class Station:
    """A station in a group: stays connected, sends messages, receives updates.

    Use it with `with`, or call start() and stop(). After a restart of your
    program, `Station(url, token, station_id, role=...)` takes the same place in
    the group again. `token` is the key to it: store it like a password, and
    keep it out of logs.

    The send_... methods return a concurrent.futures.Future. Ignore it, ask it
    with result(timeout), or wrap it with asyncio.wrap_future. It holds the
    server's answer, for a report with the `event_id`, or raises Refused or
    Unreachable. Reports and checks are kept until the server has them, also
    while the connection is lost. The server counts a repeated message once.
    """

    def __init__(self, url: str, token: str, station_id: str, *, role: str, aperture_mm: int = 0) -> None:
        _check_choice("role", role, ROLES)
        self.url = _clean_url(url)
        self.token = token
        self.station_id = station_id
        self.role = role
        self.aperture_mm = aperture_mm
        self._inbox: queue.Queue = queue.Queue()
        # Guards everything below, and wakes the sending thread.
        self._changed = threading.Condition()
        self._state = "new"
        self._status = "ready"
        self._outbox: list[_Outgoing] = []
        self._presence_due = True
        self._links: dict[str, set[str]] = {}
        self._answered_events: set[str] = set()
        self._open_flashes: dict[str, datetime] = {}

    def __repr__(self) -> str:
        return f"Station({self.station_id!r}, role={self.role!r}, state={self.state!r})"

    def __enter__(self) -> Station:
        self.start()
        return self

    def __exit__(self, *_: Any) -> None:
        self.stop()

    @property
    def state(self) -> str:
        """The connection: "new", "connecting", "online" or "reconnecting", and at the
        end "closed" (by the host), "removed" (by the host) or "stopped"."""
        with self._changed:
            return self._state

    def start(self) -> None:
        with self._changed:
            if self._state != "new":
                raise RuntimeError("a Station starts once; make another one with the same token to come back")
            self._state = "connecting"
        threading.Thread(target=self._receive, name="selenewatch-receive", daemon=True).start()
        threading.Thread(target=self._send, name="selenewatch-send", daemon=True).start()

    def stop(self, wait_s: float = 10.0) -> None:
        """Leave the watch. Messages that are not sent yet get up to `wait_s` seconds."""
        with self._changed:
            self._changed.wait_for(lambda: not self._outbox or self._state in ENDED, wait_s)
        self._finish("stopped")

    # Receiving

    def updates(self) -> Iterator[Update]:
        """Wait for updates and yield them, until the watch has ended."""
        while True:
            update = self.next_update(0.5)  # Short waits, so that Ctrl+C works on Windows.
            if update:
                yield update
            elif self.state in ENDED and self._inbox.empty():
                return

    def next_update(self, timeout_s: float = 0.0) -> Update | None:
        """The next update, or None if there is none in this time. With 0 it does
        not wait: call it from a window's timer or a camera loop."""
        try:
            return self._inbox.get(timeout=timeout_s) if timeout_s > 0 else self._inbox.get_nowait()
        except queue.Empty:
            return None

    def snapshot(self) -> dict:
        """Ask the server for everything so far: `group`, `roster`,
        `active_notices` and `events`. Waits for the answer."""
        return _request(self.url, "GET", "/v1/snapshot", "group", self.token)

    # Sending

    def set_status(self, status: str) -> None:
        """Tell the group what this station does: "ready", "monitoring" or "paused"."""
        _check_choice("status", status, STATUSES)
        with self._changed:
            self._status = status
            self._presence_due = True
            self._changed.notify_all()

    def send_notice(self, *, observation_id: str, capture_utc: datetime, exposure_ms: float,
                    time_error_ms: float) -> Future:
        """Say at once that there may be a flash, before its position is known.

        Partners then keep their frames of this moment. Without this, a faint
        flash is often lost, because they keep frames for about 10 s only.
        Follow it with send_report or cancel_notice, with the same observation_id.
        """
        message = {
            "type": "notice", "observation_id": _check_text("observation_id", observation_id, 80),
            "capture_utc": _utc_text(capture_utc, "capture_utc"),
            "exposure_ms": _check_number("exposure_ms", exposure_ms, above=0),
            "time_error_ms": _check_number("time_error_ms", time_error_ms, least=0),
            "expires_utc": _utc_text(_now() + timedelta(seconds=_NOTICE_LIFETIME_S), "expires_utc")}
        return self._enqueue(message, useless_after=capture_utc + timedelta(seconds=_NOTICE_MAX_AGE_S))

    def cancel_notice(self, *, observation_id: str, reason: str = "solve_failed") -> Future:
        """Say that no report follows, so that partners can delete their frames."""
        message = {"type": "notice_cancel", "observation_id": _check_text("observation_id", observation_id, 80), "reason": reason}
        return self._enqueue(message, useless_after=_now() + timedelta(seconds=_NOTICE_MAX_AGE_S))

    def send_report(self, *, observation_id: str, capture_utc: datetime, time_basis: str, exposure_ms: float,
                    duration_ms: float, frame_count: int, time_error_ms: float, latitude_deg: float,
                    longitude_deg: float, position_error_km: float, peak_sigma: float) -> Future:
        """Report a flash with its position on the Moon.

        observation_id     your own name for this flash, never used twice
        capture_utc        when the flash began: its first frame
        time_basis         "gps_midpoint" or "calibrated_midpoint" if the time is
                           measured to the middle of the exposure, otherwise
                           "host_arrival_estimated": the time when the frame
                           reached the computer
        duration_ms        how long it was seen, over `frame_count` frames
        latitude_deg       on the Moon, north positive
        longitude_deg      on the Moon, east positive, from -180 to 180. East is
                           the side of Mare Crisium
        position_error_km  the radius that holds the true place in 95% of cases.
                           If it is too small, one flash becomes two events
        peak_sigma         the strongest frame above the noise
        """
        _check_choice("time_basis", time_basis, TIME_BASES)
        message = {
            "type": "report", "observation_id": _check_text("observation_id", observation_id, 80),
            "capture_utc": _utc_text(capture_utc, "capture_utc"), "time_basis": time_basis,
            "exposure_ms": _check_number("exposure_ms", exposure_ms, above=0),
            "duration_ms": _check_number("duration_ms", duration_ms, least=0),
            "frame_count": int(_check_number("frame_count", frame_count, least=1)),
            "time_error_ms": _check_number("time_error_ms", time_error_ms, least=0),
            "latitude_deg": _check_number("latitude_deg", latitude_deg, least=-90, most=90),
            "longitude_deg": _check_number("longitude_deg", longitude_deg, least=-180, most=180),
            "position_error_km": _check_number("position_error_km", position_error_km, above=0),
            "peak_sigma": _check_number("peak_sigma", peak_sigma, above=0)}
        return self._enqueue(message)

    def send_check(self, *, event_id: str, result: str, **measured: Any) -> Future:
        """Say what your own frames show at the place and time of a partner's flash.

        result     "supporting_signal", "checked_negative", "inconclusive" or
                   "unable_to_check". The last two need a `reason`.
        measured   the other fields of `check` in the protocol, such as
                   checked_start_utc, valid_frames, peak_sigma or limit_sigma.
                   Times are datetimes. Leave out what was not measured.

        Ask should_check first. A partner's faint flash counts as confirmed by a
        "supporting_signal", so read the four tests that the protocol wants for
        it ("Sub-Threshold False-Positive Guard").
        """
        if self.role != "recover":
            raise ValueError('only a station with the role "recover" can send checks')
        _check_choice("result", result, CHECK_RESULTS)
        if result in ("inconclusive", "unable_to_check") and not measured.get("reason"):
            raise ValueError(f'"{result}" needs a reason')
        message = {"type": "check", "event_id": event_id, "result": result}
        for name, value in measured.items():
            _check_choice("a field of a check", name, CHECK_FIELDS)
            message[name] = _utc_text(value, name) if isinstance(value, datetime) else value
        return self._enqueue(message)

    def should_check(self, update: Update) -> bool:
        """Whether this station should look for this partner's flash (rules 2 and 6).

        False for flashes that it has reported or checked itself, also under
        another event number. Ask when the report arrives, and again just before
        you search.
        """
        if self.role != "recover" or update.type != "report" or update.own:
            return False
        with self._changed:
            events = {update.event_id, *update.related_event_ids, *self._links.get(update.event_id, ())}
            return not events & self._answered_events

    def own_flash_open(self, capture_utc: datetime) -> bool:
        """Whether this station has announced a flash at this moment and not yet
        reported or cancelled it. Wait with a check until then (rule 3): an own
        report is worth more than a check."""
        with self._changed:
            return any(abs((own - capture_utc).total_seconds()) <= _SAME_MOMENT_S
                       for own in self._open_flashes.values())

    # Inside

    def _enqueue(self, message: dict, useless_after: datetime | None = None) -> Future:
        if self.role == "follow":
            raise ValueError('a station with the role "follow" cannot send messages')
        json.dumps(message, allow_nan=False)  # A wrong value is told here, not in the sending thread.
        item = _Outgoing(message, Future(), useless_after)
        item.answer.set_running_or_notify_cancel()
        with self._changed:
            if self._state == "new" or self._state in ENDED:
                raise RuntimeError(f"this station takes no part in the watch ({self._state})")
            kind = message["type"]
            if kind == "notice":
                self._open_flashes[message["observation_id"]] = parse_utc(message["capture_utc"])
            elif kind == "notice_cancel":
                self._open_flashes.pop(message["observation_id"], None)
            elif kind == "check":
                self._answered_events.add(message["event_id"])
            self._outbox.append(item)
            self._changed.notify_all()
        return item.answer

    def _finish(self, state: str) -> None:
        """End the watch for good. Only the first reason counts."""
        with self._changed:
            if self._state in ENDED:
                return
            self._state = state
            self._inbox.put(Update("connection", {"state": state}))
            unsent, self._outbox = self._outbox, []
            self._changed.notify_all()
        for item in unsent:
            self._settle(item, Unreachable(f"not sent: the watch has ended ({state})"))

    def _deliver(self, update: Update) -> None:
        with self._changed:
            if self._state not in ENDED:  # The last update tells that the watch has ended.
                self._inbox.put(update)

    def _set_state(self, state: str) -> None:
        with self._changed:
            if self._state == state or self._state in ENDED:
                return
            self._state = state
            self._inbox.put(Update("connection", {"state": state}))
            self._changed.notify_all()

    @staticmethod
    def _settle(item: _Outgoing, outcome: dict | CollabError) -> None:
        if isinstance(outcome, CollabError):
            log.warning("%s %s: %s", item.message["type"],
                        item.message.get("observation_id") or item.message.get("event_id"), outcome)
            item.answer.set_exception(outcome)
        else:
            item.answer.set_result(outcome)

    def _refused(self, refusal: Refused) -> bool:
        """End the watch if this refusal means that it is over for this station."""
        if refusal.status != 403:
            return False
        self._finish("closed" if refusal.error == "group_closed" else "removed")
        return True

    # The sending thread: messages, and a sign of life every 20 s.

    def _send(self) -> None:
        next_presence = 0.0
        while True:
            with self._changed:
                while True:
                    if self._state in ENDED:
                        return
                    now = time.monotonic()
                    # Also while a report waits for its next try, a new notice goes out at once.
                    item = next((each for each in self._outbox if each.not_before <= now), None)
                    if item or self._presence_due or now >= next_presence:
                        break
                    waits = [each.not_before for each in self._outbox] + [next_presence]
                    self._changed.wait(max(0.01, min(waits) - now))
                presence_due = self._presence_due or now >= next_presence
                self._presence_due = False
                status = self._status
            if item:
                self._send_one(item)
            if presence_due:
                next_presence = time.monotonic() + _PRESENCE_INTERVAL_S
                self._send_presence(status)

    def _send_one(self, item: _Outgoing) -> None:
        outcome: dict | CollabError
        if item.useless_after and _now() > item.useless_after:
            outcome = Unreachable("not sent: it is too late for partners to keep their frames")
        else:
            try:
                outcome = _request(self.url, "POST", "/v1/messages", "ok", self.token, item.message)
            except CollabError as error:
                outcome = error
            if isinstance(outcome, Unreachable):
                item.attempts += 1
                item.not_before = time.monotonic() + min(2.0 ** (item.attempts - 1), _MAX_BACKOFF_S)
                log.info("%s is tried again: %s", item.message["type"], outcome)
                return
        with self._changed:
            if item not in self._outbox:
                return  # The watch ended meanwhile, and the message is settled.
            self._outbox.remove(item)
            if item.message["type"] == "report":
                self._open_flashes.pop(item.message["observation_id"], None)
                if isinstance(outcome, dict):
                    self._answered_events.add(str(outcome.get("event_id", "")))
            self._changed.notify_all()
        self._settle(item, outcome)
        if isinstance(outcome, Refused):
            self._refused(outcome)

    def _send_presence(self, status: str) -> None:
        try:
            _request(self.url, "PUT", "/v1/presence", "ok", self.token, {
                "status": status, "accepts_notices": self.role == "recover", "aperture_mm": self.aperture_mm})
        except Refused as refusal:
            if not self._refused(refusal):
                log.warning("the server refused this station's status: %s", refusal)
        except Unreachable as error:
            log.debug("no sign of life sent: %s", error)

    # The receiving thread: one request after the other that waits for news.

    def _receive(self) -> None:
        cursor: int | None = None
        backoff = 1.0
        while self.state not in ENDED:
            try:
                if cursor is None:
                    snapshot = self.snapshot()
                    self._learn_from_snapshot(snapshot)
                    cursor = int(snapshot["cursor"])
                    self._set_state("online")
                    self._deliver(Update("snapshot", snapshot))
                    if snapshot["group"].get("closed"):
                        self._finish("closed")
                else:
                    if self.state == "reconnecting":
                        self.snapshot()  # Answers at once. The next request can wait for 25 s.
                        self._set_state("online")
                    answer = _request(self.url, "GET", f"/v1/updates?after={cursor}", "updates", self.token,
                                      timeout=_LONG_POLL_TIMEOUT_S)
                    for envelope in answer["updates"]:
                        self._take(envelope)
                    cursor = max(cursor, int(answer["next_cursor"]))
                backoff = 1.0
            except Refused as refusal:
                if refusal.status == 410:
                    cursor = None  # The server no longer has the updates that were missed.
                elif not self._refused(refusal):
                    log.error("the server refused to send updates: %s", refusal)
                    self._pause(backoff)
            except Unreachable as error:
                log.info("connection lost, next try in %.0f s: %s", backoff, error)
                self._set_state("reconnecting")
                self._pause(backoff)
                backoff = min(backoff * 2, _MAX_BACKOFF_S)

    def _pause(self, seconds: float) -> None:
        with self._changed:
            self._changed.wait_for(lambda: self._state in ENDED, seconds)

    def _take(self, envelope: dict) -> None:
        message = envelope["message"]
        update = Update(
            type=str(message.get("type", "")), message=message,
            station_id=envelope.get("station_id", ""), nickname=envelope.get("nickname", ""),
            site_group=envelope.get("site_group", ""), event_id=envelope.get("event_id", ""),
            related_event_ids=tuple(envelope.get("related_event_ids") or message.get("related_event_ids") or ()),
            ambiguous=bool(envelope.get("ambiguous")), server_utc=envelope.get("server_utc", ""),
            own=envelope.get("station_id") == self.station_id)
        with self._changed:
            self._link(update.event_id, update.related_event_ids)
            if update.own and update.type in ("report", "check"):
                self._answered_events.add(update.event_id)
        self._deliver(update)
        if update.type == "group_closed":
            self._finish("closed")

    def _learn_from_snapshot(self, snapshot: dict) -> None:
        with self._changed:
            for event in snapshot["events"]:
                self._link(event["event_id"], event["related_event_ids"])
                if (self.station_id in event["checks"]
                        or any(report["station_id"] == self.station_id for report in event["reports"])):
                    self._answered_events.add(event["event_id"])

    def _link(self, event_id: str, related: Any) -> None:
        for other in related:
            self._links.setdefault(event_id, set()).add(other)
            self._links.setdefault(other, set()).add(event_id)


# --- Running a group --------------------------------------------------------

class Host:
    """The host of a group: invites, approves and removes stations.

    Normally the host uses SeleneWatch (Watch together, Host). This is for tests
    and for programs that run a group by themselves. All methods wait for the
    server's answer. `token` gives full control of the group.
    """

    def __init__(self, url: str, group_id: str, token: str) -> None:
        self.url = _clean_url(url)
        self.group_id = group_id
        self.token = token

    @classmethod
    def create_group(cls, url: str, name: str, closes_utc: datetime) -> Host:
        """Open the group of this server. After `closes_utc` nobody can join any more.

        A server holds one group. Raises Refused if it already has one, also a
        closed one: start another server with a new database.
        """
        answer = _request(_clean_url(url), "POST", "/v1/groups", "host_token",
                          body={"name": name, "closes_utc": _utc_text(closes_utc, "closes_utc")})
        return cls(url, answer["group_id"], answer["host_token"])

    def invite(self, expires_minutes: int = 60) -> str:
        """A code with which one station can ask to join."""
        return self._ask("POST", "/invites", "invite_code", {"expires_minutes": expires_minutes})["invite_code"]

    def pending_joins(self) -> list[dict]:
        """Stations that wait for approval, each with its `join_id`, `nickname`,
        `site_group`, `role` and `verification_code`."""
        return self._ask("GET", "/joins", "joins")["joins"] or []

    def answer_join(self, join_id: str, approved: bool, role: str = "") -> None:
        """Approve or reject a station. `role` can grant another role than asked for.
        Compare the verification code with the observer's first."""
        _request(self.url, "POST", f"/v1/joins/{join_id}/approve", "status", self.token,
                 {"approved": approved, "role": role})

    def remove(self, station_id: str) -> None:
        self._ask("DELETE", f"/members/{station_id}", "ok")

    def snapshot(self) -> dict:
        return _request(self.url, "GET", "/v1/snapshot", "group", self.token)

    def close(self) -> None:
        """End the watch for everyone."""
        self._ask("POST", "/close", "ok")

    def _ask(self, method: str, path: str, expect: str, body: dict | None = None) -> dict:
        return _request(self.url, method, f"/v1/groups/{self.group_id}{path}", expect, self.token, body)


# --- Checks of what is sent -------------------------------------------------

def _check_choice(name: str, value: str, choices: tuple[str, ...]) -> None:
    if value not in choices:
        raise ValueError(f"{name} must be one of {', '.join(choices)}, not {value!r}")


def _check_text(name: str, value: str, most: int) -> str:
    # The server counts bytes: a letter outside English takes two or more.
    if not isinstance(value, str) or not 1 <= len(value.encode()) <= most:
        raise ValueError(f"{name} must be a text of 1 to {most} bytes, not {value!r}")
    return value


def _check_number(name: str, value: float, *, least: float = -math.inf, most: float = math.inf,
                  above: float = -math.inf) -> float:
    number = float(value)  # Also takes the numbers of numpy, which json does not.
    if not math.isfinite(number) or not least <= number <= most or not number > above:
        limits = [f"above {above:g}"] if above > -math.inf else []
        limits += [f"at least {least:g}"] if least > -math.inf else []
        limits += [f"at most {most:g}"] if most < math.inf else []
        raise ValueError(f"{name} must be {' and '.join(limits)}, not {value!r}")
    return number
