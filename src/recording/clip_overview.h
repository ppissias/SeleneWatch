#pragma once

#include "detection/detection_mask.h"
#include "core/frame.h"
#include "recording/clip_groups.h"

#include <QtCore/QPoint>
#include <QtCore/QRect>
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtGui/QImage>

#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

// Feature-12: one picture that shows what happened in a clip.
//
// Activity is measured from the clip's own frames with the detector's
// per-pixel model: a running mean and variance with the detector's time
// constant, and a noise floor from a robust scale of each frame's
// difference. A pixel is active on a frame when it rises or falls by at
// least K times its noise. Like the detector, an active pixel is held from
// learning while it stays active so a slow light does not raise its own noise
// and fade from the picture.
//
// A clip that only the faint search asked for is different (Feature-135): the
// find is below K, and a run around it would join noise and the flickering
// edge of the Moon. Its strip shows the find's own frames at its own place.
//
// The picture is a display image, never evidence. It has a main view (the
// stretched peak frame, rises orange and falls blue over it, each trigger
// marked), a strip of enlarged crops that follows the activity, and a
// caption. With the detector's record of the patches it followed
// (Feature-75), the strip follows that light instead, so it always shows
// what triggered.

// What the caller knows about the clip beyond its frames.
struct OverviewRequest
{
    // The detector's model and K.
    double sigma{6};
    double referenceTimeConstantSeconds{2};
    double minNoiseAdu{0.5};
    // A frame is active when at least this many of its pixels changed by K.
    int minPixels{8};

    // Learning ends one second into the clip, or at this frame if sooner.
    std::optional<uint64_t> onsetFrameIndex;
    // The detector's strongest frame. Without it the main view is the frame
    // with the strongest change, or the onset frame when nothing changed.
    std::optional<uint64_t> peakFrameIndex;
    // The detector's strongest patch peak pixel on peakFrameIndex, when known.
    // Anchors the peak frame's crop so a stray pixel elsewhere cannot pull it.
    std::optional<QPoint> peakPoint;
    // A find of the faint search at peakPoint on peakFrameIndex, when the picture is about one.
    struct FaintSpot
    {
        uint64_t firstLitFrame{0}, lastLitFrame{0};
        double widthPixels{0};
    };
    std::optional<FaintSpot> faintSpot;
    // When set, only changes in the watched direction (falls when true, rises
    // when false) count toward the overview's activity and peak. Empty measures
    // both directions (for example, a manual Save now).
    std::optional<bool> darkening;
    // The strip's times count from here, normally the first trigger.
    std::optional<std::chrono::system_clock::time_point> referenceTime;
    // The clip's triggers, for its group (Feature-46). The boxes of the
    // patches are marked and numbered in this order.
    std::vector<TriggerPoint> triggers;
    // Areas the detector leaves out (Feature-11): not measured, and hatched.
    DetectionMask mask;
    // The image scale, when the site and instrument give it (Feature-14):
    // speeds are then also given in degrees per second.
    std::optional<double> arcsecPerPixel;
    // Which rules make a track: the Moon's or the sky's (Feature-79).
    TrackRules trackRules{TrackRules::Sky};
    // Feature-75: the detector's patches on the clip's frames. When given,
    // they decide the group and the strip follows the light the detector
    // followed through the peak; the overview's own run is only reported.
    std::optional<std::vector<PatchPoint>> patches;
    // Feature-145: lights of a sky clip that were followed beyond what the
    // detector passed. The strip follows such a light as a whole, and the ends
    // that only the trace found are marked.
    std::vector<StreakTrace> traces;
    // Feature-148: a light that the search for faint meteors found, when the picture is
    // about it. The strip follows it.
    struct FaintLight
    {
        std::vector<std::pair<uint64_t, QPoint>> places; // By frame.
        double lengthPixels{0};                          // Its streak on one frame.
    };
    std::optional<FaintLight> faintLight;
    // Lines about the clip, printed above the lines the overview adds.
    QStringList caption;
};

// The overview's layout for a frame of this size, in picture pixels: the
// main view, and the row of the strip's crops below it (the picture's full
// width). The nightly report shows that row as the clip's thumbnail.
struct OverviewLayout
{
    QSize view;
    QRect crops;
};
[[nodiscard]] OverviewLayout overviewLayout(int frameWidth, int frameHeight);

// The picture, and what was found to draw it.
struct ClipOverview
{
    QImage image;
    uint64_t mainFrameIndex{0};

    // Frames with activity anywhere in the clip, and the pixels that changed
    // by K on any frame.
    int activeFrames{0};
    size_t changedPixels{0};
    // The smallest box around every changed pixel, in frame pixels.
    QRect changedBounds;

    // The strip: the frames shown, and the centre of each crop in frame
    // pixels. Empty when no activity was found.
    std::vector<uint64_t> stripFrames;
    std::vector<QPoint> stripCentres;

    // What stands beside each mark of a trigger on the picture, in their order.
    // Empty for a mark that needs no name.
    QStringList markNames;

    // How far the activity around the main frame moved, from its first to
    // its last frame, in pixels and pixels per second. Zero for a flash.
    double movedX{0}, movedY{0}, speed{0};
    // That run's frames and duration, when there was one.
    std::optional<ActivityRun> run;

    // The caption line describing the activity. Empty for a find of the faint search.
    QString activity;

    // Position indices into the input `frames` vector for the detected main event
    // run, used to extract a compact animated preview around the peak event.
    size_t mainPosition{0};
    size_t firstActivePosition{0};
    size_t lastActivePosition{0};
    bool hasActiveRun{false};

    // Feature-46: the clip's group, from its triggers and the run, with what
    // was measured. It replaced Feature-15's suggested kind.
    ClipDescription description;
};

// frames must not be empty and share one layout. Throws MemoryLimitError
// when the budget refuses the per-pixel buffers or the picture.
[[nodiscard]] ClipOverview makeClipOverview(const std::vector<FramePtr>& frames,
    const OverviewRequest& request, MemoryBudget budget = {});

// Selects up to maxFrames (default 10) sorted unique indices into clip frames
// spanning [firstActive - paddingBefore .. lastActive + paddingAfter] while
// always keeping the outer context boundaries and the peak frame.
[[nodiscard]] std::vector<size_t> selectEventGifFramePositions(size_t frameCount,
    size_t firstActive, size_t peak, size_t lastActive,
    size_t paddingBefore = 2, size_t paddingAfter = 2, size_t maxFrames = 10);
