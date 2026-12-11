# SeleneWatch release notes

The newest release comes first. Each release is tagged `vYYYY.MM-NN` and published on the [releases page](https://github.com/ppissias/SeleneWatch/releases). The [User Manual](MANUAL.md) describes every control in full.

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
- **The earthshine's histogram in Auto-tune** (new). For impact flashes, once you draw the earthshine box, the Auto-tune window shows a histogram of exactly the area auto-tune measures: the outlined earthshine, or your box alone. The 3–10% aim is shaded and the median is marked. A line below gives the median as a share of full scale and whether it is in the aim, the middle 90% of the samples, the shares at 0 and saturated, and the number of samples, and asks you to raise the **Offset** if pixels are at 0. A second, brighter hump shows at once when glare or sunlit ground is in the area. [Auto-tune](MANUAL.md#17-auto-tune)
- **The earthshine outline no longer follows the glare.** Light scattered from the sunlit crescent spreads into the sky as a halo, and at some distance from the crescent the halo is as bright as the earthshine. Auto-tune's outline could follow that ring of glare round the crescent and into the sky. Each part of the image is now compared with the sky and glare at its own distance from the sunlit side, so the outline stays on the earthshine. A box drawn in the glare is reported, with a request to draw it farther from the crescent.
  - *Tested:* on frames of a crescent from the Danish Meteorological Institute's earthshine telescope ([Thejll, Gleisner and Flynn, 2016](https://doi.org/10.17632/67tyxkj4sh.1)), stretched so the crescent saturates and its glare spreads into the sky, the outline now covers the earthshine left of the crescent only, instead of wrapping round it, and the level read there is in the aim. Also on a synthetic crescent with a glare halo.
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
