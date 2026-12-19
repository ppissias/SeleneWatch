# SeleneWatch release notes

The newest release comes first. Each release is tagged `vYYYY.MM-NN` and published on the [releases page](https://github.com/ppissias/SeleneWatch/releases). The [User Manual](MANUAL.md) describes every control in full.

---

## 2026.12-03 (19 December 2026)

This release adds a **polar alignment assistant** that plans three star fields around your obstructions, solves them with a local plate solver and, on an ASCOM equatorial mount, moves the telescope from pole home through the views while you adjust the base. **Reports** become a grid of finding cards with a page for every event, one-click evidence and an in-app SER recording viewer with GIF export. **Lunar flash** reports classify each trigger from its measured shape and light curve. **Time-lapse processing** gains deconvolution, six-layer wavelets with a measured noise floor, a quality graph, an absolute quality filter, adjustable alignment points and an After histogram. The fast sky watch can optionally keep only meteors. Users of 2026.12-02 see a notice about this release the next time they start the app.

### Polar alignment and plate solving

- **Polar alignment assistant** (new). Click **Polar alignment** in the **Tools** bar, or choose **Session → Polar alignment…**. SeleneWatch measures how far your mount's axis is from the celestial pole by plate-solving star fields at three right ascension positions. It does not watch star drift, and the pole itself may be hidden. **How it works** shows the five steps as pictures. [Polar alignment assistant](MANUAL.md#polar-alignment-assistant)
- **Plan three views from your site.** Draw the opening of your balcony, roof or trees on **Obstructions (walls, roofs, trees)**, including lower and upper edges, blocked sectors and a safety margin, or import N.I.N.A. horizon files. The chart and table show whether each view and the time spent adjusting stay in open sky. **Recommended views** chooses the view 1, direction and turn size together; **Find another plan** steps through ranked alternatives and names a plan skipped by the driver's meridian-flip prediction. **Widest clear turn** under **Adjust views** explains what limits a wider turn. [Plan three views from your site](MANUAL.md#plan-three-views-from-your-site)
- **Visibility and travel.** A map can hide the pole while showing three clear star fields. After you confirm **My map is visibility only…** (or tick the checkbox on the Obstructions tab), pole home and the moves between views may pass through hidden sky, while every planned view and settled exposure field must stay in open sky. Maps saved earlier keep restricting travel until you confirm this.
- **One readiness list.** Camera, plate solving, mount, home position, observing site and planned views each show a green, red or grey light. A site mismatch names the failing coordinate and shows both latitude/longitude pairs with their differences; **Copy saved coordinates** copies the saved pair and **Use mount's coordinates** updates the site without writing to the mount. A home check stays valid while the mount tracks at home, and the window says when sidereal tracking explains the reading.
- **Automatic alignment with your ASCOM equatorial mount.** After checking pole home and approving the move, SeleneWatch slews from pole home to View 1 and then through the remaining views, solving each field. Every slew needs its own approval, **STOP** cancels the run, and a German equatorial mount is refused any move that would change pier side. No Sync, FindHome or return slew is sent. [Automatic polar alignment with your ASCOM mount](MANUAL.md#automatic-polar-alignment-with-your-ascom-mount)
- **Adjust the knobs.** After the last solve, fresh images show the polar error in arcminutes and the altitude and azimuth directions, with a predicted star path on the image and **improving**, **getting worse** or **no clear change** after each turn. Three consecutive solves within your **Goal** (3′ by default) show **Within goal** and a closing summary; **Measure again** starts a new supervised run with the same plan. [Adjust the knobs](MANUAL.md#adjust-the-knobs)
  - *Tested:* automated tests with scripted mounts and synthetic solves, and supervised runs on EQMOD Simulator. Not yet run on a physical mount.
- **Plate solving in Settings.** **Settings → Configure plate solving…** selects ASTAP or the Watney solver, with an optional second solver when the preferred one fails, per-solver paths and timeouts, and automatic exposure trials that restore the original exposure (the result says when restoration is unconfirmed). **Test plate solving…** checks a star field in Preview without moving the mount; nothing is uploaded. [Plate solve a star field](MANUAL.md#plate-solve-a-star-field)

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
- **Sharpness without a seeing width.** **Auto-tune → 3. Flash sharpness & size (optional)** starts **Off** on every launch and replaces the 70-second minimum-patch watch with an instant status and an advisory minimum-patch check. Choose **Estimate from typical seeing**, or **Measure on the Moon's limb** with **Draw limb box**; the result gives the width in pixels and, when the image scale is known, in arcseconds, and the clip record shows whether the limit came from a measured width, the telescope's diffraction limit or the one-pixel floor. Without a width, a hot pixel putting 60% or more of its light in one pixel is still caught. [Auto-tune](MANUAL.md#17-auto-tune)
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
- **Documentation.** New video tutorials for **Lunar Impact Flash (LIF) Monitoring** and **Geminids 2026** are listed in the README with the other tutorials. The MANUAL covers the polar alignment assistant, plate solving, the redesigned reports and recording viewer, the new flash and shadow checks, the sky meteor filter and the time-lapse tools. **Help → Acknowledgements** and the reference list credit the new methods and data, including NELIOTA and the DMI earthshine data.

### What was tested

The Release build passes all 34 automated test suites (19 December 2026, 709 s). The desktop end-to-end test also passes: it covers a synthetic Moon with enhanced flash and shadow settings and a saved profile, a synthetic Sky with auto-tune, a Fixed camera time-lapse that is processed and rebuilt, and a real lunar recording. The final lunar-solver change was also checked separately with repeated solves on 11 real undated recordings and the full Release suite.

- **Flash classification:** besides the simulated 75-flash recording above, the rebuilt report of a real 16 December Moon watch (110 events, 194 flash triggers) gave the same selections as before (High confidence 0, Review neighbouring light 10, Moving objects 3); the line search found one line and changed no trigger's label.
- **Flash evidence and reports:** 194 worksheets of the 16 December Moon watch were rebuilt and checked against the previous page's light-curve and candidate CSVs (byte-identical); a 49-event transit report and a 271-clip Fast sky report were also regenerated and inspected. The rebuilt 16 December report was 0.95 MB with 880 thumbnails, and the 49-event transit report 0.35 MB with 345 thumbnails.
- **Enhanced detection:** the enhanced flash check was compared on 304 injected flashes, 14 control replays and 10 additional AVIs; the enhanced shadow check was compared on 27 control recordings and injected crossings. Both remain experimental, and live false-alarm rates are not yet measured.
- **Polar alignment:** automated tests with scripted mount responses and synthetic solves, plus supervised runs on EQMOD Simulator; not yet on a physical mount. The undated lunar solver agreed with itself on 11 of 11 real recordings after the fix (6 of 11 before).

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
