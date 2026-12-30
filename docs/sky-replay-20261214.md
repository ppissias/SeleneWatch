# Feature-80 sky replay, 14–15 December 2026

The Fast sky watch that began at 18:30:35 UTC on 14 December saved 271 clips. They were recorded at 1280 × 960 in Mono8, with 30 ms exposures. The stored image scale was unknown. Treat the results as candidate selections on this one setup. A shower date and a straight track alone cannot establish shower membership.

## Replay

The replay ran the read-only meteor review gallery (`--meteor-review`, removed in Feature-88) on the original watch. It read every completed clip, including Brief and Other, and changed no event files. The [`sky_extras`](../tests/sky_extras_tests.cpp) suite still runs the same classifier on the local clips below.

| Decision | Clips | SER size | Evidence |
| --- | ---: | ---: | --- |
| Likely meteor | 50 | 14.87 GiB | 47 faster Moving clips, a Brief track split across IDs, and two Brief clips with adjacent light in the video |
| Keep for review | 80 | 30.20 GiB | 62 complex or ambiguous paths, 13 without enough context, four possible adjacent signals and one disagreement with the overview |
| Reject | 141 | 61.71 GiB | 58 slow paths and 83 isolated hits |

These are clips, so a long crossing can contribute several. Of the 118 Moving clips, 71 reported speeds up to 22 pixels/s and the other 47 started at 72 pixels/s. Metadata settled or protected 181 cases. Analysis examined adjacent frames for 90 clips. Looking at the immediate neighbours of all 83 proposed isolated rejections is a visual check and cannot establish completeness. The classifier was developed on this night. Validate false rejections independently on other nights, optics and frame rates.

**Since 31 December 2026** the clips kept for review here would mostly lose their video: only likely meteors keep it. The table shows the rules of 15 December. The eight clips below give the same decisions with both.

## Local regression data

Copy the listed subdirectories from the watch's `clips/` into `test_data/sky-20261214/` keeping their names. Only `event.txt` and `event.ser` are needed. Keep `00_overview.png` for inspection. Keep these files local, since metadata can identify the observer and site. The SER SHA-256 prefixes below identify the frames.

| Folder (UTC) | SHA-256 prefix | Expected measurement |
| --- | --- | --- |
| 20261214-204735-132 | 6E4DEEC6E8C3 | Two triggers, followed for 44 frames |
| 20261214-211203-144 | 81CA8A437656 | One trigger, 11 frames |
| 20261214-221636-775 | A389C2CFE0E8 | Three-frame crossing |
| 20261215-034139-536 | 77DE9228740C | Three consecutive frames across two patch IDs |
| 20261214-235610-517 | 1138365F80E5 | One detected patch with aligned light in neighbouring frames |
| 20261215-034258-127 | 296B10ECC16E | One detected patch with a faint continuation |
| 20261214-223438-087 | D6FE4144B291 | Isolated compact hit |
| 20261214-194122-588 | 89056465D946 | Slow crossing at 16 pixels/s |

The `sky_extras` suite runs each available clip through the read-only classifier. Synthetic tests exercise actual removal only inside temporary output folders.
