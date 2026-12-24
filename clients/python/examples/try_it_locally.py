"""A whole group watch on this PC: a server, a host and two stations.

Nothing else is needed, and nothing leaves the PC. The flash is made up.

    python try_it_locally.py "C:\\Program Files\\SeleneWatch\\SeleneWatchServer.exe"
"""

import json
import subprocess
import sys
from datetime import datetime, timedelta, timezone

from selenewatch_collab import Host, Station, request_join


def join(host: Host, nickname: str, site_group: str) -> Station:
    """Both sides of joining. Normally the host does its part in SeleneWatch."""
    request = request_join(host.url, host.invite(), nickname=nickname, site_group=site_group, role="compare")
    for waiting in host.pending_joins():
        if waiting["verification_code"] == request.verification_code:
            host.answer_join(waiting["join_id"], approved=True)
    return request.wait(timeout_s=10)


def main() -> None:
    # Port 0 takes any free port. The server ends when this program ends.
    server = subprocess.Popen([sys.argv[1], "-listen", "127.0.0.1:0", "-shutdown-on-stdin-eof"],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    try:
        url = json.loads(server.stdout.readline())["url"]
        now = datetime.now(timezone.utc)
        host = Host.create_group(url, "Test on one PC", closes_utc=now + timedelta(hours=1))

        with join(host, "Athens 8 inch", "athens") as athens, join(host, "Patras 10 inch", "patras") as patras:
            # Athens sees something and says so at once. Its position is known a little later.
            athens.send_notice(observation_id="a-1", capture_utc=now, exposure_ms=20, time_error_ms=50)
            flash = dict(time_basis="host_arrival_estimated", exposure_ms=20, duration_ms=60, frame_count=3,
                         time_error_ms=50, position_error_km=8, peak_sigma=9.5)
            athens.send_report(observation_id="a-1", capture_utc=now, latitude_deg=12.30, longitude_deg=-8.40, **flash)

            # Patras has seen it too, 40 ms later by its own clock.
            answer = patras.send_report(observation_id="p-1", capture_utc=now + timedelta(milliseconds=40),
                                        latitude_deg=12.35, longitude_deg=-8.45, **flash).result(timeout=10)
            print("Patras: the server counted my report as event", answer["event_id"])
            host.close()

            for update in patras.updates():
                sender = "me" if update.own else update.nickname or "-"
                print(f"Patras received: {update.type:14} from {sender:14} event {update.event_id or '-'}")

        event = host.snapshot()["events"][0]
        sites = {report["site_group"] for report in event["reports"]}
        print(f"Event {event['event_id']} was reported from {len(sites)} sites: {', '.join(sorted(sites))}")
    finally:
        server.stdin.close()
        server.wait(timeout=10)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main()
