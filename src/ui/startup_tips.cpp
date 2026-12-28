#include "ui/startup_tips.h"

namespace {
constexpr auto kSectionMainScreen = "12-the-main-window";
constexpr auto kSectionDrivers = "11-installing-and-connecting-a-camera";
constexpr auto kSectionOutput = "13-where-selenewatch-saves";
constexpr auto kSectionSite = "14-your-site-and-instrument";
constexpr auto kSectionSource = "15-choosing-a-source-and-starting-preview";
constexpr auto kSectionDisplay = "16-seeing-the-image-stretch-and-histogram";
constexpr auto kSectionMeasure = "17-measure";
constexpr auto kSectionEnds = "18-ending-a-session-by-itself";
constexpr auto kSectionPhone = "19-checking-on-selenewatch-from-your-phone";
constexpr auto kSectionAgent = "110-letting-your-ai-agent-set-up-a-watch-experimental";
constexpr auto kSectionGuides = "6-feature-lock-and-guiding";
constexpr auto kSectionRecording = "7-recording-every-frame";
constexpr auto kSectionLunar = "5-impact-flashes-on-the-moons-dark-side";
constexpr auto kSectionFollowMoon = "following-the-moon";
constexpr auto kSectionGetReady = "get-ready-for-a-flash-watch";
constexpr auto kSectionNoiseLevel = "setting-k-close-to-the-noise";
constexpr auto kSectionFaintSearch = "possible-faint-flashes-experimental";
constexpr auto kSectionCoordinates = "lunar-coordinates";
constexpr auto kSectionTogether = "watch-lunar-flashes-together-experimental";
constexpr auto kSectionLunarAtlas = "lunar-atlas";
constexpr auto kSectionTransits = "4-shadows-crossing-the-moon";
constexpr auto kSectionShadowControls = "shadows-controls";
constexpr auto kSectionTimelapse = "3-time-lapses-of-the-moon-and-the-planets";
constexpr auto kSectionTimelapseImprove = "improving-it-afterwards";
constexpr auto kSectionTimelapseTransits = "watching-for-transits-during-a-moon-time-lapse";
constexpr auto kSectionSky = "2-watching-the-sky";
constexpr auto kSectionReport = "the-nightly-report";
constexpr auto kSectionOutputs = "8-the-report-and-the-saved-files";
constexpr auto kSectionViewer = "the-recording-viewer";
constexpr auto kSectionTestSignals = "9-test-signals";
constexpr auto kSectionSimulatedCamera = "the-simulated-camera";
constexpr auto kSectionPolarPractice = "practise-a-polar-alignment";
constexpr auto kSectionBatchScan = "batch-scanning-in-the-desktop-app";
constexpr auto kSectionNoVideos = "evidence-without-videos";
constexpr auto kSectionCli = "annex-b-command-line-scanner-selenewatchcli";
}

const std::vector<StartupTip>& allStartupTips()
{
    static const std::vector<StartupTip> tips = {
        // ── Phase 1: First-session essentials ────────────────────────────────
        {
            "Preview vs. Monitoring",
            "Use <b>Preview</b> (blue pill) to focus, tune camera controls, and set thresholds safely without "
            "writing event clips. When ready, switch to <b>Monitoring</b> (green pill)&mdash;camera settings lock "
            "for evidence integrity while automatic capture runs. Press <code>F1</code> anytime to open the built-in "
            "<b>User Manual</b>.",
            kSectionMainScreen
        },
        {
            "Inline help beside every control",
            "Not sure what a setting does? Click the small <b>&#x24D8;</b> icon beside a control's name&mdash;or "
            "choose <b>Help &rarr; What's This?</b> and click any widget&mdash;to read a short explanation right in "
            "place, without leaving your live view.",
            kSectionMainScreen
        },
        {
            "One organized output folder",
            "Set one root directory under <b>Settings &rarr; Output folder&hellip;</b>. SeleneWatch keeps all lunar "
            "and sky sessions, continuous recordings, and time-lapses neatly organized beneath it&mdash;and warns "
            "against cloud-synced folders or missing drives before an overnight run starts.",
            kSectionOutput
        },
        {
            "Camera drivers & Connect at startup",
            "Open <b>Settings &rarr; Camera support&hellip;</b> while stopped to check ZWO, QHY, Player One, and "
            "ToupTek x64 SDK discovery&mdash;or choose a custom vendor DLL. Once your usual camera is chosen, tick "
            "<b>Connect at startup</b> in the top bar so SeleneWatch selects it automatically on launch.",
            kSectionDrivers
        },
        {
            "Measure the dark side of the Moon",
            "Open <b>Measure</b> beside the preview drawing tools. On <b>Area</b>, press <b>Draw area</b> and "
            "trace the earthshine with clicks. Double-click to finish. Adjust exposure and gain until the median "
            "is about 5–15% of full scale. Use <b>Seeing</b> on a clean, unsaturated lit limb before raising exposure.",
            kSectionMeasure
        },
        {
            "Display controls never alter saved pixels",
            "Switching to <b>Auto-stretch</b>, moving <b>Black / white levels</b>, ticking <b>Invert brightness</b>, "
            "or toggling <b>Show Bayer colour</b> in <b>Tools &rarr; Display</b> only changes what appears on screen. "
            "Saved <code>.ser</code> videos and the detector always read unmodified linear camera pixels.",
            kSectionDisplay
        },
        {
            "Zoom, pan, Focus view & Night theme",
            "Use the <b>View: Fit / 100% / 200%</b> bar above the preview&mdash;or roll the <b>mouse wheel</b> over "
            "the live image&mdash;to zoom around the cursor and <b>drag</b> to pan. Press <b>Focus view</b> "
            "(<code>F11</code>) to hide all side panels for a full-window live view, and switch between <b>Dark</b>, "
            "<b>Red night vision</b>, and <b>System</b> under <b>View &rarr; Theme</b>.",
            kSectionDisplay
        },
        {
            "Earthshine exposure & sunlit ceiling",
            "For lunar impact flashes, open <b>View &rarr; Histogram</b> in <b>Preview</b> and expose so earthshine "
            "sits around <code>5&ndash;15%</code> of full scale with <b>At 0</b> at <code>0.00%</code>. "
            "<b>Ignore brighter than</b> (<code>30%</code> default) automatically excludes the bright sunlit crescent "
            "and terminator glare while following lunar drift. Tick <b>Show mask</b> right beside it (or choose "
            "<b>Preview overlay &rarr; Excluded mask</b>) to see the ignored bright region shaded on the live preview.",
            kSectionLunar
        },
        {
            "Live markers on threshold sliders",
            "During <b>Preview</b>, <b>Sensitivity K</b>, <b>Minimum patch</b>, and <b>Maximum patch</b> show live "
            "markers right on their tracks: a teal tick for the current frame and an amber triangle holding recent "
            "peaks (while <b>Maximum box / patch</b> and <b>Minimum noise</b> track the current frame). Watch them "
            "beside the 10-second graph of the strongest pixel to place thresholds cleanly above seeing. One pixel beyond "
            "<b>K</b> is not an event yet: <b>Would trigger</b> is the detector's decision.",
            kSectionLunar
        },
        {
            "Diagnosing triggers with overlays",
            "Not sure why a threshold is firing in <b>Preview</b>? Switch <b>Preview overlay</b> in <b>Detection</b> "
            "to <b>Sigma map</b> (pixels at or above <b>K</b> light up red), <b>Noise map</b>, or <b>Excluded mask</b> "
            "(red hatch shows pixels ignored by <b>Ignore brighter than</b> or a drawn mask) to spot drifting "
            "lunar limbs, hot pixels, or noisy edges at a glance. Overlays affect the display only.",
            kSectionLunar
        },
        {
            "Four independent watches",
            "The <b>Watching</b> selector at the top of <b>Detection</b> keeps separate settings for <b>Flashes "
            "(Moon, earthlit side)</b>, <b>Shadows / crossings (Moon, Sun, planets)</b>, <b>Fast sky events "
            "(meteors, lightning)</b>, and <b>Slow &amp; faint sky (long exposures)</b>. "
            "Switching watches in <b>Preview</b> immediately applies that watch's thresholds without disturbing the others.",
            kSectionLunar
        },
        {
            "Named detection profiles",
            "Save named threshold presets with <b>Save&hellip;</b> on the <b>Profile</b> row at the top of "
            "<b>Detection</b>. You can optionally tick <b>Include mask</b> to bundle the watch's mask (a site's "
            "roofline, or a camera's sensor defects) with the profile, or leave it unticked to switch sensitivity "
            "presets without altering your current mask.",
            kSectionLunar
        },
        {
            "Masking sensor defects",
            "In <b>Flashes</b> or <b>Shadows</b>, turn on <b>Draw mask</b> and drag a rectangle (or click polygon "
            "corners) over a flickering pixel cluster, a dust shadow or a reflection. The mask stays on the same "
            "camera pixels even when the Moon drifts or <b>Stabilize detection</b> follows it. Each watch keeps its "
            "own mask, and <code>event.ser</code> stays whole.",
            "masking-sensor-defects"
        },
        {
            "Get ready for a flash watch",
            "Click <b>Get ready</b> at the top of the <b>Flashes</b> panel. A small window lists the preparations in "
            "their order, from your place and telescope to the lunar coordinates. It shows what is done and what was "
            "measured, and each step has its button. Several steps are optional, and <b>Start monitoring</b> works at any time.",
            kSectionGetReady
        },
        {
            "Flashes too faint for the standard detection",
            "<b>Faint search (experimental)</b> adds up the light of a whole spot, so it finds flashes in which no "
            "single pixel stands out. It is on from the start in <b>Flashes</b> and needs a mono camera. It saves a "
            "clip of each find, tells your group, and the nightly report lists them under <b>Possible faint flashes</b>. "
            "Expect false finds: only a second telescope can confirm a flash.",
            kSectionFaintSearch
        },
        {
            "Set K just above tonight's noise",
            "In <b>Preview</b>, click <b>Measure noise level</b> and wait about 20 seconds. The shaded part of the K "
            "bars then shows how high the noise reaches, and the <b>Use K&hellip;</b> button takes the K and the "
            "<b>Minimum patch</b> that SeleneWatch offers. A lower K finds fainter flashes, but it also saves more "
            "birds and satellites. Measure again when you change the exposure or the gain.",
            kSectionNoiseLevel
        },
        {
            "Let the detection follow the Moon",
            "<b>Stabilize detection against drift/shake</b> compares each place on the Moon with itself while the "
            "Moon drifts through the picture. It is on from the start in <b>Flashes</b>. Settings and profiles from an "
            "earlier version stay as they were: if the box is empty, tick it once. The saved frames are never shifted.",
            kSectionFollowMoon
        },
        {
            "Where on the Moon was the flash?",
            "With the stabilization locked on the Moon, click <b>Determine Lunar Coordinates</b> in <b>Flashes</b>. "
            "Each flash then gets its latitude and longitude. Tick <b>Overlay</b> and check that the names and the "
            "crater rings lie on what you see. The maps come with the program, and nothing is sent unless you choose "
            "SkySolver under <b>Solver</b>.",
            kSectionCoordinates
        },
        {
            "How wide is a point of light tonight?",
            "Open <b>Measure &rarr; Seeing</b> and press <b>Measure on the limb</b>. The faint search then knows how "
            "sharp a real flash can be, and the report uses the width when it looks for hits on the sensor. If the "
            "bright edge is overexposed or outside the picture, SeleneWatch measures the dim, earthlit edge. The mount "
            "must track for that.",
            kSectionMeasure
        },
        {
            "Watch flashes together with others (experimental)",
            "<b>Watch together (experimental)&hellip;</b> in <b>Flashes</b> connects a small private group during the "
            "night. When one station sees a flash, the others can search their own frames at that place and time, so a "
            "small telescope helps too. Your video and your exact position stay with you. So far this has only been "
            "validated in simulations, not in a real field test with many observers.",
            kSectionTogether
        },
        {
            "Try a group watch on your own",
            "In the <b>Watch together</b> window, open the <b>Test Lab</b> tab and click <b>Launch 6-Node Demo "
            "Fleet</b>. Six simulated stations start on your computer. Send them a bright or a faint flash and watch "
            "in <b>Live Events</b> how the group answers. You need no telescope and no other observer.",
            kSectionTogether
        },

        // ── Phase 2: Camera depth, ROI, timing, review & rehearsal ───────────
        {
            "Keep full sensor depth with RAW16",
            "Choosing <b>RAW16</b> in <b>Tools &rarr; Camera settings</b> preserves every ADC bit delivered by your sensor "
            "instead of scaling to 8 bits. Use <b>View &rarr; Histogram</b> in <b>Preview</b> to verify that sunlit "
            "lunar terrain or planetary bands stay unclipped for transits and time-lapses.",
            kSectionSource
        },
        {
            "Draw a hardware camera ROI on the preview",
            "Need faster frame rates or smaller files when imaging a planet or a single lunar crater? Click "
            "<b>ROI</b> above the preview (or <b>Draw ROI</b> in <b>Tools &rarr; Camera settings</b>) and drag a box directly "
            "on the live image to crop the sensor readout, or reset to full frame whenever you need the whole field back.",
            kSectionSource
        },
        {
            "Site, optics & NTP clock check",
            "Open <b>Settings &rarr; Site and instrument&hellip;</b> once to save your location and optics: reports "
            "and overviews will then compute angular speeds in <code>&deg;/s</code>, dusk/dawn and Moon-altitude "
            "limits work automatically, and ticking <b>Compare the PC clock with an NTP server</b> logs clock offset.",
            kSectionSite
        },
        {
            "Manual Save now from the ring buffer",
            "During <b>Monitoring</b>, SeleneWatch continuously holds your <b>Pre-event history</b> seconds in a "
            "memory ring buffer. If your eyes catch a faint flash or grazing event that stayed under threshold "
            "<b>K</b>, press <b>Save now</b> to write those buffered frames and the post-event tail.",
            kSectionLunar
        },
        {
            "Morning review with the nightly report",
            "Every Monitoring session writes an offline <code>report.html</code> (reopen via <b>Results &rarr; Open "
            "last nightly report</b>). It groups events by measurement (<b>brief</b>, <b>moving</b>, <b>wide</b>, "
            "<b>other</b>), merges multi-clip crossings, plays animated preview GIFs inline, opens the raw "
            "<code>event.ser</code> directly in your SER player or in SeleneWatch's viewer (stretch, zoom, crop, "
            "animated GIF, and unprocessed SER or uncompressed AVI export), and has <b>Open in SeleneWatch</b> beside <b>Open SER</b>.",
            kSectionReport
        },
        {
            "Cut a part out of a recording",
            "Click <b>Open in SeleneWatch</b> in a report to see the clip in the recording viewer. Choose the frames "
            "with <b>Set start</b> and <b>Set end</b>, tick <b>Draw crop</b> for a part of the picture, and click "
            "<b>Export SER&hellip;</b>: pixel values and frame times stay unchanged. <b>Export AVI&hellip;</b> writes "
            "the whole picture for programs that do not read SER, with a table of the frame times beside it.",
            kSectionViewer
        },
        {
            "Check on SeleneWatch from your phone",
            "Open <b>Session &rarr; Status on your phone&hellip;</b> to start a read-only status page on your local "
            "network and scan the QR code from your phone. Check mode, lock health, recent events, and a live "
            "snapshot without walking back to the telescope. It stays off until you turn it on.",
            kSectionPhone
        },
        {
            "Rehearse without clear skies",
            "You do not need clear skies to rehearse your thresholds: pick <b>Recording file</b> to replay "
            "<code>.ser</code> or uncompressed <code>.avi</code> captures (looping <b>Loop first &hellip; s</b> at "
            "<b>Fast</b> speed), or enable <b>View &rarr; Testing tools</b> to run <b>Synthetic</b> and inject "
            "<b>Bright flash</b>, <b>Dark transit</b>, <b>Moving streak</b>, <b>Blinking mover</b>, or <b>Lightning</b>.",
            kSectionTestSignals
        },
        {
            "Practise indoors with a simulated Moon",
            "Turn on <b>View &rarr; Testing tools</b> and choose <b>Simulated camera (testing)</b> as <b>Source</b>. It "
            "shows the Moon as your own telescope would, in any phase, with moving air and noise. It reacts to exposure "
            "and gain, and the picture moves with the <b>Simulated mount</b>, so you can practise calibration and "
            "guiding in daylight.",
            kSectionSimulatedCamera
        },
        {
            "Practise a polar alignment at your desk",
            "Set <b>Picture</b> of the simulated camera to <b>Stars</b> and choose a simulator of ASCOM or EQMOD under "
            "<b>Guiding</b>. <b>Polar alignment</b> then opens as a simulation, also by day: you set how crooked the "
            "mount stands, up to 15°, and turn simulated knobs until it is straight. It needs the free program ASTAP with its "
            "star database. For real mounts the assistant is still under test and switched off.",
            kSectionPolarPractice
        },
        {
            "Your AI agent can set up the watch (experimental)",
            "<b>Ask my agent&hellip;</b> at the top of the window copies a text for your own agent, such as Claude Code, "
            "Codex or Gemini CLI. It sets exposure, guiding, mask and detection, and tries them on the live picture. "
            "You point the telescope, focus, and start the watch yourself. So far this has only been tried with a "
            "simulated camera and simulated mounts.",
            kSectionAgent
        },
        {
            "Disk reserve safety",
            "Set <b>Disk reserve</b> under <b>Settings &rarr; Capture &amp; storage&hellip;</b> to keep a safety margin "
            "of free space on your output drive&mdash;especially when recording long SER runs or ticking <b>Also save "
            "raw SER bursts</b> in <b>Time-lapse</b>. If free space drops below the reserve, SeleneWatch stops writing "
            "safely instead of filling your disk.",
            kSectionOutputs
        },

        // ── Phase 3: Transits, continuous recording & guiding ────────────────
        {
            "Catching dark transits across the Moon",
            "Choose <b>Watching: Shadows / crossings (Moon, Sun, planets)</b> in <b>Detection</b> to catch aircraft, birds, "
            "or the ISS crossing the sunlit Moon or Sun (experimental on planets). It looks only for darkening, and its settings start insensitive to "
            "seeing (<code>K 12</code>, 20-pixel shadows, one frame enough for the fast ISS), so silhouettes trigger "
            "clips while bright terrain stays quiet.",
            kSectionTransits
        },
        {
            "Fewer false shadow alarms",
            "Moving air shifts the edges of crater shadows, and that can look like something crossing the Moon. "
            "<b>Filter out lunar edge artifacts</b> in <b>Shadows / crossings</b> leaves such patches out, and the "
            "Moon's own edge too. It is on for new settings. It can also drop a very faint crossing. To keep "
            "everything, untick it: the report then labels these patches.",
            kSectionShadowControls
        },
        {
            "Continuous lossless SER recording",
            "Need every frame captured continuously right now? Set the limit beside <b>Record</b> in the top bar to "
            "<b>Unlimited</b> or an exact frame count and press <b>Record</b> in either <b>Preview</b> or "
            "<b>Monitoring</b> to stream lossless SER video into <code>recordings/&lt;UTC&gt;/</code>.",
            kSectionRecording
        },
        {
            "Scheduled UTC recordings",
            "For predicted ISS transits or occultations, open <b>Session &rarr; Schedule a recording&hellip;</b> to "
            "arm a UTC start time and duration during <b>Monitoring</b>. SeleneWatch records the full continuous SER "
            "file automatically while automatic flash and transit detection keeps running.",
            kSectionRecording
        },
        {
            "Surface-feature & planetary guiding",
            "Hold a lunar crater or planetary disk steady without a guide scope: open <b>Tools &rarr; Guiding</b> in "
            "<b>Preview</b>, connect your <b>ASCOM telescope</b>, run <b>Calibrate</b>, and press <b>Start guiding</b>. "
            "SeleneWatch chooses the lock box; with <b>Draw lock box</b> you choose it yourself. "
            "Keeping <b>Tolerance</b> around <code>3.0%</code> avoids chasing atmospheric seeing.",
            kSectionGuides
        },
        {
            "Live RA & Dec drift speed readout",
            "Once your feature lock is calibrated against your mount, the <b>Guiding</b> panel breaks live drift "
            "speed into <b>RA</b> and <b>Dec</b> (in <code>&Prime;/s</code> when optics are set in Site and "
            "instrument)&mdash;handy for checking tracking quality and refining polar alignment directly on the Moon.",
            kSectionGuides
        },

        // ── Phase 4: Watching the sky ────────────────────────────────────────
        {
            "Fast sky events vs. slow & faint sky",
            "Use <b>Fast sky events (meteors, lightning)</b> (exposures up to <code>40 ms</code>) for meteors, lightning, aircraft, "
            "and satellites. Switch to <b>Slow &amp; faint sky (long exposures)</b> (exposures up to <code>2 s</code>) for aurora "
            "or airglow&mdash;it can also build an overnight sky time-lapse right beside its triggered clips.",
            kSectionSky
        },
        {
            "Masking roofs, trees & streetlights",
            "With a sky watch selected, turn on <b>Draw mask</b> in <b>Preview</b> to drag rectangles or click "
            "polygon corners (double-click to close) over roofs, trees, or streetlights. Masked areas are skipped by "
            "detection and noise statistics while <code>event.ser</code> stays whole.",
            kSectionSky
        },
        {
            "Ending an unattended night",
            "<b>Ends</b>, above the preview, stops <b>Monitoring</b> or a time-lapse by itself: at a local time, "
            "after a duration, at dawn, or when the Moon sinks below an altitude, whichever comes first "
            "(<b>Change&hellip;</b>). Dawn and the Moon use your position from <b>Settings &rarr; Site and "
            "instrument&hellip;</b>. With a mount connected, choose whether it then keeps or stops tracking.",
            kSectionEnds
        },
        {
            "Automatic night-sky exposure",
            "Under a sky watch, ticking <b>Follow the sky's brightness</b> lets SeleneWatch step exposure within "
            "your safe <code>ms</code> bounds (and gain up to your cap) whenever the unmasked sky median leaves "
            "<code>8&ndash;30%</code> of full scale&mdash;keeping wide-field runs well exposed all night.",
            kSectionSky
        },
        {
            "Letting drifting stars fade quietly",
            "On a fixed unguided camera, bright stars slowly drift from pixel to pixel. <b>Learn a patch after</b> "
            "(<code>20 s</code> default under <b>The sky</b>) releases persistent patches back into background "
            "learning so stars fade quietly while meteors, aircraft, and satellites continue firing.",
            kSectionSky
        },
        {
            "Catching lightning & fireball flares",
            "Under a sky watch, <b>Large brightening</b> triggers a clip whenever a set percentage "
            "(<code>2.0%</code> default) of unmasked pixels rises together in a single frame&mdash;catching distant "
            "lightning strokes and bright fireball flares that exceed single-patch size limits.",
            kSectionSky
        },

        // ── Phase 5: Time-lapses & testing safety reminder ───────────────────
        {
            "Lunar and planetary time-lapses",
            "Watch planets turn and lunar shadows unfold. Switch to <b>Mode: Time-lapse</b> to capture regular bursts, "
            "stack the sharpest frames, inspect them in the live <b>Latest stacks</b> strip, and export any mix of "
            "<b>MP4</b>, <b>GIF</b>, and lossless <b>SER</b> alongside 32-bit FITS stacks. End automatically via "
            "<b>Ends</b> above the preview or after a set stack count.",
            kSectionTimelapse
        },
        {
            "A lunar anchor for every Moon time-lapse",
            "Always select one for a Moon time-lapse. Without it, each stack's shift and rotation are fitted over the "
            "whole frame, where moving crater shadows or a passing cloud can pull the alignment off course and rotate a "
            "stack wrongly. In <b>Time-lapse</b>, click <b>Select&hellip;</b> beside <b>Lunar anchor</b> and box a steady "
            "sunlit region; "
            "<b>Crop around locked feature</b> can be added, but does not replace it.",
            kSectionTimelapse
        },
        {
            "Watch for transits between time-lapse bursts",
            "During a Moon time-lapse, tick <b>Also watch for transits</b> in <b>Time-lapse</b> so "
            "SeleneWatch keeps scanning for aircraft, satellites, or the ISS during the idle gaps between bursts, "
            "briefly delaying the next burst if a transit clip is still writing.",
            kSectionTimelapseTransits
        },
        {
            "Process saved stacks and level brightness",
            "After capture, open <b>Results &rarr; Process time-lapse&hellip;</b> to compare synchronized "
            "<b>Before</b> and <b>After</b> views while adjusting sharpening, tone mapping, and <b>Brightness "
            "levelling</b> (including <b>Match brightness + patchy clouds (Moon)</b>) without altering your raw "
            "<code>stacks/</code> FITS files.",
            kSectionTimelapseImprove
        },
        {
            "Drop cloudy stacks & inspect every cut",
            "In <b>Process time-lapse&hellip;</b>, use the quality filter (<b>Local rolling median</b> drops "
            "sudden cloudy dips without penalizing slow altitude drift) and step through rejected frames with "
            "<b>Dropped</b>&mdash;or open the stack quality list to override individual stacks before rebuilding.",
            kSectionTimelapseImprove
        },
        {
            "A steadier Moon with multi-point alignment",
            "The air moves each part of the Moon differently, so one shift for the whole picture leaves its parts "
            "shaking. In <b>Process time-lapse</b>, set <b>Re-align</b> to <b>Multi-point (tile alignment)</b>: it matches many small "
            "squares of ground and puts each part in place by itself. <b>Edit points</b> adds or removes points, and "
            "<b>Draw exclusion zone</b> leaves out moving shadows. Untick <b>Show alignment points</b> to judge the result. "
            "Your saved stacks are not changed.",
            kSectionTimelapseImprove
        },
        {
            "Sharper stacks while you capture",
            "For a Moon time-lapse, tick <b>Multi-point alignment in each burst</b> before you start. Each part of a frame is "
            "put in place before the frames are averaged, which keeps more fine detail. Stacking takes longer. If "
            "there is not enough time before the next burst, that burst is stacked with one shift for the whole "
            "frame, and no frame is lost.",
            kSectionTimelapse
        },
        {
            "Watch the Moon shrink and grow",
            "After processing a Moon time-lapse, click <b>Open report</b>. It shows how high and how far away the "
            "Moon was, and how its size changed during the session: calculated from your site and the time, and "
            "measured in the pictures. <b>Blink</b> compares the first picture with the last.",
            kSectionTimelapseImprove
        },
        {
            "Lossless SER export for SER Player",
            "Tick <b>SER</b> under <b>Formats</b> in <b>Process time-lapse</b> to export "
            "<code>timelapse.ser</code> with real per-frame UTC timestamps. By default it writes linear 16-bit mono "
            "(or 24-bit RGB) for further processing in SER Player, or tick <b>Stretch SER (match MP4)</b> for a "
            "ready-to-view stretched video.",
            kSectionTimelapseImprove
        },
        {
            "Identify craters live with Lunar Atlas",
            "Switch to <b>Mode: Lunar Atlas</b> while previewing the Moon to overlay craters, maria, mountains, "
            "valleys, historic landing sites, and a 15&deg; selenographic grid on your live view. Once a few steady frames "
            "are buffered, click <b>Identify Moon</b>&mdash;by default it solves completely offline against "
            "bundled NASA LRO/LOLA maps (with optional <b>SkySolver</b> fallback). Click any feature to inspect its "
            "LRO close-up, LOLA elevation profile, Sun altitude, and shadows.",
            kSectionLunarAtlas
        },
        {
            "Tour the Moon with camera framing & guiding",
            "In <b>Lunar Atlas</b>, the preview keeps your natural camera framing while labels follow live drift "
            "automatically. You can still open <b>Tools &rarr; Guiding</b> to hold a crater centred on your mount, "
            "and tick <b>Show guiding lock</b> under <b>Overlay layers</b> only when you want the box visible. "
            "Pressing <b>Record</b> while locked also saves an annotated PNG and feature catalogs beside <code>recording.ser</code>.",
            kSectionLunarAtlas
        },
        {
            "Batch scan folders of recordings in the app",
            "Have a folder tree of archive <code>.ser</code> or uncompressed <code>.avi</code> videos to check? "
            "Open <b>Results &rarr; Batch scan recordings&hellip;</b>, pick a root folder and click <b>List recordings</b> "
            "to choose folders and files, pick <b>Flashes</b> or <b>Shadows / crossings</b> (with optional "
            "<b>Auto-tune K for each recording</b>), and run a fast scan-only pass first before ticking "
            "<b>Save clips and evidence</b> on promising files.",
            kSectionBatchScan
        },
        {
            "Scan without saving every video",
            "A recording with many events can need more space for its clips than for itself. In <b>Batch scan "
            "recordings&hellip;</b>, untick <b>Save the video of each clip (SER)</b> on the <b>Output</b> tab. Each "
            "event keeps its report, pictures and measurements, and names its frames in the original recording. Keep "
            "that recording: it is then the only place with the frames.",
            kSectionNoVideos
        },
        {
            "Scan recordings unattended from the command line",
            "<code>SeleneWatchCli.exe</code> ships beside <code>SeleneWatch.exe</code> for scripting single files "
            "or recursive folders without opening the window (<code>scan</code>, <code>tune</code>, <code>inspect</code>, "
            "<code>profiles</code>). Use <code>--scan-only</code> for a quick sweep, <code>--auto-tune-k</code> to "
            "give each recording a <b>K</b> just above its noise, and <code>--resume</code> to continue interrupted batches.",
            kSectionCli
        },
        {
            "Remember to turn Testing tools off",
            "Enabling <b>View &rarr; Testing tools</b> lights up an amber <b>TESTING TOOLS ON</b> banner in the top "
            "bar and marks injected test events inside saved logs so rehearsals are never mistaken for real "
            "detections. Switch <b>View &rarr; Testing tools</b> off before starting a real observing patrol.",
            kSectionTestSignals
        },
    };
    return tips;
}

int wrapTipIndex(int index, int count)
{
    if (count <= 0) return 0;
    const int rem = index % count;
    return rem < 0 ? rem + count : rem;
}
