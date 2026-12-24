"""Report the flashes of your own detector to a group.

    python report_flashes.py https://server.example INVITE-CODE "My name" athens

Replace my_detector and find_position with your own code. As they are, they make
up a flash each time you press Enter, so use this in a test group only.
"""

import uuid
from datetime import datetime, timezone

import command_line


def my_detector():
    """Yield each possible flash as soon as your program notices it."""
    while input("Enter = a made-up flash, q = end: ") != "q":
        yield {"capture_utc": datetime.now(timezone.utc),  # The first frame with the flash.
               "exposure_ms": 20, "duration_ms": 60, "frame_count": 3, "peak_sigma": 9.5}


def find_position(flash):
    """Where on the Moon it was, and the radius in km that is right in 95% of
    cases. None if you cannot tell, or if it was not a flash after all."""
    return 12.3, -8.4, 8.0


with command_line.join("Report made-up flashes to a test group.", role="compare") as station:
    station.set_status("monitoring")
    for flash in my_detector():
        # Tell the partners at once, so that they keep their frames of this moment.
        observation_id = str(uuid.uuid4())
        station.send_notice(observation_id=observation_id, capture_utc=flash["capture_utc"],
                            exposure_ms=flash["exposure_ms"], time_error_ms=50)

        position = find_position(flash)  # This can take some seconds.
        if position is None:
            station.cancel_notice(observation_id=observation_id)
            continue
        latitude, longitude, error_km = position
        answer = station.send_report(
            observation_id=observation_id, time_basis="host_arrival_estimated", time_error_ms=50,
            latitude_deg=latitude, longitude_deg=longitude, position_error_km=error_km, **flash)
        # A real program would not wait here. The report is sent in the background.
        print("Counted as event", answer.result()["event_id"])
