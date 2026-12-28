"""A group watch with SeleneWatch windows and Python stations on this PC, under a simulated sky.

    python simulated_watch.py ..\\..\\..\\out\\build\\release ..\\..\\..\\out\\python-watch

Three real SeleneWatch windows, not shown, observe with simulated cameras
(SeleneWatchScenario --station), and the first one hosts the group. Two Python
stations take part: one reports what the plan gives it, the other one is the
example check_frames.py with a simulated 60 mm telescope. Afterwards the files of
SeleneWatch are compared with the plan. It takes about two minutes. Only the last
three runs are kept in the output folder.

The result: 0 passed, 1 failed, 2 not valid (this PC was too busy, or a station
was not ready in time), 3 wrong use.
"""

import csv
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from datetime import datetime, timezone
from pathlib import Path

sys.dont_write_bytecode = True
CLIENT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(CLIENT), str(CLIENT / "examples")]

import check_frames  # noqa: E402
from selenewatch_collab import parse_utc, request_join  # noqa: E402
from simulated_telescope import SimulatedTelescope  # noqa: E402

FOUND, NOT_SEEN = "supporting_signal", "checked_negative"
MOST_MS_BETWEEN_FRAMES = 160  # Of the simulated cameras of SeleneWatch, near a flash.


def telescope(name: str, site: str, aperture_mm: int, **more) -> dict:
    """The setup of one SeleneWatch window (ScenarioTelescope in tests/watch_scenario_sky.h)."""
    return {"name": name, "site": site, "aperture_mm": aperture_mm, "width": 640, "height": 480, "noise": 1.5,
            "threshold": 10, "min_pixels": 8, "role": "recover", "locks_coordinates": True, "post_seconds": 3} | more


TELESCOPES = [
    telescope("Athens-200", "athens", 200, moon_radius_px=400, rotation_deg=-5, centre_x=360, centre_y=240, seed=51),
    # Finds the faint flash only when told. Its own faint search could find it too, by chance.
    telescope("Crete-100", "crete", 100, moon_radius_px=300, rotation_deg=0, centre_x=310, centre_y=240, seed=52,
              faint_search=False),
    # Finds the place of a flash only after its clip: a notice first, and the report many seconds later.
    telescope("Naxos-200", "naxos", 200, moon_radius_px=320, rotation_deg=-20, centre_x=300, centre_y=250, seed=53,
              locks_coordinates=False, post_seconds=12),
]
REPORTER, SEARCHER = "Volos-Python", "Corfu-Python"

# A flash that a window has in its sky is detected by it from 24 times the noise,
# and found on request at 9 times. The strength is for 200 mm. A cloud hides it
# from the stations in hidden_at. Strength 0: nothing is there.
PLAN = [
    {"id": "bright", "second": 0, "lon_deg": -15, "lat_deg": 12, "strength": 120, "hidden_at": ["Naxos-200"]},
    {"id": "faint", "second": 12, "lon_deg": 10, "lat_deg": -15, "strength": 36, "hidden_at": ["Athens-200", "Naxos-200"]},
    {"id": "partner", "second": 30, "lon_deg": -20, "lat_deg": -8, "strength": 36, "hidden_at": ["Athens-200", "Crete-100"]},
    {"id": "false alarm", "second": 50, "lon_deg": 15, "lat_deg": 10, "strength": 0, "hidden_at": []},
    {"id": "glint", "second": 56, "lon_deg": 5, "lat_deg": 18, "strength": 0, "hidden_at": []},
]
# Who reports each one, what the others answer, and the verdict in SeleneWatch's
# files. Naxos has no coordinates, so it answers nothing.
EXPECTED = {
    "bright": ({"Athens-200", "Crete-100", REPORTER}, {SEARCHER: FOUND}, "confirmed_multi_site"),
    "faint": ({REPORTER}, {"Athens-200": NOT_SEEN, "Crete-100": FOUND, SEARCHER: FOUND}, "faint_recovery"),
    "partner": ({"Naxos-200"}, {"Athens-200": NOT_SEEN, "Crete-100": NOT_SEEN, SEARCHER: FOUND}, "faint_recovery"),
    "glint": ({REPORTER}, {"Athens-200": NOT_SEEN, "Crete-100": NOT_SEEN, SEARCHER: NOT_SEEN}, "checked_negative"),
}


class NotValid(Exception):
    pass


def log(text: str) -> None:
    print(f"{datetime.now():%H:%M:%S} {text}", flush=True)


def wait_until(done, limit_s: float, what: str) -> None:
    end = time.monotonic() + limit_s
    while not done():
        if time.monotonic() > end:
            raise NotValid(f"{what}: not in {limit_s:g} s")
        time.sleep(0.05)


class Window:
    """One SeleneWatch window in a process of its own, with its own settings and output."""

    def __init__(self, setup: dict, release: Path, run: Path) -> None:
        self.name = setup["name"]
        self.folder = run / self.name
        self.states: dict = {}
        self.texts: dict = {}
        self.problems: list = []
        self.folder.mkdir()
        (self.folder / "station.json").write_text(json.dumps(setup), encoding="utf-8")
        environment = os.environ | {"QT_QPA_PLATFORM": "offscreen", "SELENEWATCH_SETTINGS_NAME": "WatchScenario"}
        with open(self.folder / "station.log", "wb") as errors:
            self.process = subprocess.Popen(
                [release / "SeleneWatchScenario.exe", "--station", self.folder.as_posix()], env=environment,
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errors, text=True, encoding="utf-8")
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self) -> None:
        for line in self.process.stdout:
            try:
                message = json.loads(line)
            except ValueError:
                continue
            event, text = message["event"], message.get("text", "")
            self.texts[event] = text
            self.states[event] = message.get("on", True)
            if event == "problem":
                self.problems.append(text)
            if event != "invite":
                log(f"{self.name}: {event}{'' if self.states[event] else ' no longer'} {text}")

    def send(self, command: str, **more) -> None:
        self.process.stdin.write(json.dumps({"cmd": command} | more) + "\n")
        self.process.stdin.flush()

    def ended(self) -> bool:
        return self.process.poll() is not None


class Reporter:
    """The Python station that reports what the plan gives it, and remembers what it hears."""

    def __init__(self, url: str, invite: str) -> None:
        self.station = request_join(url, invite, nickname=REPORTER, site_group="volos", role="compare",
                                    aperture_mm=200).wait(20)
        self.station.start()
        self.station.set_status("monitoring")
        self.heard: list = []
        self.listener = threading.Thread(target=self._listen, daemon=True)
        self.listener.start()

    def _listen(self) -> None:
        for update in self.station.updates():
            self.heard.append((time.time(), update))
            if update.type != "snapshot":
                detail = update.message.get("result", update.message.get("state", ""))
                log(f"  {REPORTER} hears: {update.type} {update.nickname or ''} {update.event_id or ''} {detail}")

    def notice(self, flash: dict) -> None:
        self.station.send_notice(observation_id=flash["id"], capture_utc=utc(flash), exposure_ms=40,
                                 time_error_ms=50).result(10)

    def report(self, flash: dict) -> None:
        self.station.send_report(
            observation_id=flash["id"], capture_utc=utc(flash), time_basis="host_arrival_estimated", exposure_ms=40,
            duration_ms=120, frame_count=3, time_error_ms=50, latitude_deg=flash["lat_deg"] + 0.1,
            longitude_deg=flash["lon_deg"] - 0.1, position_error_km=8, peak_sigma=11).result(10)

    def play(self, plan: dict) -> None:
        """An early notice for each of its flashes, and later the report."""
        self._at(plan["bright"], 0.3, self.notice)
        self._at(plan["bright"], 3, self.report)
        self._at(plan["faint"], 0.3, self.notice)
        self._at(plan["faint"], 12, self.report)  # Longer than the 10 s that everybody keeps all frames.
        self._at(plan["false alarm"], 0.3, self.notice)
        self._at(plan["false alarm"], 3, lambda flash: self.station.cancel_notice(observation_id=flash["id"]).result(10))
        self._at(plan["glint"], 0.3, self.notice)
        self._at(plan["glint"], 3, self.report)

    @staticmethod
    def _at(flash: dict, seconds_after: float, action) -> None:
        time.sleep(max(0.0, flash["utc_ms"] / 1000 + seconds_after - time.time()))
        action(flash)


def utc(flash: dict) -> datetime:
    return datetime.fromtimestamp(flash["utc_ms"] / 1000, timezone.utc)


def play(windows: list, run: Path) -> tuple:
    """The whole watch. Returns the plan with its times, and the Python station that reported."""
    host = windows[0]
    wait_until(lambda: all(w.states.get("ready") for w in windows), 40, "The windows open")
    host.send("host")
    wait_until(lambda: "hosting" in host.texts, 20, "The first window hosts")
    url = host.texts["hosting"]

    def invite(name: str) -> str:
        host.texts.pop("invite", None)
        host.send("invite", name=name)
        wait_until(lambda: "invite" in host.texts, 12, "An invite")
        return host.texts["invite"]

    for window in windows:
        window.send("join", url=url, invite=invite(window.name))
    reporter = Reporter(url, invite(REPORTER))
    small = SimulatedTelescope(aperture_mm=60)
    searcher = request_join(url, invite(SEARCHER), nickname=SEARCHER, site_group="corfu", role="recover",
                            aperture_mm=small.aperture_mm).wait(20)

    def search_for_partners() -> None:
        with searcher:
            check_frames.watch(searcher, small.camera(), small.search)

    searching = threading.Thread(target=search_for_partners, daemon=True)
    searching.start()

    wait_until(lambda: all(w.states.get("joined") for w in windows), 30, "The windows join")
    for window in windows:
        window.send("monitor")
    wait_until(lambda: all(w.states.get("monitoring") for w in windows), 20, "Monitoring starts")
    with_coordinates = [w for w, setup in zip(windows, TELESCOPES) if setup["locks_coordinates"]]
    for window in with_coordinates:
        window.send("lock")
    wait_until(lambda: all(w.states.get("locked") for w in with_coordinates), 90, "The Moon coordinates")

    # The detectors need some seconds to learn the picture.
    first_ms = int(time.time() * 1000) + 20_000
    plan = [flash | {"utc_ms": first_ms + flash["second"] * 1000, "frames": 3} for flash in PLAN]
    (run / "plan.json").write_text(json.dumps(plan, indent=1), encoding="utf-8")
    small.set_plan(plan)
    for window in windows:
        window.send("flashes", flashes=[flash for flash in plan if flash["strength"] > 0])
    log("The sky is planned. The first flash comes in 20 s.")
    plan = {flash["id"]: flash for flash in plan}
    reporter.play(plan)
    time.sleep(15)  # The last answers.

    host.send("stop_server")
    wait_until(lambda: all("report" in w.texts for w in windows) and "host_report" in host.texts, 75, "The reports")
    reporter.listener.join(10)
    searching.join(10)
    for window in windows:
        window.send("finish")
    wait_until(lambda: all(w.ended() for w in windows), 60, "The windows close")
    return plan, reporter


class Result:
    def __init__(self) -> None:
        self.checks = self.failed = 0

    def check(self, ok: bool, what: str, found: object = "") -> None:
        self.checks += 1
        if not ok:
            self.failed += 1
            print(f"FAILED  {what} — found: {found}")


def ms(text: str) -> float:
    return parse_utc(text).timestamp() * 1000


def check_events(result: Result, plan: dict, host_folder: Path) -> None:
    summary = json.loads((host_folder / "group_summary.json").read_text(encoding="utf-8"))["server_export"]
    names = {member["station_id"]: member["nickname"] for member in summary["roster"]}
    with open(host_folder / "events.csv", encoding="utf-8-sig", newline="") as file:
        verdicts = {row["event_id"]: row["tier"] for row in csv.DictReader(file)}
    events: dict = {}
    for event in summary["events"]:
        moment = ms(event["reports"][0]["capture_utc"])
        nearest = min(plan.values(), key=lambda flash: abs(flash["utc_ms"] - moment))
        events.setdefault(nearest["id"], []).append(event)
    result.check({key: len(value) for key, value in events.items()} == dict.fromkeys(EXPECTED, 1),
                 "One event for each planned report, none for the false alarm", {k: len(v) for k, v in events.items()})

    for name, (reporters, answers, verdict) in EXPECTED.items():
        if name not in events:
            continue
        event, flash = events[name][0], plan[name]
        result.check({r["nickname"] for r in event["reports"]} == reporters, f"{name}: reported by {sorted(reporters)}",
                     sorted(r["nickname"] for r in event["reports"]))
        found = {names[station]: check["result"] for station, check in event["checks"].items()}
        result.check(found == answers, f"{name}: the answers are {answers}", found)
        result.check(verdicts[event["event_id"]] == verdict, f"{name}: the verdict is {verdict}", verdicts[event["event_id"]])
        for report in event["reports"]:
            late = ms(report["capture_utc"]) - flash["utc_ms"]
            result.check(abs(late) <= 120, f"{name}: the time of {report['nickname']}", f"{late:.0f} ms beside the plan")
            distance = 30.32 * ((report["latitude_deg"] - flash["lat_deg"]) ** 2
                                + (report["longitude_deg"] - flash["lon_deg"]) ** 2) ** 0.5
            result.check(distance <= 20, f"{name}: the place of {report['nickname']}", f"{distance:.1f} km beside the plan")
        for station, check in event["checks"].items():
            if check["result"] == FOUND:
                late = ms(check["peak_utc"]) - flash["utc_ms"]
                result.check(abs(late) <= 160, f"{name}: when {names[station]} found it", f"{late:.0f} ms beside the plan")


def check_stations(result: Result, plan: dict, windows: list, reporter: Reporter) -> None:
    from_naxos = {update.type: seen - plan["partner"]["utc_ms"] / 1000
                  for seen, update in reversed(reporter.heard) if update.nickname == "Naxos-200"}
    result.check(from_naxos.get("notice", 99) < 2, "The notice of Naxos comes within 2 s", from_naxos)
    result.check(from_naxos.get("report", 0) > 10, "Its report comes when the frames would be gone without the notice", from_naxos)
    result.check(reporter.station.state == "closed", "The Python station knows that the watch has ended", reporter.station.state)
    for window in windows:
        result.check(not window.problems, f"{window.name}: no window asked a question", window.problems)
        result.check(window.process.returncode == 0, f"{window.name}: ended normally", window.process.returncode)
        page = Path(window.texts["report"]).read_text(encoding="utf-8")
        result.check(REPORTER in page and SEARCHER in page, f"{window.name}: its report names the Python stations")
        left = [str(p) for p in (window.folder / "output" / "collab_cache").rglob("*") if p.is_file()]
        result.check(not left, f"{window.name}: no temporary copies are left", left)


def check_cameras(plan: dict, windows: list) -> None:
    """A camera that stood still near a flash says something about this PC, not about SeleneWatch."""
    for window in windows:
        with open(window.folder / "camera_frames.csv", encoding="utf-8", newline="") as file:
            times = [int(row["utc_ms"]) for row in csv.DictReader(file)]
        gaps = [after - before for before, after in zip(times, times[1:])
                if any(abs(after - flash["utc_ms"]) < 10_000 for flash in plan.values())]
        if not gaps or max(gaps) > MOST_MS_BETWEEN_FRAMES:
            raise NotValid(f"{window.name}: {max(gaps, default=0)} ms between two frames near a flash")


def remove_old_runs(output: Path) -> None:
    runs = sorted(p for p in output.iterdir() if re.fullmatch(r"\d{8}-\d{6}", p.name) and (p / "plan.json").exists())
    for old in runs[:-3]:
        shutil.rmtree(old)


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    if len(sys.argv) != 3 or not (Path(sys.argv[1]) / "SeleneWatchScenario.exe").exists():
        print("Usage: simulated_watch.py FOLDER_WITH_SELENEWATCHSCENARIO OUTPUT")
        return 3
    release, output = (Path(argument).resolve() for argument in sys.argv[1:])
    run = output / f"{datetime.now():%Y%m%d-%H%M%S}"
    run.mkdir(parents=True)
    windows: list = []
    try:
        windows += [Window(setup, release, run) for setup in TELESCOPES]
        plan, reporter = play(windows, run)
        remove_old_runs(output)
        check_cameras(plan, windows)
    except NotValid as reason:
        print(f"NOT VALID  {reason}")
        return 2
    finally:
        for window in windows:
            if not window.ended():
                window.process.kill()

    result = Result()
    page = Path(windows[0].texts["host_report"])
    check_events(result, plan, page.parent)
    check_stations(result, plan, windows, reporter)
    print(f"{result.failed} of {result.checks} checks failed. {page.as_posix()}")
    return 1 if result.failed else 0


if __name__ == "__main__":
    sys.exit(main())
