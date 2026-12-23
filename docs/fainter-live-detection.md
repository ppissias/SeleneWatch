# Could live detection find fainter flashes?

*Measured on 23 December 2026 for Feature-97. Nothing in the program was changed. Whether anything changes is the maintainer's decision.*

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
