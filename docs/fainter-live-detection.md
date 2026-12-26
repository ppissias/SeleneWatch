# Could live detection find fainter flashes?

*Measured on 23 December 2026 for Feature-97, with a test script. On 24 December the maintainer had the search built into the program (Feature-100). [What the built search does on the same clips](#the-search-in-the-program-feature-100) is at the end.*

In Watch together, a station that is told about a flash finds it in its own frames although it is too faint for its live detection. The question was whether the same kind of search could work live, on the whole picture and without being told, and how many false alarms that would bring.

**In short.** On two real watches, a search for the shape of a flash finds flashes that are about three times fainter (1.1 to 1.4 magnitudes) than the live detection finds with the settings of those nights. False alarms were few, but only six minutes of film were available. That is too short to say how many there would be in a night.

## What was measured

- **Recordings:** the maintainer's earthshine clips of 13 December (80 mm, 56 clips) and 16 December (8-inch, 111 clips), ASI120MM Mini, 30 fps, 8 bits. Only read.
- **Which part:** the 2.3 s before the first trigger of each clip, after 2 s of learning. Together that is 2.1 and 4.2 minutes.
- **Drawn flashes:** on one frame each, 3, 4.5 or 7 pixels wide, at random places on the earthlit side, from 4 to 80 brightness steps (of 255) high. Different places were used for the two methods.
- **Live detection:** the program's own detector (`SeleneWatchProbe flash-bench`) on every second clip. No lock box was drawn, so on the 8-inch it ran without stabilization.
- **The search for the shape:** a test script. It subtracts the learned background, divides by each pixel's noise, and compares every place with spots 3, 4.5 and 7 pixels wide. The score is the brightness of the whole spot in multiples of its noise. At least 3 of the 9 central pixels must stand out by 2.5 times the noise, against cosmic rays.
- **Left out in both:** everything above 15% of full scale, as in the settings of those nights.

## Results

The columns "from" give the height in brightness steps from which 9 of 10 one-frame flashes were found. Smaller is better.

| Method | 80 mm: from | 80 mm: false alarms | 8-inch: from | 8-inch: false alarms |
| --- | ---: | --- | ---: | --- |
| Live, settings of those nights (K 12.9, 2 pixels, enhanced at 20) | 48 | 0 (see below) | 62 | 0 (see below) |
| Live, the program's defaults (K 6, 8 pixels) | 38 | 29 in 1.0 min, all in 2 of 28 clips | 54 | 0 in 2.1 min |
| Live, K 9, 2 pixels, enhanced | 35 | 38 in 1.0 min | 48 | 1 in 2.1 min |
| Live, K 7, 2 pixels, enhanced | 28 | 395 in 1.0 min | 38 | 3 in 2.1 min |
| Live, K 6, 2 pixels, enhanced | 25 | 1,523 in 1.0 min | 31 | 13 in 2.1 min |
| Shape, score above 10 | 18 | 1 in 2.1 min | 22 | 1 in 4.2 min |
| Shape, score above 8 | 15 | 0 in 2.1 min | 17 | 3 in 4.2 min |

- For the search for the shape, the table counts single spots. In the 80 mm, three clips had an object crossing the Moon, which the script recognizes by its straight line. The tip of the crescent, a bright piece of ground that flickers, is left out as if it were masked.
- In the 80 mm a single spot appears at a score above 10 and not above 8, because with fewer points a line is no longer recognized as one.

## What this does not show

- **No rate for a night.** Three false alarms in 4.2 minutes can mean anything from 9 to 125 in an hour.
- **The zeros in the first row prove little.** The clips begin 5 s before the first trigger, so with those settings nothing could be found there.
- **The drawn flashes have the ideal shape** that the script looks for. Real ones, through moving air, will be found a little less well. The live detection was tested with the same kind of spots.
- **The script does not follow the Moon's drift** and says nothing about the time that such a search needs in the program at 30 fps.
- An [earlier study](faint-flashes.md) tried to add fainter spots to the present detector on other recordings and found little gain. It checked at most 128 places per frame and kept the strict shape checks and the score of 20.

## If this is to be used

The honest next step is a whole night in which the search only writes down what it would have found: no clips, no reports to a group. That gives the number of false alarms per hour and the computing time. Only then can a threshold be chosen.

## The search in the program (Feature-100)

*Measured on 24 December 2026 with `SeleneWatchProbe faint-search`, on all 167 clips of the same two watches, from start to end.*

The built search uses one width (5.5 pixels), a score from 8, and one frame or the sum of three. It then sorts what it finds. Only what is left as **possible** goes to the nightly report.

| | 80 mm, 6.5 min | 8-inch, 12.6 min |
| --- | ---: | ---: |
| Possible faint flashes | 1 | 1 |
| Too sharp for light through the air (particles) | 57 | 147 |
| Irregular (tracks) | 1 | 10 |
| Moving in a line (satellites, one row for each part of a track) | 8 | 3 |
| Stayed, or flickers before and after | 7 | 2 |

Both possible ones are most likely flicker of bright ground. The 80 mm one is at a place that flickered through the whole clip.

**Are real flashes thrown away with the rest?** Flashes of known height were drawn into 28 clips of the 80 mm and 27 of the 8-inch, half on one frame and half fading over three. They were 4, 5.5 or 7 pixels wide and lay on ground darker than the brightness limit.

| Height, in brightness steps | 80 mm: listed | 8-inch: listed |
| ---: | ---: | ---: |
| 10 | 50 of 93 | 33 of 71 |
| 13 | 77 of 92 | 57 of 88 |
| 16 | 61 of 62 | 81 of 89 |
| 20 | 96 of 96 | 66 of 66 |
| 25 to 200 | 489 of 489 | 466 of 470 |

So the built search is about as good as the script: 9 of 10 from a height of 16. The live detection with the settings of those nights needed 48 and 62 (measured with other drawn flashes, all on one frame). The narrowest flashes (4 pixels) are the ones missed first. The four bright ones missed on the 8-inch were taken for something else.

One frame takes about 6 ms on the maintainer's PC, with six searches running at once. At 30 frames in a second there are 33 ms.

**What this does not show.** The rules were made and adjusted on these same clips, so another night can bring more false finds. Two finds in 19 minutes can also mean anything from about 1 to 23 in an hour. The clips are not a random part of the night either: each was saved because something triggered. The drawn flashes have the ideal shape. A whole night with the search switched on is still needed.

## Learning the flicker at each place (Feature-108)

*Measured on 26 December 2026.*

Moving air makes steep changes of brightness flicker, so a spot there must stand out more. Until now the search assumed how much, from the steepness alone. In a simulated recording this took a quarter to a third of the score away on ordinary ground that hardly flickered at all. Now the search measures the flicker at each place, over about 300 frames, and starts with the assumed one.

**Drawn flashes on real clips,** 56 of the 80 mm and 55 of the 8-inch, the same flashes for both versions, score from 8, 5.5 px:

| Height, in brightness steps | 80 mm: before | 80 mm: now | 8-inch: before | 8-inch: now |
| ---: | ---: | ---: | ---: | ---: |
| 8 | 25 of 80 | 36 of 80 | 6 of 73 | 15 of 73 |
| 10 | 42 of 66 | 51 of 66 | 30 of 74 | 40 of 74 |
| 13 | 61 of 69 | 65 of 69 | 44 of 63 | 56 of 63 |
| 16 | 78 of 79 | 78 of 79 | 57 of 58 | 58 of 58 |
| 20 and more | 492 of 493 | 492 of 493 | 425 of 426 | 426 of 426 |

In the same clips without drawn flashes, 13 minutes in all, both versions listed the same single possible flash. Half of the clips were used only for this check, after the change was made.

**A simulated recording** of 20 minutes with 1200 one-frame flashes, 3.3 px, clock masked:

| | Listed before | Listed now | No flash, now |
| --- | ---: | ---: | ---: |
| **Ignore brighter than** 30% | 1130 | 1167 | 0 |
| Without that limit | 1152 | 1194 | 1 |

One frame takes about as long as before.

**What this does not show.** The false finds of a whole night. And in the first seconds the search still works with the assumed flicker, so a clip or a short recording gains less than a long watch.

## Bright and long flashes (Feature-112)

*Measured on 26 December 2026.*

The search was made for faint, short flashes. Before it was switched on from the start, it was tested with bright and long ones. It threw many of them away, although it had seen them:

| Drawn into 24 real clips | Listed before |
| --- | ---: |
| 16 and 40 steps high, up to 45 frames long | all |
| 120 steps, 20 frames | 21 of 24 |
| 120 steps, 45 frames | 15 of 24 |
| Overexposed, 8 frames | 17 of 24 |
| Overexposed, 20 or 45 frames | 0 of 48 |

Four causes, and what changed:

- **An overexposed spot is wider than a point of light,** so its shape did not fit. When the camera's range is full, two and three times the width are tried too.
- **The flash itself looked like flickering ground.** The search asks whether a place was restless before. It now leaves out the frames on which the flash was lit. When the light lasts longer than 10 frames, only the frames before it count.
- **A flash that shakes in moving air looked like a satellite,** because its spots lie on a short line. A line now counts only when it carried the light away from the place. A flash stays lit where it is.
- **A long flash was compared with itself.** The background of a spot now comes from the frames before the flash.

**After the change:**

| | Before | Now |
| --- | ---: | ---: |
| Bright and long flashes, drawn into 20 real clips: 16, 40, 120 and 400 steps high, 8, 20 and 45 frames long | see above | 240 of 240 |
| Faint and short flashes, drawn into 56 real clips: 80 mm | 240 of 244 | 240 of 244 |
| The same: 8-inch | 490 of 526 | 490 of 526 |
| Simulated recording, limit 40% | 1193 of 1200 | 1193 of 1200 |
| All 167 clips of the two nights without drawn flashes, 22.9 minutes: possible flashes | 1 | 1 |

**Four public recordings of real flashes** were searched with widths of 3.6, 5.5 and 7 px and without a brightness limit. All four flashes are listed with each width: NASA's of 17 March 2013, two of the NELIOTA project, and a possible impact of 1 February 2017 from Japan. Before, one of the NELIOTA flashes was never listed, and NASA's only with a width that was too large.

**The brightness limit.** With **Ignore brighter than** switched off, this search quietly used 15%. Now off means off here too. In the 167 clips without drawn flashes it then listed 6 possible flashes instead of 1. That one was later seen to be a [star at the edge of the Moon](three-searches.md#stars-beside-the-moon).

**What this does not show.** The false finds of a whole night. And the four real flashes are bright: they say nothing about the faintest that can be found.

## A lower limit on calm ground (Feature-114)

*Measured on 26 December 2026.*

A find needed a score of 8 everywhere. In the simulated recording the best spot that was no flash had 6.7, so there was room. But simply taking 7 brought new false finds in the real clips: sunlit points at the very tip of the bright crescent, which flicker in the moving air, and a satellite whose other spots were too weak to give it away.

**What changed:**

- **On calm ground a score of 7 is enough.** Where the ground flickers more than plain noise, the limit rises to 8 with the flicker. At the edge of the Moon it is 8 from the start. The search knows the edge by its steepness: in the simulation it is 11 to 13 times the noise there, and at most about 3 inside the disc.
- **Weak spots show that something moves.** Spots from a score of 6 are remembered, but never listed. Two of them on one line with a find make it a satellite, when they are at least 85% as strong as the find. From a score of 8 on, a spot always counts, as before. Without the 85%, weak blotches of a compressed video took away one of the four public flashes.
- **The least flicker** that the search believes in went from 0.5 to 0.65 (as a variance). A place that is measured too calm would give a noise spot too high a score.

| | Before | Now |
| --- | ---: | ---: |
| Simulated recording, 1200 flashes, no brightness limit | 1193 | 1197 |
| No flash in it | 0 | 0 |
| Drawn into 19 real clips, 80 mm | 263 of 291 | 269 of 291 |
| Drawn into 37 real clips, 8-inch | 513 of 602 | 544 of 602 |
| Of these, 8 to 13 steps high, both telescopes | 141 of 251 | 178 of 251 |
| Bright and long flashes (as in Feature-112) | 240 of 240 | 240 of 240 |
| The four public flashes | 4 | 4 |
| All 167 real clips without drawn flashes, 19.1 minutes | 1 star | 2 stars |

One frame takes as long as before.

**What was tried and left out:**

- **Taking away the shift of the moving air** at each place before the search. It lowered the noise of the simulated recording, but it found nothing more in the real clips, and it took about half as much time again.
- **Weights for a fading flash** instead of the plain sum of three frames. It found 6 more of 893 drawn flashes. They had been drawn to fade in just this way.

**What this does not show.** The false finds of a whole night. From the noise of the simulated recording, a limit of 7 lets about one noise spot through in three hours at 30 frames a second. That is an estimate, not a measurement.

## The search follows the Moon (Feature-115)

*Measured on 26 December 2026.*

The search compared each place of the **camera** with itself. When the Moon drifts, a crater moves over the place, and a flash has to stand out from that too. A group test with a drawn, drifting Moon missed a flash for this reason.

**What changed.** With **Stabilize detection against drift/shake** on, the search gets the same shift as the live detection. What it has learned, brightness, noise and flicker, now belongs to a place on the **Moon**. The frame itself is not shifted: the learned picture is read at the right place between its pixels and subtracted. The mask and the border stay with the camera. When the Moon moves far, new ground comes into view, and the search learns it for 40 frames before it looks there.

| | Without following | Following |
| --- | ---: | ---: |
| Real clips made to drift by 0.03, 0.3 and 1 pixel a frame, 120 runs: false finds | 170 | 0 |
| Drawn flashes found in them | 112 of 120 | 116 of 120 |
| Drawn into 19 real clips, 80 mm, hardly drifting | 269 of 291 | 268 of 291 |
| Drawn into 37 real clips, 8-inch, hardly drifting | 544 of 602 | 541 of 602 |
| Bright and long flashes | 240 of 240 | 240 of 240 |
| All 167 real clips without drawn flashes, 19.1 minutes | 2 stars | nothing |
| Simulated recording, 1200 flashes | 1197, no false find | 1196, no false find |

So it helps when the Moon drifts, and it neither helps nor harms much when the Moon stands still. The search takes as long as before, about 6 ms for one frame.

**What was tried and left out:** smoothing the shift over a few frames gave no gain, and neither did a stricter rule for ground that is over the brightness limit only now and then. The margin of 8 pixels does that already.

**What this does not show.** A whole night with a mount that drifts. The drift was made from real clips by moving the part of the picture that was used.
