# How SeleneWatch finds lunar impact flashes

A meteoroid that hits the dark side of the Moon can make a short flash of light. This document explains how SeleneWatch looks for such flashes, what each kind of detection can and cannot see, and what was measured.

You do not need it to observe. For the steps at the telescope, see [Impact flashes in the user manual](MANUAL.md#5-impact-flashes-on-the-moons-dark-side). For exposure and gain, see the [camera settings guide](CAMERA_SETTINGS_GUIDE.md).

- [What the camera sees](#what-the-camera-sees)
- [The three checks](#the-three-checks)
- [Before the checks: what is left out](#before-the-checks-what-is-left-out)
- [Standard detection](#standard-detection)
- [Enhanced flash detection](#enhanced-flash-detection)
- [Possible faint flashes](#possible-faint-flashes)
- [What happens after a trigger](#what-happens-after-a-trigger)
- [The check for a partner's flash](#the-check-for-a-partners-flash)
- [What was measured](#what-was-measured)
  - [Which search finds what](#which-search-finds-what)
  - [What the searches cost](#what-the-searches-cost)
- [What it cannot tell you](#what-it-cannot-tell-you)
- [For developers](#for-developers)

## What the camera sees

The dark side of the Moon is lit only by the Earth. On camera it is dim and **noisy**: the brightness of every pixel goes up and down a little from frame to frame, although nothing happens on the Moon.

A flash is a small round spot of light at one place. It appears suddenly and is gone after a few hundredths of a second, or up to about a second for a bright one. At 30 frames a second, a faint flash is often on a single frame. The air and the telescope blur its light over several pixels.

Other things can look similar:

| What | How it differs from a flash |
| --- | --- |
| **Noise** | One pixel, or a few that do not belong together |
| **Cosmic ray** or another sensor hit | One frame, very sharp, sometimes a short line. It did not come through the telescope, so it is not blurred |
| **Hot pixel** | Always the same pixel of the camera |
| **Satellite** | Moves along a line. One that glints only now and then can look like single flashes |
| **Shimmering edge** | Moving air makes the edge of the sunlit side and bright craters flicker |

A detector must find the first kind of light and leave out the others. No detector can do this perfectly, so SeleneWatch saves the original frames and calls everything it finds a **candidate**.

## The three checks

![Three checks look at every frame: standard detection, enhanced flash detection and possible faint flashes](docs/images/flash-three-checks.png)

*The first two save a clip and tell your group at once. The third does the same one or two seconds later, and writes a list for you to read after the watch. A flash that several checks find is saved once.*

| | [Standard detection](#standard-detection) | [Enhanced flash detection](#enhanced-flash-detection) | [Possible faint flashes](#possible-faint-flashes) |
| --- | --- | --- | --- |
| **It finds** | Flashes with several bright pixels, also bright and long ones | Small, sharp flashes with at least one bright pixel | The faintest flashes, also without any bright pixel |
| **It asks** | Do enough neighbouring pixels stand out? | Does the light around a bright pixel look like a small round spot? | Does the light of a whole spot, added up, stand out? |
| **Result** | A candidate with a clip, at once | A candidate with a clip, at once | A clip one or two seconds later, and an entry in the nightly report |
| **Watch together** | Reported to your group at once | Reported to your group at once | Reported to your group, one or two seconds later |
| **Uses Sensitivity K** | Yes | Yes | No. It has a limit of its own |
| **At the start** | Always on | Off (experimental) | On (experimental) |
| **Cameras** | All | Mono and RGB, not raw colour (Bayer) | Mono only |

**Which should you use?** Keep standard detection and the faint search, as they are at the start. The faint search found the most in our tests and listed almost nothing false. Standard detection is the faster one: it saves the clip and tells your group at once. Add **Enhanced flash detection** if your pictures are very sharp: it costs almost no computing time. See [Which search finds what](#which-search-finds-what).

**One flash, one recording.** Standard and enhanced detection are one trigger with one clip. When the faint search finds the same flash a little later, SeleneWatch sees that the live detection already caught it: the list in the report leads to that clip, and your group is not told twice. Every other find gets a clip of its own, or becomes part of the clip that is just being recorded.

All three leave out the same parts of the picture: your mask, and the ground above **Ignore brighter than** with the margin around it.

## Before the checks: what is left out

**The sunlit side.** No flash can be seen there, and its flicker would trigger all night. SeleneWatch leaves out every place whose normal brightness is above **Ignore brighter than** (30% of the camera's range), and a margin around it (**Margin around it**, 8 pixels). You can change both, and **Off** watches every brightness. This area follows the Moon as it drifts. A flash cannot switch off its own place, because the *learned* brightness counts, not the brightness of the flash.

**Your mask.** You can draw shapes over a faulty spot of the sensor. They stay on the same camera pixels.

![The area left out, shaded in red over the sunlit side](docs/images/manual-flash-mask.png)

*A real recording of the earthlit Moon, with **Show mask** on. The red area is not watched. Look at its edge: it covers the glare and both ends of the crescent, and leaves the earthlit ground free.*

**Drift and shake.** With **Stabilize detection against drift/shake** on, SeleneWatch measures how far the Moon moved since the frames before, down to parts of a pixel, and compares each place on the Moon with itself. Without it, a crater that moves by one pixel looks like a change. It takes nearly the whole picture as its hold, with the edge of the Moon, so it also works on faint earthshine. All three checks use it. It is on from the start; settings saved with an earlier version keep what you had. The saved frames are never shifted.

## Standard detection

This check always runs in a flash watch.

![A test flash seen by standard detection in four steps, and the brightness of its centre pixel over time](docs/images/flash-standard-check.png)

*A marked test flash of three frames, added to a real recording. The pictures are drawn from the saved frames with the rules below. Bottom: the pixel stays near its learned brightness, jumps far above the limit, and falls back.*

1. **Learn what is normal.** For every pixel, SeleneWatch keeps an average brightness and the size of its usual ups and downs: its **noise**. New frames count more than old ones. **Reference time** (2 seconds) says how fast old frames lose their weight.
2. **Compare.** On each new frame it asks how far a pixel rose above its average, in units of its own noise. A rise of 6 means six times the usual ups and downs. This is written as 6 σ (*sigma*). Because every pixel has its own noise, the same limit fits quiet and noisy areas.
3. **Mark.** Pixels that rose by **Sensitivity K** or more are marked. K starts at 6. **Measure noise level** shows how low it can go tonight: see [How close to the noise can K go?](docs/noise-level.md)
4. **Join.** Marked pixels that touch, also at the corners, form a **patch**.
5. **Judge the patch.** It must have 8 to 400 pixels (**Minimum patch**, **Maximum patch**), and must not be long and thin (**Maximum box / patch**, 4).
6. **Confirm.** One frame is enough while **Allow a one-frame trigger** is on. If you turn it off, the patch must be there on two frames in a row. Many real flashes would then be missed.

A patch that passes is a candidate, and a clip is saved. The same light triggers once, not on every frame. Two separate flashes on one frame both count. While a flash is lit, its pixels do not change what the detector has learned.

**One bright pixel is not a flash.** With more than a million pixels, some reach 6 by chance or because of a sensor hit. That is why the graph in the panel can cross K without a trigger. The minimum patch size does most of the work here.

**What it misses.** A flash whose light is spread thinly may have only three pixels above K, or none.

## Enhanced flash detection

*Experimental, starts off.* This check helps when a flash has bright pixels, but fewer than the minimum patch.

It takes the brightest places of a frame and looks at 9 × 9 pixels around each. It then asks how well a **small round spot of light** explains what it sees there:

- It tries spots that are 2, 3 and 4 pixels wide.
- It first removes what an even background, a slope, or a small movement of the ground would explain. This matters beside craters and at the edge of the Moon.
- The spot must explain most of what is left, better than a single bright pixel would.
- At least five of the nine pixels in the middle must be clearly brighter, side by side and one above the other. A lone hot pixel fails here.

The result is a **score**. The more light there is in the spot, and the better its shape fits, the higher the score. **Minimum flash score** starts at 20. This is not the same scale as K: a score of 20 does not mean that a pixel rose by 20 σ.

One pixel must still reach K, because the search starts from bright pixels. The enhanced check only replaces the minimum patch size. The mask, the brightness limit, the largest size and the one-frame rule stay as they are. It looks at no more than 128 bright pixels on a frame. The report says so if a frame was too busy.

In the report, **Enhanced** means that only this check found the flash. **Standard + enhanced** means that both did.

## Possible faint flashes

*Experimental, starts on. In the panel: **Faint search (experimental)**.* This search needs no bright pixel at all, and it does not use K.

![A faint test flash: no pixel reaches the limit, but the light of the whole spot stands out](docs/images/flash-faint-check.png)

*A marked test flash of one frame, added to a real recording. No pixel reaches K, so standard and enhanced detection have nothing to start from. Added up, the light of the spot stands out clearly. The search listed this flash with a score of 15.1. The pictures are drawn from the saved frames in a simplified way.*

**The idea.** Noise goes up in some pixels and down in others. When you add up many pixels, most of it cancels. The light of a flash does not cancel. So a spot that is too faint in every single pixel can be clear as a whole.

1. **Work on a smaller picture.** The search halves the picture in both directions, so it is fast enough to run beside the camera.
2. **Learn what is normal,** as standard detection does. It needs 40 frames to start. A **hot pixel** of the camera is always too bright, and while the Moon drifts it would look like a new spot again and again. The search recognizes hot pixels in the first frames and uses the pixels beside them instead. One that appears later, for example when the camera warms up, is recognized after about 200 frames. Until then it can cause a false find.
3. **Add up the light around every place,** giving most weight to the middle of a spot. It uses the width of a star-like point tonight if you have [measured the seeing](MANUAL.md#seeing), and otherwise 5.5 pixels. The measurement also works on the dim, earthlit edge of the Moon. If your picture is much sharper than that, set the width: otherwise real flashes are left out as too sharp. The report tells you when it looks that way.
4. **Look at one frame, and at three frames together,** for flashes that last longer.
5. **Keep what scores 7 or more.** The score compares a spot with the flicker at its own place. In moving air the edge of the Moon and bright craters flicker, so a spot there must stand out more. The search learns this flicker during the watch, over about 300 frames. Until then it assumes some wherever the brightness changes steeply. Where the ground flickers, and at the edge of the Moon, a spot needs a score of up to 8.
6. **Wait for 40 frames, then judge.** By then the search knows whether the light went away, came back or moved. A bright flash may take a second or two to fade, and it may be too bright for the camera at first: such a spot looks wider than a point of light, and the search allows for that.

What cannot be a flash is left out and only counted:

| Left out | Because |
| --- | --- |
| Too sharp | Light through the telescope is blurred. This is a sensor hit |
| Irregular | It does not have the shape of a point of light |
| Moving | Three spots on one line are a satellite, when the light left the place each time. Spots a little too weak to be listed count here too, if they are nearly as strong as the find |
| Lasting | It is still there after the wait, or the place flickered already before |

A frame with more than 25 spots at once is not judged at all: that is a cloud or a knock on the telescope.

**Expect false finds.** The search goes so deep that noise sometimes looks like a flash. This is why the report lists its finds separately and does not count them as triggers. It saves a clip of each find, however many there are, and tells your group. A find becomes interesting when a second telescope has light at the same moment and place, and in a group the other stations look for it at once.

**What your group gets.** The time is that of the first frame with the flash, and the place is that of the brightest one. The strength is the score of this search. It is not comparable with the σ of standard detection, because it counts the light of the whole spot.

It runs with low priority. If the computer is busy, it skips frames rather than disturb the camera, and the report says how many. With a recording it never skips frames. The mask, **Ignore brighter than** and **Margin around it** apply to it as to the other checks, also when you change them during the watch.

**Following the Moon.** With **Stabilize detection against drift/shake** on, the search compares each place on the Moon with itself while the Moon drifts through the picture. Without it, a drift of 1 pixel a frame gave false finds in our tests: 158 in 40 short runs, and none with it.

**Stars.** A star close to the edge of the Moon twinkles, and a bright moment can look like a flash. The search does not know that the spot is outside the Moon. In our real clips this happened twice without stabilization, and not with it: see [Stars beside the Moon](docs/three-searches.md#stars-beside-the-moon).

## What happens after a trigger

SeleneWatch keeps a few seconds of frames in memory all the time. So a clip begins **before** the flash. When the clip is complete, SeleneWatch measures it again, with more time and with frames from after the flash.

**How it behaved.** On how many frames in a row was there light at that place? When was it brightest? Did it stay in place? How much of the light is in one pixel?

| Label in the report | What it means |
| --- | --- |
| **strong candidate** | Light on two or more frames in a row at one place, brightest at the start, alone on the frame, away from the glare |
| **looks like a sensor hit** | One frame only, and sharper than light through the telescope can be, or a streak |
| **moving track** | It lies on the path of something that crossed the Moon |
| **unclassified** | Too little to say. A real flash of one frame ends up here |

**repeats at one place** can stand beside any of these: the same camera pixel fired before in this watch.

**What the neighbours show.** A flash of one frame may have left a little light on the frame before or after, too faint to see. SeleneWatch measures a small spot at that place on the neighbouring frames, and compares it with up to 150 quiet frames of the same clip. If a neighbour stands out by 2 σ, the event is under **Review neighbouring light**. A strong candidate with a neighbour at 4 σ is under **High confidence**.

**What the faint search read.** For a find of the faint search, the same page also shows the readings of the search itself, and marks the frames that its score comes from. When it added up three frames, the two before the trigger are part of the score, so light on them is no second, independent sign.

![Seven frames around a test flash: quiet before, bright on three frames, quiet after](docs/images/manual-flash-evidence.png)

*The **Flash evidence** of a marked test flash. The ring marks the same place on the Moon on every frame. The number below each picture says how far the spot stands out from the quiet frames.*

These labels sort your evening's work. They delete nothing. The manual explains [every part of the report](MANUAL.md#flashes-in-the-nightly-report).

## The check for a partner's flash

When you [watch together](MANUAL.md#watch-lunar-flashes-together-experimental) in the **Recover** role, SeleneWatch does one more kind of search. A partner reports a flash with its time and place on the Moon. Your station then searches its own frames **at that place and time only**.

It can go fainter than the live detection, because it does not have to guard against chance finds in the whole picture for the whole night. To keep it honest:

- It asks for the shape of a point of light, as enhanced detection does.
- It searches quiet frames before and after in exactly the same way. A flash must be at least 1.3 times as strong as the strongest spot found there.
- The more places and frames it searched, the higher the limit.
- It checks that the light follows the Moon and not a fixed camera pixel.

A spot that is stronger than the quiet frames, but not clearly, is reported as **inconclusive**. It does not count as a confirmation. The rules in full are in [COLLABORATIVE_WATCHING.md](COLLABORATIVE_WATCHING.md).

## What was measured

Nobody knows when the next flash comes, so SeleneWatch is tested with flashes drawn into copies of real recordings. This shows how faint a flash can be. It does not show how often a real night brings false finds.

- **Real flashes.** Standard detection with K 6 and the faint search both find the flash in each of four public recordings: NASA's of 17 March 2013, two of the NELIOTA project, and a possible impact of 1 February 2017 from Japan.
- **Bright and long flashes.** Drawn into 20 real clips, from 16 steps high to overexposed and lasting 8 to 45 frames, the faint search listed all 240. Standard detection with K 6 found the 180 that were 40 steps high or more. [Details](docs/fainter-live-detection.md#bright-and-long-flashes-feature-112)
- **Enhanced detection.** Of 304 flashes drawn into real recordings, standard detection found 121. With enhanced detection at a score of 20 it was 149. The same recordings without drawn flashes gave no extra triggers. The gain was largest for flashes two pixels wide: 32 of 58 instead of 13. [Details](docs/matched-flashes.md)
- **Possible faint flashes.** Flashes were drawn into the clips of two real watches, with telescopes of 80 mm and 8 inches. The search listed more than 9 of 10 from a height of 13 brightness steps, out of the camera's 256. In a separate test, the live detection with the settings of those nights needed 48 and 62 steps for the same share. In 6.5 and 12.6 minutes without drawn flashes, the search listed nothing with stabilization on, and one possible flash for each telescope with it off. Both were [faint stars](docs/three-searches.md#stars-beside-the-moon). One frame took about 6 ms. [Details](docs/fainter-live-detection.md)
- **The check for a partner's flash.** It found 99% of drawn flashes whose brightest pixel was 6 times the noise, 89% at 5 times, about half at 4 times, and 9% at 3 times. In 3,340 searches without a flash it found none.

### Which search finds what

All three searches got the same frames: a simulated recording with 1200 flashes, and clips of two real nights with flashes drawn into them. Standard detection had its normal settings (K 6, 8 pixels), then a [measured K](docs/noise-level.md).

| | Simulation | 80 mm, 13 December | 8-inch, 16 December |
| --- | ---: | ---: | ---: |
| Flashes | 1200 | 355 | 526 |
| Standard detection | 1104 | 56% | 51% |
| Standard detection, measured K | 1118 | 84% | 85% |
| Enhanced detection adds | 4 | 0 | 0 |
| Faint search | 1197 | 99% | 98% |
| **All three together** | **1198** | **99%** | **98%** |

**How faint?** On the 8-inch, the faint search found 9 of 10 flashes from a height of 10 brightness steps. Standard detection needed 25, and 16 with the measured K. The two real nights were searched with stabilization on, the simulation without.

**And false finds?** In the same clips without drawn flashes, 9 minutes in all, the faint search listed nothing. Standard detection had 36 moments with a trigger, and 129 with the measured K. Of these, 24 and 48 are the very moments for which the clips had been saved that night.

**First conclusions,** from two nights and one simulation:

- **The faint search is the most sensitive of the three, and the cleanest.** It adds up the light of the whole spot, and it knows what a sensor hit and a satellite look like.
- **Standard detection stays necessary.** It saves the clip and tells your group at once, and it works with colour cameras.
- **Enhanced detection helps with small, sharp flashes,** 2 or 3 pixels wide, and costs almost nothing. On these nights a point of light was 6 to 7 pixels wide. It also does not go together with a low K, because then the noise alone fills the 128 pixels it can look at.

**Where to go from here.** These are ideas, not plans: use the measured width of a point of light to mark sensor hits at once; leave out the tips of the crescent by themselves; give enhanced detection a K of its own. [All numbers](docs/three-searches.md)

### What the searches cost

The searches share large pictures between several processor cores. Measured on one laptop with 16 cores, with stabilization on, with simulated cameras:

| For one frame | 1.2 megapixels | 6.4 megapixels | 9 megapixels |
| --- | ---: | ---: | ---: |
| Stabilization and standard detection | 5 ms | 18 ms | 29 ms |
| Faint search, beside the others | 9 ms | 19 ms | 27 ms |

Enhanced detection added at most 1.5 ms in an earlier measurement. With all of this on, no frame was lost at 30 frames a second with 6.4 megapixels, and at 20 frames a second with 9 megapixels.

Reading recordings of 1280 x 960 pixels, the program managed 184 frames a second with standard detection, and **93 with all three**. The size of the picture matters far more than the choice of searches: a smaller camera area is the best way to gain speed.

**Not known yet:** how many false finds the two experimental checks bring in a whole night, and how the group check works between separate telescopes on a real night.

## What it cannot tell you

- **That it was an impact.** One telescope cannot prove that. A flash is confirmed when another observer, at another place, recorded it at the same moment.
- **That nothing happened.** A flash can be too faint, on the sunlit side, under the mask, or in a moment that was not recorded.
- **How large the meteoroid was.** The report gives the flash's brightness in camera units. For a magnitude you must compare it with stars of known brightness.

An exact clock matters as much as the detection: other observers compare the time. See [Your site and instrument](MANUAL.md#14-your-site-and-instrument).

## For developers

| Part | Code | Notes and tests |
| --- | --- | --- |
| Standard detection | `src/detection/flash_detector.cpp` | [detector-baseline.md](docs/detector-baseline.md) |
| Starting values | `src/detection/target_defaults.h` | |
| Noise level, for K and the minimum patch | `src/detection/noise_level.cpp`, `src/autotune/auto_tune_watch.cpp` | [noise-level.md](docs/noise-level.md) |
| Enhanced detection | `src/detection/flash_match.cpp`, `flash_spot_fit.h` | [matched-flashes.md](docs/matched-flashes.md) |
| Possible faint flashes | `src/detection/faint_flash_search.cpp`, `src/session/faint_flash_watch.h` | [fainter-live-detection.md](docs/fainter-live-detection.md), and the earlier experiment in [faint-flashes.md](docs/faint-flashes.md) |
| Comparison of the three searches | | [three-searches.md](docs/three-searches.md) |
| Width of a point of light, from the Moon's edge | `src/sky/point_spread.cpp` | |
| Check for a partner's flash | `src/recording/collab_recovery_checker.cpp` | [COLLABORATIVE_WATCHING.md](COLLABORATIVE_WATCHING.md) |

The methods come from the papers listed in the README under [Detecting changes in the image](README.md#detecting-changes-in-the-image).
