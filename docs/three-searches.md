# What each of the three flash searches finds, and what it costs

Measured on 26 December 2026 with standard detection, [enhanced detection](matched-flashes.md) and the [search for possible faint flashes](fainter-live-detection.md) on the same frames. How they work is in [FLASH_DETECTION.md](../FLASH_DETECTION.md).

## In short

- **The faint search found by far the most,** in the simulation and in real clips of two nights, and it listed almost nothing false.
- **Standard detection** finds everything that is bright enough. With a [measured K](noise-level.md) it gets much closer to the faint search, at the price of more clips.
- **Enhanced detection added almost nothing** here: 4 of 1200 flashes in the simulation and none in the real clips. It also costs almost nothing.
- **Bright and long flashes** were a weak point of the faint search. That is [corrected](#bright-and-long-flashes).

## A simulated recording

20 minutes at 60 frames a second, 960 x 960 pixels, 1200 flashes of one frame, about 3 pixels wide, with noise and moving air. The whole disc is evenly lit, as by earthshine; there is no sunlit side. **Ignore brighter than** was **Off**, so the whole disc was searched. The clock in the corner was masked. The faint search was set to a width of 3.3 pixels.

| Height of the flash, of 256 steps | 10-19 | 20-29 | 30-59 | 60-99 | 100-200 | All |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Flashes | 55 | 62 | 192 | 235 | 656 | 1200 |
| Standard, K 6, 8 px | 0 | 25 | 188 | 235 | 656 | 1104 |
| Standard, measured K 7.8, 4 px | 0 | 36 | 191 | 235 | 656 | 1118 |
| Standard + enhanced, K 6 | 0 | 26 | 191 | 235 | 656 | 1108 |
| Faint search | 54 | 61 | 192 | 234 | 656 | 1197 |
| **All three together, K 6** | 54 | 61 | 192 | 235 | 656 | **1198** |

No search had a find that was not a flash.

The faint search is shown as it is since [Feature-114](fainter-live-detection.md#a-lower-limit-on-calm-ground-feature-114). Before, it listed 1193.

**Why three are missing.** All three together list 1198, the faint search alone 1197. The three flashes that the faint search does not list:

- **One is too faint for its place.** It is only 10 steps high, and it lies beside a sharp, dark groove. In the moving air this place flickers nearly twice as much as ordinary ground. Its score was 5.1, and a find needs 7. The other 16 flashes with 10 or 11 steps are all listed.
- **Two are at the very edge of the Moon.** The simulated moving air makes the edge flicker there all the time, so a spot must stand out more. They were bright enough elsewhere, 29 and 61 steps. Standard detection found the brighter one, and with the measured K also the other.

**Why the limit is not lower still.** The best spot that was no flash had a score of 6.7. These are the spots from each score on that are no flash, in the 20 minutes:

| Score from | 5 | 5.5 | 6 | 6.5 | 7 |
| --- | ---: | ---: | ---: | ---: | ---: |
| No flash | 4844 | 654 | 69 | 8 | 0 |

## Flashes drawn into real clips

The same flashes were drawn into 65 clips of two nights and given to all searches: 5.5, 7 or 8.5 pixels wide, half on one frame and half fading over three, at least 60 pixels from the border of the picture. Only flashes on ground below the 30% limit count. Stabilization was on.

**80 mm, 13 December**, 355 flashes

| Height in steps | 8 | 10 | 13 | 16 | 20 | 25 | 32 | 40 | 60 | All |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| K 12.9, 2 px, enhanced (used that night) | 0% | 0% | 0% | 0% | 0% | 3% | 38% | 100% | 100% | 31% |
| Standard, K 6, 8 px | 0% | 0% | 2% | 15% | 74% | 97% | 100% | 100% | 100% | 56% |
| Standard, measured K 3.5, 7 px | 9% | 43% | 96% | 100% | 100% | 100% | 100% | 100% | 100% | 85% |
| Faint search | 97% | 100% | 98% | 100% | 100% | 100% | 100% | 100% | 100% | 99% |

**8-inch, 16 December**, 528 flashes

| Height in steps | 8 | 10 | 13 | 16 | 20 | 25 | 32 | 40 | 60 | All |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| K 12.9, 2 px, enhanced (used that night) | 0% | 0% | 0% | 0% | 0% | 0% | 0% | 0% | 98% | 18% |
| Standard, K 6, 8 px | 0% | 0% | 0% | 0% | 0% | 13% | 87% | 100% | 100% | 36% |
| Standard, measured K 3.6, 6 px | 0% | 0% | 10% | 48% | 98% | 100% | 100% | 100% | 100% | 65% |
| Faint search | 88% | 98% | 100% | 100% | 100% | 98% | 98% | 100% | 100% | 98% |

With enhanced detection on, the two standard rows stay exactly the same. The faint search was set to 7 pixels. With its normal 5.5 it found 99% and 98%.

**In the same clips without drawn flashes**

| | 80 mm, 3.9 minutes | 8-inch, 5.0 minutes |
| --- | ---: | ---: |
| K 12.9, 2 px, enhanced | 29 moments with a trigger | 33 |
| Standard, K 6, 8 px | 21 | 13 |
| Standard, measured K | 220 | 19 |
| Faint search, 5.5 px | 1 | 0 |

These clips were saved because something had triggered, so a quiet part of a night has fewer.

## Bright and long flashes

The flashes above last one to three frames. A bright impact can take a second or more to fade, and it can be too bright for the camera at first. The faint search threw many of those away, and all long ones that were overexposed: it took them for a satellite, or for flickering ground. Standard detection found every one of them from 40 steps up.

Since [Feature-112](fainter-live-detection.md#bright-and-long-flashes-feature-112) the faint search lists them too. Of 240 flashes drawn into 20 real clips, 16 to 400 steps high and 8 to 45 frames long, it listed all. Standard detection with K 6 found 180: all but the 60 that were 16 steps high.

**Real flashes.** Four public recordings show a flash that others reported. Standard detection with K 6 and the faint search both find all four. Before the correction the faint search missed one of them, and a second one when it was told the right width.

The tables on this page did not change with that correction.

## Why enhanced detection adds so little

- **It was made for small, sharp flashes.** [Its own test](matched-flashes.md) had flashes down to 2 pixels wide. On these nights a point of light was 6 to 7 pixels wide, and such a flash either has enough bright pixels for standard detection, or no bright pixel at all.
- **It does not go together with a low K.** It starts from single bright pixels and looks at the 128 brightest of a frame. At K 3.5 the noise alone gives more than that: in all clips of the two nights, 67% and 75% of the frames had more.

## All clips of the two nights again

All 167 clips were searched with all three searches: K 3.5 with 7 px and K 3.6 with 6 px, and the faint search with widths of 3.5, 5.5 and 7 pixels.

**No spot looked like a flash.** Of the 562 triggers of standard detection, two also passed the enhanced check, and none came from enhanced detection alone. They were:

| | 80 mm, 56 clips | 8-inch, 111 clips |
| --- | ---: | ---: |
| The tips of the bright crescent, or its glare at the border of the picture | 363 | 0 |
| Something moving | 66 | 3 |
| Too sharp for light through the telescope, or irregular | 41 | 72 |
| Looked at one by one: sensor hits, satellites, the flickering edge of the sunlit side, the border of the picture | 8 | 9 |

This search was made just before a [correction of the stabilization](#a-correction-found-on-the-way). With it, 13 December has somewhat fewer triggers.

**Sharpness decides.** Satellites show how wide a point of light really was: 6.2 pixels across their trail with the 80 mm, about 7 with the 8-inch. Five bright spots of one frame, which had looked the most promising before, were about 1.5 to 2.3 pixels wide. Light from the Moon cannot be so much sharper than the rest of the picture. They were most likely sensor hits.

The clips are only the few seconds around each trigger of those nights. What did not trigger was not saved, so this says nothing about the rest of the time.

## Stars beside the Moon

In the tables above, the faint search has one find that was not a drawn flash. It lies at the dark edge of the Moon. A second look at it, and at the next best spots below the limit of 8, showed what they are: **faint stars.** Since Feature-114 the limit is 7 on calm ground, and in all 167 clips the search lists two of these stars by itself.

![Three stars reach the dark edge of the Moon and disappear behind it](images/stars-at-the-edge.png)

*Real recordings of two nights. Each picture is the mean of 80 frames, slightly smoothed, enlarged and brightened. The earthlit Moon is grey, the sky is black.*

On a single frame such a star is hidden in the noise. When it twinkles, it stands out for one or a few frames, just like a faint flash. The Moon moves in front of the stars, so each of them came closer to the edge from clip to clip and was gone afterwards. The second one disappeared during a clip: its light stops from one frame to the next.

**How to recognize one.** The place is at the edge of the Moon or outside, and the spot comes back at the same place. The sum of many frames shows it as a steady point. The search looks at the sky beside the Moon too, and it does not know where the Moon ends.

Standard detection with the measured K also triggered on the first star several times.

## The margin around the bright area

The faint search used to leave out at least 12 pixels around the bright area, whatever was set. Since [Feature-113](../implemented%20features.md#feature-113--the-faint-search-always-saves-clips-and-one-margin-for-all-three-checks) it takes the same **Margin around it** as the other two. All 167 clips without drawn flashes, limit 30%, 5.5 px:

| Margin | 12 px | 8 px (at the start) | 4 px | none |
| --- | ---: | ---: | ---: | ---: |
| Possible flashes listed | 2 | 2 | 3 | 5 |

The two finds with 12 and 8 pixels are two of the stars above.

## A higher brightness limit

Every third clip of 13 December, 2.5 minutes, moments with a trigger or a find:

| **Ignore brighter than** | 15% | 30% | 40% | 60% |
| --- | ---: | ---: | ---: | ---: |
| Standard, K 6, 8 px | 11 | 17 | 25 | 48 |
| Standard, K 3.5, 7 px | 45 | 143 | 232 | 344 |
| Faint search | 1 | 1 | 1 | 1 |

Beside a sunlit crescent the limit is needed for standard detection. The faint search does not mind, because it compares each place with its own flicker.

## A correction found on the way

One of the group tests with simulated telescopes saved a clip without a flash. The drawn Moon had moved by 0.02 pixels, but the stabilization thought that it had jumped by 2, and bright edges looked like flashes.

It follows a patch of the picture, and it worked out the place between two pixels separately for left-right and up-down. That goes wrong when the patch holds a slanted edge, such as the edge of the Moon. Now it looks at both directions together:

| Drawn Moon, 3 minutes, three noise patterns | Typical error (rms) before | now | Jumps of more than 0.7 px before | now |
| --- | ---: | ---: | ---: | ---: |
| 30 mm | 0.51 px | 0.11 px | 67 to 71 | 0 |
| 100 mm | 0.33 px | 0.10 px | 30 to 42 | 0 |
| 200 mm | 0.30 px | 0.12 px | 18 to 24 | 0 |
| 250 mm | 0.05 px | 0.04 px | 0 | 0 |

In the clips of 13 December without drawn flashes, standard detection with K 6 had 21 moments with a trigger instead of 28. The 8-inch clips of 16 December did not change. All tables on this page are with the correction, except the one of all clips and the times below. The simulated recording was searched without stabilization.

## What the searches cost

Mean time for one frame on one laptop (AMD Ryzen 9 9955HX, 16 cores), stabilization on. Standard and enhanced detection share one thread, the faint search has its own.

| | 1280 x 960 | 2560 x 1920 |
| --- | ---: | ---: |
| Stabilization | 0.7 to 4.5 ms | 0.7 ms |
| Standard detection | 7 to 10 ms | 36 ms |
| Enhanced detection, in addition | 0 to 1.5 ms | less than 1 ms |
| Faint search, on its own thread | 6 ms | 25 ms |

The large picture was put together from four copies of a small one, so its stabilization time is only a rough guide.

**Frames a second.** The whole program, reading a quiet recording of 1280 x 960 pixels from the disk:

| | Frames a second |
| --- | ---: |
| Standard | 87 |
| Standard + enhanced | 85 |
| All three | 67 |
| All three, K 3.6 with 6 px | 65 |

So all three together keep up with 30 frames a second with room to spare, and with 60 only just. For 2560 x 1920 pixels the times above allow about 27 frames a second. A slower computer needs more time. In the live window, watch the processing share in the status bar. When it is too much, the faint search skips frames first, and the report counts them.

## What this suggests

First conclusions from two nights and one simulation, not rules:

1. **Use the faint search.** It finds the most, costs little and adds almost no false finds. Since Feature-112 it is on from the start.
2. **Keep standard detection.** It saves the clip and tells your group at once. The faint search decides a second later. It saves clips too, but tells nobody.
3. **Enhanced detection is for very sharp pictures,** with a point of light of 2 or 3 pixels. It costs so little that it can stay.

A flash that several searches find is saved once.

**Ideas for later,** none of them decided:

- Let the faint search tell the group. It is now the more sensitive and the cleaner of the two.
- Recognize a star beside the Moon: a spot outside the edge, or one that the sum of many frames shows all the time.
- Use the measured width of a point of light during the watch, so that sensor hits are marked at once.
- Leave out the tips of the bright crescent by themselves. They gave three quarters of all triggers in the clips of 13 December.
- Give enhanced detection a K of its own.
- Give the faint search a higher brightness limit than standard detection. Flashes on the ground between the two limits must be tested first.

## What this does not show

- **A whole night.** All numbers without flashes come from minutes, not hours.
- **Real flashes,** apart from the four recordings. The drawn ones have the ideal shape.
- **Other telescopes.** Both nights had soft pictures. With sharper ones enhanced detection may do better.
