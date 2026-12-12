# Detector baseline, 12 December 2026

Windows x64 Release, detector at `94e5636`. These measurements use the manual probes. The live detector, defaults, evidence writer and input files are unchanged.

**First priority for the next comparison** is the flash at frame 81 of `FDS_moon_2.avi`. With alignment on, the detector searched only frame 61 of 93. Lock loss at 62 and reacquisition at 67 each restarted learning. The detector missed the flash during warm-up. With alignment off it searched 32 frames and triggered at 81. With alignment on and warm-up disabled for diagnosis it searched 90 and triggered at 81. Both detections were within two pixels per axis of (163, 946).

The [stabilizer](../src/session/frame_stabilizer.cpp#L478) requests both resets. [Session](../src/session/session.cpp#L1340) applies them and the [detector](../src/detection/flash_detector.cpp#L317) clears its learned time. Compare a carefully validated transition back to a usable reference with the current restart. Keep the protection against firing on newly exposed terrain. This result gives no basis for globally disabling warm-up.

## Flashes

Each row compares alignment off and on with identical input, locations and thresholds. K = 6, minimum eight pixels, two-second reference, normal warm-up. The Earthshine run uses the 30% ceiling. The two other runs use the full field. Each of eight windows has one or two frames and a Gaussian width at half maximum of 2, 3 or 4 pixels. Each amplitude is a separate trial at that location. Trials at one site share the same background.

| Recording | Searched frames and time in both runs | Recovered off → on | Control candidates off → on | Control trigger frames off → on | p95 ms off → on |
|---|---|---|---|---|---|
| Earthshine, stretched 16-bit replay | 39/100, 1.30 s | 16 → 20 of 40 | 0 → 0 | 0 → 0 | 1.03 → 1.67 |
| Drifting sunlit Moon, 8-bit stress case | 462/500, 25.20 s | 21 → 29 of 48 | 15 → 4 | 9 → 4 | 5.43 → 8.48 |
| NASA impact recording, 8-bit | 182/244, 6.07 s | 16 → 14 of 48 | 7 → 5 | 2 → 2 | 2.13 → 3.51 |

All three stayed locked throughout the aligned run. No gaps in source indices, limited searches, ceiling exclusions at the injection sites, control coincidences or clipped centre additions occurred in these sweeps. The NASA control peaks cluster around the impact at frames 125 and 127. Its two lost injections were three pixels wide at frame 114 (+20 ADU) and 178 (+30 ADU). Alignment gains depend on the scene.

| Increasing peak addition in native camera counts (ADU) | Recovered at each level, out of eight, off | On |
|---|---|---|
| Earthshine 4000, 8000, 12000, 16000, 24000 | 0, 1, 3, 6, 6 | 0, 2, 6, 6, 6 |
| Drifting Moon 15, 25, 40, 60, 90, 120 | 0, 0, 2, 6, 6, 7 | 0, 1, 6, 6, 8, 8 |
| NASA 5, 10, 15, 20, 30, 45 | 0, 0, 1, 3, 5, 7 | 0, 0, 1, 2, 4, 7 |

With alignment on, the narrowest spots accounted for 0/10 recoveries on Earthshine, 4/12 on the drifting Moon and 1/12 on NASA. Sites and widths are confounded. Reducing the minimum to three pixels gave 29/40 and zero control candidates on Earthshine, and 39/48 with **nine** control candidates on the drifting Moon. Keep the eight-pixel default for comparison. Evaluate compact flash scoring against both the narrow misses and the increased clutter at three pixels.

**Reference events.** At K = 8 the NASA recording produced four new patches on one frame, 125, in both modes. On the [padded Flash170201 replay](../DEVELOPER.md#flash170201-replay-regression) at K = 5, both modes triggered at frames 1010 and 1011. The aligned run spent all 1060 frames in fallback. Repeated lead-in frames add no independent observing time. The NELIOTA comparison above uses K = 8.

**Interpretation.** Candidates are new detector patches. Several may come from one physical event. These short controls include real signals and unclassified triggers. They cannot establish a false-positive rate per observing hour. Use longer independently reviewed recordings at matched coverage before accepting a sensitivity improvement. Check known events and compare repeated timing runs at the target camera cadence.

## How to repeat the flash runs

Use a fresh output name under an existing scratch directory. From the repository root with the Release probe on PATH, run for example

```powershell
SeleneWatchProbe flash-bench test_data/Moon_171311.ser out/moon-on.json tools/flash_bench/moon-drift.json
```

| [Plan](../tools/flash_bench/) | Input under `test_data/` | SHA-256 prefix |
|---|---|---|
| earthshine.json | earthshine_crescent_glare.ser | d7535e8af571 |
| moon-drift.json | Moon_171311.ser | ad1b6a96d5d2 |
| impact-background.json, nasa.json | nasa/nasa_msfc_lunar_impact_20130317.ser | de4388833b8c |
| nasa.json | neliota/FDS_moon_2.avi | 42c777f9dead |
| flash170201.json, coincidence.json | Flash170201_replay_20s.ser | 3c15977e94b1 |

- Copy the plan and set `stabilize` to false for the off runs. For the other comparisons change only `minPixels` to 3 or only `warmup` to false. Empty windows give a control replay. The SHA-256 covers the input file. Keep any timing sidecars with it.
- `atFrame` is a zero-based recording position. Use ordered, non-overlapping windows and camera pixel coordinates. `fallbackFps` supplies missing cadence. Each trial copies the detector and automatic stabilizer state just before its window, then injects into a private copy before registration. A two-frame spot stays at the same camera coordinates. No guide lock, mask, auto-tune, clip writing or frame drops from live load are simulated.
- A recovery requires a new rise starting during the window, with a peak on a brightened pixel within one FWHM of the centre (minimum radius one pixel). Each trial scores at most once. A nearby rise in the uninterrupted original replay excludes the trial. The coincidence plan excluded both additions at the existing peak at 1010 and gave no credit to either faint addition elsewhere at 1011 despite the real trigger.
- The report includes the plan, input hash, software version, first 1000 peaks and reset positions, and trial diagnostics. Review learning, clipping, ceiling and limited-search flags. Only coincidences leave the denominator. Searched time sums the preceding interval divided by the source index step on ready, unrestricted frames. It estimates coverage and cannot measure exposure duty cycle. Percentiles cover all original frames including warm-up, alignment, analysis and reference update. They exclude reading, hashing, checkpoint copies and trial work.

## Shadows

```powershell
SeleneWatchProbe stabilize-bench recording test_data/Moon_171311.ser out/shadow-control.json --watch shadows
SeleneWatchProbe stabilize-bench recording test_data/Moon_171311.ser out/shadow-injected.json --watch shadows --inject-shadow
```

At K = 12 the unmodified recording had zero triggers in all three modes. Off, integer and subpixel recovered 5, 3 and 8 of 11 silhouettes respectively. Control detector p95 was 7.78 ms off and 10.11 ms subpixel, with estimator p95 of 0.83 ms measured separately. This [historical benchmark](stabilized-detection-benchmark.md) uses its own estimator and paints after registration. Revised scoring checks the direction of change at the new peak and counts each injection once. Unlike the paired flash probe it has no same-site control veto. Repeat with production registration and real transits before changing Shadows.

## Fast and Slow Sky

A 60-second synthetic Mono8 field, 320 × 240, with horizontal drift of 0.8 pixels/s, rotation, wobble and three trails. The same noise generator without stars or trails yielded zero candidates and no lock in both watches. No compact searches hit the limit.

| Watch | Frames searched off → on | Trails off → on | Other candidates from 5 s off → on | Locked | Mean detector ms off → on | Mean tracker ms |
|---|---|---|---|---|---|---|
| Fast, 10 fps | 580 → 577 | 3 → 3 | 1 → 0 | 598/601 | 0.34 → 0.46 | 0.13 |
| Slow, 1 fps | 50 → 47 | 3 → 3 | 17 → 0 | 58/61 | 0.36 → 0.41 | 0.74 |

The probe scores only a rise whose peak lies on the current three-pixel-wide trail segment. Trail start times are 10, 25, 40 seconds for Fast and 20, 35, 50 for Slow to allow learning. These simple spots and trails omit exposure blur and real sky backgrounds. Field validation remains open.

Generate the marked noise recordings in an existing `out/` directory with Python 3.9+ using the standard library.

```python
from pathlib import Path
import random
import struct

width, height = 320, 240
epoch = 630822816000000000
for watch, step in [('fast', 1_000_000), ('slow', 10_000_000)]:
    frames = 600_000_000 // step + 1
    rng = random.Random(54)
    with Path(f'out/sky-{watch}-test.ser').open('xb') as f:
        f.write(struct.pack('<14s7I40s40s40sQQ', b'LUCAM-RECORDER', 0, 0, 0,
                            width, height, 8, frames, b'SeleneWatch TEST DATA;undated',
                            b'Synthetic noise', b'', epoch, epoch))
        levels = bytes(12 + (i & 3) + ((i >> 2) & 3) for i in range(256))
        for _ in range(frames):
            f.write(rng.randbytes(width * height).translate(levels))
        for i in range(frames):
            f.write(struct.pack('<Q', epoch + i * step))
```

```powershell
SeleneWatchProbe star-drift out/sky-fast-test.ser out/fast.json 0.8
SeleneWatchProbe star-drift out/sky-slow-test.ser out/slow.json 0.8 --slow
```

Omit the speed for noise alone and supply fresh output paths.
