<img src="icons/selenewatch-256.png" alt="SeleneWatch logo" width="112" align="right">

# SeleneWatch

### Catch the unexpected. Time-lapse the Moon and planets.

SeleneWatch is a free, open-source astronomy application for Windows that uses a camera—on a telescope or a fixed lens—to capture both fleeting events and gradual changes in the sky.

Record the Moon or planets on demand, explore lunar terrain with Live Lunar Atlas, watch for events such as meteors, satellite transits and lunar impact flashes, or build time-lapses of changes like lunar shadows and planetary rotation.

It combines real-time event detection, UTC-timestamped lossless recordings (with frames from before and after each event), stacked time-lapses, and lunar and planetary guiding directly through the main camera—making extended, unattended observing sessions practical.

It works with ZWO, QHYCCD, Player One and ToupTek cameras, or with your own SER and AVI recordings.

[Download releases](https://github.com/ppissias/SeleneWatch/releases) · [Website](https://startales.eu/SeleneWatch/) · [Video tutorials](#video-tutorials) · [User manual](MANUAL.md) · [How flashes are found](FLASH_DETECTION.md) · [Camera settings guide](CAMERA_SETTINGS_GUIDE.md)

> **What SeleneWatch saves are candidates, not discoveries.** A clip shows that something changed in the frame. What it was is for you to judge, and a lunar impact flash is normally confirmed only when another observer recorded it too.

## Start here

- [Video tutorials](#video-tutorials)
- [What you can do with it](#what-you-can-do-with-it) ([Sky](#1-watch-the-sky-through-the-night) · [Capture](#2-capture-lunar-and-planetary-video) · [Lunar Atlas](#3-explore-the-moon-with-live-lunar-atlas) · [Time-lapses](#4-time-lapses-of-the-moon-and-the-planets) · [Lunar shadows](#5-shadows-crossing-the-moon) · [Impact flashes](#6-impact-flashes-on-the-moons-dark-side))
- [Surface-feature and planetary guiding](#surface-feature-and-planetary-guiding)
- [Batch scanning and command-line scanner](#also-in-selenewatch)
- [Status on your phone](#status-on-your-phone)
- [Also in SeleneWatch](#also-in-selenewatch)
- [Getting SeleneWatch](#getting-selenewatch)
- [How far it has been tested](#how-far-it-has-been-tested)
- [Documentation](#documentation)
- [Acknowledgements](#acknowledgements)

![SeleneWatch replaying a lunar recording in Shadows / crossings mode](docs/images/readme-main-window.png)

*SeleneWatch playing a recorded lunar video in **Shadows / crossings** mode. At the top are the five modes, on the right the detection settings with their live graph.*

---

## Video tutorials

<table>
  <tr>
    <td width="33%" valign="top">
      <a href="https://youtu.be/CwNk60LUJKg"><img src="docs/images/youtube-lif-get-ready.jpg" alt="Lunar impact flash monitoring with Get ready on YouTube — a simulated earthlit Moon with feature names, the bright side excluded, and a test flash with its light curve" width="300"></a><br>
      <b><a href="https://youtu.be/CwNk60LUJKg">Lunar Impact Flash (LIF) Monitoring with Get ready</a></b><br>
      Preparing a flash watch step by step with <b>Get ready</b>, then the watch and its report. Shown with the simulated camera and test flashes.
    </td>
    <td width="33%" valign="top">
      <a href="https://youtu.be/6nYmAr_bcTI"><img src="docs/images/youtube-crater-shadows.jpg" alt="Capturing moving lunar crater shadows on YouTube — lunar craters near the terminator and the Process time-lapse window with its alignment points" width="300"></a><br>
      <b><a href="https://youtu.be/6nYmAr_bcTI">Capturing Moving Lunar Crater Shadows</a></b><br>
      A two-hour lunar time-lapse, from the camera settings and the lunar anchor to alignment, sharpening and the finished video.
    </td>
    <td width="33%" valign="top">
      <a href="https://youtu.be/G2mTuq71twY"><img src="docs/images/youtube-geminids-2026.jpg" alt="Geminids 2026 on YouTube — 42 captured meteors from 14–15 December 2026" width="300"></a><br>
      <b><a href="https://youtu.be/G2mTuq71twY">Geminids 2026: 42 captured meteors</a></b><br>
      Forty-two captured Geminids meteors from 14–15 December 2026 shown on video.
    </td>
  </tr>
  <tr>
    <td width="33%" valign="top">
      <a href="https://youtu.be/gW-bCJMfgOw"><img src="docs/images/youtube-lif-monitoring.jpg" alt="Lunar Impact Flash (LIF) Monitoring on YouTube — SeleneWatch in Flashes mode on an earthshine crescent, with the noise map overlay" width="300"></a><br>
      <b><a href="https://youtu.be/gW-bCJMfgOw">Lunar Impact Flash (LIF) Monitoring</a></b><br>
      Watching the earthshine for lunar impact flashes in Flashes mode.
    </td>
    <td width="33%" valign="top">
      <a href="https://youtu.be/46wMeEYT3oE"><img src="docs/images/youtube-lunar-atlas.jpg" alt="Live Lunar Plate Solving and Interactive Lunar Atlas on YouTube — SeleneWatch labelling the craters around Plato offline, with the Fontenelle feature card open" width="300"></a><br>
      <b><a href="https://youtu.be/46wMeEYT3oE">Live Lunar Plate Solving &amp; Interactive Lunar Atlas</a></b><br>
      Lunar Atlas identifies the Moon offline, labels the craters in view, and opens a crater's details.
    </td>
    <td width="33%" valign="top">
      <a href="https://youtu.be/CpH4f08rm_M"><img src="docs/images/youtube-tutorial.jpg" alt="SeleneWatch Tutorial on YouTube — Real-time sky, lunar and planetary monitoring" width="300"></a><br>
      <b><a href="https://youtu.be/CpH4f08rm_M">SeleneWatch Tutorial</a></b><br>
      A walkthrough of sky monitoring, transit detection, lunar impact flashes, and lunar and planetary time-lapses.
    </td>
  </tr>
</table>

**Articles**

- [ScopeTrader article on SeleneWatch](https://scopetrader.com/lunar-impact-flash-monitor-selenewatch/) (21 December 2026)

---

## What you can do with it

### 1. Watch the sky through the night

Point a camera at the sky, start Monitoring, and go to bed. SeleneWatch compares every frame with what it has learned the sky looks like, and saves a clip whenever something appears: meteors, lightning, aircraft, satellites, or anything else that happened where the camera was pointing.

There are two ways to watch:
- **Fast events**, with exposures up to 40 ms: meteors, lightning and anything that moves, with its path frame by frame.
- **Slow and faint**, with exposures up to 2 seconds: faint light that lasts, such as aurora or airglow, with a time-lapse of the whole night beside it.

For a meteor watch, you can tick **Only keep meteors** before starting Fast sky monitoring. It looks for fast motion across consecutive frames. **It permanently removes the SER video of every clip in which it finds no likely meteor.** Pictures and measurements stay. Leave it off to keep every recording, including possible single-frame meteors.

To catch fainter meteors, tick **Faint meteors (experimental)**. A second search then looks at every frame for a faint light that moves on by the same step three times in a row, and saves a clip of each. [Faint meteors](MANUAL.md#faint-meteors-experimental)

For a long lens on a fixed tripod, **Compensate for star drift** helps the detector follow the stars as they move. [Watching the sky](MANUAL.md#2-watching-the-sky)

In the morning, a report lists the night's events. It groups them by what was measured, not by guesses: **brief** (everything in one place within a fifth of a second, such as a glint or a very short meteor), **moving** (along a straight line, such as an aircraft, a satellite or a meteor seen on several frames), **wide** (a large part of the sky at once, such as lightning) and **other**. A long aircraft crossing saved as several clips is shown as one event. Each event shows its frames, plays its animation, and opens the original video in your SER player or, with **Open in SeleneWatch**, in SeleneWatch's own viewer to adjust brightness and asinh stretch, zoom and pan, choose a frame range and crop, and export an animated GIF or an uncompressed AVI with per-frame UTC times.

<p align="center">
  <img src="docs/images/readme-meteor-realtime.gif" alt="A meteor captured automatically on 21 November 2026, played at its real speed" width="426">
  &nbsp;&nbsp;
  <img src="docs/images/readme-meteor-20261125-realtime.gif" alt="A bright meteor streaking across the frame on 25 November 2026, played at its real speed" width="230">
</p>

*Two meteors caught automatically by a fixed camera (ZWO ASI120MM Mini), played at their real speed: left, 21 November 2026 at 03:49:57 UTC; right, 25 November 2026 at 22:05:24 UTC (30 ms exposures, 34 frames over 1.1 s, 48.6 σ peak rise; its full overview is in the [user manual](MANUAL.md#2-watching-the-sky)).*

![The overview SeleneWatch made of that meteor](docs/images/readme-meteor-overview.jpg)

*The overview SeleneWatch saved with it: where in the frame it happened, the frames before, during and after, and what changed. The hatched area is a mask over the rooftops, where nothing is tested.*

![The morning report of that night](docs/images/sky-report.png)

*The report of the same night: 55 clips became 25 events, 12 of them brief (the meteor is one). The pictures are crops around each event, so its shape shows: several of the brief events are streaks.*

### 2. Capture lunar and planetary video

Frame your target in Preview and press **Record**. Set a frame count or record until you press **Stop**. SeleneWatch saves the original camera frames and their timestamps in a lossless SER video. [Recording controls](MANUAL.md#7-recording-every-frame)

Watch **Processing** beside the status messages. **Near limit** means there is little time left to handle each frame. Hover over the reading for [timings and advice](MANUAL.md#processing-load). The camera's reported drops appear separately.

![SeleneWatch Preview showing a lunar close-up, the Record controls, and the histogram](docs/images/readme-capture-preview.jpg)

*A Celestron C9.25 lunar recording playing in SeleneWatch’s Preview mode. The **Record** controls are above the image, and the histogram is at right.*

<a name="live-lunar-atlas"></a>

### 3. Explore the Moon with Live Lunar Atlas

Switch to **Lunar Atlas** in the top **Mode** bar while previewing the Moon—from a live camera or a SER/AVI recording—to identify lunar craters, maria, mountain ranges, valleys, rilles, and historic mission landing sites directly on the live image.

With preview stopped, drop a Moon photo or stack (PNG, JPEG, TIFF, or FITS) onto the Atlas or click **Open image…**, then **Identify Moon** to explore the same features on a still image.

By default, SeleneWatch solves the Moon **locally and offline** against bundled public-domain NASA LRO/LOLA maps using your capture UTC timestamp (with optional online fallback to [SkySolver](https://skysolver.app) if needed). Once identified, foreshortened crater rings, feature labels, a 15° selenographic grid, and a Lunar North arrow follow live telescope drift in the camera view. Move the pointer across the Moon to read live latitude, longitude, LOLA elevation, and Sun altitude, or click any feature to open its north-up NASA LRO close-up, west-to-east LOLA elevation profile, local shadow geometry, and nearby landmarks. You can also save an annotated PNG overlay and feature catalogs (`lunar_atlas.txt` and `lunar_atlas.json`) automatically alongside untouched raw `.ser` recordings. [Lunar Atlas in the manual](MANUAL.md#lunar-atlas)

![Live Lunar Atlas identifying lunar craters and LOLA topography offline in SeleneWatch](docs/images/manual-lunar-atlas.png)

*Live Lunar Atlas solving a recorded lunar video offline against bundled NASA LRO/LOLA maps: foreshortened crater rings, named features, lat/lon grid, Lunar North arrow, live cursor coordinates/elevation, and the floating **Aristoteles** feature card with a north-up NASA LRO close-up and west-to-east LOLA elevation profile.*

<a name="2-time-lapses-of-the-moon-and-the-planets"></a>

### 4. Time-lapses of the Moon and the planets

Shadows lengthen across lunar craters, Jupiter turns, its moons move. A time-lapse shows changes too slow to see at the eyepiece.

Switch to **Mode: Time-lapse**, preview and frame your target, and start a session. At a fixed interval, for example every minute, SeleneWatch captures a short burst of frames, keeps the sharpest, aligns and stacks them, and saves each stack as a 32-bit FITS file. Above the preview you can switch live between **Live camera**, **Latest stack**, and **Sequence loop**, and inspect completed frames from the collapsible **Latest stacks** strip below. A **feature lock** follows a crater or the planet's disk, and can guide your mount to keep it in the field for hours. A Moon time-lapse is aligned on a steady area you choose (the lunar anchor) rather than on the whole frame, where a passing cloud could turn the image; a planet is kept centred on its disk.

The moons of a planet are often too faint for the exposure that suits the planet. With a live camera, each interval can have a second burst with a longer exposure, and SeleneWatch joins the two afterwards. *This is new and has only been tried with drawn planets so far.* [Two exposures in the manual](MANUAL.md#two-exposures-for-a-planet-and-its-moons)

With **Also watch for transits** enabled, you get a nightly report of crossings detected between bursts when the time-lapse ends.

Choose **Fixed camera** under **Target preset** for sunsets, moving clouds, or a landscape. The time-lapse keeps the camera framing and shows changes in light as the scene changes. [Time-lapse instructions](MANUAL.md#3-time-lapses-of-the-moon-and-the-planets)

<p align="center">
  <img src="docs/images/readme-saturn-titan.gif" alt="Animated test time-lapse of Saturn with Titan moving beside the rings" width="363">
</p>

*A short test time-lapse of Saturn with an 80 mm telescope (9 December 2026, real capture): 35 frames from 48 one-minute stacks over 47 minutes, with Titan moving beside the rings.*

<p align="center">
  <img src="docs/images/lunar-shadows-triptych.gif" alt="Animated triptych of lunar crater shadows moving across Purbach and Regiomontanus, Ptolemaeus, and Walther" width="522">
</p>

*Shadows move across lunar craters in a two-hour time-lapse near the terminator (16 December 2026, real capture): Purbach/Regiomontanus, Ptolemaeus and Walther. Each loop shows 86 frames from 114 one-minute stacks (15-second bursts, best 25% stacked).*

After capture, open **Process time-lapse…** to re-align, sharpen, adjust brightness and colour, review dropped stacks on a quality graph, and export MP4, GIF, or lossless SER. An absolute quality filter with a draggable threshold line drops soft stacks, and **Multi-point (tile alignment)** steadies a Moon time-lapse by matching many small squares of ground, because the air moves each part of the picture differently. The alignment points are drawn on the preview, where you can add and remove them and draw exclusion zones over moving shadows. During the capture, **Multi-point alignment in each burst** does the same between the frames of every Moon burst, for sharper stacks. Sessions with saved raw bursts can be stacked again later, with or without it. A histogram below the After preview follows the processed brightness as you stretch and sharpen. Each processing run has its own output folder. For the Moon it also holds a report: how the Moon's distance and size changed during the time-lapse, calculated from your site and the time and measured in the pictures, with the first and the last picture to compare.

Zoom and draw a crop in the **After** preview to export a close-up at the size you see. **MP4 quality** offers **Medium**, **High** and **Very high**. [Time-lapse instructions](MANUAL.md#improving-it-afterwards)

![Processing a lunar time-lapse in SeleneWatch](docs/images/manual-resharpen.png)

*Processing a short test time-lapse made from a recorded video of the Alpine Valley region. On the left is the list of stacks, in the centre the same area **Before** and **After** sharpening at 100%, on the right the controls.*

<a name="3-shadows-crossing-the-moon"></a>

### 5. Shadows crossing the Moon

Aircraft, the International Space Station and satellites pass in front of the sunlit Moon as dark silhouettes. A watch for shadows looks only for parts of the Moon that suddenly get darker, so the shimmer of the bright surface does not set it off. Unpredicted crossings are saved as they happen; for a predicted one, SeleneWatch can record every frame over a time you set in advance.

The feature lock and mount guiding keep the Moon in place. Use **Measure** on the sunlit Moon to check the bright end of the histogram as you adjust exposure and gain. The session can end by itself: at a time, after a duration, or when the Moon sinks too low.

For a faint crossing, try [**Enhanced shadow detection (experimental)**](MANUAL.md#enhanced-shadow-detection-experimental). It looks for a shadow moving steadily across three aligned frames. The usual one-frame check stays available for fast crossings.

A dark patch can also come from the edge of the stabilized view, from the Moon's moving edge, or from a crater's shadow that the seeing moves by a pixel. Each event's page (**Event details ↗** on its card) shows each trigger frame's comparison at full size beside its trigger, opening the originals in a new tab. **Filter out lunar edge artifacts**, on by default, drops these candidates before clip capture in the desktop app and CLI. With it off they are saved, and the report labels them. If SeleneWatch cannot check the edge motion for a candidate, it keeps the candidate and labels it **Limb unchecked**.

<p align="center">
  <img src="docs/images/transit-iss-nasa-moon.gif" alt="Animated preview of the ISS crossing the Moon on a public-domain NASA sequence" width="384">
  &nbsp;&nbsp;
  <img src="docs/images/transit-iss-nasa-sun.gif" alt="Animated preview of the ISS crossing the Sun on a public-domain NASA sequence" width="384">
</p>

*Sample data: animated clip previews (`04_event_preview.gif`) saved automatically by SeleneWatch for public-domain NASA lunar (left, 16 March 2019, `NHQ201903160004`) and solar (right, 24 June 2020, `NHQ202006240004`) ISS transit sequences (credit: NASA / Joel Kowsky).*

![An ISS silhouette crossing the Moon, detected by SeleneWatch on a public-domain NASA sequence](docs/images/transit-iss-nasa-moon.png)

*Sample data: the overview SeleneWatch saved for the same public-domain NASA lunar ISS transit sequence (credit: NASA / Joel Kowsky, `NHQ201903160004`), replayed through the shadows watch at its default K 12 with a one-frame trigger. SeleneWatch detected all five crossing frames in a straight line (grouped as **Moving**, 220 σ deepest fall) and centred the crop strip on the ISS silhouette. The [user manual](MANUAL.md#4-shadows-crossing-the-moon) also shows the solar ISS transit overview and a test-signal run.*

*Unexpected bench validation (real capture):* not quite the ISS—while testing the shadows watch live at a bright window on a ZWO ASI120MM Mini, an uninvited bug flew through the frame and got tracked across 4 frames over 0.10 s in a straight line (5,767 px/s, 99.7 σ deepest fall, grouped as **Moving**):

<p align="center">
  <img src="docs/images/transit-bug-window.gif" alt="Animated clip of a bug flying past a bright window during daytime bench testing of the shadows watch" width="460">
</p>

![SeleneWatch detection overview of a bug crossing a bright window during daytime bench testing](docs/images/transit-bug-window.png)

<a name="4-impact-flashes-on-the-moons-dark-side"></a>

### 6. Impact flashes on the Moon's dark side

Small meteoroids hit the Moon all the time. On the part of the Moon lit only faintly by the Earth (earthshine), a large enough impact shows as a brief flash of light, from a few hundredths of a second up to about a second. Amateurs with a small telescope and a video camera can record these **lunar impact flashes**.

SeleneWatch compares every pixel with its own usual noise, so it notices a small sudden light on the dark side. The bright sunlit side and its glare are left out. Each flash is saved as a clip that begins before it. With [Determine Lunar Coordinates](MANUAL.md#lunar-coordinates) it also gets its place on the Moon.

<p align="center">
  <img src="docs/images/flash-nasa-2013.gif" alt="Animated preview of the 17 March 2013 Mare Imbrium lunar impact flash on NASA MSFC telescope footage" width="420">
</p>

*Sample data: a real impact, the flash of 17 March 2013 in Mare Imbrium. It was recorded by NASA's Marshall Space Flight Center (Meteoroid Environment Office) and published by NASA's Goddard Space Flight Center (`SVS 11806`, public domain). SeleneWatch played the recording, found the flash and made this animation.*

**Get ready, step by step.** A button in the **Flashes** panel lists the preparations: your place and telescope, brightness, stabilization, guiding, seeing, what is not watched, noise and lunar coordinates. It shows what is done and what was measured. Several steps are optional, and you can start at any time. [Get ready for a flash watch](MANUAL.md#get-ready-for-a-flash-watch)

**Three ways to find a flash.** The standard detection always runs and saves a clip at once. Beside it, the experimental **Faint search** adds up the light of whole spots. It saves a clip of each find too, and lists them as **possible faint flashes** in the nightly report. **Enhanced flash detection** is for small, sharp flashes; you switch it on yourself. A flash that several of them find is saved once. [How SeleneWatch finds lunar impact flashes](FLASH_DETECTION.md) explains all three with pictures, and says what was measured.

![Determine Lunar Coordinates on a recorded earthlit Moon](docs/images/manual-flash-coordinates.png)

*A real recording of the earthlit Moon in **Flashes** mode. SeleneWatch has found out which part of the Moon it sees: look at the crater names, the rings and the yellow edge of the Moon.*

**The next morning,** the nightly report sorts the events and shows the frames around each flash. Every flash has [a page of its own](MANUAL.md#the-flash-page) with its light curve, its place on the Moon, and files for other observers. [Flashes in the nightly report](MANUAL.md#flashes-in-the-nightly-report)

![A nightly report of a flash watch](docs/images/manual-flash-report.png)

*Test data: the report of a short watch with three marked test flashes in a real recording. Look at the selection buttons, the list of events, and the frames below each picture.*

#### Watch flashes together (experimental)

A flash is confirmed only when another telescope at another place recorded it too. **Watch together** connects a private group of observers during the night. When one station reports a flash, the others see it on a map of the Moon within seconds. Their stations can also search their own frames at that place and time, and so find a flash that was too faint for them to detect alone. Your video and your exact position stay with you.

![Collaborative lunar flash watching window showing a simulated 6-node run on the live lunar map](docs/images/manual-collab-live.png)

*Simulated test data, not real impacts. The green flash was reported from five places. The two light blue ones were found by partners who searched their frames. The amber one was seen from one place only.*

It was tested in software and with simulated stations, not yet with separate telescopes on a real night. You can try it alone with six simulated stations. [Watch lunar flashes together](MANUAL.md#watch-lunar-flashes-together-experimental) · [All rules in detail](COLLABORATIVE_WATCHING.md)

#### Not every light is a flash

<p align="center">
  <img src="docs/images/readme-satellite-crossing-1.gif" alt="Animated real-camera clip of a bright satellite streak crossing the dark side of the Moon during a Flashes watch" width="360">
  &nbsp;&nbsp;
  <img src="docs/images/readme-satellite-crossing-2.gif" alt="Animated real-camera clip of a satellite crossing the dark earthshine beside the sunlit crescent during a Flashes watch" width="360">
</p>

*Two satellites that crossed the dark side during flash watches (real captures). The report marks such lights as moving.*

---

## Asteroid occultations

When an asteroid hides a star for some seconds, **Occultation** in the **Tools** bar helps you to record it. Type the star of the prediction. SeleneWatch finds it in the picture, shows its name, measures whether the exposure suits it, and records the minutes around the predicted time. Beside the video it notes how far the clock was off, so that other programs can measure the event. It was tried with drawn stars, not yet with a real one. [Asteroid occultations](MANUAL.md#asteroid-occultations)

---

## Surface-feature and planetary guiding

**Polar alignment assistant: still under test.** The **Polar alignment** button in the top **Tools** bar is switched off in this release, because the assistant has not been tried on a real mount yet. It will solve star fields at three positions of the mount, find where the mount's axis points, and guide you while you turn the knobs. A mount that stands up to 15° off is no problem: then you turn the tripod first. The manual [describes it](MANUAL.md#polar-alignment-assistant), and how to [practise it indoors](MANUAL.md#practise-a-polar-alignment) with drawn stars and a mount simulator.

**Go to the Moon or a planet: still under test.** The button **Go to…** solves the stars where the telescope looks, warns you, tells the mount where it is, and slews to the Moon, Jupiter, Saturn, Uranus or Neptune, or to the star of an asteroid occultation. Then it solves again and corrects until the target is near the middle. A large **STOP** is in reach the whole time. It too is switched off for real mounts until it has been tried on one, and it can be [practised indoors](MANUAL.md#go-to-the-moon-or-a-planet).

In **Settings → Configure plate solving…**, choose ASTAP or Watney and optionally let the other solver try if the first fails. [Test a star field](MANUAL.md#plate-solve-a-star-field) in Preview to check where the camera points. SeleneWatch can try different exposures and restore the original one. Click **ⓘ** in either window for help.

Keeping a lunar region or a planet centred for hours usually fails with standard star guiders—there are no guide stars on the Moon, and the Moon moves at its own rate against the stars. SeleneWatch guides directly on the main camera's live stream instead.

Draw a box around a crisp lunar crater, terminator detail, or a planet's disk (SeleneWatch automatically uses **Feature Lock** for lunar surface detail and **Disk centroid** for full disks), and it tracks drift to sub-pixel precision in real time. Open **Tools → Guiding** to monitor **Match score**, **Drift speed**, and a live 2D **drift bullseye plot** inside your tolerance ring. Once calibrated against your [ASCOM](https://ascom-standards.org/) mount, it sends **guide pulses only** (never slews, parks, or unexpected tracking changes) to hold the feature steady through time-lapses, shadow-transit watches, impact-flash runs, or long continuous recordings. If clouds break the lock, guiding pauses and waits through a grace period before ending safely; you can also watch live drift speed along RA and Dec to refine polar alignment.

![Feature lock tracking a lunar crater in SeleneWatch](docs/images/readme-guiding.png)

*Feature lock tracking a sunlit lunar crater on a real recording: the dashed cyan box marks the reference position, the solid green box follows the crater as the field drifts, and the floating Guiding window shows live match score, drift speed, a 2D drift bullseye plot inside the tolerance circle, and ASCOM pulse-guiding controls.*

---

## Status on your phone

Leaving the telescope running outside while you step indoors? Open **Session → Status on your phone…**, click **Start status page** (and optionally tick **Start automatically when SeleneWatch opens**), and scan the QR code to open a read-only status page on your local home network—no cloud account, no port forwarding, protected by a session key, and off by default.

From your phone's browser you can check what SeleneWatch is doing (Monitoring, Preview, or Time-lapse), when the session is scheduled to end, whether the feature lock and guiding hold, live frame rate, processing load and free disk space, the latest saved clip's crops, and a live preview snapshot. An undated replay is still usable, with relative timing and capture UTC marked unknown.

<p align="center">
  <img src="docs/images/phone-status-live.png" alt="SeleneWatch read-only status page on a phone during a live Flashes watch, showing session state and scheduled end, event counts with the latest clip's crops, guiding lock, camera and disk health, and a live view" width="320">
</p>

*The read-only status page on a phone during a live Flashes watch (16 December 2026): live session state, scheduled end time, event counts with the latest saved clip's crops, guiding lock, camera and disk health, and the live view (brightened here so the Moon can be seen).*

---

## Also in SeleneWatch

- **Cameras:** ZWO ASI, QHYCCD, Player One, and ToupTek (with the brands whose cameras it makes, such as Altair). Recordings in SER and uncompressed AVI, with FireCapture's log files. A synthetic Moon and sky, and a [simulated camera](MANUAL.md#the-simulated-camera) that shows the Moon as your own telescope would, for practice without hardware.
- **Capture controls:** SeleneWatch locks the live camera settings while recording. When a session ends, it shows which files it is still finishing and when you can start again.
- **Focused workspace:** switch between **Flashes**, **Shadows / crossings**, **Sky**, **Time-lapse**, and **Lunar Atlas** in the top **Mode** bar; open **Camera**, **Guiding**, and **Display** as floating tool windows from the **Tools** bar. The menu bar keeps current-run actions under **Session**, saved-output workflows under **Results**, and persistent choices under **Settings**. Adjust clip timing and safety limits under **Settings → Capture & storage…**; switch between Dark, Red night vision, and System themes, or press `F11` for Focus view.
- **Preview first, then capture:** Preview always comes first across live cameras and recordings. See the camera's real pixels at any zoom, optionally stabilize the preview or detection against mount shake, stretch the display, read the histogram, let the detector adapt cleanly to the scene, and see what would trigger, without saving anything.
- [**Measure**](MANUAL.md#17-measure) shows the histogram of a box or polygon you draw on the preview. Its Seeing tab measures the blur of the lunar limb and checks whether Minimum patch fits a faint flash. In the sky watches, [Focus](MANUAL.md#focus) finds a star and shows whether it gets sharper or wider as you turn a wide lens. In the Moon watches and Time-lapse, [Focus](MANUAL.md#focusing-a-telescope) plots the width of the Moon's edge or a star as you turn the telescope's focuser. It leaves the camera settings alone.
- **Unattended nights:** the session ends by itself at a time, after a duration, at dawn or when the Moon sets, and also when the camera, the guiding or the disk fails. You choose whether the mount then keeps tracking.
- **Scheduled recording:** record over a time set in advance for a predicted event. [Recording controls](MANUAL.md#7-recording-every-frame)
- **Lossless evidence:** every saved frame is kept exactly as the camera delivered it, with its time and index, and test signals are marked on every frame they touch.
- **Copies of a part of a recording:** the recording viewer saves chosen frames, cropped if you like, as an unprocessed SER with their times, or whole frames as an uncompressed AVI for other programs with a list of each frame's UTC time. [The recording viewer](MANUAL.md#the-recording-viewer)
- **Your AI agent sets up the watch (experimental):** an agent such as Claude Code, Codex or Gemini CLI looks through the camera, sets exposure, guiding, mask and detection, and tries them on the live picture. You start the watch. So far tried only with a simulated camera and simulated mounts. [Letting your AI agent set up a watch](MANUAL.md#110-letting-your-ai-agent-set-up-a-watch-experimental)
- **Batch scan recordings** (**Results → Batch scan recordings…**): select folders and SER/AVI recordings in the desktop app, inspect formats and durations, choose **Flashes** or **Shadows / crossings** (with an optional `K` for each file just above its noise, stabilization, and lunar edge-artifact filtering), run scan-only sweeps or full clip exports (also without videos, to save disk space), list possible faint flashes, and review one batch HTML report with per-recording pages. [Batch scanning in the desktop app](MANUAL.md#batch-scanning-in-the-desktop-app)
- **Command-line scanner (`SeleneWatchCli.exe`):** run the same single-file or recursive folder batch scans unattended from PowerShell or scripts, with `--scan-only`, `--auto-tune-k` (a `K` just above the noise of each file), `--resume`, JSON/CSV/HTML summaries, and optional full evidence export. [Command-line scanner](MANUAL.md#annex-b-command-line-scanner-selenewatchcli)

---

## Getting SeleneWatch

Download the latest release from the [releases page](https://github.com/ppissias/SeleneWatch/releases). It comes as a Windows installer (per user, no administrator rights needed) or as a zip to run from any folder. Windows 10 or 11, 64-bit.

Install your camera maker's driver first. ZWO's library comes with SeleneWatch; for the other cameras SeleneWatch finds the maker's library on your computer. To guide a mount, install the [ASCOM Platform](https://ascom-standards.org/) and your mount's driver. The [user manual](MANUAL.md#11-installing-and-connecting-a-camera) has the details.

---

## How far it has been tested

- **In use:** the sky watch, all night with a ZWO ASI120MM Mini, catching meteors, aircraft and satellites; Moon time-lapses at the telescope; tested on hardware with ZWO ASI (ASI120MM Mini), QHYCCD (QHY5L-II colour), and ToupTek cameras.
- **Tested in software:** every feature, with automated tests, recordings from 2010 to 2019, public-domain NASA sequences (lunar and solar ISS transits at K 12, and NASA MSFC's 17 March 2013 lunar impact flash recording), and test signals added to real lunar recordings.
- **Waiting for real tests:** Player One cameras on hardware; the polar alignment assistant on a physical mount (switched off until then); a whole night of mount guiding under the Moon; an impact flash or a shadow caught at the telescope; a predicted ISS transit recorded on schedule; a watch set up by an AI agent under the real Moon; exported AVIs checked in ALFI / LunarScan and with a real colour camera recording; a real multi-site collaborative lunar flash watch at separate telescopes.

The [user manual](MANUAL.md#11-what-has-been-tested) lists what has been tested, feature by feature.

---

## Documentation

| Document | For | What it covers |
| --- | --- | --- |
| [Get ready video](https://youtu.be/CwNk60LUJKg) | Observers | YouTube walkthrough of preparing a flash watch with **Get ready**, the watch and its report, with the simulated camera and test flashes |
| [Crater shadows video](https://youtu.be/6nYmAr_bcTI) | Observers | YouTube walkthrough of capturing and processing a two-hour lunar time-lapse |
| [Geminids 2026 video](https://youtu.be/G2mTuq71twY) | Observers | YouTube video of 42 captured Geminids meteors from 14–15 December 2026 |
| [Lunar impact flash video](https://youtu.be/gW-bCJMfgOw) | Observers | YouTube walkthrough of watching the earthshine for lunar impact flashes |
| [Lunar Atlas video](https://youtu.be/46wMeEYT3oE) | Observers | YouTube walkthrough of live lunar plate solving and the interactive Lunar Atlas |
| [Video tutorial](https://youtu.be/CpH4f08rm_M) | Observers | YouTube walkthrough of sky monitoring, transits, lunar impact flashes, and time-lapses |
| [User manual](MANUAL.md) | Observers | Setting up, observing workflows, the report and the files, troubleshooting |
| [How SeleneWatch finds lunar impact flashes](FLASH_DETECTION.md) | Observers | The three kinds of flash detection explained with pictures, and what was measured |
| [Camera settings guide](CAMERA_SETTINGS_GUIDE.md) | Observers | Exposure, gain and histogram for each kind of observing |
| [Collaborative watching guide](COLLABORATIVE_WATCHING.md) | Observers & developers | Experimental `/v1` protocol, matching rules, disk holds, 4-guard recovery checks, hosting, and session reports |
| [Python client for Watch together](clients/python/README.md) | Developers | Joining a group watch from your own Python program: one file, with examples |
| [Developer guide](DEVELOPER.md) | Contributors | Building from source, tests, packaging |
| [Project description](PROJECT_DESCRIPTION.md) | Reviewers | The design and the rules that keep saved data trustworthy |
| [Third-party licenses](THIRD_PARTY_LICENSES.md) | Everyone | The libraries SeleneWatch uses and their licenses |

---

## Acknowledgements

### Software & Utilities

#### Open Source Software & Libraries

SeleneWatch is built with the following open-source libraries and components (license details in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)):

- **Qt 6** by The Qt Company and contributors ([qt.io](https://www.qt.io)) — desktop interface, images, networking and threads, dynamically linked under the GNU LGPL v3.
- **OpenCV** by the OpenCV team ([opencv.org](https://opencv.org)) — edge-aware debayering, phase-correlation burst alignment and live Lunar Atlas drift tracking, rigid Euclidean/ECC lunar alignment, SIFT/FLANN/RANSAC/CLAHE orthographic feature matching in the offline local lunar plate solver, pyramidal Lucas–Kanade point matching for tile alignment, Lanczos resampling, bilateral pre-denoise, linear unsharp masking, and morphological/distance-transform region masking, under the Apache License 2.0.
- **CFITSIO** by NASA/GSFC HEASARC ([heasarc.gsfc.nasa.gov/fitsio](https://heasarc.gsfc.nasa.gov/fitsio/)) — reading and writing linear 32-bit floating-point FITS stacks with astronomy metadata headers.
- **FFmpeg** by the FFmpeg developers ([ffmpeg.org](https://ffmpeg.org)) — external LGPLv3 shared build (`win64-lgpl-shared`, with `libopenh264`) for encoding MP4, palette-optimized GIF time-lapses and compact event clip previews.
- **QR Code generator library** by Project Nayuki ([nayuki.io](https://www.nayuki.io/page/qr-code-generator-library)) — generates the QR code for **Session → Status on your phone**, under the MIT License.
- **Go standard library & `modernc.org/sqlite`** ([go.dev](https://go.dev/), [pkg.go.dev/modernc.org/sqlite](https://pkg.go.dev/modernc.org/sqlite)) — pure-Go HTTP/JSON server and embedded SQLite database compiled into the standalone `SeleneWatchServer.exe` collaboration server together with the small Go modules they need, under BSD-3-Clause, MIT and SQLite Public Domain.

#### Camera & Mount Software

- Camera SDKs for **ZWO**, **QHYCCD**, **Player One** and **ToupTek** cameras, and the **[ASCOM Platform](https://ascom-standards.org/)** for mount guiding. SeleneWatch ships ZWO's library; the others are installed separately by the observer.
- **[ASTAP](https://www.hnsky.org/astap.htm)** by Han Kleijn and **[Watney Astrometry](https://github.com/Jusas/WatneyAstrometry)** by Jussi Saarivirta — star-field plate solvers. Both are separate programs that the observer installs; SeleneWatch starts the one chosen in **Settings → Configure plate solving…**.
- The stars of the simulated camera are read from the star database of ASTAP on the observer's PC, which was made from data of the European Space Agency (ESA) mission **[Gaia](https://www.cosmos.esa.int/gaia)**, processed by the Gaia Data Processing and Analysis Consortium (DPAC).
- **[ERFA](https://github.com/liberfa/erfa)** — the numbers for the orbits of the planets, under the BSD 3-Clause License.

#### External Online Services

- **SkySolver** ([skysolver.app](https://skysolver.app)) — optional free, anonymous lunar plate-solving REST API (`/api/v1/solve/moon`) used only when the observer explicitly selects **Local → SkySolver fallback** or **SkySolver (online)** in **Lunar Atlas**, selects **Local -> SkySolver fallback** or **SkySolver only** under **Determine Lunar Coordinates** in **Flashes**, or clicks **Solve lunar position (SkySolver)** in a **Flash Analysis** page (`flash-<n>.html`). The default offline local solver runs locally on bundled NASA LRO/LOLA maps with zero internet traffic.
- **European Space Agency (ESA), [Gaia DR3](https://www.cosmos.esa.int/web/gaia)** — place, movement and brightness of the star of an asteroid occultation and of its neighbours, asked only when the observer looks for a star. It comes from the [Gaia archive of ESA](https://gea.esac.esa.int/archive/) (with the observer's own free account, if there is one), from VizieR and from [ARI Heidelberg](https://gaia.ari.uni-heidelberg.de/). Credit: **ESA/Gaia/DPAC**. Gaia data are processed by the [Data Processing and Analysis Consortium](https://www.cosmos.esa.int/web/gaia/dpac/consortium); national institutions support DPAC through the Gaia Multilateral Agreement. Requested references: [Gaia Collaboration (2016), mission paper](https://doi.org/10.1051/0004-6361/201629272), and [Gaia Collaboration (2023), DR3 release paper](https://doi.org/10.1051/0004-6361/202243940). [Gaia citation guidance](https://gea.esac.esa.int/archive/documentation/GDR3/Miscellaneous/sec_credit_and_citation_instructions/).
- **CDS (Centre de Données astronomiques de Strasbourg)** — [SIMBAD](https://simbad.cds.unistra.fr/simbad/) for the names of stars ([Wenger et al. 2000](https://doi.org/10.1051/aas:2000332)) and [VizieR](https://vizier.cds.unistra.fr/) for UCAC4, Tycho-2 and Gaia DR3 ([Ochsenbein, Bauer & Marcout 2000](https://doi.org/10.1051/aas:2000169); [service DOI](https://doi.org/10.26093/cds/vizier)), also from their copies in the USA and South Africa.

#### Development & Packaging

[CMake](https://cmake.org/) and [Ninja](https://ninja-build.org/) build the application; **Qt Test** and **CTest** run the automated suites; CPack and [WiX Toolset 3](https://wixtoolset.org/) create the Windows `.msi` installer and `.zip` archive.

#### AI Coding Assistants

The development of SeleneWatch has been supported by these AI coding assistants:

- <img src="docs/images/logos/claude.png" alt="Claude logo" width="20" height="20" /> **Claude** by Anthropic ([Claude](https://www.anthropic.com/claude))
- <img src="docs/images/logos/openai.png" alt="OpenAI logo" width="20" height="20" /> **Codex** by OpenAI ([Codex](https://openai.com/codex/))
- <img src="docs/images/logos/gemini.png" alt="Gemini logo" width="20" height="20" /> **Gemini** by Google ([Gemini](https://gemini.google.com/))
- **DeepSeek** by DeepSeek ([DeepSeek](https://www.deepseek.com/))

Logos are trademarks of their respective owners.

### Scientific References & Algorithms

References for established methods, standards and interfaces implemented directly in SeleneWatch's own code (algorithms and formats supplied by libraries such as OpenCV and CFITSIO are credited through those libraries above). Each entry identifies its contribution; related literature is omitted unless it supplies an additional method used here. The same credits are available inside the application via **Help → Acknowledgements**.

#### Detecting changes in the image

- **Wren, Azarbayejani, Darrell & Pentland (1997)** — *Pfinder: Real-Time Tracking of the Human Body*, [IEEE TPAMI 19(7), 780–785](https://doi.org/10.1109/34.598236). Per-pixel running Gaussian background model in `FlashDetector` and `clip_overview`, with an exponential time constant in seconds and firing-pixel hold-out.
- **Hampel (1974)** — *The Influence Curve and Its Role in Robust Estimation*, [JASA 69(346), 383–393](https://doi.org/10.1080/01621459.1974.10482962). Robust MAD × 1.4826 scale estimator for the sampled noise floor in `FlashDetector` and `clip_overview`, structured-scene noise in `FeatureLock`, outlier rejection in the lunar-limb fit (`lunar_limb`), residual, wavelet (the finest layer's, or each layer's with the earlier shared threshold) and dual-region sky noise scales in `stack_processor`, and sigma-clipped sky-annulus photometry in `flash_photometry`.
- **Welford (1962)** — *Note on a Method for Calculating Corrected Sums of Squares and Products*, [Technometrics 4(3), 419–420](https://doi.org/10.1080/00401706.1962.10490022). One-pass running mean and variance in `FrameTimingMeter` and `auto_tune`.
- **Turin (1960)** — *An Introduction to Matched Filters*, [IRE Trans. Inf. Theory 6(3), 311–329](https://doi.org/10.1109/TIT.1960.1057571). The faint search (`FaintFlashSearch`): the difference from the learned picture, in multiples of its noise, is matched with a spot as wide as a point of light, on one frame and in the sum of three.
- **Stetson (1987)** — *DAOPHOT: A Computer Program for Crowded-Field Stellar Photometry*, [PASP 99, 191–222](https://doi.org/10.1086/131977). Telling a point of light from a particle hit by fitting both a Gaussian spot and something narrower: in the enhanced flash detection and the recovery checks of **Watch together** (`fitFlashSpot`), and for the faint search's too sharp spots.
- **Gumbel (1958)** — *Statistics of Extremes*, [Columbia University Press](https://doi.org/10.7312/gumb92958). The law for the largest of many chance values, with which **Measure noise level** and auto-tune work out how high the noise reaches about once a minute (`noise_level`).
- **Reichenbach, Park & Narayanswamy (1991)** — *Characterizing Digital Image Acquisition Devices*, [Optical Engineering 30(2), 170–177](https://doi.org/10.1117/12.55783). The slanted-edge method: an edge that crosses the pixels at an angle shows the blur more finely than one pixel. **Measure on the Moon's limb** uses it on the sunlit and the earthlit limb (`point_spread`).

#### Keeping the field (feature lock & guiding)

- **Lewis (1995)** — *Fast Normalized Cross-Correlation*, Vision Interface 1995 ([author's expanded version](https://www.scribblethink.org/Work/nvisionInterface/nip.html)). Direct zero-mean normalised cross-correlation with parabolic sub-pixel peak fitting in `FeatureLock`.
- **Immerkær (1996)** — *Fast Noise Variance Estimation*, [CVIU 64(2), 300–302](https://doi.org/10.1006/cviu.1996.0060). The 3×3 second-difference operator (factor 6), paired with Hampel's MAD × 1.4826 scale, in `FeatureLock::pixelNoise`.
- **Harris & Stephens (1988)** — *A Combined Corner and Edge Detector*, [Alvey Vision Conference, 23.1–23.6](https://doi.org/10.5244/C.2.23). The two eigenvalues of the summed gradient products tell detail in both directions from a straight edge. `FeatureLock` refuses a box whose detail runs in one direction only.
- **Keys (1981)** — *Cubic Convolution Interpolation for Digital Image Processing*, [IEEE Trans. Acoust., Speech, Signal Process. 29(6), 1153–1160](https://doi.org/10.1109/TASSP.1981.1163711). Reading the learned picture between its pixels while the faint search follows the drifting Moon (`FaintFlashSearch`).

#### Time-lapse brightness levelling, sharpening & tone-mapping

- **Huber (1964)** — *Robust Estimation of a Location Parameter*, [Ann. Math. Statist. 35(1), 73–101](https://doi.org/10.1214/aoms/1177703732). Huber-reweighted iteratively reweighted least squares (IRLS) implemented in `stack_processor` to fit affine brightness levelling between aligned time-lapse stacks without cloud-edge bias.
- **Starck, Fadili & Murtagh (2007)** — *The Undecimated Wavelet Decomposition and its Reconstruction*, [IEEE TIP 16(2), 297–309](https://doi.org/10.1109/TIP.2006.887733). Six-layer isotropic undecimated (*à trous*) B3-spline (`[1, 4, 6, 4, 1]/16`) wavelet decomposition, with dyadic or linear layer sizes, and additive reconstruction implemented directly in `stack_processor` (`applyLinearSharpening`).
- **Starck & Murtagh (1998)** — *Automatic Noise Estimation from the Multiresolution Support*, [PASP 110(744), 193–199](https://doi.org/10.1086/316124). The default wavelet noise floor in **Process time-lapse**: each layer's noise as the image noise times that layer's white-noise ratio (computed from the B3 kernels in `waveletNoiseRatios`), with the image noise taken from the finest layer, in `stack_processor`.
- **Richardson (1972)** — *Bayesian-Based Iterative Method of Image Restoration*, [JOSA 62(1), 55–59](https://doi.org/10.1364/JOSA.62.000055), & **Lucy (1974)** — *An iterative technique for the rectification of observed distributions*, [AJ 79, 745–754](https://doi.org/10.1086/111605). The same iteration, found independently, credited to both: **Deconvolution → Lucy–Richardson** in **Process time-lapse**, implemented in `stack_processor`.
- **Dey, Blanc-Féraud, Zimmer, Roux, Kam, Olivo-Marin & Zerubia (2006)** — *Richardson-Lucy algorithm with total variation regularization for 3D confocal microscope deconvolution*, [Microsc. Res. Tech. 69(4), 260–266](https://doi.org/10.1002/jemt.20294). The total-variation term that holds back noise in the Lucy–Richardson iterations: **Regularisation** under **Deconvolution → Lucy–Richardson**, in `stack_processor`.
- **Wiener (1949)** — *Extrapolation, Interpolation, and Smoothing of Stationary Time Series*, Technology Press of MIT & John Wiley & Sons. **Deconvolution → Wiener** in **Process time-lapse**: one-step deconvolution with a constant noise-to-signal ratio (**Regularisation**), in `stack_processor`.
- **Moffat (1969)** — *A Theoretical Investigation of Focal Stellar Images in the Photographic Emulsion and Application to Photographic Photometry*, [A&A 3, 455](https://ui.adsabs.harvard.edu/abs/1969A%26A.....3..455M). The **Moffat** blur shape (with **Moffat beta**) for deconvolution in **Process time-lapse**, in `stack_processor`.
- **Levenberg (1944)** — *A Method for the Solution of Certain Non-Linear Problems in Least Squares*, [Q. Appl. Math. 2(2), 164–168](https://doi.org/10.1090/qam/10666), & **Marquardt (1963)** — *An Algorithm for Least-Squares Estimation of Nonlinear Parameters*, [J. SIAM 11(2), 431–441](https://doi.org/10.1137/0111030). The damped least-squares fit of a blurred step to brightness profiles across the lunar limb: **Measure on limb** in **Process time-lapse** (`measureLimbPsf` in `stack_processor`).
- **Donoho (1995)** — *De-Noising by Soft-Thresholding*, [IEEE Trans. Inf. Theory 41(3), 613–627](https://doi.org/10.1109/18.382009). Per-layer soft-threshold wavelet noise shrinkage (paired with Hampel's MAD × 1.4826 noise-floor scale) in `stack_processor`.
- **Lupton, Blanton, Fekete, Hogg, O'Mullane, Szalay & Wherry (2004)** — *Preparing Red-Green-Blue Images from CCD Data*, [PASP 116(816), 133–137](https://doi.org/10.1086/382245). Colour-preserving luminance-ratio `asinh` stretch with hue-preserving highlight scaling implemented directly in `stack_processor` (`applyStretchCurve`) for global and dual-region planet/moon video tone-mapping.
- **Kabsch (1976)** — *A Solution for the Best Rotation to Relate Two Sets of Vectors*, [Acta Cryst. A 32(5), 922–923](https://doi.org/10.1107/S0567739476001873). The best shift and rotation between two sets of points, in its form for a plane, when stacks are aligned (`tile_alignment`).
- **Kalal, Mikolajczyk & Matas (2010)** — *Forward-Backward Error: Automatic Detection of Tracking Failures*, [ICPR 2010, 2756–2759](https://doi.org/10.1109/ICPR.2010.675). Tile alignment matches each point to the picture and back, and drops a point that does not return to its place (`tile_alignment`).
- **Westerweel & Scarano (2005)** — *Universal Outlier Detection for PIV Data*, [Experiments in Fluids 39(6), 1096–1100](https://doi.org/10.1007/s00348-005-0016-6). Tile alignment drops a point whose movement is far from the median of its neighbours, measured by their own scatter (`tile_alignment`).

#### Sun, Moon positions & offline lunar shading

- **Meeus (1998)** — [*Astronomical Algorithms*, 2nd ed.](https://shopatsky.com/products/astronomical-algorithms-2nd-edition), Willmann-Bell. Through NOAA's Solar Calculator ([calculation details](https://gml.noaa.gov/grad/solcalc/calcdetails.html)) for `sunAltitudeDegrees`; Greenwich Mean Sidereal Time (Ch. 12), solar longitude (Ch. 25), truncated ELP-2000/82 lunar coordinates and distance (Ch. 47) in `geocentricMoon` (`moon_position.cpp`), and lunar optical libration & selenographic solar coordinates (Ch. 53) in `computeLunarEphemeris` (`local_lunar_solver.cpp`).
- **Simon, Bretagnon, Chapront, Chapront-Touzé, Francou & Laskar (1994)** — *Numerical expressions for precession formulae and mean elements for the Moon and the planets*, Astronomy & Astrophysics 282, 663–683. The positions of Jupiter, Saturn, Uranus and Neptune in `planet_position`, compared with JPL Horizons.
- **Sæmundsson (1986)** — *Atmospheric Refraction*, Sky & Telescope 72, 70. The refraction in `refractionDegrees`, also used for how much the air flattens the Moon's disk in the reports.
- **Lommel (1887)** — *Die Photometrie der diffusen Zurückwerfung*, Sitzungsber. K. Bayer. Akad. Wiss. 17, 95–132, & **Seeliger (1887)** — *Zur Theorie der Beleuchtung der grossen Planeten, insbesondere des Saturn*, Abh. K. Bayer. Akad. Wiss. 16(2), 405–516. Lommel–Seeliger lunar reflectance law (μ₀ / (μ₀ + μ)) blended with Lambertian shading over LOLA DEM slopes and LROC WAC albedo in `LocalLunarSolver` to synthesize phase- and libration-matched lunar reference templates and shaded feature close-ups.
- **Snyder (1987)** — *Map Projections—A Working Manual*, [USGS Professional Paper 1395](https://doi.org/10.3133/pp1395). Forward and inverse spherical orthographic projection formulas used in `LunarView` and `LocalLunarSolver` to project selenographic coordinates onto the camera frame.
- **The Astronomical Almanac** (USNO / HMNAO), *Low-Precision Formulae for Geocentric Coordinates of the Moon* — adapted from **Van Flandern & Pulkkinen (1979)**, [ApJS 41, 391–411](https://doi.org/10.1086/190623). Geocentric lunar series with topocentric parallax correction in `moonAltitudeDegrees`.
- **Kåsa (1976)** — *A Circle Fitting Procedure and Its Error Analysis*, [IEEE Trans. Instrum. Meas. IM-25(1), 8–14](https://doi.org/10.1109/TIM.1976.6312298). The circle through the points of the Moon's limb in `LocalLunarSolver`.
- **Lieske, Lederle, Fricke & Morando (1977)** — *Expressions for the Precession Quantities Based upon the IAU (1976) System of Astronomical Constants*, [A&A 58, 1–16](https://ui.adsabs.harvard.edu/abs/1977A%26A....58....1L). Star positions of J2000 brought to the date of the observation, in `polar_alignment`.
- **Reda & Andreas (2004)** — [Solar Energy 76(5), 577–589](https://doi.org/10.1016/j.solener.2003.12.003), and **NASA JPL Horizons** ([ssd.jpl.nasa.gov/horizons](https://ssd.jpl.nasa.gov/horizons/)). Published reference values used only in the automated altitude tests (neither algorithm/service is invoked at run time).

#### Formats, protocols & interfaces

- **SER v3** — Heiko Wilkens & Grischa Hahn ([specification](https://www.grischa-hahn.homepage.t-online.de/astro/ser/SER%20Doc%20V3b.pdf)) Lossless astronomical video with 100-ns UTC frame timestamps, read and written by `SerReader` and `SerWriter`.
- **AVI 1.0 (RIFF) & OpenDML AVI 2.0** — Microsoft RIFF AVI specification & OpenDML AVI M-JPEG File Format Subcommittee (*OpenDML AVI File Format Extensions, v1.02*). Uncompressed 8-bit/YUY2/RGB AVI and multi-part `AVIX`/`indx` index parsing implemented directly in `AviReader`.
- **ITU-R BT.709-6** (06/2015) — *Parameter values for the HDTV standards for production and international programme exchange* ([itu.int](https://www.itu.int/rec/R-REC-BT.709)). The luminance weights 0.2126, 0.7152 and 0.0722 (item 3.2), applied to linear data to give the brightness of colour frames and stacks in `stack_processor`: frame ranking and alignment while stacking, re-alignment, brightness levelling, auto stretch, dual-region masks, **Sharpen brightness only** and **Measure on limb**.
- **ASCOM Telescope interface** ([ascom-standards.org](https://ascom-standards.org/)). Late-bound COM calls in `ascom_mount` to read mount state, send guide pulses and, in the supervised tools, slew and sync.
- **FireCapture** `.txt` capture logs by Torsten Edelmann ([firecapture.de](https://www.firecapture.de/)). Parsed by `firecapture_log` during SER/AVI replay to recover camera settings and timestamps.

#### Sample Astronomical Imagery & Data

- **NASA Scientific Visualization Studio — CGI Moon Kit (`SVS 4720`)** ([svs.gsfc.nasa.gov/4720](https://svs.gsfc.nasa.gov/4720), Ernie Wright, NASA/GSFC) — public-domain global lunar reference maps bundled in `data/lunar_atlas/` for offline **Lunar Atlas** solving, **Flash Analysis** plate solving, north-up shaded feature close-ups, and west-to-east elevation profiles:
  - **LROC WAC** global albedo mosaic (NASA/GSFC/Arizona State University) — **Robinson et al. (2010)**, *Lunar Reconnaissance Orbiter Camera (LROC) Instrument Overview*, [Space Sci. Rev. 150, 81–124](https://doi.org/10.1007/s11214-010-9634-2).
  - **LOLA** 16 px/deg digital elevation model (NASA/GSFC LOLA Science Team) — **Smith et al. (2010)**, *The Lunar Orbiter Laser Altimeter Investigation on the Lunar Reconnaissance Orbiter Mission*, [Space Sci. Rev. 150, 209–241](https://doi.org/10.1007/s11214-009-9512-y).
- **IAU / USGS Gazetteer of Planetary Nomenclature** ([planetarynames.wr.usgs.gov](https://planetarynames.wr.usgs.gov/)) & **NASA / Roscosmos / CNSA / ISRO** historic mission landing-site coordinates (Apollo, Surveyor, Luna / Lunokhod, Chang'e, Chandrayaan-3) — public-domain selenographic coordinates and diameters for the curated nearside feature catalog in **Lunar Atlas**.
- **NASA / Joel Kowsky** (NASA Headquarters) — public-domain International Space Station lunar transit sequence (16 March 2019, `NHQ201903160004`, [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:ISS_Lunar_Transit_(NHQ201903160004).webm)) and solar transit sequence (24 June 2020, `NHQ202006240004`, [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:ISS_Solar_Transit_(NHQ202006240004).webm)), replayed as sample data to verify and illustrate SeleneWatch's shadows watch.
- **NASA's Marshall Space Flight Center (Meteoroid Environment Office) & NASA's Goddard Space Flight Center (Scientific Visualization Studio)** — public-domain 17 March 2013 Mare Imbrium lunar impact flash telescope recording (`SVS 11806`, [svs.gsfc.nasa.gov/11806](https://svs.gsfc.nasa.gov/11806)), replayed as sample data to verify and illustrate SeleneWatch's lunar impact flashes watch.
- **Yanagisawa & Kakinuma (2022)** — *A low-dispersion spectral video camera for observing lunar impact flashes*, [Earth, Planets and Space 74, 22](https://doi.org/10.1186/s40623-022-01575-9). Published `Flash170201.ser` recording used as an optional local CLI replay regression fixture (`tools/prepare_flash170201_replay.py`; not shipped).
- **NELIOTA** ([neliota.astro.noa.gr](https://neliota.astro.noa.gr/)) — earthshine lunar impact flash videos used as local test recordings for the flashes watch and its detector benchmarks (not shipped). *The Lunar Impact Flashes Database was developed by the NELIOTA project, which was funded by the European Space Agency (ESA) during its first two phases, and by the European Union's Horizon Europe Programme in its third phase, with implementation by ESA.*
- **Thejll, Gleisner & Flynn (2016)** — *Lunar images using Earthshine telescopes*, Mendeley Data v1, [doi:10.17632/67tyxkj4sh.1](https://doi.org/10.17632/67tyxkj4sh.1) (CC0 1.0). Frames of the Danish Meteorological Institute's earthshine telescope at Mauna Loa (27 April 2012), made into a local test recording of an earthshine crescent with glare for area measurements (not shipped).

Use of NASA imagery does not imply endorsement by NASA.

---

SeleneWatch is free software under the BSD 2-Clause license. It is written in C++ with Qt 6 and is at an early stage: observing reports and suggestions are welcome.
