# Feature-76 · Flashes below K

Offline experiment, 12 December 2026. **Keep the experimental flash settings unchanged.** A wider search for faint spots added one recovery at a score of 18 with no extra peaks on these controls. That recovery came from repeated footage. More permissive rules added many control peaks. These results do not establish an observing false alarm rate.

## Where the misses occurred

The [six injection plans](matched-flashes.md#injection-results) gave the same 149 recoveries out of 304 as the integrated enhanced detector at score 20. Of the 155 misses, **92 stayed below K** in the detector's positive sigma map throughout the 9 × 9 box centred on the injection, across all injected frames. The other 63 had at least one pixel at or above K nearby. This distinction says where to investigate next. A nearby peak could come from the background.

| Plan | Trials | Recovered | Misses below K | Other misses |
|---|---:|---:|---:|---:|
| Earthshine | 40 | 23 | 8 | 9 |
| Drifting Moon | 48 | 31 | 5 | 12 |
| NASA impact background | 48 | 18 | 18 | 12 |
| NASA extended | 48 | 31 | 10 | 7 |
| NELIOTA extended | 48 | 44 | 0 | 4 |
| NELIOTA long | 72 | 2 | 51 | 19 |
| **Total** | **304** | **149** | **92** | **63** |

All injection frames were ready, the centre additions were unclipped and the ordinary search was within budget. The maximum within one injected FWHM of the centre gave the same below-K count. Twenty of the 92 did not reach 3 sigma anywhere in the box. These tests use injected Gaussian spots at integer pixel centres. They do not measure an absolute limiting magnitude.

## Would a second search help?

An isolated Windows Release probe used the detector and [flash benchmark](../tools/flash_bench.cpp) from the Feature-77 working tree, with the production option enabled at 20. The extra search ran after analysis and before learning. It never admitted a candidate, protected the reference or wrote a clip. Each trial started from a copy of the preceding control state. Input hashes, candidate positions and injection outcomes were checked against the earlier enhanced runs.

The probe searched the full positive sigma map for 3 × 3 local maxima at least 3 sigma high with every pixel in their 9 × 9 neighbourhood below K. It kept at most 128 maxima, first by peak height, then in a second run by the sum of positive sigma values in the central 3 × 3. Both runs used the [native pixel fit](../src/detection/flash_match.cpp) with its background, shape and noise checks. A recovery required a fitted peak within one injected FWHM on a pixel the injection brightened, without a corresponding control peak. Each trial counted once. Both rankings recovered the same eight below-K trials at the lowest recorded fit score of 1.

The table uses the **3 × 3 sum ranking**. The score is a separate cutoff for the additional search. Changing the score on the current Flashes panel cannot enable this search.

| Minimum score | Additional recoveries out of 92 | Additional peaks on unmodified replays |
|---|---:|---:|
| 20 | 0 | 0 |
| 18 | 1 | 0 |
| 16 | 2 | 5 |
| 14 | 2 | 59 |
| 12 | 5 | 783 |

The score 18 recovery was a two-frame, 3-pixel FWHM injection at frame 484 of the NASA extended background, +20 ADU. Its maximum reached 7.40 sigma at K = 8 and the fit scored 19.03. No below-K injection on the long NELIOTA replay scored above 13.28.

**Two consecutive frames.** Of the 92 cases, 48 lasted one frame and 44 lasted two. Requiring fits within two camera pixels on consecutive frames, each scoring at least 10 with the square root of their summed squared scores at least 16, recovered 2 of 44. One was the NASA case above. The other was the +45 ADU, 4.5-pixel spot at frames 510–511 of the long NELIOTA recording. The same rule gave six control pairs across the NASA replays. The synthetic two-frame spots add the same brightness twice at a fixed location. Real flashes can fade or split unequally between exposures.

## Limits and next step

The 14 control passes searched 6,045 of 6,883 frames. In addition to the six plans they include the original NASA impact at K = 8, the short NELIOTA clip, both extended positive clips, Copernicus, Moon_203806 and Moon_221449 at K = 8, and the padded Flash170201 replay at K = 5. Control peaks are per-frame measurements. These recordings include real signals, different settings on the same input and repeated frames. Control pairs can overlap. Neither count measures independent false events. All scores were explored on the same data.

The extra search hit its cap on 2,811 control frames and on at least one frame in 54 of the 92 below-K trials. To isolate that effect, a third pass searched only the 11 × 11 box of possible peak centres around each injection and the same box in its control. It never reached the cap. The same eight trials produced fits with identical best scores. Expanding the search budget alone would have added no recoveries in this sample.

For the next offline experiment, measure how often the fit rejects a spot for insufficient neighbouring support, poor shape agreement or excessive residual noise. Compare a model that pools evidence across exposures before applying per-frame shape requirements. Keep a separate one-frame test. Freeze a proposed rule before checking it on independent nights. The present results do not justify adding a live search or lowering the default score.
