# SeleneWatch Camera Settings & Histogram Guide

Practical camera, exposure, gain, offset, ROI, and histogram recommendations for SeleneWatch's four observing workflows—with a focus on **maximizing signal-to-noise ratio (SNR) for lunar impact flashes** on the Moon's earth-illuminated side (earthshine).

For step-by-step operating instructions inside SeleneWatch, see the [User Manual](MANUAL.md). For how SeleneWatch looks for a flash in the frames, see [How SeleneWatch finds lunar impact flashes](FLASH_DETECTION.md).

---

## 1. Lunar Impact Flashes (Earthshine / Dark Side of the Moon)

### 1.1 The Golden Rule: Where Should Earthshine Sit on the Histogram?

Place the **earthshine surface** at **5 % to 15 % of full scale** on the raw linear histogram (**View → Histogram**), ideally near **10 %**. Keep off-limb dark sky slightly above zero (`1–2 %`, with **`At 0`** reading **`0.00%`**) and let the sunlit crescent saturate. **Up to 20 % is fine too,** as long as **Show mask** leaves the earthlit ground free:

| Stream Format (`View → Histogram` range) | Off-Limb Dark Sky | Earthshine Surface Target (`5 % – 15 %`) | Sunlit Crescent / Glare |
| --- | --- | --- | --- |
| **`RAW16`** live camera / 16-bit SER (`0–65535 ADU`) | `500 – 1500 ADU` (`~1–2 %`) | **`3300 – 9800 ADU`** | Saturates at `65535` (expected) |
| **`12-bit low`** SER recording (`0–4095 ADU`) | `40 – 90 ADU` (`~1–2 %`) | **`200 – 610 ADU`** | Saturates at `4095` (expected) |
| **`RAW8`** (`0–255 ADU`) | `3 – 6 ADU` (`~1–2 %`) | **`13 – 38 ADU`** | Saturates at `255` (expected) |

```text
Counts
  ^
  |    [1] Dark sky      [2] Earthshine
  |     (1-2% ADU)        (5-15% ADU)                     [3] Sunlit glare
  |        ||                /---\         ~85% headroom      (saturated)
  |        ||               /     \       for flashes            ||
  +--------++--------------+-------+-----------------------------++----> Native ADU
  0       At 0            5%      15%                        max code
         (0.00%)                                              (100%)
```

**The percentage includes the camera's own black level** (its **Offset**). On one of our test nights the darkest sky already read 4 %. So a reading of 3 % can mean that there is almost no light on the ground.

*(Note: Tick **Log counts** in **Histogram** so the small dark-sky and earthshine humps stay tall and easy to read even when saturated sunlit pixels sit at `max code`, and toggle **Fit range** briefly if you want to zoom directly into the earthshine distribution.)*

---

### 1.2 Why *Not* Push the Earthshine Histogram to 40–50 %?

Unlike deep-sky or planetary imaging of a steady target, a **lunar impact flash is extremely brief** (`15–100 ms`, typically lasting only **1 to 3 frames**), whereas earthshine and scattered sunlight are steady backgrounds:

1. **Why longer exposures (`> 50–100 ms`) hurt flash detection:**
   - Suppose an impact flash lasts `20 ms`. A `20 ms` exposure captures 100 % of that flash's photons in a single frame.
   - If you lengthen the exposure to `200 ms` to push earthshine up to 50 % of the histogram, you collect **the exact same number of flash photons**, but **10× more earthshine and scattered-light photons**.
   - Because background Poisson shot noise grows as `√background`, collecting 10× more background raises the noise by `√10 ≈ 3.16×`—**cutting your flash SNR (σ) by more than a factor of 3** while also smearing the event's UTC timing.
2. **Why cranking digital gain to 50 % hurts dynamic range:**
   - Once your camera is above its low-read-noise (HCG) knee and earthshine noise is **2–3× higher than read noise**, raising digital gain further does not collect a single extra photon—it multiplies flash signal and background noise equally.
   - Meanwhile, excessive gain **throws away dynamic range (headroom)**:
     - Medium and bright flashes clip at `255` / `65535`, preventing accurate peak brightness and impactor energy photometry.
     - The saturated glare zone spilling from the sunlit crescent expands much farther across the dark earthshine limb, blinding a larger fraction of the Moon.
3. **Why SeleneWatch itself stops watching ground that is too bright:**
   - **Ignore brighter than** leaves out everything above 30 % of full scale, and **Margin around it** 8 more pixels all round. This keeps out the sunlit side and its glare. When the earthshine itself comes near 30 %, it is left out too, and a flash there is not found.
   - **Show mask** shows this area in red. If the red area grows over the earthlit ground, lower the gain, or raise **Ignore brighter than**. A higher limit also watches more of the glare beside the crescent, so expect more false triggers there.

**What we measured** (27 December 2026). We drew flashes that last one frame into eight clips from each of two real nights. Then we made the clips brighter by calculation, as more gain would, and ran the faint search on them:

| Gain | 80 mm: ground at | Found of 285 | 8-inch: ground at | Found of 267 |
| --- | ---: | ---: | ---: | ---: |
| As recorded | 8 % | 280 | 12 % | 259 |
| 1.5 times | 10 % | 280 | 16 % | 257 |
| 2 times | 12 % | 280 | 20 % | 259 |
| 3 times | 17 % | 268 | 28 % | 181 |
| 4 times | 22 % | 241 | 37 % | 19 |

- **More gain found nothing extra.** The losses at the bottom come only from **Ignore brighter than**: with the limit at 60 %, the last two rows found 280 and 280 on the 80 mm, and 261 and 263 on the 8-inch. The 80 mm loses some already at 17 %, because parts of its ground are much brighter than the median.
- **Exposure, in a simulation:** from 16 to 66 ms about the same number of flashes was found. At 100 ms it was somewhat fewer, and at 200 ms about half.
- **Where the light comes from, in the same simulation:** a telescope that collects twice the light found more flashes. Twice the background from glare found fewer. So a brighter picture is only better when the extra light comes from the Moon's dark side.
- **Not measured:** a camera really set to other gains, 16-bit video and colour cameras. Both nights used a ZWO ASI120MM Mini with 8 bits and 30 to 33 ms. The drawn flashes have the ideal shape.

> **Use Display Stretch for your eyes, not camera gain:** Keep raw earthshine at **5–15 %** on the histogram, and open **Tools → Display** to switch to **Auto-stretch** (or set **Black / white levels** around the earthshine ADU range). You get a bright, high-contrast live view on screen while the detector and saved `event.ser` keep about 85 % linear headroom.

---

### 1.3 Recommended Camera Parameters for Lunar Flashes

| Parameter | Recommended Setting | Rationale |
| --- | --- | --- |
| **Exposure time** | **`16 ms` – `33 ms`** (`30` – `60 fps`) | Standard cadence used by professional lunar impact surveys (NELIOTA, MIDAS, NASA Marshall/ALPO). Matches typical `20–50 ms` flash peaks for maximum contrast while resolving multi-frame decay. |
| **Gain** | **Sensor HCG / unity knee + modest boost** | Set gain to the sensor's High Conversion Gain (HCG) point where read noise drops to `~1–2 e⁻`, then adjust slightly until earthshine reaches **5–15 %**. |
| **Offset / Black level** | **Keep `At 0` at `0.00%`** | Raise camera **Offset** until the leftmost dark-sky edge clears `0 ADU` (`At 0 0.00%`). Clipped zero pixels break local noise estimation and can hide faint limb flashes. |
| **Pixel format** | **`RAW16`** (preferred) or **`RAW8`** | Use **`RAW16`** whenever your USB 3 bus and SSD sustain `30+ fps`: it eliminates coarse 8-bit quantization steps on dim earthshine and resists glare saturation near the terminator. With **`RAW8`**, aim for about **10 %** (`25 ADU`) or a little more, so that `1 ADU` quantization steps stay smaller than pixel noise. |
| **ROI & USB Bandwidth** | **Tight ROI around earthshine; USB bandwidth tuned with 0 SDK drops** | Crop excess empty sky with **ROI** to hold `30–60 fps` comfortably without saturating USB/disk bandwidth; monitor **SDK drops** in the bottom status bar during Preview. |
| **Lunar phase window** | **From about 10 % illumination to 50 % or more, depending on your telescope** *(waxing from ~2 days after New Moon to First Quarter or beyond; waning the same way before New Moon)* | Below about 10 % the Moon sets soon after dusk or rises shortly before dawn. The upper limit depends on how well your telescope keeps stray light from the sunlit side out of the field, and on how transparent the sky is. A well-baffled refractor can often go to 60 % or more on a transparent night. An open Newtonian, or a truss tube in a dome lit by the Moon, may have to stop around 40 %. A larger phase leaves less of the dark side to watch, but the Moon is farther from the Sun in the sky, so it is usually up longer after dark, and more nights each month are usable. How much you gain depends on your latitude and the season. |

---

### 1.4 Framing the Burned Sunlit Side & Guiding

The sunlit lunar surface is roughly **10,000× brighter** than earthshine. **Letting the sunlit side saturate is normal and unavoidable.** To minimize its impact:

1. **Keep most of the sunlit crescent *outside* the field of view:**
   - Frame the dark earthshine limb so the bright sunlit crescent sits just outside the sensor (or barely grazes one edge).
   - Keeping bright sunlit terrain out of the telescope's baffle tube dramatically reduces internal optical scatter and stray glare across the dark side.
2. **Avoid wasting sensor area on flat saturated white (`255` / `65535`):**
   - Saturated pixels have zero variance—they cannot detect flashes and cannot be used for guiding.
   - Because SeleneWatch estimates noise **per pixel**, the bright scattered-light gradient near the burned crescent automatically receives a higher local noise estimate `σ(x, y)` (preventing false triggers), while darker earthshine farther from the terminator keeps a low `σ(x, y)` and full sensitivity.
   - The brightest part is left out completely: see **Ignore brighter than** in [1.2](#12-why-not-push-the-earthshine-histogram-to-4050-).
3. **Where to place the Feature Lock box (`Tools → Guiding` or `Lock box` above the preview):**
   - **Often you need no box.** **Stabilize detection against drift/shake** is on from the start in **Flashes** and follows the Moon by itself, with nearly the whole picture. For guiding, **Auto select** does the same. A box that you draw is used for both. If the automatic box does not hold, try one of these:
   - **Option A — Lock directly on earthshine:** If the sunlit side is completely outside the frame, drag a large lock box (`250` to `400 px` across) over dark maria and brighter highlands (for example around *Aristarchus*, *Copernicus*, *Grimaldi* or *Mare Crisium*), or over a curved stretch of the dark limb. [More about lock boxes](MANUAL.md#61-how-selenewatch-tracks-the-moon-sun-and-planets). SeleneWatch's normalized cross-correlation runs on native ADU and tracks earthshine features reliably even at 5 % histogram levels.
   - **Option B — Lock on an unsaturated terminator cusp:** If a corner of the terminator is in view, lock onto an **unsaturated** crater rim near the high-latitude cusp where shadow contrast is crisp in both X and Y—never onto a flat saturated white plateau.

---

### 1.5 30-Second Pre-Monitoring Checklist in SeleneWatch

**Measure the patch you care about.** In Preview, open **Measure → Area** and press **Draw area**. Draw a box or click around the earthshine and double-click to finish. Adjust gain and exposure yourself while watching the median against the 5–15% band. Use **Measure → Seeing** on the lit limb before raising exposure. Check K with **Would trigger** and a marked test flash. [Using Measure](MANUAL.md#17-measure)

Before pressing **Start monitoring**:

1. **Check `View → Histogram`:**
   - Confirm **`At 0`** reads **`0.00%`** (raise camera **Offset** if `> 0.00%`).
   - Confirm the **earthshine hump** sits around **5–15 %** (`3300–9800 ADU` in `RAW16`, `13–38 ADU` in `RAW8`).
   - Tick **Show mask** beside **Ignore brighter than**: the red area must cover the sunlit side and its glare, and leave the earthshine free.
2. **Check local pixel noise & sensitivity (`View → Testing tools`):**
   - Turn on **View → Testing tools**, optionally zoom to **100%** or **200%**, and click a pixel in the middle of the earthshine on the preview.
   - Read **`noise X.XX ADU`** in the **Test flash** bar and **`Noise floor`** in **Detection**:
     - On a `RAW8` stream, earthshine noise is typically **`1.5 – 4.0 ADU`** (well above the `0.5 ADU` minimum noise floor). If it is below about `1 ADU`, raise the gain: the steps of the 8 bits then hide faint flashes.
     - On a `RAW16` stream (12-bit shifted high into 16-bit words), earthshine noise typically scales by ~16× into **`~25 – 150 ADU`**. *(**Minimum noise** starts at `0.5 ADU`, for 8-bit cameras.)*
   - Select **Kind: Bright flash** (`FWHM 3.0 px`, `Duration 2 frames`) and press **Inject blip** to confirm the weakest ADU flash you want to catch cleanly exceeds your **Sensitivity K** without false triggers from seeing.
   - Turn **View → Testing tools** **OFF** before starting your real patrol.
   - **Sensitivity K** starts at 6. **Measure noise level** takes about 20 seconds and offers a K just above tonight's noise. It finds fainter flashes and saves more clips of other things. Measure again when you change exposure or gain. [Setting K close to the noise](MANUAL.md#setting-k-close-to-the-noise)
   - The **Faint search** is on from the start and looks for flashes that are too faint for K. It has nothing to set. [Possible faint flashes](MANUAL.md#possible-faint-flashes-experimental)
3. **Save your Detection Profile:**
   - Click **Save…** on the **Profile** row in **Detection** (e.g. `"Moon Earthshine RAW16"`) so you can restore your thresholds in one click on future nights.

---

## 2. Settings for the Other Observing Workflows

### 2.1 Lunar Transits & Shadows (`Mode: Shadows / crossings`)

- **Goal:** Keep the entire **sunlit lunar disk** unsaturated so aircraft, birds, satellites, or the ISS produce crisp, high-SNR negative contrast dips rather than dipping inside a clipped plateau.
- **Histogram target:** Peak sunlit crater rims around **60 % – 80 %** of full scale (`~150–205 ADU` in `RAW8`, `~40000–52000 ADU` in `RAW16`), with **`At max code` reading `0.00%`** (especially important if recording continuously via **Record** or **Session → Schedule a recording…** for occultations or ISS transits).
- **Exposure & Gain:** Use **low gain** and fast shutter speeds (**`1 – 10 ms`**, `60 – 200+ fps`) so fast transits (`0.5 s` ISS pass) remain sharp across many frames.
- **Detection:** Switch to **Mode: Shadows / crossings** (or **Watching: Shadows / crossings (Moon, Sun, planets)**). Darkening is always on there, and its own settings start at **`K 12`** (raise to `16` if seeing still triggers), `20 px` shadows, and one frame is enough, so the ISS and satellites, which never show twice in the same place, are caught too.

### 2.2 Lunar & Planetary Time-Lapses (`Mode: Time-lapse`)

- **Goal:** Freeze atmospheric seeing per frame (`1 – 15 ms`) with high dynamic range so stacks of the sharpest frames (`stacks/*.fits`) align cleanly and tolerate aggressive **Process time-lapse…** deconvolution/USM without noise explosion or blown highlights.
- **Histogram target:** **65 % – 85 %** on the brightest sunlit lunar highland/crater rim or Jupiter/Saturn cloud band, keeping **`At max code`** at **`0.00%`** (`0` clipped white pixels—clipped pixels cannot be recovered by sharpening).
- **Exposure & Burst Window:**
  - **Moon:** `2 – 12 ms` exposure, **Interval** e.g. `60 s`, **Capture window** `10 – 20 s`, **Keep best** `25 %` (cap `100–150` frames). Set **Lunar anchor** on a crater that stays sunlit for the whole run.
  - **Planets (Jupiter/Saturn/Mars):** `3 – 15 ms` exposure; keep **Capture window** **`≤ 60–90 s`** so planetary axial rotation does not blur surface details inside a single stack; **Keep best** `15 %` (cap `150–200` frames).

### 2.3 Wide-Field Sky Watch (Meteors, Fireballs, Lightning, Aircraft)

- **Goal:** Maximize sky coverage and detection sensitivity across the night while leaving headroom for bright meteor flares and lightning, and ignoring horizon clutter via **Mask** (**Draw mask**).
- **Histogram target:** Keep the **unmasked sky median** between **8 % and 30 %** of full scale (`~5000–20000 ADU` in `RAW16`, `20–75 ADU` in `RAW8`), with **`At 0` = `0.00%`**.
  - When **Follow the sky's brightness** is enabled under **Mode: Sky**, SeleneWatch automatically adjusts camera exposure (up to `2×` per step within your `ms` bounds) and then gain (within your cap) whenever the unmasked sky median drifts outside **8 % – 30 %**.
- **Exposure & Gain (`Watching: Fast sky events (meteors, lightning)`):** about **`20 – 40 ms`** (`25 – 50 fps`) with moderate-to-high gain. A meteor crosses a pixel in a few milliseconds, so a longer exposure leaves no more of its light in each pixel. It only adds sky background, and the noise each pixel is tested against. Short exposures also give the timing and trajectory frame by frame.
- **Slow and faint light (`Watching: Slow & faint sky (long exposures)`):** aurora, airglow waves, slow satellites and long glows, and a time-lapse of the night. Light that stays in place keeps adding up, so use **`0.25 – 2 s`**, keeping the sky median in the same 8–30 % band. Its detection settings learn the background over about five frames, and **Time-lapse while monitoring** keeps a frame every 30 or 60 s.
- **Sensor Color Note:** Both **mono** and **raw Bayer colour** sensors work identically in **Detection** (per-pixel statistics run on the raw mosaic; **Show Bayer colour** only affects screen display, never evidence).

---

## 3. Quick Reference Summary

| Workflow | Target Histogram Level | Typical Exposure & Rate | Gain & Format | Key Detection / Panel Settings |
| --- | --- | --- | --- | --- |
| **1. Lunar Impact Flashes** *(Earthshine)* | **5 % – 15 %** on earthshine (`At 0` = `0.00%`; sunlit side allowed to saturate) | **`16 – 33 ms`** (`30 – 60 fps`) | HCG / unity gain; **`RAW16`** preferred (or `RAW8` near 10 %) | **Mode:** `Flashes` · **K:** `6`, or what **Measure noise level** offers · **Patch:** `8 – 400 px` · **1-frame trigger:** `On` · **Ignore brighter than:** `30 %` · **Stabilize** and **Faint search:** `On` · **Tools → Display:** `Auto-stretch` |
| **2. Lunar Transits & Shadows** *(Sunlit Moon)* | **60 % – 80 %** on brightest sunlit crater rims (`At max code` = `0.00%`) | **`1 – 10 ms`** (`60 – 200+ fps`) | Low gain (maximize dynamic range); `RAW8` or `RAW16` | **Mode:** `Shadows / crossings` · **K:** **`12.0 – 16.0 σ`** · **Maximum patch:** `20000 px` (or **Record** / **Schedule…**) |
| **3. Lunar & Planetary Time-Lapses** | **65 % – 85 %** on brightest sunlit terrain or cloud belts (`At max code` = `0.00%`) | **`2 – 15 ms`** (`60 – 150+ fps`) | Low-to-moderate gain; `RAW8` or `RAW16` (mono or Bayer colour) | **Mode:** `Time-lapse` · `Moon` (`25 %` best, `150` cap) or `Planet` (`15 %` best, `200` cap, window `≤ 60–90 s`) |
| **4. Wide-Field Sky Watch** *(Fixed Camera)* | **8 % – 30 %** unmasked sky median (`At 0` = `0.00%`) | Fast events: **`20 – 40 ms`** (`25 – 50 fps`); slow and faint: **`0.25 – 2 s`** | Moderate-to-high gain; **Follow the sky's brightness** optional | **Mode:** `Sky` · **K:** `6.0 – 14.0 σ` · **Max patch:** `3000 px` · **Box/patch:** `30 ×` · **Large brightening:** `2 %` · **Learn after:** `20 s` · **Mask** on horizon |
