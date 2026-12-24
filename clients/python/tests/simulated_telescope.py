"""A small simulated telescope for the example check_frames.py.

It takes 25 pictures a second, with noise and the planned flashes that it can
see, and searches them when a partner reports a flash. To be fast enough without
other packages, it draws only the surroundings of the planned places.
"""

import math
import random
import time
from datetime import datetime, timezone
from operator import mul

from check_frames import HALF_WINDOW, Frame, KeptFlash

FPS = 25
NOISE = 1.5
PIXELS_PER_DEGREE = 4
KM_PER_PIXEL = 30.32 / PIXELS_PER_DEGREE  # In the middle of the Moon's disk.
SIZE = 25                                 # Width and height of each drawn piece, in pixels.
SPOT = 4                                  # A flash is drawn and measured this far from its centre.
LIMIT_SIGMA = 5.0


def spot_rows() -> list:
    """The picture of a point of light, 3 pixels wide at half its height."""
    around = range(-SPOT, SPOT + 1)
    return [[math.exp(-0.5 * (x * x + y * y) / (3 / 2.3548) ** 2) for x in around] for y in around]


class SimulatedTelescope:
    def __init__(self, aperture_mm: int) -> None:
        self.aperture_mm = aperture_mm
        self._plan: list = []
        self._spot = spot_rows()
        self._spot_norm = math.sqrt(sum(value * value for row in self._spot for value in row))
        self._random = random.Random(5)
        self._noise = [self._random.gauss(0, NOISE) for _ in range(100_000)]

    def set_plan(self, flashes: list) -> None:
        """The planned flashes, as SeleneWatchScenario gets them. Strength 0 is a place without a flash."""
        self._plan = flashes

    def camera(self):
        """Yield the pictures: for each planned flash the rows of pixels around its place."""
        due = time.time()
        while True:
            pixels = {flash["id"]: self._draw(flash, due) for flash in self._plan}
            taken = datetime.fromtimestamp(due, timezone.utc)
            due += 1 / FPS
            time.sleep(max(0.0, due - time.time()))
            yield Frame(taken, pixels)

    def _draw(self, flash: dict, now: float) -> list:
        start = self._random.randrange(len(self._noise) - SIZE * SIZE)
        rows = [self._noise[start + y * SIZE:start + (y + 1) * SIZE] for y in range(SIZE)]
        if 0 <= now - flash["utc_ms"] / 1000 < flash["frames"] / FPS:
            # The light grows with the square of the aperture. The plan is for 200 mm.
            height = flash["strength"] * (self.aperture_mm / 200) ** 2 * NOISE
            first = SIZE // 2 - SPOT
            for y, spot in enumerate(self._spot):
                for x, value in enumerate(spot):
                    rows[first + y][first + x] += height * value
        return rows

    def search(self, flash: KeptFlash) -> dict:
        """What the kept pictures show at the reported place.

        Three of the four tests of the protocol: the shape of a point of light, a
        limit for the number of places tried, and the quiet pictures before and
        after. The fourth, that a flash moves with the Moon and a bad pixel does
        not, has no meaning here, because this picture does not move.
        """
        report = flash.report.message
        for planned in self._plan:
            right = round((report["longitude_deg"] - planned["lon_deg"]) * PIXELS_PER_DEGREE)
            down = round((planned["lat_deg"] - report["latitude_deg"]) * PIXELS_PER_DEGREE)
            if max(abs(right), abs(down)) <= 3:
                break
        else:
            return {"result": "unable_to_check", "reason": "outside_fov"}

        frames = [frame for frame in flash.frames if planned["id"] in frame.pixels]
        inside = [abs(frame.utc - flash.capture_utc) <= HALF_WINDOW for frame in frames]
        if sum(inside) < 1.8 * HALF_WINDOW.total_seconds() * FPS:
            return {"result": "unable_to_check", "reason": "frames_expired_before_report"}

        radius_km = report["position_error_km"] + 10
        steps = range(-4, 5)
        places = [(right + x, down + y) for x in steps for y in steps if math.hypot(x, y) * KM_PER_PIXEL <= radius_km]
        scores = [[self._score(frame.pixels[planned["id"]], *place) for place in places] for frame in frames]

        # Three pictures in a row together, as long as a flash of the plan.
        best, quiet = (-math.inf, None, None), -math.inf
        for n in range(1, len(frames) - 1):
            together = [sum(three) / math.sqrt(3) for three in zip(*scores[n - 1:n + 2])]
            if inside[n]:
                best = max(best, (max(together), frames[n].utc, places[together.index(max(together))]))
            elif not any(inside[n - 1:n + 2]):
                quiet = max(quiet, *together)
        peak, peak_utc, (x, y) = best

        used = [frame for frame, is_inside in zip(frames, inside) if is_inside]
        answer = {
            "result": "checked_negative", "checked_start_utc": used[0].utc, "checked_end_utc": used[-1].utc,
            "valid_frames": len(used), "dropped_frames_in_window": 0, "exposure_ms": 1000 // FPS,
            "search_radius_km": radius_km, "trials_tested": len(used) * len(places), "peak_sigma": round(peak, 1),
            "limit_sigma": LIMIT_SIGMA, "control_max_sigma": round(quiet, 1), "aperture_mm": self.aperture_mm}
        if peak >= LIMIT_SIGMA:
            answer["result"] = "supporting_signal" if peak >= 1.3 * quiet else "inconclusive"
            answer["peak_utc"] = peak_utc
            answer["offset_km"] = round(math.hypot(x - right, y - down) * KM_PER_PIXEL, 1)
        return answer

    def _score(self, rows: list, x: int, y: int) -> float:
        """How much this looks like a point of light at this place, in multiples of the noise."""
        left, top = SIZE // 2 + x - SPOT, SIZE // 2 + y - SPOT
        light = sum(sum(map(mul, spot, rows[top + n][left:left + 2 * SPOT + 1])) for n, spot in enumerate(self._spot))
        return light / (NOISE * self._spot_norm)
