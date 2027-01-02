# SeleneWatch release notes

The newest release comes first. Each release is tagged `vYYYY.MM-NN` and published on the [releases page](https://github.com/ppissias/SeleneWatch/releases). The [User Manual](MANUAL.md) describes every control in full.

---

## 2027.01-01 (draft, not released yet)

> **Draft of 2 January 2027.** It says what was built since 2026.12-04. Before a release: decide whether **Polar alignment** and **Go to…** stay switched off for real mounts, as this text says (in the source they are switched on for the maintainer's test), run the complete regression test, and set the date.

This version is mostly about **meteors**: focusing the lens, catching fainter ones, and keeping the right videos. It can also record **asteroid occultations**, and a time-lapse of a planet can show its **moons**.

### Highlights

- **Fainter meteors (experimental).** A second search looks at every frame for a faint light that moves on evenly. On 296 saved clips it found 18 meteors that nobody had noticed before.
- **Focus a wide lens with a star.** SeleneWatch finds a star and a fitting exposure. You turn the lens and read whether the star gets sharper or wider.
- **Only keep meteors does what it says.** The filter had kept nearly every video. Now only likely meteors keep theirs, and it recognises more of them.
- **Meteors are followed from beginning to end.** SeleneWatch traces the light through the clip, also on frames where it was too faint to be detected.
- **Asteroid occultations.** Type the star of the prediction. SeleneWatch finds it in the picture, shows its name and records the minutes around the event. *Not yet tried on a real star.*
- **A planet and its moons in one time-lapse.** Each interval can have a second, longer exposure for the moons, and the two are joined afterwards. *Not yet tried on a real planet.*

The **polar alignment assistant** and **Go to…**, which now also knows the planets, are still under test for real mounts and stay switched off. You can practise both indoors.

### If you used an earlier version

- **Only keep meteors removes more videos than before.** Every clip that was checked and shows no likely meteor loses its video. Pictures and measurements stay. Leave the option off to keep everything. [Only keep meteors](MANUAL.md#only-keep-meteors)
- **Polar alignment and Go to… are only in the Tools bar now,** no longer in the **Session** menu. **Go to the Moon** is now called **Go to…**.
- **Reports of the sky look different.** Fewer clips are called **Moving**, and fewer are joined into one event, because twinkling stars no longer count as a path.
- **Your saved time-lapse profiles look as before.** The new option **Remove the planet's glow** starts switched off in a profile that already used **Dual-region**.

### Watching for meteors

- **Faint meteors (experimental), off until you tick it.** A faint meteor draws its light out into a thin line, and no single pixel of it is bright enough for the detector. The new search adds up the light along short lines and looks for one that moves on by the same step on three pictures in a row. Each find gets a clip, and the report has a section **Faint meteors**. The search fits itself to the frame rate of the camera and to the speed of the computer, and a line under the box says how it is going. [Faint meteors](MANUAL.md#faint-meteors-experimental)
- **Focus.** **Measure** has a third tab in the two sky watches. **Find a star** picks a star that stands alone and sets an exposure of up to about 200 ms for it. While you turn the lens, the tab shows how wide the star is, the smallest width so far, and whether to go on or to turn back. Your own exposure comes back afterwards. [Focus](MANUAL.md#focus)
- **The whole path of a meteor.** When a clip is saved, SeleneWatch looks in its frames for more light on the path of what was detected, and goes on where the light nearly goes out. The text says so, for example *1 detected, 13 traced*. All 12 meteors in 19 clips of one night were traced, and no star and no aircraft. [The report](MANUAL.md#8-the-report-and-the-saved-files)
- **Only keep meteors, corrected.** In one watch the filter had kept 119 of 129 videos in 100 minutes, about 41 GB. After the correction, two of those 119 stayed. It now also finds a meteor beside a star or an aircraft, and at the edge of the picture. A clip that could not be checked keeps its video.
- **Twinkling stars no longer make a path.** A clip is **Moving** when something in it moves steadily through at least three places, whatever twinkles elsewhere, and a second moving light is named too. In one night, 61 clips were **Moving** instead of 222, and 27 events were joined from several clips instead of 153.
- **The pictures show the light that moves,** also when a particle hit in the same clip was brighter.

### Focusing a telescope

Open **Measure → Focus** in Preview in either Moon watch or **Time-lapse**. It measures the bright edge of the Moon or a planet on a mono camera, or a star on a mono or colour camera. Turn the focuser and compare the width now with the smallest so far on the graph. The meter changes no camera settings. [Focusing a telescope](MANUAL.md#focusing-a-telescope)

### Asteroid occultations

- **Seven steps in one window:** star and time, finding the star, exposure, guiding, clock, delay of the camera, and the recording. Press **Occultation** in the **Tools** bar. [Asteroid occultations](MANUAL.md#asteroid-occultations)
- **The star is found by its name:** a number of UCAC4, TYC, HIP, HD or Gaia DR3, a proper name, or coordinates. In the picture it gets its name only when a star is there, alone and about as bright as expected. The mark stays in its place while the star is gone. A free Gaia account of your own is optional.
- **The recording starts and ends by itself.** The times in the video are not changed. `occultation.txt` beside it names what to add for the clock, for the delay of the camera and to the middle of the exposure.
- **Guiding on another star** is possible while the window is open.
- **SeleneWatch does not measure the event.** That is done with other programs, such as PyMovie with PyOTE, or Tangra. No video of SeleneWatch has been opened in them yet.

### Time-lapses of the planets

- **Two exposures.** With a live camera, **Long exposure** adds a second burst to each interval for the faint moons. **Combine the two exposures…** in **Process time-lapse** then takes the planet from the short stacks and the moons from the long ones. Guiding goes on meanwhile. [Two exposures](MANUAL.md#two-exposures-for-a-planet-and-its-moons)
- **Find the exposures…** helps to choose both. It shows how bright the planet is, and when you click a moon, whether it is clear, too faint or burnt out. [Finding the two exposures](MANUAL.md#finding-the-two-exposures)
- **Remove the planet's glow.** Strong settings for the moons also lifted the light around the planet, which drew a dark and a bright ring around it. Now only what stands above that light is lifted. [Improving it afterwards](MANUAL.md#improving-it-afterwards)
- **A bright moon no longer pulls the planet from its place.** In a test with a drawn planet, the stack had been almost one pixel off. Now it is less than a tenth.

### Go to… and polar alignment: still under test

- **The Moon, Jupiter, Saturn, Uranus, Neptune, or the star of an occultation.** After one approval the telescope slews, takes another picture of the stars, and corrects up to three times by itself. **STOP** is in reach the whole time. [Go to…](MANUAL.md#go-to-the-moon-or-a-planet)
- **It tells the mount where it really looks,** once in each run. The mount decides whether it accepts that. If it refuses, the telescope does not move. SeleneWatch warns when the mount is more than 10° off.
- **For real mounts both tools stay switched off** until they have been tried on one. With drawn stars and a mount simulator you can practise them now.

### The recording viewer

- **Recordings play at their real speed.** Playback was limited to 30 frames a second. Now it follows the recorded rate, skips no frame, and says so when the computer cannot keep up.
- **The marker of the current frame** can be dragged again when it stands on the start or the end of the chosen range.

### Corrected

- **Times of QHY cameras.** The times at which frames arrived scattered by up to 31 ms. Now it is 3 ms, measured with one real camera.
- **Clock advice.** SeleneWatch now also asks a time program other than that of Windows, such as Meinberg NTP, before it says that nothing keeps the clock. It has not been tried with Meinberg itself yet. A time server that is not synchronized itself is no longer believed.
- **The first stack of a time-lapse** could hold frames of the exposure from before. The first interval now begins when the camera has settled.
- **Changing the exposure while guiding.** Guiding now waits until the camera has settled and goes on with the same lock, also when a planet burns out and looks larger.
- **A clip of a faint flash could be lost** when the disk was asleep or busy. The faint search now asks for the clip before it writes anything.
- **A recording counts as complete** only when the video, the times and the description are all saved.
- **A scheduled recording that already runs** keeps its end when you change or clear the schedule.
- **Recordings in Preview** now keep the guide pulses in a `guiding.txt` of their own.
- **Test frames in a time-lapse** are marked in the stacks, in `timelapse.txt` and in an exported SER.

### Command line

- `--faint-search` now also works with `--watch sky`, and then looks for faint meteors.

### Credits

**Help → Acknowledgements** and the [README](README.md#scientific-references--algorithms) now name the European Space Agency and the Gaia mission, CDS with SIMBAD and VizieR, ERFA, and the paper of Simon and others (1994) for the positions of the planets.

### What was tested

All 65 automated test suites pass (2 January 2027). The desktop end-to-end test and all five group watches pass too, including the watch with two real lunar recordings and the one with the Python client.

- **Meteors:** on 296 clips saved with one 8 mm lens, the search for faint meteors found all 65 paths that were known, 18 meteors that nobody had noticed, and one false one in 51 minutes. The filter kept the videos of all 72 likely meteors among the same clips. An earlier state of this version watched two real nights, one of them for almost seven hours without losing a frame.
- **Large cameras:** with the search for faint meteors on, simulated cameras with 6.4 megapixels at 30 frames a second and 9 megapixels at 20 lost no frame in ten seconds each, and every frame was searched.
- **Wide lens focus** was tried on one evening with a real 8 mm lens. The fixed exposure and the better search for a star were built after it.
- **Telescope focus** was checked with drawn stars and a disk and with recordings of the Moon and Mars. A trial while turning the telescope's focuser is still to come.
- **Asteroid occultations:** a drawn star that disappears for two seconds was recorded, and it was gone in the right frames. The star catalogues were asked over the internet.
- **Two exposures:** drawn planets and a simulated camera, from the capture to the joined pictures.
- **Go to…:** with drawn stars and the mount simulators of ASCOM and EQMOD, whole runs ended within 7′ of the Moon and within 2′ of the planets. The calculated places of the planets agree with JPL Horizons to 1.5′ on 24 dates.

**Still waiting for a real test:** a whole night with the search for faint meteors, a real occultation, the delay of a real camera, a real planet with two exposures, and **Go to…** and the polar alignment on a real mount.

---

## 2026.12-04 (30 December 2026)

This release is mostly about **lunar impact flashes**: finding fainter ones, knowing where on the Moon they were, and watching for them together with other observers.

### Highlights

- **Fainter flashes.** The new **faint search** (experimental, for mono cameras) adds up the light of a whole spot instead of looking at single pixels. In a simulated recording it found 1197 of 1200 flashes; the standard detection found 1104. Both run side by side, and a flash is saved once.
- **A steadier Moon.** The stabilization now holds on to nearly the whole picture, so it works on faint earthshine too. For flashes it is on from the start.
- **Settings that fit your night.** **Measure noise level** takes about 20 seconds and offers a K just above the noise of your own picture. **Measure** reads the exposure and the sharpness.
- **A list that gets you ready.** **Get ready** in the **Flashes** panel shows the preparations of a flash watch one by one: what is done, what was measured, and a button for each.
- **A place for each flash.** **Determine Lunar Coordinates** gives each flash its latitude and longitude on the Moon, and it works without the internet.
- **Watch lunar flashes together (experimental).** Observers at different places tell each other about a flash within seconds, and each station can look for it in its own frames. So far this has only been validated in simulations, not in a real field test with many observers.
- **Your AI agent can set up the watch (experimental).** It looks through the camera, sets exposure, guiding and detection, and tries them. You start the watch yourself. So far this has only been tried with a simulated camera.
- **Practise indoors.** A simulated camera shows the Moon as your own telescope would. It can also show the stars, so that you can practise a whole polar alignment at your desk.
- **Steadier, sharper lunar time-lapses.** **Multi-point (tile alignment)** puts each part of the Moon in place by itself. On a two-hour session less than half of the shake was left.

For real mounts, the **polar alignment assistant** and the new **Go to the Moon** are still under test and stay switched off.

### If you used an earlier version

- **Tick Stabilize detection against drift/shake once** in **Flashes**. It is on for new settings, but your saved settings and profiles stay as they were. [Following the Moon](MANUAL.md#following-the-moon)
- **The Auto-tune window is gone.** Two tools replace it: **Measure** above the preview for exposure and sharpness, and **Measure noise level** in the detection panel for K.
- **Command line:** a scan for flashes is now stabilized unless you add `--no-stabilize`. `--auto-tune-max-k`, `--short-recording-fallback` and the exit code `3` no longer exist; remove them from your scripts. [How auto-tune chooses K](MANUAL.md#how-auto-tune-chooses-k)
- **New tips** explain the new tools in a few sentences each, with a link to the manual: **Help → Tips**

### Lunar impact flashes

- **Get ready.** A button at the top of the **Flashes** panel opens a list with eight steps, from your place and telescope to the lunar coordinates. Each shows whether it is done and what was measured, says why it helps, and has a button that starts it. When you change the exposure or the gain, the list says what to measure again. Several steps are optional, and **Start monitoring** works at any time. [Get ready for a flash watch](MANUAL.md#get-ready-for-a-flash-watch)
- **Faint search (experimental), on from the start.** It adds up the light of a whole spot, so it finds flashes too faint for the standard detection. It saves a clip of each find, like the standard detection, and lists all finds under **Possible faint flashes** in the nightly report. It leaves out particle hits, hot pixels, satellites, light that stays, and flicker at bright edges. It needs a mono camera and some more memory; a message says so when the **RAM ceiling** is too small. [Possible faint flashes](MANUAL.md#possible-faint-flashes-experimental)
- **A stabilization that holds.** It now takes nearly the whole picture as its hold, with the edge of the Moon, not one small patch. It therefore works on faint earthshine too, and the faint search follows the Moon with it. In clips of two real nights 0.54 pixels of movement were left with an 80 mm telescope, instead of 0.80 without it, and 0.66 instead of 2.16 with an 8-inch. It is **on from the start** in **Flashes**. [Following the Moon](MANUAL.md#following-the-moon)
- **Large cameras keep their full rate.** With 6 to 9 megapixels, SeleneWatch was too slow and lost about half of the frames. The searches now share a picture between several processor cores and find exactly the same. On a laptop with 16 cores, simulated cameras with 6.4 megapixels at 30 frames a second and with 9 megapixels at 20 lost none. Scans of recordings are faster too: 184 instead of 104 frames a second in a test without the faint search, and 93 instead of 73 with it. No real camera of this size was tried yet. [The load of the computer](MANUAL.md#12-the-main-window)
- **Measure noise level** takes about 20 seconds in Preview, shows on the K bars how high the noise reaches, and offers a K just above it with a suitable **Minimum patch**. A second bar sets K in steps of 0.1. [Setting K close to the noise](MANUAL.md#setting-k-close-to-the-noise)
- **Feature Lock no longer jumps** when the box holds a slanted edge. Guiding uses the same code.
- **Three checks side by side.** The standard detection, the enhanced detection and the faint search are together in the panel, each with a short explanation. **Ignore brighter than** and its margin count for all three. A flash that several of them find is saved once.
- **Determine Lunar Coordinates** finds out during the watch which part of the Moon the camera sees, so that each flash gets its latitude and longitude. **Overlay** draws names, grid and the Moon's edge over the preview. The maps in the program do the work; the website skysolver.app is asked only if you choose it. You can do it in Preview: after **Start monitoring** SeleneWatch finds them again by itself. After a cloud it tries once more, too. The nightly report gives the latitude, the longitude and the nearest crater on the card of each event. [Lunar coordinates](MANUAL.md#lunar-coordinates)
- **A clearer report.** The page of each flash is now called **Flash Analysis**. The report says **strong**, **weak** or **below 2 σ** for the light in the frames beside a flash, and shows the check of the PC clock in one short line. When a clip holds a normal trigger and faint finds, the faint finds have dashed marks such as **F016** in the picture and are folded away on the event's page. **Flash evidence** is open from the start. For a faint find it shows what the search read on each frame and which frames its score comes from, and the small pictures in the overview now stay at the find. [The report](MANUAL.md#8-the-report-and-the-saved-files)
- **You see that a watch is closing.** After **Stop**, the button says **Closing…**, and a small window says what is still being done. The report now waits for the place of the last flash on the Moon.
- **How it all works,** with pictures and with what was measured, is in the new document [How SeleneWatch finds lunar impact flashes](FLASH_DETECTION.md).

**What the checks found in our tests:**

| | Standard, K 6 | Standard, measured K | Faint search |
| --- | ---: | ---: | ---: |
| Simulated recording, 1200 flashes | 1104 | 1118 | 1197 |
| 355 flashes drawn into real clips, 80 mm telescope | 56% | 84% | 99% |
| 526 flashes drawn into real clips, 8-inch telescope | 51% | 85% | 97% |

The simulated recording was searched without stabilization. With it, the faint search finds 1196 of the 1200, and in four separate minutes the standard detection found 216 instead of 210 of 240 flashes. The faint search listed nothing false in the simulation. In 19 minutes of real clips without drawn flashes it listed nothing with the stabilization on. These clips are parts of two nights, not whole nights: expect false finds. [All results](docs/three-searches.md)

### Watch lunar flashes together (experimental)

So far this has only been validated in simulations, not in a real field test with many observers. SeleneWatch says so each time you open the window.

- **Observers at different places, in one private group.** When one station reports a flash, the others see it on a map of the Moon within seconds. Their stations can search their own frames at that place and time, and so find a flash that was too faint for them to detect alone. This also helps small telescopes. One observer hosts the group with the server that comes with SeleneWatch; nothing connects by itself. Your video, your exact position and your camera's serial number stay on your computer. [Watch lunar flashes together](MANUAL.md#watch-lunar-flashes-together-experimental)
- **Finds of the faint search count too.** The group hears of them about two seconds after the flash, and the others then look for it as for every other flash. So two stations can confirm a flash that was too faint for the standard detection of both. A flash that the standard detection has already reported is not sent again.
- **My Station** shows what your station is doing, what it has done, and the highlights of the night. Reports made while the connection is lost are sent when it returns.
- **A report at the end** for the host and for each observer. The **Test Lab** tab lets you try everything with simulated stations.
- **For developers:** the [protocol](docs/collab-protocol-v1.md) with example exchanges, and a [Python client](clients/python/README.md) in one file, so that other programs can take part.

### Your AI agent sets up the watch (experimental)

- **Ask my agent…** at the top of the window copies a text for your own agent, such as Claude Code, Codex or Gemini CLI. The agent looks through the camera, sets exposure, guiding, stabilization, mask and detection for **Flashes**, **Shadows / crossings** or a **Time-lapse**, and tries them on the live picture. You start the watch yourself, and guiding that the agent turned on goes on. So far it has only been tried with a simulated camera and simulated mounts, and SeleneWatch says so before it lets an agent in. [Letting your AI agent set up a watch](MANUAL.md#110-letting-your-ai-agent-set-up-a-watch-experimental)
- **A text for any other question** to your agent, with the place of the manual, your reports and the last watch.

### Guiding

- **The lock box chooses itself.** **Calibrate** now takes the same box as the stabilization, nearly the whole picture, so you no longer need to look for a good crater. **Auto select** shows it before that, and **Draw lock box** stays for a box of your own. **Lock at selection** is gone. [The automatic box](MANUAL.md#the-automatic-box)
- **Guiding starts where the Moon is.** **Start guiding** now keeps the Moon where it is at that moment. Before, it first moved the Moon back to where the lock was taken, for example after a calibration. [Step by step](MANUAL.md#step-by-step)

### A simulated camera

- **The Moon as your own telescope would show it.** With **View → Testing tools** on, **Source** offers a camera that shows it in any phase, with seeing, noise and scattered light that you can set. It follows the simulated mount and the ASCOM mount simulator once you press **Connect** under **Guiding**, so calibration and guiding can be practised indoors. [The simulated camera](MANUAL.md#the-simulated-camera)
- **Five ZWO cameras to choose from:** ASI120MM, ASI178MM, ASI174MM, ASI533MM and ASI2600MM. Read noise and frame rate follow the maker's data; the hot pixels and the pattern of the sensor are assumed.

### Time-lapses of the Moon

- **Multi-point (tile alignment)** in **Process time-lapse** matches many small squares of ground and bends each part of a stack onto the reference. The air moves each part of the Moon differently, and one shift for the whole picture leaves its parts shaking. On a two-hour session the shake fell from 0.45 to 0.17 pixels. You can add and remove alignment points by hand and draw several exclusion zones. It replaces **Auto multi-point**, which gave the whole picture one shift and turn; **Feature box** still does that. A stack that finds fewer than a quarter of its points, for example behind a cloud, keeps the alignment of the capture, and the result names it. [Improving it afterwards](MANUAL.md#improving-it-afterwards)
- **Multi-point alignment in each burst** does the same inside each burst while you capture, for sharper stacks. In three recordings it kept 30 to 37% more fine detail. Stacking takes longer. Off until you turn it on.
- **Rebuild stacks from raw SER…** makes the stacks again from a session with saved raw bursts.
- **Show alignment points** in **Process time-lapse** takes the points and the exclusion zones off the previews, so that you can judge the sharpening. The alignment uses them all the same.
- **A report for each Moon time-lapse:** how high and how far the Moon was, how its size changed, calculated and measured in the pictures, and the first and last picture to compare.

### Shadows crossing the Moon

- **Filter out lunar edge artifacts** now also leaves out ground that the seeing moves, and it is on from the start. Settings saved earlier stay as they were. In the 49 clips of one real watch without any crossing, 65 false triggers became 4 with the filter off, and none with it on. Of 180 crossings drawn into real recordings, the standard check finds 77, as before, and together with **Enhanced shadow detection** 116 instead of 121. [Shadows controls](MANUAL.md#shadows-controls)

### Measure

- **Area:** draw a box or a polygon and read the histogram of exactly that ground, with a guide band for each kind of watch.
- **New advice for the Moon's dark side: 5–15% of full scale,** ideally about 10%, instead of 3–10%. In clips of two real nights made brighter by calculation, the faint search found as many flashes up to 12% with an 80 mm telescope and 20% with an 8-inch. Much brighter ground is left out by **Ignore brighter than**. [What was measured](CAMERA_SETTINGS_GUIDE.md#12-why-not-push-the-earthshine-histogram-to-4050-)
- **Seeing:** measure on the Moon's limb how wide a point of light is tonight. If the bright edge is overexposed or outside the picture, SeleneWatch measures the dim, earthlit edge. Both work in Preview and while Monitoring. [Measure](MANUAL.md#17-measure)

### Batch scans and the command line

- **Auto-tune K for each recording** measures the noise of each recording and scans with a K just above it. Recordings with many flashes work too, and no recording is left out any more.
- **Faint search**, a **Mask** and the **Width of a point of light** can be set for a batch.
- **Save the video of each clip (SER)** can be switched off for a scan. Each event then keeps its report, pictures and measurements, and names the frames in the original recording. [Evidence without videos](MANUAL.md#evidence-without-videos)

### The recording viewer

- **Export SER…** copies a part of a recording, and an area if you draw one, with its pixel values and frame times unchanged.
- **Export AVI…** writes an uncompressed AVI for other programs, with a table of the frame times beside it. *Not yet checked in ALFI and LunarScan, nor with a real colour recording.*

### Corrected

- **Lock coverage in the nightly report.** The report said that guiding had held the Moon 0% of the time, even when it had held it all night, and it never counted a lost lock. Both numbers are now right.
- **Burnt-out ground in RAW16.** Cameras with 12 bits burn out slightly below the highest value of a 16-bit file. **Measure** showed 0% burnt out there, and a lock box could be set on ground without any detail.
- **The Moon on a large sensor.** With a picture of 3008 × 3008 pixels, for example, the stabilization and the automatic guiding box could take the Moon for a planet and follow the middle of its light, which moves with the brightness. They now follow its ground, as on smaller sensors.
- **A planet lost in guiding.** With a lock box of about 590 to 640 pixels, guiding could refuse a planet although nothing had changed. With one of more than about 510 pixels, it could fail to find the planet again after a cloud.
- **The legend of the preview flickered** while stabilization was on. It now always lists the automatic box and the excluded edge.
- **Switching to a Sky watch in Preview.** With stabilization on, the Moon watch's settings stayed at work while the window showed those of the Sky watch.
- **What is being saved.** The badge at the top right now names the event clips and the recording of every frame separately, and says so when a recording has failed.

### Polar alignment: practise it indoors

- **Drawn stars.** The simulated camera can show the star field where a mount simulator points, at the present time and at your place. The free program ASTAP solves these pictures like real ones. You need ASTAP with its star database D50, and a mount simulator of ASCOM or EQMOD. [The stars of the simulated camera](MANUAL.md#the-stars-of-the-simulated-camera)
- **A whole polar alignment at your desk, also by day.** You set how crooked the simulated mount stands. The assistant measures it from three or five solved pictures, and you turn simulated knobs until the mount is straight. [Practise a polar alignment](MANUAL.md#practise-a-polar-alignment)
- **The mount may stand up to 15° off.** Before, the assistant refused a mount that was 4° to 5° off, partly with a misleading message. Now a large error has two steps, and the windows say so: after two pictures you turn the whole tripod while the numbers follow, and then you measure again for the knobs. [Two steps](MANUAL.md#if-the-mount-is-more-than-5-off-two-steps)
- **Exposure and gain in the assistant.** The main window cannot be used while the assistant is open. If the picture is too dim, you can now change both in the window of the run and beside the knobs. [Adjust the knobs](MANUAL.md#adjust-the-knobs)
- **A clearer window for the knobs.** The solved picture is much larger and stays in its place while new images are taken. A text beside it says what the lines and arrows mean.
- **For real mounts the assistant is still under test.** Without the simulation, the **Polar alignment** button and **Session → Polar alignment…** stay switched off, as in 2026.12-03. Nobody has tried the assistant on a real mount yet, and a drawn picture never moves one.

### Go to the Moon: practise it indoors

- **A new button in the Tools bar.** It solves the stars where the telescope looks, shows how far the mount is off, warns you, and slews to the Moon after your approval. A large **STOP** stays in reach the whole time. With the drawn stars and a mount simulator you can practise it now. [Go to the Moon](MANUAL.md#go-to-the-moon-or-a-planet)
- **For real mounts it is still under test,** and the button stays switched off, until it has been tried on one.

Plate solving of a star field ([test it here](MANUAL.md#plate-solve-a-star-field)) works as before.

### Credits

**Help → Acknowledgements** and the [README](README.md#scientific-references--algorithms) now name eleven more scientific papers and books whose methods SeleneWatch uses, and the plate solvers ASTAP and Watney. The list of AI assistants now names DeepSeek, and no longer Grok.

### What was tested

All 56 automated test suites pass (30 December 2026). The desktop end-to-end test passes too. It works through the program's windows with a drawn Moon, a drawn sky, a time-lapse that is processed and rebuilt, and a real recording of the Moon.

- **Watch together:** five whole group watches passed on one computer: three stations, seven stations, a night on which much goes wrong, real recordings, and the Python client. Together they make 2,734 checks, and all of them pass. In earlier rounds, the watches found two errors, which are corrected: a wrong time that the faint search gave to the group, and, once, a second flash of a clip that got the place of the first. Some watches had to be repeated: twice the computer itself paused near a flash, for up to 0.9 seconds, and twice a recording was played more than a second late; the one time it was measured, the disk was slow at that moment. In the watch with the Python client, a station once found a flash by itself that it should only find when told. The program was right, and the test was corrected.
- **Guiding:** ten minutes with the simulated mount and with the ASCOM mount simulator, with the automatic box. Guiding never stopped, and in the last round the Moon stayed within 13 pixels of its place on each axis. In 31 calibrations with the simulated mount, the automatic box was up to 5.5° and 6% off; guiding held the Moon with such a calibration too. After that the box was made more exact once more: over 28 days of the simulated Moon, its largest error fell from 3.4 to 2.2 pixels.
- **Practising a polar alignment:** eight whole alignments with ASTAP and the ASCOM mount simulator, in both hemispheres. Six were up to 3° off: each error was found within 1′ and corrected with the knobs. Two were 7° and 14° off and went through both steps: the turn of the tripod was right to 0.1°, and the knobs corrected the rest. A mount 18° off was refused with the reason. Only automated tests have done this so far, and the EQMOD simulator has not been tried with it.
- **Practising Go to the Moon:** with ASTAP and the ASCOM mount simulator, from pole home and with a mount more than 1° crooked. The first slew ended about half a degree from the Moon, the second within 6′. **STOP** in the middle of a slew stopped it. No real mount has done it yet.
- **The place of a flash in the report:** once through the whole window with the simulated camera, from the coordinates in Preview over **Start monitoring** to the report. For both test flashes the report, the flash page and `event.txt` name the same place. With drawn clouds over the simulated Moon, the coordinates were back 13 seconds after the cloud. No real cloud has tested it yet.
- **Get ready:** every rule of the list with given values, and once through its steps in the real window with the simulated camera. Nobody has used it at a telescope yet.
- **Large cameras:** simulated cameras with 6.4 and 9 megapixels, at 30 and 20 frames a second, lost no frame, and the faint search skipped none.
- **Flash detection:** measured with the simulated recording and with 65 real clips of two nights, as in the table above. 167 real clips without drawn flashes were searched for false finds.
- **Stabilization:** measured on 21 real clips of the same two nights.

**Still waiting for a real test:** a whole night with the faint search at the telescope, also in a group, a group watch with separate telescopes, a mount that tracks for hours, a polar alignment of a real mount, Player One cameras, and a real impact flash that a second telescope confirms.

---

## 2026.12-03 (19 December 2026)

This release redesigns **reports** around finding cards with a page for every event, one-click evidence and an in-app SER recording viewer with GIF export. **Lunar flash** reports classify each trigger from its measured shape and light curve. **Time-lapse processing** gains deconvolution, six-layer wavelets with a measured noise floor, a quality graph, an absolute quality filter, adjustable alignment points and an After histogram. The fast sky watch can optionally keep only meteors. Users of 2026.12-02 see a notice about this release the next time they start the app.

### Plate solving settings

- **Local star-field plate solvers.** **Settings → Configure plate solving…** selects ASTAP or the Watney solver, with an optional second solver when the preferred one fails, per-solver paths and timeouts, full resolution in ASTAP for narrow fields, and automatic exposure trials that restore the original exposure (the result says when restoration is unconfirmed). Both are separate programs installed on your computer; nothing is uploaded. **Test plate solving…** checks a star field in Preview without moving the mount, and its **Advanced** section accepts an approximate J2000 right ascension and declination to search within 3°. [Plate solve a star field](MANUAL.md#plate-solve-a-star-field)
- **Polar alignment assistant (under development).** The **Polar alignment** button in the **Tools** bar and **Session → Polar alignment…** are disabled in this release and show an under-development tooltip; the assistant's planning, supervised mount movement and knob-adjustment screens cannot be opened yet. They remain in the code for a later release.

### Lunar Atlas

- **Repeatable solves for recordings without a capture time.** The offline lunar solver now seeds its star matching and searches a full 3° libration grid before refining. On 11 real undated recordings (10 crescent close-ups and one polar close-up), repeated solves agreed in 11 of 11 cases after the fix, against 6 of 11 before; the crescent libration settled consistently and frame centres came within 0.25° of a dated solve instead of up to 1.4°. Times changed from 12–20 s to 24–29 s for the first undated close-up of a night, and 15–18 s for later ones from the same night.

### Lunar impact flashes

- **Enhanced flash detection (experimental).** Tick **Enhanced flash detection (experimental)** in **Flashes**, the batch scanner or `SeleneWatchCli` (`--enhanced-flashes`, `--min-flash-score`). **Minimum flash score** starts at 20. The extra check fits a compact point of light to bright samples, so a flash with only a few pixels above **Sensitivity K** can trigger even when it is below **Minimum patch**. It shares the mask, brightness ceiling, shape limits and confirmation with the standard detector. The report marks **Enhanced**, **Standard + enhanced** or **Standard**, with the score and fitted width. Raw Bayer frames use standard detection only, and limited fits are reported. The option is experimental: compare a recording with it off and on. [Enhanced flash detection (experimental)](MANUAL.md#enhanced-flash-detection-experimental)
- **A margin from the sunlit glare.** **+ px margin** beside **Ignore brighter than** leaves out additional pixels around the ignored area, following the Moon and shown in **Show mask**. It applies only to the brightness ceiling, not to shapes you draw. The Flashes watch and CLI now start with 8 px; watches and profiles saved before the margin existed keep 0 until you set it. On a 13 December crescent replay, 8 px removed every trigger within 8 px of the glare, kept every trigger farther away and left out about 9% of the earthlit area. [Flash controls](MANUAL.md#flash-controls)
- **Flash labels from measured shape and light curve.** The report measures each flash trigger in the saved frames:
  - **looks like a sensor hit** now needs a shape a point of light cannot have: a single-frame spot sharper than tonight's seeing allows, or a streak. Another spot on the same frame or a pixel that fired earlier is reported as a fact, not a label on its own; a repeat in the session adds **repeats at one place**, which keeps it out of **High confidence**. The number of box pixels at full scale is reported as a fact.
  - **strong candidate** needs light on two or more consecutive frames, brightest on its first or second frame, with no other spot or streak and a centre that stays within 1.5 px. Light that brightens for longer is reported as *brightening over N frames before its peak*. A flash on the frame that fills a clip now starts the next clip as its own trigger, so the frames after it are measured and it is listed once.
  - **moving track** is assigned per trigger when it fits the moving track measured for the clip or event, and also when three or more flash triggers anywhere in the watch lie on one straight line at a steady speed, within 10 s of the next; the report gives the line's endpoints, speed, spacing and duration. A trigger on such a line also shows its own spot check. Spots that look like sensor hits are left out of the line search.
  - Cards and the findings index count flash triggers by assessment (for example *12 flash triggers: 1 strong candidate · 4 look like sensor hits · 7 unclassified; 2 repeat at one place*) and by their worksheets.
  - *Tested:* on a simulated lunar-impact video of 75 injected flashes, 73 were detected, with 74 trigger records instead of 81; labels changed from 19 strong, 33 unclassified and 19 sensor hits to 49 strong, 21 unclassified and 0 sensor hits. The line search found 15 lines across the watch. On a real Moon watch report rebuilt from copies, the line search changed no trigger's label.
- **Sharpness without a seeing width.** **Auto-tune → 3. Flash sharpness & size (optional)** starts **Off** on every launch and replaces the 70-second minimum-patch watch with an instant status and an advisory minimum-patch check. Choose **Estimate from typical seeing**, or **Measure on the Moon's limb** with **Draw limb box**; the result gives the width in pixels and, when the image scale is known, in arcseconds, and the clip record shows whether the limit came from a measured width, the telescope's diffraction limit or the one-pixel floor. Without a width, a hot pixel putting 60% or more of its light in one pixel is still caught. [Auto-tune](MANUAL.md#17-measure)
- **Flash evidence worksheets.** Each worksheet shows three frames on either side of the trigger with their local noise readings, the expected position, and two aligned rows: **Aligned background removed · shared ±7σ stretch** and **Aligned lunar surface · shared stretch**, so the same place on the Moon looks alike across the quiet frames. **Compare with the background** below keeps the mean before, mean after, typical control and highest control at the aligned residual and shared ±7σ scale. **High confidence** requires the same trigger to pass both the spot check and the neighbour check. [Measuring a flash for another station](MANUAL.md#measuring-a-flash-for-another-station)
- **Clock warning at Start.** When a flash watch starts, the status bar warns — without blocking Start — if the Windows Time service is not running, the NTP check is off or unanswered, or the PC clock is more than 100 ms off. The nightly report shows the same at its top.
- **A steadier reference.** Automatic detection tracking tries a second reference patch before dropping its lock. Masked sensor pixels are excluded from background learning, noise is mapped in camera coordinates, grid samples are balanced, wide brightness changes rearm, and limb fits are bounded. Detection stays active through patch loss and protects quiet regions during overload; an incomplete edge check is reported as **Limb unchecked**.

### Shadows crossing the Moon

- **Enhanced shadow detection (experimental).** Tick **Enhanced shadow detection (experimental)** in **Shadows / crossings**, the batch scanner or `SeleneWatchCli` (`--enhanced-shadows`). It requires **Stabilize detection against drift/shake**. Beside the standard detector, an extra check looks for patches of at least six pixels that darken by at least six times their noise across three consecutive aligned frames, moving steadily in one direction at a similar speed. A motion-only candidate triggers on the third frame with the first frame as its onset and is labelled **Enhanced shadow (motion)**. Standard detection continues when alignment is lost, a frame is missing or the scene is busy, and skipped checks are counted in **Processing**, the report and batch summary. Auto-tune tests your chosen combination and keeps the motion thresholds fixed. [Enhanced shadow detection (experimental)](MANUAL.md#enhanced-shadow-detection-experimental)
- **Limb unchecked label.** If SeleneWatch cannot check the lunar edge motion for a candidate, it keeps the candidate and labels it **Limb unchecked** rather than hiding the missing check.

### Reports and the recording viewer

- **One top-level report.** Each report type is a single page of finding cards in a responsive grid, with a **Findings index** at the top that jumps to each card in the same tab. Each card shows the overview (click it for the full picture in a new tab), **▶ Play GIF** to play the preview in place, what was measured, its tags and direct links. Older reports keep working; new reports write display thumbnails under `thumbs/` and one page per event under `events/`; originals are never changed. [The nightly report](MANUAL.md#the-nightly-report)
- **Event details ↗.** Every event has its own page in a new tab, with **‹ Previous event** and **Next event ›** (and the ← → keys) following the report's order. It shows **Pictures**, **Triggers & evidence** with each trigger frame's comparison at full size, **Motion**, **Recording** and **All files**. A flash trigger has a worksheet panel with its marked picture, 3× view around the aperture, headline numbers, support, neighbour frames, quality flags, lunar position and a small light curve. Every link to another page or file opens in a new tab, so the report stays where it is. [Event details](MANUAL.md#the-nightly-report)
- **Flash worksheet numbers in C++.** The baseline, excess, 3σ range, peak and integrated excess and the light curve are now computed once when the worksheet is saved and stored with it; the worksheet page and report panel show the stored numbers. The candidate and light curve CSV files are unchanged.
- **Event groups follow the detector.** For new clips, the clip group (**Brief**, **Moving**, **Wide**, **Other**) and the overview strip come from the light the detector actually followed, recorded in `event.txt` as `patch:` lines, rather than from the overview's separate model. The overview's own measurement is still reported beside it. A light on one frame at least 10 px long and three times longer than wide is reported as *a streak L px long on one frame*. Clips saved before this change are grouped as before. [What the detector followed](MANUAL.md#the-nightly-report)
- **Flash filters and browser Back.** The lunar flash report has five counted buttons — **All events**, **High confidence**, **Review neighbouring light**, **Moving objects** and **Other events** — with event counts and flash-trigger counts; a crossing is counted once, and a separate flash in the same event stays visible in its own selection. The selected view, open details and page position are kept in the address, so refresh and Back restore them. [Choosing events in a lunar flash watch](MANUAL.md#the-nightly-report)
- **Batch report.** `batch_report.html` is the top-level report for a scan, with settings and summary at the top and one section per recording that carries its finding cards in full mode (or candidate rows in scan-only mode). `recording-reports/<id>.html` is a compact recording-details page linked from it. **Open evidence report** and source links open in new tabs. [Batch scanning in the desktop app](MANUAL.md#batch-scanning-in-the-desktop-app)
- **Open in SeleneWatch and export a GIF.** Report cards, event pages, flash worksheets, continuous recordings and CLI batch rows for SER files now have **Open in SeleneWatch** beside **Open SER**. It opens the recording in SeleneWatch's own viewer: play and pause, step frames, loop a selected range, seek on the timeline with two range handles, set **Start frame** and **End frame**, zoom with the mouse wheel and drag to pan, and adjust **Black level**, **White level**, **Gamma** or the colour-preserving **Asinh** curve. Tick **Draw GIF crop** and drag a rectangle; its size on screen at the drawn zoom sets the output size, with warnings below 100% or after a zoom change. **Export GIF…** asks where to save, suggesting `*_clip.gif` beside the recording, and uses the selected range, stretch and crop. The source SER is only read. Only SER files get this link; AVI files keep their existing links.

### Time-lapses of the Moon and the planets

- **Deconvolution in Process time-lapse.** Undo seeing and optical blur with **Lucy–Richardson** (optional total-variation **Regularisation**, **Iterations**) or **Wiener** before other sharpening. The blur shape is **Gaussian**, **Moffat** (with **Moffat beta**) or **Star image**, chosen from a FITS or image file of one unsaturated star. **Measure on limb** fits the blur across the sunlit limb and reports the result with its spread. **Prevent ringing at the limb** is on by default. [Improving it afterwards](MANUAL.md#improving-it-afterwards)
- **Wavelets with a measured noise floor.** **Wavelets (à trous)** now has six layers with doubling (1–32 px) or linear (1–6 px) layer sizes, each with its own strength and noise suppression. By default each layer's noise floor is measured from the stack's own noise; **Use the Noise threshold for wavelets (earlier versions)** keeps the old single threshold, and older profiles turn it on. **Halo guard** limits overshoot at edges, and **Sharpen brightness only (keeps colours)** sharpens colour stacks without amplifying colour noise. **Blink** swaps **After** with **Before** in place. **Before** keeps the same brightness at any sharpening strength.
- **True 100% zoom and crop fixes.** **100%** now means one image pixel per screen pixel on 125% and 150% Windows displays. An export crop is measured in screen pixels, so a GIF or MP4 drawn at 100% exports at the stack's resolution, and the readout warns when the zoom is below 100% or differs from the zoom at which the crop was drawn.
- **Quality graph and absolute filter.** The stack list graph plots each stack's quality score: kept stacks filled, dropped stacks open, the best ringed and the selected stack outlined; click a point to select that stack. **Quality filter** gains **Minimum quality (absolute)** with a draggable dashed threshold line (or a typed **Q ≥** value) that shows how many stacks are excluded and updates as you drag. It is saved in profiles and keeps manual overrides and the sharpest stack.
- **Automatic alignment points and exclusion zone.** In **Auto multi-point (rigid, Moon)**, **Point spacing (px)** and **Rectangle size (px)** adjust the grid (both **Auto** by default, up to 120 points and 8–256 px patches), and the chosen points are drawn as green rectangles on the previews. **Draw exclusion zone** marks an area on **Before** where control points are not chosen, for a moving shadow or glare; **Clear** removes it.
- **After histogram.** A new **After histogram** below the After preview plots the displayed image's brightness from 0 to 255 and shows the shares at 0 and 255 and the median, updating with sharpening, stretch, dual-region and alignment changes.
- **Clear reference and skipped periods.** Automatic processing waits for the background clear-reference check to choose the sharpest clear stack while keeping the settings you applied. When memory refuses every frame of a time-lapse burst, the period is recorded in `timelapse.txt` with the refusal count (`ram_refused`) and a warning is shown.

### Watching the sky

- **Only keep meteors** (new, off by default, **Fast sky events** only). SeleneWatch checks for rapid motion across consecutive frames and, for an isolated hit, looks at the raw frames before and after for faint light along the streak. Confidently rejected single-frame hits and slow crossings have their original `event.ser` **permanently removed**, while previews, measurements, candidate logs and journals remain; `meteor.txt` records the decision and reason, and the report lists them under **Filtered clips and reasons**. Uncertain, mixed, untracked, incomplete or gapped clips, manual saves, marked tests and continuous recordings are kept. [Only keep meteors](MANUAL.md#only-keep-meteors)
  - *Tested:* on a read-only replay of 271 real sky clips, the rule would remove 141 SER files (61.71 GiB), keep all 47 faster Moving clips and find three additional likely tracks among Brief clips. The original watch was untouched; field validation on more nights and cameras is still needed.

### Preview, status and saved files

- **Processing load.** The status bar now shows **Processing** beside the frame rate and counts: **High** at 75% of the frame interval, **Near limit** at 90%, and **Behind** for paced input that falls behind. Hover for mean and 95th-percentile frame times, a breakdown by alignment, detection, enhanced fits, time-lapse and other work, and limited search counts. The phone status page shows the current reading and warning; the session record and nightly report keep the near-limit start and end times and totals. Decoding, drawing and background writes are excluded; no detector thresholds change. [Processing load](MANUAL.md#processing-load)
- **Saved files stay intact.** A failed preview-picture save no longer invalidates an already written `event.ser` or its `complete: yes` mark. FITS stacks, `timelapse.txt` and finished FFmpeg videos are written atomically; a failed sky time-lapse journal keeps the first saved PNG's metadata and reports unwritten frames. SER headers update TEST DATA, undated and layout marks consistently, and ToupTek frame numbering stays monotonic across sequence wraps and missing readings, with unknown drops reported.
- **Other fixes.** Clip overview noise estimates now ignore masked pixels and handle malformed spot checks; lunar map files decode from Unicode paths; image scale uses the live camera's reported binned pixel size where available and falls back to the saved Site pixel size for recordings and still images; a restarted Auto-tune request ignores results from the earlier one; a registration reset is paired with the capture history; and **Process time-lapse** bounds its memory and runs the clear-reference probe off the window thread. A stop during a measurement or capture now cleans up its state.
- **Documentation.** New video tutorials for **Lunar Impact Flash (LIF) Monitoring** and **Geminids 2026** are listed in the README with the other tutorials. The MANUAL covers plate solving, the redesigned reports and recording viewer, the new flash and shadow checks, the sky meteor filter and the time-lapse tools; the polar alignment assistant is marked under development. **Help → Acknowledgements** and the reference list credit the new methods and data, including NELIOTA and the DMI earthshine data.

### What was tested

The Release build passes all 34 automated test suites (19 December 2026, 709 s). The desktop end-to-end test also passes: it covers a synthetic Moon with enhanced flash and shadow settings and a saved profile, a synthetic Sky with auto-tune, a Fixed camera time-lapse that is processed and rebuilt, and a real lunar recording. The final lunar-solver change was also checked separately with repeated solves on 11 real undated recordings and the full Release suite.

- **Flash classification:** besides the simulated 75-flash recording above, the rebuilt report of a real 16 December Moon watch (110 events, 194 flash triggers) gave the same selections as before (High confidence 0, Review neighbouring light 10, Moving objects 3); the line search found one line and changed no trigger's label.
- **Flash evidence and reports:** 194 worksheets of the 16 December Moon watch were rebuilt and checked against the previous page's light-curve and candidate CSVs (byte-identical); a 49-event transit report and a 271-clip Fast sky report were also regenerated and inspected. The rebuilt 16 December report was 0.95 MB with 880 thumbnails, and the 49-event transit report 0.35 MB with 345 thumbnails.
- **Enhanced detection:** the enhanced flash check was compared on 304 injected flashes, 14 control replays and 10 additional AVIs; the enhanced shadow check was compared on 27 control recordings and injected crossings. Both remain experimental, and live false-alarm rates are not yet measured.
- **Polar alignment (under development):** automated tests with scripted mount responses and synthetic solves exist for the assistant, which is disabled in this release; not yet run on a physical mount.
- **Lunar solver:** agreed with itself on 11 of 11 real undated recordings after the fix (6 of 11 before).

---

## 2026.12-02 (10 December 2026)

This release reworks **time-lapse processing**: wavelet sharpening, a colour-preserving stretch, separate treatment of a planet and its faint moons, and cropped close-up GIFs and MP4s. **Lunar Atlas** can now identify still images as well as video. Masks can now hide sensor defects in the Moon watches, and Auto-tune shows the earthshine's histogram and no longer mistakes the crescent's glare for earthshine. Fixes to observing integrity keep saved files, the mount and the controls in step with the frames that were actually captured. Users of 2026.12-01 see a notice about this release the next time they start the app.

### Time-lapses of the Moon and the planets

- **Capture and processing are now separate.** A time-lapse saves its unsharpened 32-bit FITS stacks while it captures. When capture ends, **Process time-lapse…** on the panel, or **Results → Process time-lapse…**, opens the stacks to make the video. You can process the same session again later with different settings. [Improving it afterwards](MANUAL.md#improving-it-afterwards)
- **Fixed camera preset** (new) for sunsets, clouds and landscapes, with the camera on a tripod or the mount's tracking off. Every frame keeps its original position. Brightness levelling, auto stretch and colour neutralization start off, so the changing light and colour stay in the video. [Time-lapses](MANUAL.md#3-time-lapses-of-the-moon-and-the-planets)
- **Processing is organised by target.** **Moon**, **Planet** and **Fixed camera** buttons set suitable alignment, brightness and region choices. SeleneWatch picks one from the session's saved metadata, and you can switch at any time. The controls are in five sections in processing order: frames and alignment, sharpening, stretch and brightness, dual-region, and export.
- **Wavelet sharpening.** Besides the unsharp mask, you can sharpen with four wavelet layers (about 1, 2, 4 and 8 pixels), each with its own strength and noise suppression, starting from Moon or planet presets.
- **Asinh stretch.** A colour-preserving asinh curve can replace the gamma curve, so faint detail rises without changing the colours of bright areas.
- **A planet and its moons together (dual-region).** SeleneWatch can find the bright planet on every stack, or you draw an ellipse or a box. The planet keeps its own stretch, while the sky around it gets a stronger stretch, gain and optional noise smoothing to bring out faint moons. The two zones blend over a feathered border, and the sky level is matched across it. **Sharpen target region only** keeps sharpening on the planet.
  - *Tested:* on a real Saturn time-lapse, Titan was lifted with no visible seam between the zones.
- **Match planet brightness (disc & sky)** levels a small planet's brightness through haze and thin cloud, measured on the planet's disc and the sky around it instead of the whole frame.
  - *Tested:* on a hazy Saturn stack against a clear one from the same night.
- **Cropped close-ups.** Zoom in on **After**, click **Draw export crop** and drag a box: its size at that zoom sets the size of the GIF or MP4, up to 4096 pixels per side. **Scaling filter** chooses Lanczos for a smooth enlargement or Nearest to show the original pixels. The crop is saved with the run, so you can rebuild the video with another crop, quality or frame rate without sharpening again.
  - *Tested:* a 660 × 376 animated GIF of 35 frames was built from an archived Saturn and Titan session.
- **MP4 quality** has three presets: **Medium**, **High** and **Very high**.
- Alignment borders no longer pull the automatic black level down to zero. Small planets such as Saturn are no longer blown out by the automatic white level.

### Shadows crossing the Moon and impact flashes

- **Masks for sensor defects** (new in **Flashes** and **Shadows / crossings**). Click **Mask** on the preview bar and draw over a flickering pixel cluster, a dust shadow or a reflection. The mask stays on the same camera pixels when the Moon drifts or when **Stabilize detection** follows it. Masks are saved for each watch, can be included in named profiles, and work with `--mask` in `SeleneWatchCli`. [Masking sensor defects](MANUAL.md#masking-sensor-defects)
  - *Tested:* in automated tests with stabilization by whole and half pixels. It has not yet been tried on a real camera's defect.
- **The earthshine's histogram in Auto-tune** (new). For impact flashes, once you draw the earthshine box, the Auto-tune window shows a histogram of exactly the area auto-tune measures: the outlined earthshine, or your box alone. The 3–10% aim is shaded and the median is marked. A line below gives the median as a share of full scale and whether it is in the aim, the middle 90% of the samples, the shares at 0 and saturated, and the number of samples, and asks you to raise the **Offset** if pixels are at 0. A second, brighter hump shows at once when glare or sunlit ground is in the area. [Auto-tune](MANUAL.md#17-measure)
- **The earthshine outline no longer follows the glare.** Light scattered from the sunlit crescent spreads into the sky as a halo, and at some distance from the crescent the halo is as bright as the earthshine. Auto-tune's outline could follow that ring of glare round the crescent and into the sky. Each part of the image is now compared with the sky and glare at its own distance from the sunlit side, so the outline stays on the earthshine. A box drawn in the glare is reported, with a request to draw it farther from the crescent.
  - *Tested:* on frames of a crescent from an earthshine telescope, stretched so the crescent saturates and its glare spreads into the sky, the outline now covers the earthshine left of the crescent only, instead of wrapping round it, and the level read there is in the aim. Also on a synthetic crescent with a glare halo.
- **A faint flash keeps its place in the report.** The picture for each clip measures the clip again with its own simpler model, learned from the clip alone. When that model put a faint flash just under the threshold, it could take other activity in the frame within half a second as the event: the strip then showed the wrong frames and the wrong place, and the clip could be grouped **Moving**. The strip and the group now start from the frame and pixel the detector caught.
  - *Tested:* three test flashes on a replay of the earthshine telescope frames were all caught; before the fix the report grouped two as Moving and showed the Moon's edge instead of the flash, and after it all three are Brief with the flash in the strip.
- **A test flash no longer warns about itself.** While a bright test flash was being added on the earthshine, the readout said its pixel was above **Ignore brighter than** and would not be tested, although the flash was caught. The readout measured the frame with the test flash in it; the detector judges the pixel's learned brightness. The readout now shows the detector's own decision.
- **Observing past half Moon.** The [camera settings guide](CAMERA_SETTINGS_GUIDE.md#13-recommended-camera-parameters-for-lunar-flashes) and the MANUAL no longer stop flash watching at 50% illumination. The limit depends on how well your telescope keeps the sunlit side's stray light out of the field, and on the sky: a well-baffled refractor can often reach 60% or more. A larger phase leaves less of the dark side to watch, but the Moon is usually up longer after dark and more nights are usable, by an amount that depends on your latitude and the season.
- **Starting a new watch starts afresh.** A wide brightening or darkening still running from the previous Monitoring run no longer stops the first event of the next one from being saved.

### Lunar Atlas

- **Identify still images** (new). Stop the preview, then drop a PNG, JPEG, TIFF or FITS file on the Atlas, or click **Open image…**, and press **Identify Moon**. You can zoom into the picture at full resolution with the labels fixed on it. If you know when the picture was taken, enter it with **Capture UTC…**. SeleneWatch also reads the time from FITS headers (`DATE-AVG` or `DATE-OBS`) and from a PNG's `DATE-OBS` text. Without a time, the coordinates are labelled as estimated. [Lunar Atlas](MANUAL.md#lunar-atlas)
  - *Tested:* four archive stills were identified offline, and a 5748 × 3475 mosaic was identified, both as TIFF and as FITS.

### Feature lock and guiding

- **Guiding only from fresh measurements.** Calibration and guiding send a mount pulse only from a lock measured on a recent frame. When the camera stalls, guiding pauses and shows how old the last frame is, instead of correcting from an old position.
- **A stop waits for the mount.** After **Stop guiding**, or at the end of a session, a pulse already sent is followed until it ends (at most 3 seconds). Only then is guiding reported as stopped, and only then does **Start guiding** become available again.
- **More reliable calibration.** Declination backlash and the north leg are now measured across the RA axis, so periodic error or seeing along RA can no longer end them too early. A calibration whose axes are skewed by 20° to 45° is now corrected and accepted, and the correction is noted in `guiding.txt`. Calibrations skewed by more than 45° are still rejected. `guiding.txt` now records the measured axes and pulses of failed calibrations too.
- **Clear lock** on the preview bar removes the lock. If **Stabilize detection** was using it, stabilization switches to its own automatic tracking. **Show guiding / stabilization lock** draws the lock box, the excluded edge strips and a small legend.
- The MANUAL explains where to place the lock box when watching earthshine beside an overexposed crescent. [Feature lock and guiding](MANUAL.md#6-feature-lock-and-guiding)

### Recordings and saved files

- **Camera settings are locked while a recording starts or runs**, so every frame in a file matches the settings written in its `recording.txt`.
- **Live intervals use a steady clock.** A correction of the computer's clock during a live session no longer stretches or shortens clips, the frame history or the detector's learning time. It is noted in the record instead.
- **Recordings without a capture time stay undated** through clips, stacks, SER exports and reports, which say the time is unknown instead of showing a plausible but false date.
- **Starting a recording waits for its index.** The window says when it is reading a recording's index, and choosing another recording meanwhile cancels the pending start.

### Interface

- **New menus.** **Session** holds actions for the run in progress, such as scheduling a recording or the phone status page. **Results** opens reports, the output folder, time-lapse processing and batch scans. **Settings** holds the site and instrument, the output folder, capture and storage, and camera support.
- **Each mode has its own look.** The **Flashes**, **Shadows / crossings**, **Sky**, **Time-lapse** and **Lunar Atlas** buttons have their own icons and colours, repeated in a badge at the top right and in the sidebar header. The histogram keeps its own height in each mode.
- **The phone status page starts only when you ask.** In **Session → Status on your phone…**, click **Start status page**. SeleneWatch no longer opens a network port, or causes a Windows firewall prompt, when it starts, unless you tick **Start automatically when SeleneWatch opens**. [Checking on SeleneWatch from your phone](MANUAL.md#19-checking-on-selenewatch-from-your-phone)
- The **Noise map** uses a blue-to-yellow palette, keeping red for pixels above K and for excluded areas. Noise and sigma maps show a colour-bar legend.
- Long tooltips wrap over several lines.
- ToupTek cameras are now listed as tested on real hardware, with ZWO ASI and QHYCCD.
- **Help → Acknowledgements** describes the feature-lock correlation correctly, lists the newer uses of OpenCV, CFITSIO and the robust noise estimate, and no longer lists the NTP standard.
- The release packages now include the license notices of the libraries built into OpenCV, such as libjpeg-turbo, libpng, OpenJPEG, zlib, Protocol Buffers and Intel IPP.

### What was tested

The release build passes all 28 automated test suites. The desktop end-to-end test also passes. It covers a synthetic Moon with a saved profile and flash and shadow clips, a synthetic sky with auto-tune, a Fixed camera time-lapse that is processed and rebuilt, and a real lunar recording.

---

## 2026.12-01 (6 December 2026)

This release adds **Lunar Atlas**, a map of the Moon drawn over your camera view, which works without an internet connection. It also adds two ways to scan a whole archive of recordings for flashes and shadows: a window in the app and a command-line scanner. Users of 2026.11-01 see a notice about this release the next time they start the app.

### Watching the sky

- **Compensate for star drift** (new, off by default). On a fixed tripod the stars move across the sensor and can trigger the detector again and again. With this option ticked, SeleneWatch follows several stars and shifts its comparison with them. Sky that drifts into view is learned before it may trigger. The status bar shows the drift speed. It is saved separately for **Fast sky events** and **Slow & faint sky**, and it works on raw colour cameras too. [Watching the sky](MANUAL.md#2-watching-the-sky)
  - *Tested:* on replays with synthetic stars over real camera noise, false candidates fell to zero from up to 119 per replay, and 36 of 36 test trails were found instead of 33. A night under real stars is still to come.

### Lunar Atlas (new)

Switch to **Lunar Atlas** in the **Mode** bar while you preview the Moon, live from the camera or from a SER or AVI recording. Then press **Identify Moon**. SeleneWatch works out which part of the Moon is in view and labels it. It draws crater rings and names, maria, mountains and valleys, landing sites, a 15° latitude and longitude grid, and lunar north. [Lunar Atlas](MANUAL.md#lunar-atlas)

- **Works offline.** The default solver, **Local (offline)**, compares your frame with a Moon rendered from NASA LRO and LOLA maps that come with the app, lit as it was at the capture time. Nothing is sent over the internet. You can also choose the online SkySolver service, either directly or as a fallback when the local solver is unsure. Online requests are limited to 8 a minute.
- **Follows the drift.** Once the Moon is identified, the labels follow it as it drifts or the seeing shakes it, without solving again. **Auto-identify when telescope settles** solves once after the view has been steady for 2.5 seconds.
- **Click a feature for its details:** a NASA LRO close-up, an elevation profile, how high the Sun is there and where shadows fall, and the nearest neighbouring features. Under the mouse pointer the panel shows latitude, longitude, elevation and Sun altitude.
- **Save overlay & feature list with recordings** (on by default). When you record while the view is identified and steady, an annotated picture and a list of the features in view are saved beside the recording.
- **Recordings without a capture time**, such as AVIs without a FireCapture log, can be identified too. SeleneWatch tries the Sun at every phase and works out from the image how the Moon was tilted toward Earth (its libration). The coordinates are then labelled as estimated. The first such recording of a night takes about 15 seconds to identify, and later ones from the same night a few seconds.
- **Guiding** still works from **Tools → Guiding**. **Show guiding lock** under **Overlay layers** draws the lock box on the Atlas view.
- *Tested on recorded lunar close-ups from three nights:*
  - 35 of 35 recordings of a near-full Moon, with their capture time.
  - 10 of 10 crescent recordings without a capture time. One of them was identified only after another recording from the same night.
  - A recording near the north pole without a capture time.

### Time-lapses of the Moon and the planets

- A Moon time-lapse with **Also watch for transits** now also writes a nightly report. It is listed with the other recent reports.

### Shadows crossing the Moon

- **Candidates at the lunar edge are labelled.** At high magnification, stabilization can expose pixels at the frame edge that make dark patches. Seeing can also move the lunar limb. SeleneWatch now labels these candidates as possible edge artifacts and keeps their evidence in the report. Tick **Filter out lunar edge artifacts** (off by default) to reject them while detecting.
- **Trigger comparisons in reports.** For each trigger, the report shows the whole frame, crops from the frames before, at and after the trigger, and how the brightness changed.
- **Faster on noisy frames.** With the filter off, detection is faster on noisy frames. On a NASA video of the ISS crossing the Moon, a scan that had not finished after 60 seconds now takes about 7 seconds.
- Auto-tune now measures with the same stabilization the live detector uses.

### Impact flashes on the Moon's dark side

- **A worksheet for each flash candidate.** Each automatic flash candidate gets an ID and its own worksheet page beside its clip, linked from the nightly report. The worksheet shows:
  - the trigger frame and the timing;
  - a light curve measured in a small circle (aperture) around the flash;
  - CSV downloads to compare with other stations.
  [Measuring a flash for another station](MANUAL.md#measuring-a-flash-for-another-station)
- **Lunar position of the flash.** When the Moon in the clip can be identified, the worksheet gives the flash's position on the Moon. If the recording has no capture time, the position is labelled as estimated, with the fitted libration.

### Scanning an archive of recordings (new)

- **Results → Batch scan recordings…** opens a window where you choose a folder and tick the recordings to scan, subfolders included. Each recording's format, length and size are listed, and unreadable files show the reason. You can then:
  - choose the watch (flashes or shadows) and its detection settings;
  - set K yourself or let SeleneWatch tune it for each recording;
  - choose whether to save clips or only list candidates.
  Progress shows as the scan runs. You can stop after the current recording and resume later. The result is one index page with a page for each recording, and they all open offline. Every control has a tooltip and **Help → What's This?** help. [Batch scanning in the desktop app](MANUAL.md#batch-scanning-in-the-desktop-app)
- **`SeleneWatchCli.exe`**, a command-line scanner, is now included in the packages. It scans one recording or whole folder trees with the same detection as the app, can tune K for each recording, and can resume an interrupted batch. [Command-line scanner](MANUAL.md#annex-b-command-line-scanner-selenewatchcli)

### Recordings and saved files

- **Scheduled recordings stop when stopped.** A scheduled recording no longer starts again after you stop it, or after the disk reserve stops it.
- **Recordings without a capture time:**
  - their output folders are named with the current UTC date instead of 1970;
  - SER files saved from them are marked as undated and keep the original frame rate in other SER players.
- **SER headers** written by SeleneWatch now fill both of the header's date fields, as FireCapture does, so other players read the frame times.

### Interface and documentation

- Separator lines are easier to see in all themes.
- The README links to video tutorials on YouTube, and the MANUAL covers colour cameras, Lunar Atlas and batch scanning.
- **Help → Acknowledgements** credits NASA LRO/LOLA, SkySolver and the IAU/USGS lunar names.

### What was tested

The release build passes all 28 automated test suites. The desktop end-to-end test also passes: it covers a synthetic Moon and sky, a time-lapse, and a real lunar recording.
