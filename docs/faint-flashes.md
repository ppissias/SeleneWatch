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

## Limits of the single-frame search

The 14 control passes searched 6,045 of 6,883 frames. In addition to the six plans they include the original NASA impact at K = 8, the short NELIOTA clip, both extended positive clips, Copernicus, Moon_203806 and Moon_221449 at K = 8, and the padded Flash170201 replay at K = 5. Control peaks are per-frame measurements. These recordings include real signals, different settings on the same input and repeated frames. Control pairs can overlap. Neither count measures independent false events. All scores were explored on the same data.

The extra search hit its cap on 2,811 control frames and on at least one frame in 54 of the 92 below-K trials. To isolate that effect, a third pass searched only the 11 × 11 box of possible peak centres around each injection and the same box in its control. It never reached the cap. The same eight trials produced fits with identical best scores. Expanding the search budget alone would have added no recoveries in this sample.

## Combining exposures before the shape checks

**12 December 2026.** The offline search added one recovery at score 20, taking the result from 149 to 150 of 304. It added no peaks on the 14 control passes at that score. The one gain was on the same extended NASA background where a single-frame fit had already scored 19.03. Keep the current live detector and defaults. We still need independent recordings to assess the false alarm rate.

### Why the single-frame search missed faint spots

At each of the 92 below-K misses we ran the earlier single-frame search at the known injection location. We recorded the furthest step reached by any eligible peak in either exposure. Each trial appears once. These are checks in the experimental search below K. The live detector requires a pixel at or above K before it attempts a fit.

| Where the search stopped | Trials |
|---|---:|
| No eligible 3-sigma seed on a brightened pixel within one injected FWHM | 21 |
| Central signal below 3 noise units after fitting the local background | 9 |
| Too few supporting pixels or insufficient support along both axes | 27 |
| No positive spot model explained at least 60% of the remaining energy | 27 |
| Shape passed but the score stayed below 20 | 8 |
| **Total** | **92** |

Twenty trials never reached 3 sigma anywhere in the 9 × 9 box. One more trial had no eligible 3-sigma seed on a pixel the injection brightened within the matching radius. The eight successful shape fits reproduced the earlier scores. Even before the penalty for unexplained noise, none of their template responses reached 20. Removing that penalty alone would have gained no recoveries here.

### Two-frame results

The comparison uses the 44 missed below-K flashes that lasted two exposures. The other 48 below-K misses lasted one exposure. The existing detector ran on every frame. For the extra search, count only the pair ending on the second injected exposure. For a one-frame injection, check the pair ending on that frame with its unmodified predecessor.

| Extra search score | Recovered out of 44 two-frame misses | Recovered out of 48 one-frame misses | Extra peaks on control pairs |
|---|---:|---:|---:|
| 20 | 1 | 0 | 0 |
| 18 | 1 | 0 | 0 |
| 16 | 3 | 0 | 12 |
| 14 | 4 | 1 | 121 |
| 12 | 5 | 1 | 982 |

The extended NASA injection at frames 484–485 peaked at 7.40 and 7.13 sigma with K = 8. The combined fit scored 23.11. In the long NELIOTA replay, combining frames 510–511 increased the score from 13.28 to 17.62. The highest control score was 16.80. Choosing a threshold between them after seeing the results risks overfitting. All 12 control peaks at 16 came from NASA replays that share footage. They need review and cannot be counted as 12 independent false alarms.

### What changes when the flash fades?

We repeated the two-frame injections with 70% of the requested centre counts in the first exposure and 30% in the second, rounded to whole counts. We excluded three +120 ADU trials on the drifting Moon where the first exposure clipped, leaving 149 paired trials. With equal contributions the current enhanced detector recovered 73. With the stronger first exposure it recovered 91, retaining all 73 previous recoveries. Pooling added one at score 20 on the equal split and none on the fading split. The single-frame path therefore remains important even for flashes that span two exposures.

### Method and limits

A scratch probe used the [same plans and inputs](matched-flashes.md#injection-results) and the detector from `ee45631`. It saved the state before each reference update, skipping pairs across a gap, reset, recentering, change of shift mode, learning or limited patch search. For each of 6,027 eligible consecutive pairs it did the following.

1. Match the two positive sigma maps in reference coordinates. Require a positive rise in both frames at the proposed centre. Find local maxima whose sum divided by √2 reaches 3. Reject a 9 × 9 area with any pixel reaching K in either map. Retain up to 128 centres by the 3 × 3 sum of these combined map values.
2. At each centre, use the nearest native camera samples for the common reference location. Interpolate each learned background to those pixels using its own fractional shift. Add the **signed** brightness differences and backgrounds, and combine the two noise estimates by the square root of the sum of their squares. Run the existing spatial fit once on the combined patch. This leaves fractional position differences between exposures. The noise model assumes independent fluctuations and can overstate the evidence when seeing or compression produces correlated errors.
3. Require a match on a brightened pixel within one injected FWHM and check the same position in the corresponding unmodified replay. There were no competing peaks at the below-K trial locations. The extra fits never changed admission or learning. Input hashes, all original injection decisions and control candidate positions matched the previous experiment.

The 128-centre limit applied to 2,549 control pairs and 20 of the 44 two-exposure trials below K. We repeated all six plans with the search restricted to the same 11 × 11 box of centres around each injection and its control. The cap was never reached there. The best pooled scores on the 92 below-K misses were identical to the full-frame results. The probe copied detector state for diagnosis. Its runtime does not predict live acquisition performance.

The next useful test would be to freeze the score at 20 and compare the pooled and existing paths on independent, labelled recordings with different seeing, drift and camera sampling. The small gain on these fixtures leaves that as research for a future flash study.
