# Moon watch replay fixtures, 13 December 2026

Nine clips from the maintainer's Moon watch of 13 December 2026, kept as local regression and injection data. ZWO ASI120MM Mini, 1280 × 960 Mono8, 33 ms, about 30 fps, a waxing crescent with earthshine filling the frame. Guiding ran throughout, so most clips contain guide pulses. Each clip holds 5 s of history before its first trigger and 3–10 s after it. The files stay under the ignored `test_data/moon-20261213/` folder and are not distributed: each clip's `event.txt` names the observer and the site.

| Clip | Role | K | Ceiling | Frames | SHA-256 prefix |
|---|---|---|---|---|---|
| 20261213-163439-934 | Satellite crossing the earthshine | 12.9 | 0.15 | 289 | 424f35305b99 |
| 20261213-164715-452 | Satellite crossing the earthshine | 12.9 | 0.15 | 287 | 5dfa7f8d7efd |
| 20261213-170418-097 | One-frame 107σ point on the dark side | 12.9 | 0.15 | 240 | e8c02eab8012 |
| 20261213-162403-924 | Dark-side background | 12.2 | 0.2 | 240 | 8a6fa49cef0e |
| 20261213-171211-010 | Dark-side background | 12.9 | 0.15 | 240 | f4b073cd8d68 |
| 20261213-162046-472 | Shimmer at the crescent's edge | 11.4 | 0.2 | 270 | 9d3ac7cbbfda |
| 20261213-161820-195 | Shimmer at the crescent's edge | 9.6 | 0.2 | 334 | fc13502bbe39 |
| 20261213-161919-029 | Shimmer at the crescent's edge | 9.6 | 0.2 | 240 | 1182cfca8117 |
| 20261213-161908-366 | Shimmer at both horns | 9.6 | 0.2 | 352 | 44adac830c51 |

K and the ceiling are the values live when each clip was recorded. The other settings are those of all three sessions: minimum 2 and maximum 920 pixels, one frame, 2.05 s reference, 0.5 ADU noise floor, box ratio 30.34, compact flash scoring at 20, stabilization on.

## Is 5 s of lead enough?

Yes. The detector's warm-up ("Adapting detector to the scene") lasts the reference time, 2.05 s, and the injection runs below started searching at frames 63–68, including one run whose stabilizer reset at frame 5. The first trigger is at frame 149.

Four clips were replayed as recorded, without their timestamps, and after a 20 s ping-pong lead over their first 60 frames, with the scanner in scan-only mode. The 16:47:15 crossing, the 17:04:18 point and the 16:18:20 limb clip gave the same triggers in all three: same frames and positions, peak σ within 2 % and noise floors within 0.01 ADU. The 16:34:39 crossing kept its trigger at frame 149, but its ping-pong copy added 11 triggers at the upper horn. The clip opens during a 3 s guide pulse, so the looped lead moved the image back and forth and each reversal fired at the horn; one false trigger fell in the original frames, at frame 33. Replay the clips as recorded. Auto-tune needs about 12 s and is not reproduced, which is why each replay fixes K.

## Replay results with the current detector

Full-mode `scan` of each clip with its own settings (`CliTests::moon20261213Replay`):

| Clip | Candidates | Groups and labels |
|---|---|---|
| 163439-934 | 1 | Moving, followed on 50 frames at 523 px/s; moving track |
| 164715-452 | 14 | Moving at 619 px/s; all 14 on the moving track |
| 170418-097 | 1 | Brief at (704, 30), frame 149, 107σ; no label |
| 162403-924, 171211-010 | 0 | Their weak live triggers (15σ) do not recur |
| 162046-472 | 0 | Its live triggers at the edge do not recur |
| 161820-195 | 3 | Other and Brief; no strong label |
| 161919-029 | 4 | Other; no strong label |
| 161908-366 | 6 | **Moving** at 253 px/s, horn to horn (4 of 6 triggers); one trigger labelled **strong**, one sensor hit |

The live run had learned for longer, so 11 of the 14 limb clips of the two short sessions gave no candidate on replay. The expected results are therefore those of the first replay, not the live record. The last row is a known problem: triggers at the two horns lie on a straight line, and one horn trigger passes the spot test. The test marks both checks as expected failures, so a fix shows up as an unexpected pass.

The two crossings were checked separately: the dark limb fits a circle of 709 px radius, which with the Moon's topocentric radius of 892″ gives 1.26″ per pixel. Their angular speeds (0.18°/s and 0.21°/s) and the steady light on every frame fit satellites in low orbit at 550–1150 km and 390–920 km. No aircraft strobe appears.

## Injection on the dark side

`tools/flash_bench/moon-20261213.json` adds Gaussian spots at eight dark-side sites, more than 80 px from the saturated crescent and 60 px from the sky, at the session's K = 12.9 and ceiling 0.15. Four windows have one frame and four have two, with widths of 2, 3 or 4 pixels. Each peak addition is a separate trial:

```powershell
SeleneWatchProbe flash-bench test_data/moon-20261213/20261213-171211-010.ser out/moon-1712.json tools/flash_bench/moon-20261213.json
```

| Peak added, 8-bit ADU | 10 | 20 | 30 | 45 | 70 | 100 | 150 |
|---|---|---|---|---|---|---|---|
| 162403-924, recovered of 8 | 0 | 0 | 0 | 5 | 8 | 8 | 8 |
| 171211-010 | 0 | 0 | 1 | 7 | 8 | 8 | 8 |
| 170418-097 | 0 | 0 | 0 | 5 | 8 | 8 | 8 |

Release build at `a5a2787`, 14 December 2026. The local noise at the sites was 2.0–5.2 ADU. No measurement was above the ceiling, limited, unready or unlocked. The control replays gave no candidate except the clip's own 107σ point in 170418-097. At this K a spot needs a peak of about 45 ADU to be found half the time. These are eight sites in three 8-second clips: they compare detector versions on this camera, not a detection rate per observing hour.
