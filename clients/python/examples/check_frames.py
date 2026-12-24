"""Look for your partners' flashes in your own frames.

    python check_frames.py https://server.example INVITE-CODE "My name" athens

A flash that is too faint for your detector can still be in your frames, and once
you know where and when to look, you can find it. This shows which frames to keep
and when to search them. Replace my_camera and my_search with your own code. As it
is, my_search always answers that this station cannot check.
"""

import time
from collections import deque
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone

import command_line
from selenewatch_collab import Station, Update, frames_ready_utc, parse_utc

HALF_WINDOW = timedelta(seconds=1.0)  # Where to search, before and after the reported time.
QUIET = timedelta(seconds=1.5)        # More frames on each side, to know how strong the noise is.
IN_MEMORY = timedelta(seconds=10)     # How long every frame is kept.
KEPT_AT_MOST = timedelta(seconds=120)


@dataclass
class Frame:
    utc: datetime
    pixels: object


@dataclass
class KeptFlash:
    """The frames around a partner's flash, and its report once that has arrived."""

    capture_utc: datetime
    frames: list
    delete_utc: datetime
    report: Update | None = None

    def wants(self, frame: Frame) -> bool:
        return abs(frame.utc - self.capture_utc) <= HALF_WINDOW + QUIET


def my_camera():
    """Yield each frame of your camera with its time."""
    while True:
        yield Frame(datetime.now(timezone.utc), None)
        time.sleep(0.02)


def my_search(flash: KeptFlash) -> dict:
    """What your frames show at the reported place and time.

    A real search compares the place with the quiet frames before and after. Say
    "supporting_signal" only after the four tests in docs/collab-protocol-v1.md,
    because it confirms the flash. Say "checked_negative" only if you have frames
    of the whole search time.
    """
    if not flash.frames:
        return {"result": "unable_to_check", "reason": "frames_expired_before_report"}
    return {"result": "unable_to_check", "reason": "no_search_in_this_example"}


def watch(station: Station, camera, search) -> None:
    """Keep the frames of the partners' flashes and answer their reports, until the watch ends."""
    station.set_status("monitoring")
    recent: deque = deque()
    kept: dict = {}

    def keep(update: Update) -> KeptFlash:
        flash = KeptFlash(parse_utc(update.message["capture_utc"]), [], datetime.now(timezone.utc) + KEPT_AT_MOST)
        flash.frames = [frame for frame in recent if flash.wants(frame)]
        return flash

    for frame in camera:
        recent.append(frame)
        while recent[0].utc < frame.utc - IN_MEMORY:
            recent.popleft()
        for flash in kept.values():
            if flash.wants(frame):
                flash.frames.append(frame)

        # What the partners say. This never waits, so no frame is lost.
        while update := station.next_update():
            key = (update.station_id, update.message.get("observation_id"))
            if update.type == "notice" and not update.own:
                kept[key] = keep(update)
            elif update.type == "notice_cancel":
                kept.pop(key, None)
            elif update.type == "report":
                if station.should_check(update):
                    kept.setdefault(key, keep(update)).report = update
                else:
                    kept.pop(key, None)

        # Search when the frames after the flash are in too, and no own report is on its way.
        for key, flash in list(kept.items()):
            if flash.report and frame.utc >= frames_ready_utc(flash.capture_utc, HALF_WINDOW.total_seconds()) \
                    and not station.own_flash_open(flash.capture_utc):
                del kept[key]
                if station.should_check(flash.report):
                    station.send_check(event_id=flash.report.event_id, **search(flash))
                    print("Answered event", flash.report.event_id)
            elif frame.utc > flash.delete_utc:
                del kept[key]

        if station.state in ("closed", "removed"):
            print("The watch has ended:", station.state)
            break


if __name__ == "__main__":
    with command_line.join("Look for partners' flashes in your own frames.", role="recover") as joined:
        watch(joined, my_camera(), my_search)
