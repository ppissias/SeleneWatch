"""Build deterministic, lossless detector-test SER recordings from local fixtures.

The script reads the uncompressed 8-bit grayscale NELIOTA AVI directly, without
re-encoding it. It writes only new files under test_data/extended/ and refuses
to replace any existing output. Python's standard library is sufficient.
"""

from __future__ import annotations

import hashlib
import json
import struct
import sys
from datetime import datetime, timezone
from pathlib import Path
from typing import BinaryIO, Iterable


ROOT = Path(__file__).resolve().parents[1]
OUTPUT_DIR = ROOT / "test_data" / "extended"
MANIFEST_PATH = OUTPUT_DIR / "manifest.json"
SER_HEADER_SIZE = 178
TICKS_PER_SECOND = 10_000_000
SYNTHETIC_EPOCH = datetime(2000, 1, 1, tzinfo=timezone.utc)

NASA_PATH = ROOT / "test_data" / "nasa" / "nasa_msfc_lunar_impact_20130317.ser"
NELIOTA_PATH = ROOT / "test_data" / "neliota" / "FDS_moon_2.avi"

EXPECTED_HASHES = {
    "nasa": "de4388833b8cf0d9bfb2bf4b4898e5d995a45a153b2ab8789e27b664039b6761",
    "neliota": "42c777f9dead3b4139e2173d7cc4fea5dd1d5f6fbe08b9a5fb421828ef48a5aa",
}


class RecordingError(RuntimeError):
    """Raised when a source recording does not match the supported contract."""


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(8 * 1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def read_exact(stream: BinaryIO, size: int) -> bytes:
    data = stream.read(size)
    if len(data) != size:
        raise RecordingError(f"Unexpected end of file while reading {size} bytes.")
    return data


def iter_chunks(stream: BinaryIO, start: int, end: int) -> Iterable[tuple[bytes, int, int]]:
    position = start
    while position < end:
        if end - position < 8:
            raise RecordingError("Truncated RIFF chunk header.")
        stream.seek(position)
        chunk_id, size = struct.unpack("<4sI", read_exact(stream, 8))
        data_offset = position + 8
        next_position = data_offset + size + (size & 1)
        if next_position > end:
            raise RecordingError(f"RIFF chunk {chunk_id!r} exceeds its parent list.")
        yield chunk_id, data_offset, size
        position = next_position


def list_type(stream: BinaryIO, data_offset: int, size: int) -> bytes:
    if size < 4:
        raise RecordingError("Truncated RIFF LIST.")
    stream.seek(data_offset)
    return read_exact(stream, 4)


def list_chunks(stream: BinaryIO, data_offset: int, size: int) -> list[tuple[bytes, int, int]]:
    if size < 4:
        raise RecordingError("Truncated RIFF LIST.")
    return list(iter_chunks(stream, data_offset + 4, data_offset + size))


def pack_ser_text(value: str) -> bytes:
    encoded = value.encode("ascii")
    if len(encoded) > 40:
        raise RecordingError(f"SER text field is longer than 40 bytes: {value!r}")
    return encoded.ljust(40, b"\x00")


def ticks_for_utc(value: datetime) -> int:
    if value.tzinfo is None:
        raise RecordingError("Synthetic timestamp epoch must include a timezone.")
    delta = value.astimezone(timezone.utc) - datetime(1, 1, 1, tzinfo=timezone.utc)
    return (delta.days * 86_400 + delta.seconds) * TICKS_PER_SECOND + delta.microseconds * 10


class SerFrames:
    """Read an uncompressed monochrome 8-bit SER source without changing pixels."""

    def __init__(self, path: Path) -> None:
        self.path = path
        self.stream = path.open("rb")
        self.stream.seek(0, 2)
        self.file_size = self.stream.tell()
        self.stream.seek(0)
        self.header = read_exact(self.stream, SER_HEADER_SIZE)
        if self.header[:14] != b"LUCAM-RECORDER":
            raise RecordingError(f"{path} is not a SER file.")
        lu_id, color_id, little_endian, width, height, depth, count = struct.unpack_from(
            "<7I", self.header, 14
        )
        if lu_id != 0 or color_id != 0 or little_endian != 1 or depth != 8:
            raise RecordingError(f"{path} is not uncompressed monochrome 8-bit SER.")
        if width <= 0 or height <= 0 or count <= 0:
            raise RecordingError(f"{path} has invalid SER dimensions or frame count.")
        self.width = width
        self.height = height
        self.depth = depth
        self.color_id = color_id
        self.frame_count = count
        self.frame_size = width * height
        pixel_data_end = SER_HEADER_SIZE + count * self.frame_size
        trailer_size = self.file_size - pixel_data_end
        if trailer_size not in (0, count * 8):
            raise RecordingError(
                f"{path} has an unexpected trailer or data length."
            )
        self.tick_step: int | None = None
        if trailer_size:
            self.stream.seek(pixel_data_end)
            source_ticks = [
                struct.unpack("<Q", read_exact(self.stream, 8))[0] for _ in range(count)
            ]
            differences = [later - earlier for earlier, later in zip(source_ticks, source_ticks[1:])]
            if not differences or any(step <= 0 for step in differences):
                raise RecordingError(f"{path} has non-monotonic source timestamps.")
            if any(step != differences[0] for step in differences):
                raise RecordingError(f"{path} has a variable source cadence.")
            self.tick_step = differences[0]

    def frame(self, index: int) -> bytes:
        if not 0 <= index < self.frame_count:
            raise RecordingError(f"SER frame index {index} is out of range.")
        self.stream.seek(SER_HEADER_SIZE + index * self.frame_size)
        return read_exact(self.stream, self.frame_size)

    def close(self) -> None:
        self.stream.close()


class AviGrayFrames:
    """Read BI_RGB 8-bit grayscale AVI frames and normalize them to SER row order."""

    def __init__(self, path: Path) -> None:
        self.path = path
        self.stream = path.open("rb")
        self.stream.seek(0, 2)
        self.file_size = self.stream.tell()
        self.stream.seek(0)
        root_id, riff_size, form_type = struct.unpack("<4sI4s", read_exact(self.stream, 12))
        if root_id != b"RIFF" or form_type != b"AVI " or riff_size + 8 != self.file_size:
            raise RecordingError(f"{path} is not a complete AVI RIFF file.")

        top = list(iter_chunks(self.stream, 12, self.file_size))
        hdrl = next(
            (
                (offset, size)
                for chunk_id, offset, size in top
                if chunk_id == b"LIST" and list_type(self.stream, offset, size) == b"hdrl"
            ),
            None,
        )
        movi = next(
            (
                (offset, size)
                for chunk_id, offset, size in top
                if chunk_id == b"LIST" and list_type(self.stream, offset, size) == b"movi"
            ),
            None,
        )
        if hdrl is None or movi is None:
            raise RecordingError(f"{path} is missing its AVI headers or movie list.")

        avih = None
        strh = None
        strf = None
        for chunk_id, offset, size in list_chunks(self.stream, *hdrl):
            if chunk_id == b"avih":
                self.stream.seek(offset)
                avih = read_exact(self.stream, min(size, 56))
            elif chunk_id == b"LIST" and list_type(self.stream, offset, size) == b"strl":
                for stream_id, stream_offset, stream_size in list_chunks(self.stream, offset, size):
                    if stream_id == b"strh":
                        self.stream.seek(stream_offset)
                        strh = read_exact(self.stream, min(stream_size, 56))
                    elif stream_id == b"strf":
                        self.stream.seek(stream_offset)
                        strf = read_exact(self.stream, stream_size)
        if avih is None or len(avih) < 40 or strh is None or len(strh) < 56 or strf is None:
            raise RecordingError(f"{path} has incomplete AVI stream headers.")

        if strh[:4] != b"vids":
            raise RecordingError(f"{path} does not contain a video stream.")
        self.fps_scale, self.fps_rate, self.frame_count = struct.unpack_from("<III", strh, 20)
        if self.fps_scale <= 0 or self.fps_rate <= 0:
            raise RecordingError(f"{path} has invalid AVI frame cadence.")

        (
            bitmap_size,
            self.width,
            signed_height,
            planes,
            bit_count,
            compression,
            image_size,
            _x_pixels_per_meter,
            _y_pixels_per_meter,
            colors_used,
            _important_colors,
        ) = struct.unpack_from("<IiiHHIIiiII", strf)
        if bitmap_size < 40 or planes != 1 or bit_count != 8 or compression != 0:
            raise RecordingError(f"{path} is not an uncompressed 8-bit BI_RGB AVI.")
        if self.width <= 0 or signed_height == 0:
            raise RecordingError(f"{path} has invalid AVI image dimensions.")
        self.height = abs(signed_height)
        self.top_down = signed_height < 0
        self.frame_size = ((self.width * bit_count + 31) // 32) * 4 * self.height
        if image_size not in (0, self.frame_size):
            raise RecordingError(f"{path} has an unexpected AVI frame size.")
        palette_size = len(strf) - bitmap_size
        palette_count = colors_used or 256
        if palette_count != 256 or palette_size < palette_count * 4:
            raise RecordingError(f"{path} does not have a complete 8-bit grayscale palette.")
        palette = strf[bitmap_size : bitmap_size + palette_count * 4]
        for value in range(256):
            blue, green, red, reserved = palette[value * 4 : value * 4 + 4]
            if (blue, green, red, reserved) != (value, value, value, 0):
                raise RecordingError(f"{path} does not use an identity grayscale palette.")

        self.row_stride = ((self.width * bit_count + 31) // 32) * 4
        self.frame_offsets: list[int] = []
        for chunk_id, offset, size in list_chunks(self.stream, *movi):
            if chunk_id == b"00db":
                if size != self.frame_size:
                    raise RecordingError(f"{path} contains a video frame with an unexpected size.")
                self.frame_offsets.append(offset)
            elif chunk_id == b"00dc":
                raise RecordingError(f"{path} contains compressed AVI frames.")
        self.frame_count = len(self.frame_offsets)
        avih_frames = struct.unpack_from("<I", avih, 16)[0]
        stream_frames = struct.unpack_from("<I", strh, 32)[0]
        if self.frame_count == 0 or self.frame_count != avih_frames or self.frame_count != stream_frames:
            raise RecordingError(f"{path} AVI frame counts do not agree.")

    def frame(self, index: int) -> bytes:
        if not 0 <= index < self.frame_count:
            raise RecordingError(f"AVI frame index {index} is out of range.")
        self.stream.seek(self.frame_offsets[index])
        raw = read_exact(self.stream, self.frame_size)
        rows = [
            raw[row * self.row_stride : row * self.row_stride + self.width]
            for row in range(self.height)
        ]
        if not self.top_down:
            rows.reverse()
        return b"".join(rows)

    def close(self) -> None:
        self.stream.close()


def ping_pong_prefix(start: int, end: int, cycles: int) -> list[int]:
    if start < 0 or end <= start or cycles <= 0:
        raise RecordingError("Invalid ping-pong source section.")
    period = list(range(start, end + 1)) + list(range(end - 1, start, -1))
    return period * cycles + list(range(start, end + 1))


def sequence_digest(sequence: list[int]) -> str:
    digest = hashlib.sha256()
    for frame_index in sequence:
        digest.update(struct.pack("<I", frame_index))
    return digest.hexdigest()


def synthetic_timestamps(
    count: int, fps_num: int, fps_den: int, tick_step: int | None
) -> list[int]:
    epoch_ticks = ticks_for_utc(SYNTHETIC_EPOCH)
    if tick_step is not None:
        return [epoch_ticks + index * tick_step for index in range(count)]
    return [
        epoch_ticks + (index * TICKS_PER_SECOND * fps_den + fps_num // 2) // fps_num
        for index in range(count)
    ]


def make_ser_header(
    source_header: bytes | None,
    width: int,
    height: int,
    frame_count: int,
    timestamps: list[int],
    instrument: str,
) -> bytes:
    if source_header is None:
        header = bytearray(SER_HEADER_SIZE)
        header[:14] = b"LUCAM-RECORDER"
        struct.pack_into("<7I", header, 14, 0, 0, 1, width, height, 8, frame_count)
    else:
        header = bytearray(source_header)
        struct.pack_into("<I", header, 38, frame_count)
    header[42:82] = pack_ser_text("SeleneWatch TEST DATA")
    header[82:122] = pack_ser_text(instrument)
    header[162:170] = struct.pack("<Q", timestamps[0])
    header[170:178] = struct.pack("<Q", timestamps[-1])
    return bytes(header)


def verify_output(
    path: Path,
    expected_header: bytes,
    sequence: list[int],
    source_frames: dict[int, bytes],
    timestamps: list[int],
    frame_size: int,
) -> dict[str, int | str]:
    digest = hashlib.sha256()
    pixel_bytes_verified = 0
    with path.open("rb") as stream:
        header = read_exact(stream, SER_HEADER_SIZE)
        if header != expected_header:
            raise RecordingError(f"Generated SER header did not read back exactly: {path}")
        digest.update(header)
        if not header[42:82].startswith(b"SeleneWatch TEST DATA"):
            raise RecordingError(f"Generated SER is not marked TEST DATA: {path}")

        for output_index, source_index in enumerate(sequence):
            actual = read_exact(stream, frame_size)
            digest.update(actual)
            expected = source_frames[source_index]
            if actual != expected:
                mismatch = next(i for i, (left, right) in enumerate(zip(actual, expected)) if left != right)
                raise RecordingError(
                    f"Pixel mismatch in {path.name}, output frame {output_index}, "
                    f"source frame {source_index}, byte {mismatch}."
                )
            pixel_bytes_verified += frame_size

        stored_timestamps = [
            struct.unpack("<Q", read_exact(stream, 8))[0] for _ in sequence
        ]
        for tick in stored_timestamps:
            digest.update(struct.pack("<Q", tick))
        if stream.read(1):
            raise RecordingError(f"Generated SER has trailing data: {path}")
    if stored_timestamps != timestamps:
        raise RecordingError(f"Generated SER timestamps did not read back exactly: {path}")
    if any(later <= earlier for earlier, later in zip(stored_timestamps, stored_timestamps[1:])):
        raise RecordingError(f"Generated SER timestamps are not strictly increasing: {path}")
    return {
        "sha256": digest.hexdigest(),
        "frames": len(sequence),
        "pixel_bytes_verified": pixel_bytes_verified,
        "pixel_for_pixel_equal": True,
        "timestamps_monotonic": True,
    }


def write_recording(
    path: Path,
    source_header: bytes | None,
    width: int,
    height: int,
    fps_num: int,
    fps_den: int,
    tick_step: int | None,
    sequence: list[int],
    source_frames: dict[int, bytes],
    instrument: str,
) -> tuple[bytes, list[int]]:
    if any(previous == current for previous, current in zip(sequence, sequence[1:])):
        raise RecordingError(f"{path.name} repeats a frame at a ping-pong reversal.")
    timestamps = synthetic_timestamps(len(sequence), fps_num, fps_den, tick_step)
    header = make_ser_header(source_header, width, height, len(sequence), timestamps, instrument)
    frame_size = width * height
    created = False
    completed = False
    try:
        with path.open("xb") as stream:
            created = True
            stream.write(header)
            for source_index in sequence:
                frame = source_frames[source_index]
                if len(frame) != frame_size:
                    raise RecordingError(f"Source frame {source_index} has an unexpected pixel count.")
                stream.write(frame)
            for tick in timestamps:
                stream.write(struct.pack("<Q", tick))
        completed = True
    finally:
        if created and not completed:
            path.unlink(missing_ok=True)
    return header, timestamps


def main() -> int:
    if not NASA_PATH.is_file() or not NELIOTA_PATH.is_file():
        raise SystemExit("Required local NASA and NELIOTA source recordings are missing.")
    if MANIFEST_PATH.exists():
        raise SystemExit(f"Refusing to overwrite {MANIFEST_PATH}.")

    output_names = [
        "nasa_impact_background_20s.ser",
        "nasa_impact_flash_once_after_20s.ser",
        "neliota_fds_moon_2_background_20s.ser",
        "neliota_fds_moon_2_flash_once_after_20s.ser",
    ]
    output_paths = [OUTPUT_DIR / name for name in output_names]
    existing = [path for path in output_paths if path.exists()]
    if existing:
        raise SystemExit(f"Refusing to overwrite existing output: {existing[0]}")

    source_hashes = {
        "nasa": sha256_file(NASA_PATH),
        "neliota": sha256_file(NELIOTA_PATH),
    }
    for key, actual in source_hashes.items():
        if actual != EXPECTED_HASHES[key]:
            raise SystemExit(f"The {key.upper()} source recording differs from the verified fixture.")

    nasa = SerFrames(NASA_PATH)
    neliota = AviGrayFrames(NELIOTA_PATH)
    try:
        if (nasa.width, nasa.height, nasa.depth, nasa.frame_count) != (948, 602, 8, 244):
            raise RecordingError("NASA SER dimensions or frame count differ from the documented fixture.")
        if nasa.header[18:22] != struct.pack("<I", 0):
            raise RecordingError("NASA SER source is not monochrome.")
        if (neliota.width, neliota.height, neliota.frame_count, neliota.fps_scale, neliota.fps_rate) != (
            1080,
            1280,
            93,
            1,
            30,
        ):
            raise RecordingError("NELIOTA AVI dimensions or cadence differ from the documented fixture.")

        nasa_prefix = ping_pong_prefix(0, 124, 2)
        neliota_prefix = ping_pong_prefix(67, 80, 23)
        if len(nasa_prefix) != 621 or len(neliota_prefix) != 612:
            raise RecordingError("Unexpected generated learning-prefix length.")
        nasa_event_sequence = nasa_prefix + list(range(125, nasa.frame_count))
        neliota_event_sequence = neliota_prefix + list(range(81, neliota.frame_count))
        if 125 not in nasa_event_sequence or nasa_event_sequence.count(125) != 1:
            raise RecordingError("NASA event frame is not present exactly once.")
        if any(nasa_event_sequence.count(index) != 1 for index in (125, 127)):
            raise RecordingError("NASA benchmark event frames are not each present exactly once.")
        if 81 not in neliota_event_sequence or neliota_event_sequence.count(81) != 1:
            raise RecordingError("NELIOTA event frame is not present exactly once.")
        nasa_tick_step = nasa.tick_step
        if nasa_tick_step is None:
            raise RecordingError("NASA source lacks the frame timestamps needed to preserve cadence.")
        nasa_learning_seconds = len(nasa_prefix) * nasa_tick_step / TICKS_PER_SECOND
        neliota_learning_seconds = len(neliota_prefix) / 30
        if nasa_learning_seconds < 20 or neliota_learning_seconds < 20:
            raise RecordingError("An event variant has less than 20 seconds of background learning.")

        nasa_indices = set(range(244))
        neliota_indices = set(range(67, 93))
        nasa_frames = {index: nasa.frame(index) for index in sorted(nasa_indices)}
        neliota_frames = {index: neliota.frame(index) for index in sorted(neliota_indices)}
        nasa_header = nasa.header
        neliota_width, neliota_height = neliota.width, neliota.height
    finally:
        nasa.close()
        neliota.close()

    specs = [
        {
            "path": output_paths[0],
            "source": "nasa",
            "sequence": nasa_prefix,
            "source_header": nasa_header,
            "width": 948,
            "height": 602,
            "fps_num": 30,
            "fps_den": 1,
            "tick_step": nasa_tick_step,
            "instrument": "NASA MSFC SER source",
            "event_onset": None,
            "recipe": {
                "ping_pong_source_frames_inclusive": [0, 124],
                "complete_ping_pong_cycles": 2,
                "terminal_forward_pass_inclusive": [0, 124],
            },
        },
        {
            "path": output_paths[1],
            "source": "nasa",
            "sequence": nasa_event_sequence,
            "source_header": nasa_header,
            "width": 948,
            "height": 602,
            "fps_num": 30,
            "fps_den": 1,
            "tick_step": nasa_tick_step,
            "instrument": "NASA MSFC SER source",
            "event_onset": 125,
            "recipe": {
                "ping_pong_source_frames_inclusive": [0, 124],
                "complete_ping_pong_cycles": 2,
                "terminal_forward_pass_inclusive": [0, 124],
                "original_source_suffix_inclusive": [125, 243],
            },
        },
        {
            "path": output_paths[2],
            "source": "neliota",
            "sequence": neliota_prefix,
            "source_header": None,
            "width": neliota_width,
            "height": neliota_height,
            "fps_num": 30,
            "fps_den": 1,
            "tick_step": None,
            "instrument": "NELIOTA AVI grayscale",
            "event_onset": None,
            "recipe": {
                "ping_pong_source_frames_inclusive": [67, 80],
                "complete_ping_pong_cycles": 23,
                "terminal_forward_pass_inclusive": [67, 80],
                "selection_note": (
                    "The final learning pass uses the post-reacquisition section; "
                    "the documented lock loss at frame 62 is not adjacent to the flash."
                ),
            },
        },
        {
            "path": output_paths[3],
            "source": "neliota",
            "sequence": neliota_event_sequence,
            "source_header": None,
            "width": neliota_width,
            "height": neliota_height,
            "fps_num": 30,
            "fps_den": 1,
            "tick_step": None,
            "instrument": "NELIOTA AVI grayscale",
            "event_onset": 81,
            "recipe": {
                "ping_pong_source_frames_inclusive": [67, 80],
                "complete_ping_pong_cycles": 23,
                "terminal_forward_pass_inclusive": [67, 80],
                "original_source_suffix_inclusive": [81, 92],
                "selection_note": (
                    "The final learning pass uses the post-reacquisition section; "
                    "the documented lock loss at frame 62 is not adjacent to the flash."
                ),
            },
        },
    ]

    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    created_paths: list[Path] = []
    results: list[dict[str, object]] = []
    completed = False
    try:
        for spec in specs:
            source_frames = nasa_frames if spec["source"] == "nasa" else neliota_frames
            sequence = spec["sequence"]
            path = spec["path"]
            header, timestamps = write_recording(
                path,
                spec["source_header"],
                spec["width"],
                spec["height"],
                spec["fps_num"],
                spec["fps_den"],
                spec["tick_step"],
                sequence,
                source_frames,
                spec["instrument"],
            )
            created_paths.append(path)
            verification = verify_output(
                path,
                header,
                sequence,
                source_frames,
                timestamps,
                spec["width"] * spec["height"],
            )
            prefix_frames = len(nasa_prefix) if spec["source"] == "nasa" else len(neliota_prefix)
            prefix_seconds = (
                prefix_frames * nasa_tick_step / TICKS_PER_SECOND
                if spec["source"] == "nasa"
                else prefix_frames / 30
            )
            recording_seconds = (
                (len(sequence) - 1) * nasa_tick_step / TICKS_PER_SECOND
                if spec["source"] == "nasa"
                else (len(sequence) - 1) / 30
            )
            output = {
                "path": str(path.relative_to(ROOT)).replace("\\", "/"),
                "sha256": verification["sha256"],
                "container": "SER",
                "marked_test_data": True,
                "dimensions": [spec["width"], spec["height"]],
                "pixel_format": "monochrome 8-bit",
                "bayer_pattern": None,
                "frame_cadence_hz": (
                    f'{TICKS_PER_SECOND}/{spec["tick_step"]}'
                    if spec["tick_step"] is not None
                    else f'{spec["fps_num"]}/{spec["fps_den"]}'
                ),
                "frame_count": verification["frames"],
                "recording_duration_seconds": recording_seconds,
                "synthetic_timestamp_epoch_utc": SYNTHETIC_EPOCH.isoformat().replace("+00:00", "Z"),
                "timestamp_unit": "100 ns SER ticks",
                "timestamps_monotonic": verification["timestamps_monotonic"],
                "background_learning_frames_before_event": (
                    prefix_frames if spec["event_onset"] is not None else None
                ),
                "background_learning_seconds_before_event": (
                    prefix_seconds
                    if spec["event_onset"] is not None
                    else None
                ),
                "event_source_frame": spec["event_onset"],
                "event_output_frame": prefix_frames if spec["event_onset"] is not None else None,
                "source_frame_recipe": spec["recipe"],
                "source_frame_sequence_sha256": sequence_digest(sequence),
                "pixel_verification": {
                    "method": "Read back the generated SER and compare every pixel byte with its source frame.",
                    "pixel_for_pixel_equal": verification["pixel_for_pixel_equal"],
                    "frames_checked": verification["frames"],
                    "pixel_bytes_checked": verification["pixel_bytes_verified"],
                },
            }
            results.append(output)
            print(
                f"Verified {path.name}: {verification['frames']} frames, "
                f"{verification['pixel_bytes_verified']:,} pixel bytes."
            )

        post_hashes = {
            "nasa": sha256_file(NASA_PATH),
            "neliota": sha256_file(NELIOTA_PATH),
        }
        if post_hashes != source_hashes:
            raise RecordingError("A source recording changed during generation.")

        manifest = {
            "purpose": "Extended lossless TEST DATA for SeleneWatch detector development.",
            "generated_by": "tools/extend_detector_recordings.py",
            "regeneration_command": "python tools/extend_detector_recordings.py",
            "original_recordings_modified": False,
            "artificial_flashes_or_shadows_injected": False,
            "synthetic_timestamps": {
                "epoch_utc": SYNTHETIC_EPOCH.isoformat().replace("+00:00", "Z"),
                "rate": "100 ns SER ticks",
                "formula": (
                    "Use the source's exact constant SER tick step when present; otherwise "
                    "epoch_ticks + round(frame_index * 10,000,000 * fps_den / fps_num)."
                ),
                "strictly_monotonic": True,
            },
            "ping_pong_rule": (
                "Each cycle visits start..end, then end-1..start+1; the terminal forward "
                "pass starts at start. Adjacent reversal frames are never duplicated."
            ),
            "sources": {
                "nasa": {
                    "path": "test_data/nasa/nasa_msfc_lunar_impact_20130317.ser",
                    "sha256": source_hashes["nasa"],
                    "format": "SER, original has one per-frame timestamp trailer",
                    "dimensions": [948, 602],
                    "pixel_format": "monochrome 8-bit",
                    "bayer_pattern": None,
                    "frame_count": 244,
                    "cadence_hz": "10000000/333333",
                    "cadence_basis": (
                        "The source trailer has a constant 333333-tick interval (100 ns ticks); "
                        "the established detector fallback is nominal 30 fps."
                    ),
                    "documented_event_locations": {
                        "flash_onset_source_frame": 125,
                        "benchmark_candidate_frames": [125, 127],
                        "evidence": "docs/detector-baseline.md",
                    },
                },
                "neliota": {
                    "path": "test_data/neliota/FDS_moon_2.avi",
                    "sha256": source_hashes["neliota"],
                    "format": "AVI BI_RGB, uncompressed 8-bit grayscale with identity palette",
                    "dimensions": [1080, 1280],
                    "pixel_format": "monochrome 8-bit",
                    "bayer_pattern": None,
                    "frame_count": 93,
                    "cadence_hz": "30/1",
                    "documented_event_locations": {
                        "flash_source_frame": 81,
                        "alignment_lock_loss_source_frame": 62,
                        "alignment_reacquisition_source_frame": 67,
                        "evidence": "docs/detector-baseline.md",
                    },
                    "regression_case": {
                        "path": "test_data/neliota/FDS_moon_2.avi",
                        "status": "Original short recording retained untouched as a separate regression case.",
                    },
                },
            },
            "outputs": results,
            "source_hashes_unchanged_after_generation": post_hashes == source_hashes,
        }
        with MANIFEST_PATH.open("x", encoding="utf-8", newline="\n") as stream:
            created_paths.append(MANIFEST_PATH)
            json.dump(manifest, stream, indent=2)
            stream.write("\n")
        completed = True
    finally:
        if not completed:
            for created_path in reversed(created_paths):
                created_path.unlink(missing_ok=True)

    print(f"Manifest: {MANIFEST_PATH.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RecordingError, struct.error) as error:
        print(f"Recording generation failed: {error}", file=sys.stderr)
        raise SystemExit(1) from error
