"""Prepare SeleneWatch's local replay from the Flash170201 SER in Additional file 4.

Source: Masahisa Yanagisawa and Fumihiro Kakinuma, Earth, Planets and Space
74, 62 (2022), https://doi.org/10.1186/s40623-022-01575-9.
Only the separate, marked test replay has a repeated prefix and adjusted header.
"""

from fractions import Fraction
from hashlib import sha256
from pathlib import Path
import struct


def main():
    fixtures = Path(__file__).resolve().parents[1] / "test_data"
    original = fixtures / "Flash170201.ser"
    replay = fixtures / "Flash170201_replay_20s.ser"
    if not original.is_file():
        raise SystemExit(f"Place the original Springer supplement file at {original} first.")
    source = original.read_bytes()
    if sha256(source).hexdigest() != "230e29e231edcb1311731cc42ae611ecba8d9ee4d2c20d10aeb14e218e9fb442":
        raise SystemExit(f"{original} differs from the original SER in the Springer supplement.")
    if replay.exists():
        if sha256(replay.read_bytes()).hexdigest() != "3c15977e94b1b6579009d20d80c3a9d69f14ff9141f9398937b019e2dfa0870e":
            raise SystemExit(f"{replay} already exists with different contents.")
        print(f"Verified {replay}")
        return

    header = bytearray(source[:178])
    frames = source[178:]
    first_pass = frames[:40 * 200 * 200 * 2]
    copies = 24
    prepended_frames = copies * 40
    struct.pack_into("<I", header, 38, prepended_frames + 100)
    header[42:82] = b"SeleneWatch TEST DATA; replay prefix".ljust(40, b"\x00")
    # The source has no time trailer. Keep its nominal timing at 49.26 fps
    # for the original frames by shifting the replay's header start times.
    ticks = round(prepended_frames * 10_000_000 / Fraction("49.26"))
    for offset in (162, 170):
        start, = struct.unpack_from("<Q", header, offset)
        struct.pack_into("<Q", header, offset, start - ticks)

    output = replay.open("xb")
    try:
        with output:
            output.write(header)
            for _ in range(copies):
                output.write(first_pass)
            output.write(frames)
    except BaseException:
        replay.unlink()
        raise
    print(f"Prepared {replay}")


if __name__ == "__main__":
    main()
