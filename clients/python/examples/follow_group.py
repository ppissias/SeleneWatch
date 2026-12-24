"""Show what happens in a group. This station only listens.

    python follow_group.py https://server.example INVITE-CODE "My name" athens
"""

import command_line

with command_line.join("Show what happens in a group watch.", role="follow") as station:
    for update in station.updates():
        message, who = update.message, update.nickname
        if update.type == "notice":
            print(f"{who} may have seen a flash at {message['capture_utc']}")
        elif update.type == "report":
            print(f"{who} reported event {update.event_id} at {message['capture_utc']}: "
                  f"{message['latitude_deg']:.1f}, {message['longitude_deg']:.1f} "
                  f"± {message['position_error_km']:.0f} km, {message['peak_sigma']:.1f} sigma")
        elif update.type == "check":
            print(f"{who} looked for event {update.event_id} in its own frames: {message['result']}")
        elif update.type == "connection":
            print("Connection:", message["state"])
