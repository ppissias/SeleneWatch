#pragma once

#include "core/frame.h"
#include "detection/detection_mask.h"
#include "recording/clip_groups.h"

#include <QtCore/QPoint>
#include <QtCore/QString>

#include <map>
#include <vector>

// Feature-145: looks in a sky clip's frames for light that was too faint for
// the detector, on the line of what the detector did see. A meteor often
// passes the detector's limits on only a few of its frames.
//
// A path begins with what the detector passed: a light it followed for a short
// time, or a spot it saw alone. Spots on neighbouring frames are then looked
// for with a lower limit, but only where the motion puts them. A light that
// stays in its place, such as a star that twinkles, is not a path.
//
// It measures and changes nothing. The caller writes the result beside the
// detector's own record, never into it.

// What the detector made of the clip, and what it was told to leave out.
struct StreakTraceRequest
{
    // What the detector passed on the clip's frames.
    std::vector<PatchPoint> patches;
    // Where the picture stood on a frame: its place on the sensor less the
    // detector's reference. A frame that is not listed did not move.
    std::map<uint64_t, QPoint> offsets;
    // What the detector leaves out is left out here too.
    DetectionMask mask;
    double ignoreAboveShare{0};
    int ignoreMarginPixels{0};
    double minNoiseAdu{0.5};
};

// What was found in one clip.
struct StreakTraces
{
    // Only paths with at least one frame that the detector did not have.
    std::vector<StreakTrace> paths;
    // Lights of the detector that were tried, and spots beyond the limit.
    int tried{0}, leftOut{0};
    // Why nothing was looked for. Empty when it was.
    QString notLookedFor;
};

// The frames that show the sky without the light at this position in a clip of so many frames:
// some before and some after it, not the nearest ones. Empty when there are too few.
[[nodiscard]] std::vector<size_t> framesOfSky(size_t frames, size_t position);

// frames: the clip's, oldest first, all of one layout. The work counts towards
// their memory budget, and MemoryLimitError says that it had no room.
[[nodiscard]] StreakTraces traceStreaks(const std::vector<FramePtr>& frames, const StreakTraceRequest& request);
