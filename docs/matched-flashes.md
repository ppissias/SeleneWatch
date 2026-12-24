# Lunar flash fits, 12 December 2026

[Feature-76](#feature-76-integrated-test) adds an experimental option for live monitoring and playback. It is off by default. The initial comparison below used a read-only probe.

**Offline results.** At a score of 20 the offline comparison recovered 149 of 304 injected spots, up from 121, with zero extra peaks in the controls tested. The largest gain was for spots two pixels wide, from 13 to 32 out of 58. The separate long NELIOTA recording gained only two recoveries, both at the highest amplitude. We still need independent observing nights to measure false alarms.

The [Feature-76 follow-up](../implemented%20features.md#feature-76--detector-follow-up) records the proposed independent validation and further detector experiments.

## Reproduce the comparison

Use the Windows x64 Release probe from the repository root with a fresh report name. The underlying detection and alignment code is from `7c0863a`.

```powershell
SeleneWatchProbe flash-bench test_data/Moon_171311.ser out/drift20.json tools/flash_bench/moon-drift.json --matched 20
SeleneWatchProbe flash-bench test_data/neliota/FDS_moon_1.avi out/long20.json tools/flash_bench/neliota-long.json --matched 20
```

Omit `--matched` for the [original benchmark](detector-baseline.md). Supply a positive finite score to add the comparison. The input, its timing and the observer's settings stay untouched. Each injection uses a private copy of the control state, before alignment. The control runs continuously without injections.

- `matched` compares both methods on the same trials. Exclude a trial if either method finds a nearby peak in the control during the window. Count a recovery once, requiring a peak on a pixel the injection brightened within one injected FWHM of the centre (at least one pixel). The ordinary `recovered` field retains its original exclusion rule.
- `testFlashes` gives the first matching fit, the control coincidence flag, additional recovery and per-frame budget flags. The fit never suppresses a conventional candidate, protects the reference, writes a clip or changes a future frame's history.
- `control.matched` gives the strongest eligible score, number of fits evaluated, frames over budget, extra peaks and the first 1,000 peak locations. Peaks are counted per frame. An extra peak can be part of a known flash or an unresolved feature. There is no event grouping or physical classification here.

## What gets fitted

The [fit](../src/detection/flash_match.cpp) runs between analysis and reference update for one-frame Flashes. It reads Mono8, Mono16 or the detector's mean RGB intensity. Bayer data are unsupported. It skips learning and limited searches. It keeps at most the strongest 128 unprotected samples over the usual K threshold per frame, then checks local maxima. A 9 × 9 window must have fewer above-K pixels than the ordinary area minimum. Border, mask, protection, brightness ceiling and insufficient reference history can exclude a fit.

Interpolate the learned reference onto native camera pixels. This avoids counting a hot pixel spread by alignment as several measurements. Weight by inverse pixel noise and project a constant, two slopes and two reference gradients out of the residual and each Gaussian template. Compare 2, 3 and 4 pixel full widths at half maximum (FWHM). A candidate needs a central residual of at least 3 noise units and four or more samples at 2.5 in the central 3 × 3, with support along both axes. [Changed on 24 December 2026](#the-shape-test-with-the-spot-in-the-fit).

A positive spot must explain at least 60% of the remaining energy and improve the fit more than a single-pixel impulse. The score divides the normalized template response by the larger of one and the residual RMS estimated with 75 degrees of freedom. Overlapping fits within the larger FWHM keep the strongest. The score is empirical. It has no calibrated false-alarm probability. A flash entirely below K still has no seed. The [below-K experiment](faint-flashes.md) tested a separate search for these spots.

## Injection results

The plans below use automatic stabilization, warm-up, an eight-pixel minimum and a two-second reference. Baseline is the ordinary detector. Other columns count the union of baseline and qualifying fits. All 304 trials were paired and ready, without centre clipping, ceiling exclusions, limited searches or fit budget overruns.

| [Plan](../tools/flash_bench/) | K | Trials | Baseline | Score ≥14 | Score ≥20 |
|---|---:|---:|---:|---:|---:|
| earthshine | 6 | 40 | 20 | 25 | 23 |
| moon-drift | 6 | 48 | 29 | 33 | 31 |
| impact-background | 6 | 48 | 14 | 22 | 18 |
| nasa-extended | 8 | 48 | 24 | 36 | 31 |
| neliota-extended | 8 | 48 | 34 | 44 | 44 |
| neliota-long | 8 | 72 | 0 | 10 | 2 |
| **Total** | | **304** | **121** | **170** | **149** |

The first five plans use the [baseline recordings](detector-baseline.md). The last uses `test_data/neliota/FDS_moon_1.avi` (SHA-256 prefix `74c5f74e98ea`). Its 12 sites use widths from 1.8 to 4.5 pixels between or outside the templates. The score of 14 was chosen before this separate replay. The stricter score of 20 was chosen after seeing control peaks, so these results are exploratory.

At 20, single-frame recovery rose from 60 to 73 of 152 and two-frame recovery from 61 to 76 of 152. The two extended backgrounds supplied 17 of the 28 additional recoveries. They reuse frames. Four new recoveries at +10 ADU on the extended NELIOTA background contrast with zero at +10 through +65 ADU on the long AVI. Recovery depends on the background. Sites, amplitudes and widths share data, and the injected centres are on integer pixels.

## Control checks and cost

No injection plan added a peak to its control at either score. Eight further replays used the empty-window `nasa.json` plan at K = 8, except for `flash170201.json` at K = 5. The two extended positives are the corresponding `*_flash_once_after_20s.ser` files. Counts are per replay, including the same NASA source at a second K.

| Control | Searched frames | Ordinary candidates | Extra at 14 | Extra at 20 |
|---|---:|---:|---:|---:|
| copernicus.ser | 146 | 241 | 19 | 0 |
| Moon_203806.avi | 262 | 0 | 0 | 0 |
| Moon_221449.avi | 34 | 0 | 1 | 0 |
| NASA impact | 182 | 4 | 0 | 0 |
| FDS_moon_2.avi | 32 | 1 | 1 | 0 |
| Flash170201_replay_20s.ser | 960 | 2 | 0 | 0 |
| Extended NASA positive | 678 | 1 | 1 | 0 |
| Extended NELIOTA positive | 563 | 1 | 0 | 0 |

All 19 extra Copernicus peaks used the widest template. The strongest scored 18.31. On the short NELIOTA clip the extra peak at 85 was close to the ordinary event at 81. Ordinary detections remained at 125 on NASA and at 621 and 612 on the two extended positives. The coincidence plan excluded both trials at the known Flash170201 peak. A separate pair at (876, 739) in frame 57 of Moon_221449 was excluded at score 14 by the fit alone.

After choosing 20, a separate check used the same empty K = 8 plan on ten RGB lunar AVIs from one session. Of 2,616 frames, 304 were learning and one had limited search. The other 2,311 covered 154.07 seconds. One short clip never finished learning. There were 407 ordinary candidates, 2,200 evaluated fits and zero extra peaks. The highest score was 13.53. The existing candidates remain unclassified.

At 20, the largest per-recording p95 fit time in these runs was 0.34 ms on Copernicus. Its combined p95 was 70.8 ms. The supplemental seed limit was reached on 13 Copernicus frames, one NASA frame at K = 6 and 19 RGB frames. Timing covers all control frames including learning, with other tests running concurrently. This gives no live throughput guarantee.

Before changing capture, freeze the rule and test on longer, independent nights with labelled events and artifacts. Measure grouped false events per searched hour, skipped fits, subpixel and non-Gaussian signals, frame drops under load and how protecting new events changes later decisions.

## Feature-76 integrated test

The experimental switch is available in **Flashes**, off by default. For the live decision path use `--enhanced` in the benchmark. The earlier `--matched` option still runs the comparison above and leaves admission untouched. Neither benchmark writes event clips.

```powershell
SeleneWatchProbe flash-bench test_data/Moon_171311.ser out/standard.json tools/flash_bench/moon-drift.json
SeleneWatchProbe flash-bench test_data/Moon_171311.ser out/enhanced.json tools/flash_bench/moon-drift.json --enhanced 20
```

The integrated version fits before connected patches are admitted. It uses a fixed heap of 128 above-K pixel indices, including pixels in ordinary passing patches, and tests local maxima only. A fit at the peak of an actual connected component can substitute for the minimum area. The component still has to meet the maximum area and box ratio. This replaces the offline proxy that counts above-K pixels in a square. If the ordinary search is limited, only that search runs. Raw Bayer frames also retain ordinary detection alone.

One shared patch tracker confirms each event and holds its reference during the event. In two-frame mode consecutive observations can pass by different methods. A small enhanced flash that grows into a standard patch stays one firing event. The method records the trigger frame. A qualifying fit also records the fitted width and score, separately from the peak sigma. The earlier hold can change later measurements, so compare complete replays as well as single frames. The standard test still runs on every searchable frame.

### Verify admission and evidence

Use an isolated settings name and a fresh output directory for each CLI run. These example measurements use the stretched and retimed Earthshine sequence with warm-up disabled solely to inspect frame 10.

```powershell
SeleneWatchCli scan test_data/earthshine_crescent_glare.ser --watch flashes --stabilize --no-warmup --ref-time 2.05 --k 6.4 --min-pixels 3 --ignore-above 0.15 --enhanced-flashes --min-flash-score 12 --no-lunar-solve --output out/early-flash
```

At (180, 273) a single pixel crossed K. The enhanced fit scored 12.40 with a width of 2 px. Repeating at 20, turning the option off, restoring warm-up or using a copy with the spot removed each produced zero candidates. This observation does not establish a physical impact. The exported SER matched all 100 input pixel planes and timestamp entries. A separate 180-frame synthetic recording produced one enhanced trigger and two agreements with standard detection. In two-frame mode it confirmed the first two signals on their second frames and ignored the one-frame signal. The one-frame export matched all 180 input planes and timestamps.

At score 20, rerunning all six injection plans using integrated admission reproduced 149/304 recoveries versus 121/304 with the option off. Every previously recovered trial still passed. Control candidate counts, frame positions and peak coordinates matched across the 14 paired replays. The ten additional RGB AVIs retained all 407 original candidate positions with no new ones. The integrated version reported 53 frames over the fit budget across the 14 plans and 82 across the RGB replays. Its budget also covers ordinary detections, so those counts differ from the offline comparison. These controls are short and include reused footage. They cannot establish a nightly false alarm rate.

### Processing time

Windows x64 Release, same workstation and files with the switch off and on. Each entry is the median of three runs of the corresponding percentile in milliseconds per frame, alternating order (off/on, on/off, off/on). Timings include learning, alignment when selected, detection and reference update. They exclude input decoding, drawing the interface, writing clips and trial injections. Other tests may run concurrently, so small differences can reflect scheduling noise.

| Input | p95 off → on, ms | p99 off → on, ms |
|---|---:|---:|
| Synthetic 640 × 480, quiet | 1.128 → 1.135 | 1.161 → 1.185 |
| Synthetic 640 × 480, many spikes | 1.185 → 1.455 | 1.230 → 1.490 |
| Synthetic 1280 × 960, many spikes | 6.752 → 7.011 | 7.159 → 7.314 |
| Earthshine, 512 × 512, aligned | 1.775 → 1.754 | 1.846 → 1.826 |
| Drifting Moon, 1296 × 964, aligned | 10.450 → 10.585 | 11.181 → 11.378 |

The synthetic Mono8 recordings use a flat field of 36 ADU at 120 fps, K = 6, 8 pixels, reference 0.25 s, warm-up enabled, no alignment or ceiling. Use empty injection windows. For the busy inputs add 65 ADU to isolated pixels on a grid from frame 41 onward. Start at (10 + floor(frame/13) mod 13, 10 + frame mod 13). Use spacing 28 within x < 610, y < 460 on the 900-frame small field and spacing 50 within x < 1250, y < 930 on the 480-frame large field. The quiet input is the same small field without spikes.

The busy 640 × 480 CLI Monitoring replay processed all 900 frames without a source-index gap, reported 859 fit-limited frames and produced no candidate. In one accelerated CLI Monitoring pass per setting, the large field averaged 200.13 fps off and 190.23 fps on. Both processed all 480 frames without an index gap or a candidate. The enhanced pass reached its fit limit on 439 frames. The fit limit bounds extra work while allowing a real standard detection elsewhere in the frame. It can cost enhanced coverage. At 120 fps the entire acquisition and recording pipeline has 8.33 ms per frame on average. The aligned drifting Moon already exceeded this at p95 with standard detection alone. Check throughput and reported drops on the actual camera. Accelerated playback cannot demonstrate sustained live acquisition or account for extra writer load when more events are accepted.

## The shape test with the spot in the fit

*24 December 2026, Feature-97.* The same fit answers a partner's report in Watch together. In a simulated group watch it answered "nothing found" to a flash that was plainly there, nine times the noise. The flash lay on a slope between bright and dark ground. The change of brightness across a slope looks much like a flash, so the terms for moved ground took most of its light, and the test for a spot then counted too few bright samples in what was left.

The test now judges the ground's terms with the spot in the fit:

- Five samples in the central 3 × 3 must stand out at 2.5, along both axes, and the centre at 3, with the spot's own light given back to it. At least two must stand out also without that.
- The spot must explain at least three times as much as the ground's movement does. Otherwise what a moved crater leaves over could pass as a flash.

| Partner check, drawn flashes on a drawn Moon | Before | After |
|---|---:|---:|
| 9 times the noise, lost | 6 of 1,200 | 0 |
| 7 times the noise, lost | 64 of 1,200 | 0 |
| 6 times the noise, lost | 143 of 1,200 | 4 |
| No flash, normal tracking (0.08 to 0.5 pixels off), found | 0 of 2,000 each | 0 of 2,000 each |
| No flash, tracking 0.8 pixels off, found | 1 of 2,000 | 5 of 2,000 |

Later the same day the check was repeated many more times with the smallest telescope of the simulated group (45 mm, a Moon 520 pixels wide), because it twice found a flash that the test had thought too weak for it:

| Brightest pixel of the drawn flash | Found before | Found after |
|---|---:|---:|
| No flash, tracking 0.08 or 0.4 pixels off | 0 of 40,000 | 4 of 40,000 |
| 1 times the noise | not measured | 4 of 10,000 |
| 1.8 times the noise | 1 of 1,000 | 9 of 1,000 |
| 2 times the noise | not measured | 280 of 10,000 |

Without a flash the search now finds something once in 10,000 checks. The limit that the check states allows chance about once in 200.

On the clips of two real watches there is little difference. Of 912 drawn flashes 880 were found before and 878 after, and in 1,824 checks where nothing was drawn 2 were found before and 4 after. The live detection, repeated with the plans and controls above, finds exactly the same drawn flashes at scores of 14 and 20. Extra peaks at 14 went from 22 to 18, and at 20 there are none, as before.
