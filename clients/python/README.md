# Join a SeleneWatch group watch from Python

With **Watch together**, observers in different places watch the Moon at the same time. When one of them sees a possible impact flash, the others learn it within seconds and look at the same place in their own frames. A flash that two places saw at the same moment is much more than a spot in one video.

You do not need SeleneWatch to take part. With this client your own Python program can join a group, report the flashes that it finds, and hear what the others see.

- **One file:** [selenewatch_collab.py](selenewatch_collab.py). It needs Python 3.10 or newer and nothing else. It was tested with Python 3.12 on Windows.
- **It never holds up your program.** The network runs in the background, so a camera loop or a window goes on.
- **BSD-2-Clause license,** like SeleneWatch. You may use it in your own programs, also commercial ones.

The feature is experimental, and so is this client. It has not been used in a real watch with separate telescopes yet.

## Try it on your own PC

You need `SeleneWatchServer.exe`, which is in the folder of every SeleneWatch installation. In this folder, run:

```
pip install .
cd examples
python try_it_locally.py "C:\Program Files\SeleneWatch\SeleneWatchServer.exe"
```

It starts a server, opens a group, lets two stations in, and has both of them report one made-up flash. Nothing leaves your PC. On Linux or a Mac, build the server from the `server` folder of the repository with `go build ./cmd/selenewatch-server`.

## Use it in your program

Copy `selenewatch_collab.py` into your program, or run `pip install .` in this folder.

```python
from datetime import datetime, timezone
from selenewatch_collab import request_join

# The host of the group gives you the address and an invite code.
request = request_join("https://server.example", "INVITE-CODE",
                       nickname="Athens 8 inch", site_group="athens", role="compare", aperture_mm=200)
print("Tell the host this code:", request.verification_code)
station = request.wait()          # Until the host has let you in.

with station:
    moment = datetime.now(timezone.utc)

    # Your program may have seen a flash. Say so at once.
    station.send_notice(observation_id="flash-1", capture_utc=moment, exposure_ms=20, time_error_ms=50)

    # Some seconds later you know where on the Moon it was.
    station.send_report(observation_id="flash-1", capture_utc=moment, time_basis="host_arrival_estimated",
                        exposure_ms=20, duration_ms=60, frame_count=3, time_error_ms=50,
                        latitude_deg=12.3, longitude_deg=-8.4, position_error_km=8, peak_sigma=9.5)

    # What happens in the group, until the watch ends.
    for update in station.updates():
        print(update.type, update.nickname, update.event_id, update.message)
```

**Send the notice, even if the position follows only seconds later.** The others keep their frames for about 10 seconds. The notice makes them keep the right ones, so that a small telescope can still find a faint flash. If it was not a flash after all, call `cancel_notice`.

### Choose a role

| Role | Your program | Example |
| --- | --- | --- |
| `follow` | only listens | [follow_group.py](examples/follow_group.py) |
| `compare` | also reports its own flashes | [report_flashes.py](examples/report_flashes.py) |
| `recover` | also looks for the others' flashes in its own frames | [check_frames.py](examples/check_frames.py) |

Start with `follow`, then go on to `compare`. For `recover`, your program must keep its last 10 seconds of frames and be able to measure a faint spot. The search itself is not part of this client: `check_frames.py` shows which frames to keep and when to search them.

### In a window, a camera loop or asyncio

- **A window or a camera loop:** call `station.next_update()` from a timer or once per frame. It returns `None` at once when there is nothing new.
- **asyncio:** `await asyncio.wrap_future(station.send_report(...))` and `await asyncio.to_thread(station.next_update, 1.0)`.
- **To know that a report has arrived:** every `send_...` method returns a `Future`. `result(timeout)` gives the server's answer with the `event_id`, or raises `Refused` or `Unreachable`.

## What your program must know about a flash

The server puts two reports together when their times and places agree. This is why these values matter:

- **`capture_utc`:** when the flash began, as a UTC time. Set your PC's clock from the internet, or better from GPS. Use `time_basis="host_arrival_estimated"` when you take the time as the frame reaches the computer. The server then lets two reports differ by 0.85 seconds. If both are measured better, it is only 0.1 seconds, or the sum of both `time_error_ms` if that is more.
- **`latitude_deg`, `longitude_deg`:** the place on the Moon, not in the sky. North and east are positive, and east is the side of Mare Crisium.
- **`position_error_km`:** the radius that holds the true place in 95 of 100 cases. Do not be too optimistic, or one flash becomes two events.

The client refuses values that cannot be right, such as a time without a time zone, and names the field.

## What the client does for you

- It stays connected, and connects again after a failure. What the others sent meanwhile arrives then.
- It keeps reports and checks until the server has them. A repeated one counts once. They are kept in memory only, so they are lost if your program ends.
- It does not send a notice that is older than 9 seconds, because it cannot help anyone any more.
- `should_check` and `own_flash_open` tell a `recover` station when to leave a check out or wait with it, as the protocol asks.

## Please keep in mind

- **Send made-up flashes to test groups only.** Others may spend their night on them.
- **A `supporting_signal` confirms a flash.** Send it only after the four tests that [the protocol](../../docs/collab-protocol-v1.md) asks for under "Sub-Threshold False-Positive Guard". `inconclusive` is a good answer too.
- **`station.token` is a key.** Anyone who has it can report in your name. With it, `Station(url, token, station_id, role=...)` takes the same place again after your program restarts.
- **Use `https://` or a VPN over the internet.** With plain `http://` everything can be read on the way, including the key.
- **Give a rough place as `site_group`,** such as a city, never your coordinates. Two telescopes at one place use the same one, because they cannot confirm each other.

## Tests

```
set SELENEWATCH_SERVER_EXE=C:\Program Files\SeleneWatch\SeleneWatchServer.exe
python -m unittest discover -s tests
```

They use the real server and the project's [shared examples](../../server/testdata/vectors/v1_conformance.json) of reports that belong together. `tests/simulated_watch.py` plays a whole watch with SeleneWatch itself; it needs a [build of SeleneWatch](../../DEVELOPER.md#the-group-watch-scenario).

In another language, start from [the protocol](../../docs/collab-protocol-v1.md) and [openapi.yaml](../../server/openapi.yaml).
