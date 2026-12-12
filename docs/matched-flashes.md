# Offline lunar flash fits, 12 December 2026

**Keep the live detector unchanged.** At a score of 20 the offline comparison recovered 149 of 304 injected spots, up from 121, with zero extra peaks in the controls tested. The largest gain was for spots two pixels wide, from 13 to 32 out of 58. The separate long NELIOTA recording gained only two recoveries, both at the highest amplitude. We still need independent observing nights to measure false alarms.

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

Interpolate the learned reference onto native camera pixels. This avoids counting a hot pixel spread by alignment as several measurements. Weight by inverse pixel noise and project a constant, two slopes and two reference gradients out of the residual and each Gaussian template. Compare 2, 3 and 4 pixel full widths at half maximum (FWHM). A candidate needs a central residual of at least 3 noise units and four or more samples at 2.5 in the central 3 × 3, with support along both axes.

A positive spot must explain at least 60% of the remaining energy and improve the fit more than a single-pixel impulse. The score divides the normalized template response by the larger of one and the residual RMS estimated with 75 degrees of freedom. Overlapping fits within the larger FWHM keep the strongest. The score is empirical. It has no calibrated false-alarm probability. A flash entirely below K still has no seed.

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
