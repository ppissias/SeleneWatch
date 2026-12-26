# How close to the noise can K go?

*Measured on 26 December 2026 for Feature-109.*

A low **Sensitivity K** finds fainter flashes, but below some value the noise itself triggers. SeleneWatch can now measure where that is, and offer a K and a minimum patch just above it. This page shows how, and what was measured.

**In short.** On two real nights the measured settings (K 3.5 to 3.6 with 6 or 7 pixels) found 9 of 10 drawn flashes from a height of about 20 brightness steps, out of the camera's 256. The normal settings (K 6, 8 pixels) needed 32 to 40, and the settings used on those nights 60. The price is more clips of other things.

## How the noise is measured

On every frame, some pixels stand out by chance, and some of them touch. For each patch size, SeleneWatch notes the highest K at which such a patch still holds together. This is the K at which the noise would just trigger on that frame.

The noise gives nearly the same value on every frame. A flash, a satellite or a bird gives a much higher one, but on few frames. So:

1. The middle half of all frames says how high the noise usually reaches and how much that varies. The usual law for the largest of many chance values (Gumbel's) then gives the K that even noise passes about once a minute.
2. Frames above that K hold an event. They are left out, and the K is worked out once more. This is the **noise level**.
3. The offered K is 1.0 above the noise level, and never below 3.5. Lower values were not tested.

For **Flashes** it does this for patches of 4 to 8 pixels and offers the pair that lets the faintest flash trigger, for the width of a point of light that you measured (otherwise 5.5 pixels).

The measurement does not depend on the K that is set: started from K 3.5, 6 and 12.9, it gave the same result.

## Noise levels

| Recording | 4 px | 5 px | 6 px | 8 px | Offered |
| --- | ---: | ---: | ---: | ---: | --- |
| 80 mm, 13 December, 48 clips | 3.3 | 2.9 | 2.7 | 1.8 | K 3.5, 7 px |
| 8-inch, 16 December, 48 clips | 3.2 | 2.8 | 2.6 | 1.8 | K 3.6, 6 px |
| Simulated, 1200 flashes, with moving air, 3.3 px | 6.7 | 6.4 | 6.3 | 6.3 | K 7.8, 4 px |

1.8 means that the noise never came near a K that matters.

**Events hardly raise it.** In a test with a bright flash on every sixth frame, the level changed by less than 0.4. In a real clip in which something crossed the Moon it was 4.6 for 4 pixels. Without step 2 it would have been 13.

## Why 1.0 above

Moving air is not even. It comes in bursts that a short measurement may miss. The K from one stretch of about 20 seconds was tried on all other clips of the same night, in the quiet time of the clips (about 2 minutes for each night). Three clips of 13 December with much larger changes (K 5 or more with 5 pixels) were left out.

| K above the level, 5 px | 13 December: noise triggers in a minute | 16 December |
| ---: | ---: | ---: |
| 0.4 | 3.7 | 0 |
| 0.6 | 2.6 | 0 |
| 0.8 | 1.1 | 0 |
| 1.0 | 0.25 | 0 |
| 1.2 | 0 | 0 |

A K that is 0.5 higher needs a flash that is about 14% brighter. That is little for a night without hundreds of useless clips.

## What it finds

Flashes of known height were drawn into 24 clips of each night, half on one frame and half fading over three, 4 to 7 pixels wide. Everything above 15% of full scale was left out, as on those nights. Triggers are those in the same clips without drawn flashes, 3.3 and 3.2 minutes, for any reason.

**80 mm, 13 December**

| Settings | 16 steps | 20 | 25 | 32 | 40 | 60 | Triggers | outside the three busiest clips |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| K 12.9, 2 px, enhanced (used that night) | 0 of 28 | 0 of 34 | 0 of 29 | 0 of 27 | 1 of 21 | 30 of 30 | 24 | 17 |
| K 6, 8 px (normal) | 0 of 28 | 0 of 34 | 10 of 29 | 24 of 27 | 20 of 21 | 30 of 30 | 8 | 3 |
| **K 3.5, 7 px (measured)** | 19 of 28 | 31 of 34 | 29 of 29 | 27 of 27 | 21 of 21 | 30 of 30 | 74 | 19 |
| K 4.0, 5 px | 16 of 28 | 31 of 34 | 29 of 29 | 27 of 27 | 21 of 21 | 30 of 30 | 80 | 22 |

**8-inch, 16 December**

| Settings | 16 steps | 20 | 25 | 32 | 40 | 60 | Triggers | outside the three busiest clips |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| K 12.9, 2 px, enhanced (used that night) | 0 of 28 | 0 of 24 | 0 of 26 | 0 of 23 | 0 of 34 | 23 of 25 | 99 | 21 |
| K 6, 8 px (normal) | 0 of 28 | 0 of 24 | 0 of 26 | 14 of 23 | 32 of 34 | 24 of 25 | 10 | 3 |
| **K 3.8, 6 px (near the measured one)** | 8 of 28 | 20 of 24 | 25 of 26 | 23 of 23 | 34 of 34 | 24 of 25 | 17 | 9 |
| K 3.5, 7 px | 13 of 28 | 21 of 24 | 25 of 26 | 23 of 23 | 34 of 34 | 24 of 25 | 17 | 9 |

In the simulated recording the noise of the moving air is high, and little can be gained: in 240 flashes, K 7.9 with 4 px found 215 and the normal settings 213, both without any other trigger. There the [faint search](fainter-live-detection.md) finds much more.

**Shadows and crossings.** In three recordings of the sunlit Moon the measured K was 9.8, 11.0 and 13.1, close to the normal 12. In two of them neither K triggered. In the third, the lower K found one more dark spot, 46 times the noise.

## What this does not show

- **A whole night.** The quiet time was about 2 minutes for each night. Not one trigger in 2 minutes can still mean one or two in a minute.
- **The clips are not a random part of the night.** Each was saved because something triggered.
- **The drawn flashes have the ideal shape.** Real ones will be found a little less well.
- **The seeing changes.** A level measured in the evening may not fit later.
