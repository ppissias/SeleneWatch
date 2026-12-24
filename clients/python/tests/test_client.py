"""Tests of the Python client, with the real SeleneWatchServer and with a server
that gives wrong answers.

    set SELENEWATCH_SERVER_EXE=C:\\path\\to\\SeleneWatchServer.exe
    python -m unittest discover -s tests

Without the variable, the tests that need the server are skipped.
"""

import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import selenewatch_collab as collab  # noqa: E402
from selenewatch_collab import Host, Refused, Station, Unreachable, Update, request_join  # noqa: E402

SERVER = os.environ.get("SELENEWATCH_SERVER_EXE", "")
VECTORS = Path(__file__).resolve().parents[3] / "server/testdata/vectors/v1_conformance.json"
REPORT = dict(time_basis="calibrated_midpoint", exposure_ms=20, duration_ms=40, frame_count=2, time_error_ms=20,
              latitude_deg=14.2, longitude_deg=-18.5, position_error_km=7.5, peak_sigma=8.5)


def now() -> datetime:
    return datetime.now(timezone.utc)


def vectors(category: str) -> list:
    return [each for each in json.loads(VECTORS.read_text(encoding="utf-8"))["vectors"] if each["category"] == category]


def free_port() -> int:
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def wait_until(condition, seconds: float = 10.0) -> bool:
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.02)
    return False


def collect(station: Station, kind: str, count: int = 1, seconds: float = 10.0) -> list:
    """The next `count` updates of this kind. Others are left out."""
    found, end = [], time.monotonic() + seconds
    while len(found) < count and time.monotonic() < end:
        update = station.next_update(0.1)
        if update and update.type == kind:
            found.append(update)
    return found


@unittest.skipUnless(SERVER, "SELENEWATCH_SERVER_EXE is not set")
class WithServer(unittest.TestCase):
    """A real server and a host for each test."""

    def setUp(self) -> None:
        self.open_group()

    def open_group(self, *options: str) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.database = str(Path(folder.name) / "server.sqlite")
        self.port = free_port()
        self.start_server(*options)
        self.addCleanup(self.stop_server)
        self.host = Host.create_group(f"http://127.0.0.1:{self.port}/", "Test", now() + timedelta(hours=1))

    def start_server(self, *options: str) -> None:
        self.server = subprocess.Popen(
            [SERVER, "-listen", f"127.0.0.1:{self.port}", "-db", self.database, "-poll-timeout", "2s",
             "-shutdown-on-stdin-eof", *options],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.assertIn('"ready":true', self.server.stdout.readline())

    def stop_server(self) -> None:
        if self.server.poll() is not None:
            return
        self.server.stdin.close()
        self.server.wait(timeout=10)
        self.server.stdout.close()

    def join(self, nickname: str, site_group: str = "athens", role: str = "recover") -> Station:
        request = request_join(self.host.url, self.host.invite(), nickname=nickname, site_group=site_group,
                               role=role, aperture_mm=200)
        waiting = next(each for each in self.host.pending_joins() if each["nickname"] == nickname)
        self.assertEqual(waiting["verification_code"], request.verification_code)
        self.assertIsNone(request.poll())
        self.host.answer_join(waiting["join_id"], approved=True)
        return self.started(request.wait(timeout_s=5))

    def started(self, station: Station) -> Station:
        station.start()
        self.addCleanup(station.stop, 0)
        self.assertTrue(collect(station, "snapshot"))
        return station

    def test_two_sites_report_one_flash(self) -> None:
        athens, patras = self.join("Αθήνα"), self.join("Patras", "patras")
        moment = now()
        first = athens.send_report(observation_id="a-1", capture_utc=moment, **REPORT).result(5)
        second = patras.send_report(observation_id="p-1", capture_utc=moment, **REPORT).result(5)
        self.assertEqual(first["event_id"], second["event_id"])

        received = collect(patras, "report", 2)
        self.assertEqual([(each.nickname, each.site_group, each.own) for each in received],
                         [("Αθήνα", "athens", False), ("Patras", "patras", True)])
        self.assertEqual(received[0].event_id, first["event_id"])
        self.assertEqual(received[0].message["latitude_deg"], REPORT["latitude_deg"])
        self.assertAlmostEqual(collab.parse_utc(received[0].message["capture_utc"]), moment,
                               delta=timedelta(milliseconds=1))
        member = next(each for each in patras.snapshot()["roster"] if each["nickname"] == "Αθήνα")
        self.assertTrue(member["online"] and member["accepts_notices"])
        self.assertEqual(member["aperture_mm"], 200)

    def test_conformance_vectors_of_the_server(self) -> None:
        """The project's shared examples give the same events when they are sent with this client."""
        for vector in vectors("server_matching"):
            with self.subTest(vector["id"]):
                self.stop_server()
                self.open_group()
                stations: dict = {}
                for each in vector["reports"]:
                    each = dict(each)
                    name, site = each.pop("station"), each.pop("site_group")
                    station = stations.get(name) or stations.setdefault(name, self.join(name, site))
                    station.send_report(capture_utc=collab.parse_utc(each.pop("capture_utc")), **each).result(5)
                events, expected = self.host.snapshot()["events"], vector["expected"]
                reports = [report for event in events for report in event["reports"]]
                self.assertEqual(len(events), expected["event_count"])
                self.assertEqual(len(reports), len(vector["reports"]))
                if "distinct_site_groups" in expected:
                    self.assertEqual(len({each["site_group"] for each in reports}), expected["distinct_site_groups"])
                if "ambiguous" in expected or "all_ambiguous" in expected:
                    self.assertEqual({event["ambiguous"] for event in events},
                                     {expected.get("ambiguous", expected.get("all_ambiguous"))})
                for station in stations.values():
                    station.stop(0)

    def test_the_same_report_counts_once_and_a_changed_one_is_refused(self) -> None:
        station, moment = self.join("Athens"), now()
        first = station.send_report(observation_id="a-1", capture_utc=moment, **REPORT).result(5)
        again = station.send_report(observation_id="a-1", capture_utc=moment, **REPORT).result(5)
        self.assertEqual(first["event_id"], again["event_id"])
        with self.assertRaises(Refused) as refused:
            station.send_report(observation_id="a-1", capture_utc=moment, **{**REPORT, "latitude_deg": 5}).result(5)
        self.assertEqual(refused.exception.status, 409)
        self.assertEqual(station.state, "online")
        self.assertEqual(len(self.host.snapshot()["events"][0]["reports"]), 1)

    def test_notices(self) -> None:
        athens, patras = self.join("Athens"), self.join("Patras", "patras")
        moment = now()
        athens.send_notice(observation_id="a-1", capture_utc=moment, exposure_ms=20, time_error_ms=50).result(5)
        self.assertEqual(collect(patras, "notice")[0].message["observation_id"], "a-1")
        self.assertTrue(athens.own_flash_open(moment + timedelta(seconds=1)))
        self.assertFalse(athens.own_flash_open(moment + timedelta(seconds=5)))
        athens.cancel_notice(observation_id="a-1").result(5)
        self.assertEqual(collect(patras, "notice_cancel")[0].message["reason"], "solve_failed")
        self.assertFalse(athens.own_flash_open(moment))

        late = athens.send_notice(observation_id="a-2", capture_utc=now() - timedelta(seconds=9.5),
                                  exposure_ms=20, time_error_ms=50)
        with self.assertRaisesRegex(Unreachable, "too late"):
            late.result(5)

    def test_which_flashes_to_check(self) -> None:
        """Rules 2, 3 and 6 of the protocol, with three reports that agree only in part."""
        reporters = {name: self.join(name, name) for name in "ABC"}
        checker = self.join("D", "patras")
        vector = next(each for each in vectors("server_matching") if each["id"].startswith("nontransitive"))
        for each in vector["reports"]:
            each = dict(each, capture_utc=collab.parse_utc(each["capture_utc"]))
            each.pop("site_group")
            reporters[each.pop("station")].send_report(**each).result(5)
        first, second, other = collect(checker, "report", 3)
        self.assertNotEqual(first.event_id, other.event_id)
        self.assertEqual(collect(checker, "event_link")[0].related_event_ids, (other.event_id,))

        self.assertTrue(checker.should_check(first))
        answer = checker.send_check(event_id=first.event_id, result="checked_negative", valid_frames=40,
                                    peak_sigma=0.0, limit_sigma=4.3, checked_start_utc=now(), checked_end_utc=now())
        self.assertEqual(answer.result(5)["event_id"], first.event_id)
        self.assertFalse(checker.should_check(second), "checked before")
        self.assertFalse(checker.should_check(other), "can be the same flash as one that was checked")
        self.assertFalse(reporters["C"].should_check(other), "its own flash")
        check = self.host.snapshot()["events"][0]["checks"][checker.station_id]
        self.assertEqual((check["result"], check["peak_sigma"]), ("checked_negative", 0))

        # The same after a restart of the program.
        checker.stop()
        again = self.started(Station(self.host.url, checker.token, checker.station_id, role="recover"))
        self.assertFalse(again.should_check(first))

    def test_nothing_is_lost_while_the_server_is_away(self) -> None:
        athens, patras = self.join("Athens"), self.join("Patras", "patras")
        self.stop_server()
        self.assertTrue(wait_until(lambda: athens.state == patras.state == "reconnecting"))
        moment = now()
        waiting = athens.send_report(observation_id="a-1", capture_utc=moment, **REPORT)
        notice = athens.send_notice(observation_id="a-2", capture_utc=moment - timedelta(seconds=8.8),
                                    exposure_ms=20, time_error_ms=50)
        with self.assertRaises(Unreachable):
            notice.result(15)
        self.assertFalse(waiting.done())

        self.start_server()
        event_id = waiting.result(20)["event_id"]
        self.assertEqual([each.event_id for each in collect(patras, "report")], [event_id])
        self.assertEqual(collect(patras, "report", seconds=2.5), [], "each update comes once")
        self.assertEqual((athens.state, patras.state), ("online", "online"))

    def test_too_many_missed_updates(self) -> None:
        self.stop_server()
        self.open_group("-cursor-limit", "2")
        athens, patras = self.join("Athens"), self.join("Patras", "patras")
        patras.url = f"http://127.0.0.1:{free_port()}"  # Only Patras loses its connection.
        self.assertTrue(wait_until(lambda: patras.state == "reconnecting", 15))
        for number in range(6):
            athens.send_report(observation_id=f"a-{number}", capture_utc=now() + timedelta(minutes=number),
                               **REPORT).result(5)
        patras.url = self.host.url
        missed = collect(patras, "snapshot", seconds=20)[0]
        self.assertEqual(len(missed.message["events"]), 6)
        athens.send_report(observation_id="a-last", capture_utc=now() - timedelta(minutes=5), **REPORT).result(5)
        self.assertEqual(collect(patras, "report")[0].message["observation_id"], "a-last")

    def test_removed_by_the_host(self) -> None:
        station = self.join("Athens")
        self.host.remove(station.station_id)
        states = [each.message["state"] for each in station.updates() if each.type == "connection"]
        self.assertEqual(states[-1], "removed")
        with self.assertRaisesRegex(RuntimeError, "removed"):
            station.send_report(observation_id="a-1", capture_utc=now(), **REPORT)

    def test_group_closed_by_the_host(self) -> None:
        station = self.join("Athens")
        self.host.close()
        self.assertEqual([each.type for each in station.updates()][-2:], ["group_closed", "connection"])
        self.assertEqual(station.state, "closed")

    def test_a_server_holds_one_group(self) -> None:
        for state in ("open", "closed"):
            with self.subTest(state), self.assertRaisesRegex(Refused, "new database") as refused:
                Host.create_group(self.host.url, "Another", now() + timedelta(hours=1))
            self.assertEqual((refused.exception.status, refused.exception.error), (409, "group_exists"))
            self.host.close()

    def test_rejected_by_the_host(self) -> None:
        request = request_join(self.host.url, self.host.invite(), nickname="Nobody", site_group="x")
        self.host.answer_join(self.host.pending_joins()[0]["join_id"], approved=False)
        with self.assertRaisesRegex(Refused, "did not accept"):
            request.wait(timeout_s=5)

    def test_stop_sends_what_is_waiting(self) -> None:
        station = self.join("Athens")
        for number in range(5):
            station.send_report(observation_id=f"a-{number}", capture_utc=now(), **REPORT)
        station.stop()
        self.assertEqual(sum(len(event["reports"]) for event in self.host.snapshot()["events"]), 5)
        self.assertEqual(list(station.updates())[-1].message, {"state": "stopped"})


class WrongAnswers(unittest.TestCase):
    """What the client does when the answer is not what it should be."""

    def setUp(self) -> None:
        self.answers: dict = {}
        self.requests: list = []
        test = self

        class Handler(BaseHTTPRequestHandler):
            def answer(self) -> None:
                self.rfile.read(int(self.headers.get("Content-Length") or 0))
                path = self.path.split("?")[0]
                test.requests.append((self.command, self.path, self.headers.get("Authorization")))
                planned = test.answers.get(path, [(200, {"ok": True})])
                status, body = planned.pop(0) if len(planned) > 1 else planned[0]
                raw = body.encode() if isinstance(body, str) else json.dumps(body).encode()
                self.send_response(status)
                if status == 302:
                    self.send_header("Location", "/elsewhere")
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)
                if path == "/v1/updates":
                    time.sleep(0.05)

            do_GET = do_POST = do_PUT = answer

            def log_message(self, *_) -> None:
                pass

        server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        self.url = f"http://127.0.0.1:{server.server_port}"
        self.answers["/v1/snapshot"] = [(200, self.snapshot(7))]
        self.answers["/v1/updates"] = [(200, {"updates": [], "next_cursor": 7})]

    @staticmethod
    def snapshot(cursor: int) -> dict:
        return {"cursor": cursor, "group": {"closed": False}, "roster": [], "active_notices": [], "events": []}

    def station(self, role: str = "recover") -> Station:
        station = Station(self.url, "key", "st-1", role=role)
        station.start()
        self.addCleanup(station.stop, 0)
        return station

    def test_the_login_page_of_a_network_is_not_the_server(self) -> None:
        for page in ((200, "<html>Please log in</html>"), (403, "<html>Forbidden</html>"), (200, {"hello": 1})):
            with self.subTest(page):
                self.answers["/v1/snapshot"] = [page, (200, self.snapshot(7))]
                station = self.station()
                states = [each.message["state"] for each in collect(station, "connection", 2)]
                self.assertEqual(states, ["reconnecting", "online"])
                station.stop(0)

    def test_the_key_is_not_sent_to_another_address(self) -> None:
        self.answers["/v1/snapshot"] = [(302, "")]
        with self.assertRaises(Unreachable):
            Station(self.url, "key", "st-1", role="follow").snapshot()
        self.assertEqual([each[1] for each in self.requests], ["/v1/snapshot"])

    def test_missed_updates_that_the_server_no_longer_has(self) -> None:
        self.answers["/v1/snapshot"] = [(200, self.snapshot(7)), (200, self.snapshot(500))]
        self.answers["/v1/updates"] = [(410, {"error": "cursor_expired"}), (200, {"updates": [], "next_cursor": 500})]
        station = self.station()
        self.assertEqual([each.message["cursor"] for each in collect(station, "snapshot", 2)], [7, 500])
        self.assertTrue(wait_until(lambda: any(each[1] == "/v1/updates?after=500" for each in self.requests)))

    def test_a_report_is_sent_again_after_a_server_error_and_a_new_notice_goes_first(self) -> None:
        self.answers["/v1/messages"] = [(500, {"error": "internal_error"}), (200, {"ok": True, "event_id": "1"})]
        station = self.station()
        report = station.send_report(observation_id="a-1", capture_utc=now(), **REPORT)
        self.assertTrue(wait_until(lambda: any(each[1] == "/v1/messages" for each in self.requests)))
        notice = station.send_notice(observation_id="a-2", capture_utc=now(), exposure_ms=20, time_error_ms=50)
        notice.result(5)
        self.assertFalse(report.done())
        self.assertEqual(report.result(5)["event_id"], "1")

    def test_too_many_notices(self) -> None:
        self.answers["/v1/messages"] = [(429, {"error": "notice_rate_limit"})]
        station = self.station()
        with self.assertRaises(Refused):
            station.send_notice(observation_id="a", capture_utc=now(), exposure_ms=20, time_error_ms=50).result(5)
        self.assertNotIn(station.state, collab.ENDED)

    def test_messages_that_cannot_be_right_are_not_sent(self) -> None:
        station = self.station()
        wrong = [dict(capture_utc=datetime.now()), dict(latitude_deg=91), dict(longitude_deg=200),
                 dict(peak_sigma=float("nan")), dict(position_error_km=0), dict(frame_count=0),
                 dict(time_basis="gps"), dict(observation_id="")]
        for change in wrong:
            with self.subTest(change), self.assertRaisesRegex(ValueError, next(iter(change))):
                station.send_report(**{**REPORT, "observation_id": "a", "capture_utc": now(), **change})
        with self.assertRaisesRegex(ValueError, "peak_sigm"):
            station.send_check(event_id="1", result="checked_negative", peak_sigm=1)
        with self.assertRaisesRegex(ValueError, "reason"):
            station.send_check(event_id="1", result="inconclusive")
        with self.assertRaisesRegex(ValueError, "follow"):
            self.station("follow").send_report(observation_id="a", capture_utc=now(), **REPORT)
        with self.assertRaisesRegex(ValueError, "recover"):
            self.station("compare").send_check(event_id="1", result="checked_negative")
        with self.assertRaisesRegex(ValueError, "https"):
            Station("server.example", "key", "st-1", role="follow")
        self.assertNotIn("/v1/messages", [each[1] for each in self.requests])

    def test_the_end_of_the_watch_settles_what_was_not_sent(self) -> None:
        self.answers["/v1/messages"] = [(403, {"error": "group_closed"})]
        self.answers["/v1/updates"] = [(500, {"error": "internal_error"})]
        station = self.station()
        reports = [station.send_report(observation_id=str(number), capture_utc=now(), **REPORT) for number in range(3)]
        for report in reports:
            with self.assertRaises(collab.CollabError):
                report.result(5)
        self.assertEqual(station.state, "closed")


class Times(unittest.TestCase):
    def test_reading_times(self) -> None:
        expected = datetime(2026, 12, 21, 21, 14, 8, 342000, tzinfo=timezone.utc)
        for text in ("2026-12-21T21:14:08.342Z", "2026-12-21T21:14:08.3420000Z", "2026-12-21T23:14:08.342+02:00"):
            self.assertEqual(collab.parse_utc(text), expected)
        self.assertEqual(collab.parse_utc("2026-12-21T21:14:08Z").microsecond, 0)
        with self.assertRaises(ValueError):
            collab.parse_utc("2026-12-21T21:14:08")

    def test_when_the_frames_are_complete(self) -> None:
        vector = next(each for each in vectors("client_recovery") if each["id"] == "immediate_report_post_window_wait")
        given, moment = vector["input"], now()
        ready = collab.frames_ready_utc(moment, given["half_win_sec"], given["local_readout_latency_sec"])
        self.assertAlmostEqual((ready - moment).total_seconds(), vector["expected"]["min_ready_offset_sec"], places=3)


if __name__ == "__main__":
    unittest.main()
