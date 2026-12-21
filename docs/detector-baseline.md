# Detector baseline, 12 December 2026

Windows x64 Release, detector at `94e5636`. These measurements use the manual probes. The live detector, defaults, evidence writer and input files are unchanged.

The [Phase 2 results](#phase-2-comparison-12-december-2026) below resolve the first alignment issue. The [Feature-76 follow-up](../implemented%20features.md#feature-76--detector-follow-up) records the detector experiments and their limitations.

**First priority at baseline** is the flash at frame 81 of `FDS_moon_2.avi`. With alignment on, the detector searched only frame 61 of 93. Lock loss at 62 and reacquisition at 67 each restarted learning. The detector missed the flash during warm-up. With alignment off it searched 32 frames and triggered at 81. With alignment on and warm-up disabled for diagnosis it searched 90 and triggered at 81. Both detections were within two pixels per axis of (163, 946).

The [stabilizer](../src/session/frame_stabilizer.cpp#L478) requests both resets. [Session](../src/session/session.cpp#L1340) applies them and the [detector](../src/detection/flash_detector.cpp#L317) clears its learned time. Compare a carefully validated transition back to a usable reference with the current restart. Keep the protection against firing on newly exposed terrain. This result gives no basis for globally disabling warm-up.

## Flashes

The [offline matched-filter comparison](matched-flashes.md) repeats these injection plans and checks an additional recording with intermediate spot widths.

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
| moon-20261213.json | moon-20261213/20261213-162403-924.ser, 171211-010, 170418-097 | 8a6fa49cef0e, f4b073cd8d68, e8c02eab8012 |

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

## Phase 2 comparison, 12 December 2026

### Did we regain the missed flash?

Yes. In the original 93-frame `FDS_moon_2.avi`, automatic stabilization now tries a second, non-overlapping patch from the same reference frame if the primary match fails. The alternative must pass the same quality and displacement limits. With normal warm-up at K = 8 the detector searched 32 frames, up from one, with zero resets instead of two. The production CLI and the probe each reported **one candidate at frame 81**, peak (161, 945). The clip spent 85 frames locked and eight in grace. A genuine loss of both matches can still restart learning.

```powershell
SeleneWatchCli scan test_data/neliota/FDS_moon_2.avi --watch flashes --stabilize --k 8 --ignore-above 0 --scan-only --output out/short-comparison
```

All 136 original aligned injection outcomes at K = 6 were unchanged, including the individual misses. The original control peaks also matched in frame and position. Earthshine, the drifting Moon and the NASA background recovered 20/40, 29/48 and 14/48 respectively. The NASA K = 8 reference triggered at 125 and Flash170201 at 1010 and 1011. Fast and Slow Sky each recovered all three synthetic trails in both modes. With compensation off they had one and 17 other candidates respectively, and with compensation on both had zero.

### Extended fixtures

The [manifest](../test_data/extended/manifest.json) covers four files. The SHA-256 digests, TEST DATA headers, dimensions, increasing timestamps and all 2,597 decoded pixel planes were checked against the originals and the frame recipes. The two background files use 125 distinct NASA frames and only 14 distinct NELIOTA frames. The original NELIOTA interruption lies outside the repeated segment. Use the short file to check tracking continuity.

Run `flash-bench` with `nasa.json` on all four extended SERs, then use `nasa-extended.json` and `neliota-extended.json` on their respective background files. All these plans use K = 8, minimum eight pixels, a two-second reference, normal warm-up, no brightness ceiling and automatic stabilization. Positions below are zero-based. Times are the 95th percentile of alignment, analysis and learning across the entire replay, in milliseconds per frame on one Windows Release workstation.

| Extended recording | Searched | Control peaks before and after | p95 before → after |
|---|---|---|---|
| NASA background | 559/621 | None | 3.80 → 3.73 |
| NASA with flash | 678/740 | One at 621 | 3.92 → 3.80 |
| NELIOTA background | 551/612 | None | 12.16 → 11.82 |
| NELIOTA with flash | 563/624 | One at 612 | 8.53 → 9.22 |

The original short NELIOTA p95 increased from 4.44 to 10.98 ms because 31 additional frames underwent a search. On the drifting Moon it changed from 8.48 to 8.53 ms. These are single runs. Live acquisition, evidence writing and dropped frames under load need separate measurements.

| Extended background | +10 ADU | +20 | +30 | +45 | +65 | +90 | Total |
|---|---|---|---|---|---|---|---|
| NASA | 0/8 | 0/8 | 2/8 | 6/8 | 8/8 | 8/8 | 24/48 |
| NELIOTA | 0/8 | 6/8 | 6/8 | 6/8 | 8/8 | 8/8 | 34/48 |

These are new reference measurements for the next experiment. All 96 trials ran on ready frames, without clipping at the centre, control coincidences or a limited search. The repeated frames add no independent evidence about false positives per hour.

### Shadows and sensitivity to the noise estimate

The production CLI scanned all 1,219 frames of `test_data/iss/iss_lunar_transit_1080p.ser` with `--watch shadows --scan-only --stabilize`. Compared with the packaged v2026.12-02 CLI, every candidate matched by frame and peak coordinates at both K values. At K = 12 both builds reported the 12 crossing frames, 583 through 594, with no others. At K = 8 both also reported five earlier candidates. The same packaged CLI missed frame 81 of the short NELIOTA recording using the flash command above.

On the drifting Moon at the default K = 12, the historical recording probe still recovered 5/11 off and 8/11 subpixel, with no control triggers in either mode. Across the K sweep, three recovery counts changed. At K = 6 without alignment, recovery improved from 9/11 to 11/11. At K = 8 with subpixel alignment it fell from 11/11 to 10/11, missing the faint silhouette at frame 60. At K = 12 in the probe's integer mode it fell from 3/11 to 2/11. Control trigger counts stayed the same across the sweep. The [paired shadow comparison](shadow-motion.md) revisits frame 60 and tests a supplementary motion rule. This result does not establish a general sensitivity gain.

### Coverage and reporting checks

- In a synthetic 320 × 240 CLI replay, a 7,200-pixel disturbance with a 16-pixel extension touched a tile boundary. A separate 4 × 4 flash at (192, 192) was the only candidate. The scanner reported one limited frame and flagged that candidate. A connected fragment did not become a second detection.
- In a second CLI replay with 40 separated 5 × 5 dark patches and lunar filtering on, the scanner retained all 40 and marked eight as unchecked. The direct detector tests verify the 32-fit limit with filtering both on and off. The saved test clip matched all 68 input pixel planes and all relative timestamp intervals. The undated test input and saved test clip use different time origins.
- Regression cases cover a camera-fixed hot or cold defect under fractional drift, camera-to-reference noise mapping, Bayer phases, and large rises and falls continuing from Preview into Monitoring. The short NELIOTA regression runs when the local AVI is available.
