#pragma once

#include <QtCore/QPoint>
#include <QtCore/QRect>
#include <QtCore/QString>

#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

// Feature-46: what a clip shows, in one of five groups decided only by what
// was measured, never by what it might have been.
//
//  - Moving, in the sky (Feature-145): what the detector passed on three or
//    more frames, in three or more separate places, follows one steady motion
//    within a few pixels, whatever else lit up elsewhere. Or a light was
//    traced in the clip's frames along such a path, where it was too faint for
//    the detector. Or the search for faint meteors found one (Feature-148).
//    Usually an aircraft, a satellite or a meteor.
//  - Moving, on the Moon: three or more triggers, on three or more frames and
//    in three or more separate places, advance along a straight line, close to
//    a steady motion (Feature-79) (fitted against time, leaving out at most
//    a fifth of them as strays, or a dominant straight track carrying at least
//    two-thirds of the detected pixels and signal when smaller strays are
//    present). Or the light the detector followed from a trigger, frame by
//    frame, went along such a line (Feature-75). Usually a bird, an aircraft
//    or a satellite crossing.
//  - Brief: every trigger within 0.2 s, and the detector followed none of
//    them for longer. A meteor, a glint, a cosmic-ray hit, one blink of a
//    strobe, a flash.
//
// Clips saved before Feature-75 have no record of what the detector
// followed. For them the run the overview followed around the peak takes
// its place, as before: with fewer than three triggers, a run that moved is
// Moving, and a Brief clip's run is brief and still. With the record the run
// is only reported, beside what the detector followed.
//  - Wide: a large share of the frame brightened or darkened at once.
//    Lightning, headlights or a torch, a cloud, a fireball's flare.
//  - Other: the rest, described by what was measured.
//  - Faint: only the faint search found something (Feature-104). Its finds are
//    no triggers: they never make a track, join clips or change the group of
//    a clip that the live detection triggered.
//
// A clip's group is written into event.txt and onto its overview when the
// clip is saved. The nightly report groups each clip again from event.txt
// with this same code, so clips saved by earlier versions are grouped the same
// way, and it never opens a SER to do so. The report then puts consecutive
// clips of one event together (clipsIntoEvents): a long aircraft crossing is
// saved as several clips of at most 20 s each. A clip that was not cut joins
// only an event that is a track by itself, and only at the track's speed.
//
// Times are the frames' source times. Positions are frame pixels.

enum class ClipGroup { Brief, Moving, Wide, Other, Faint };

// What makes a track inside one clip. Sky: a steady motion fitted to every
// patch the detector passed (Feature-145), because stars twinkle all over the
// picture while a meteor is seen on a few frames. Moon: a line through nearly
// all the triggers (Feature-79). Clips are joined by the same rule for both.
enum class TrackRules { Sky, Moon };

// Feature-145: a light that moves steadily through a sky clip, in the
// detector's reference pixels and seconds.
struct SkyPath
{
    QPointF from, to;
    double pixelsPerSecond{0};
    double seconds{0};
    size_t frames{0};
    // Which of the triggers or patches given lie on it, in time order.
    std::vector<size_t> points;
};

// One trigger, as event.txt records it.
struct TriggerPoint
{
    enum class Change { Rise, Fall, WideRise, WideFall, Manual, Faint, Streak };
    Change change{Change::Rise};
    std::chrono::system_clock::time_point time;
    uint64_t frameIndex{0};
    // The patch's strongest pixel and its box. A wide change and a manual
    // save have neither.
    QPoint peak;
    QRect box;
    int pixels{0};
    double sigma{0};
    // A wide change: the share of the unmasked frame that changed.
    double share{0};
    uint32_t track{0};
    int faintId{0}; // Of a Faint or a Streak: its number in the list of that search.
    // Of a Streak: the way of the light on the camera. Its frames are the searched
    // pictures, and sigma above is that of the best three of them together.
    SkyPath path;
    QPoint sensorOffset; // Subtract for motion fits only. Peak and box stay on the sensor.
    bool continuation{false};
};

// Feature-75: one patch the detector passed on one frame, as event.txt's
// patch lines record it. Patches with the same track continue one another.
// The centre is in the detector's reference coordinates: fixed to the Moon
// when detection is stabilized, to the stars when their drift is followed,
// otherwise the frame's. The peak and the box are on the sensor.
struct PatchPoint
{
    uint64_t frameIndex{0};
    std::chrono::system_clock::time_point time;
    uint32_t track{0};
    QPoint peak;
    QPointF centre;
    QRect box;
    int pixels{0};
    double sigma{0};
    // Along its long axis, in pixels, and how many times longer than wide.
    double length{1}, elongation{1};
    bool triggered{false};
};

// The patches of one track, in frame order: the light the detector followed
// through the patch that has this peak on this frame. Empty when no patch on
// that frame has it.
[[nodiscard]] std::vector<PatchPoint> followedTrack(const std::vector<PatchPoint>& patches,
    uint64_t frameIndex, QPoint peak, uint32_t trackId = 0);

// Feature-145: one frame of a light that was followed in the clip's frames
// beyond what the detector passed (recording/streak_trace).
struct TracePoint
{
    uint64_t frameIndex{0};
    std::chrono::system_clock::time_point time;
    QPointF centre; // In the detector's reference coordinates, as a patch's.
    QPoint place; // On the sensor.
    int pixels{0};
    double length{1}; // Along its long axis, in pixels.
    double sigma{0}; // Of its strongest pixel.
    double summedSigma{0}; // Of all its pixels together.
    bool detected{false}; // The detector passed it on this frame too.
};
// One light, one point a frame, in frame order.
struct StreakTrace
{
    std::vector<TracePoint> points;
};
// Whether the detector's patch is the traced light on that frame.
[[nodiscard]] bool isSameLight(const TracePoint& traced, const PatchPoint& patch);

// The path with the most frames first, then others beside it. Empty when
// nothing moves steadily through three places.
[[nodiscard]] std::vector<SkyPath> skyPaths(const std::vector<TriggerPoint>& triggers);
[[nodiscard]] std::vector<SkyPath> skyPaths(const std::vector<PatchPoint>& patches);

// The run of activity the overview followed around the clip's strongest
// frame (Feature-12): its frames, from first to last.
struct ActivityRun
{
    // Zero when not known (clips saved before Feature-46).
    int frames{0};
    double seconds{0};
    // How far it moved from its first frame to its last; zero unless it moved
    // over three frames or more.
    double movedPixels{0};
};

// Objective classification (group + plain-text measurements) produced by
// describeClip() / describeEvent() and written into event.txt and report.html.
struct ClipDescription
{
    ClipGroup group{ClipGroup::Other};
    // What was measured, as a phrase without the group's name.
    QString facts;
    // Feature-79. One flag per input trigger in original order when a
    // track was fitted. A Moving group alone is insufficient.
    std::vector<bool> movingTriggers{};
    // Feature-145: what else moved in a sky clip, beside the light seen longest.
    // An event of several clips names it, because its line is the crossing's.
    QString otherPaths{};
    // Feature-145: what the pictures of a sky clip are about when something moves steadily in
    // it: the strongest patch of that light. Something else can have been brighter.
    std::optional<PatchPoint> movingPeak{};
    [[nodiscard]] bool onMovingTrack(size_t i) const
    {
        return i < movingTriggers.size() && movingTriggers[i];
    }
};

// "brief", "moving", "wide", "other" or "faint".
[[nodiscard]] QString groupName(ClipGroup group);
// "Brief", ...: the name as a heading.
[[nodiscard]] QString groupTitle(ClipGroup group);

// The group of one clip from its triggers and, when the overview measured
// it, the run around its peak. arcsecPerPixel adds speeds in degrees.
// patches: what the detector followed (Feature-75); none for a clip saved
// before it, which is then grouped with the run. traces: what was found beside
// them in the frames of a sky clip (Feature-145).
[[nodiscard]] ClipDescription describeClip(const std::vector<TriggerPoint>& triggers,
    const std::optional<ActivityRun>& run = {}, std::optional<double> arcsecPerPixel = {},
    TrackRules rules = TrackRules::Sky, const std::optional<std::vector<PatchPoint>>& patches = std::nullopt,
    const std::vector<StreakTrace>& traces = {});

// A clip as the report sees it when putting clips together.
struct ClipSpan
{
    std::vector<TriggerPoint> triggers;
    // The clip stopped at its length or memory limit while collecting.
    bool cut{false};
    // The time of its last frame.
    std::optional<std::chrono::system_clock::time_point> end;
    TrackRules rules{TrackRules::Sky};
};

// Puts consecutive clips, given in order of their first trigger, together
// when they show one event: a clip that starts within 1 s of the end of a
// clip that was cut continues it; and a clip that starts within 60 s of the
// event's last trigger joins it when all their triggers advance along one
// straight line and none of the new clip's leave it. Each event is the
// indices of its clips, in order.
[[nodiscard]] std::vector<std::vector<size_t>> clipsIntoEvents(const std::vector<ClipSpan>& clips);

// The group of an event of several clips, from all their triggers. members
// are the clips' own descriptions, in order; one member is returned as it is.
[[nodiscard]] ClipDescription describeEvent(const std::vector<ClipSpan>& clips,
    const std::vector<ClipDescription>& members, std::optional<double> arcsecPerPixel = {});

// Feature-92, on the Moon: three or more triggers anywhere in one watch, in
// separate clips or among unrelated flashes of one clip, that lie on one
// straight line and advance along it at a steady speed (Feature-79's lunar
// rules), each within 10 s of the next. A satellite that glints now and then
// does this, and so does anything crossing that is seen only at moments.
// The clip fit (describeClip) finds such a line only when it carries most of
// that clip's triggers, so the answer depended on where clips were cut.
struct TriggerLine
{
    // Indices into the triggers given, in time order.
    std::vector<size_t> members;
    // What was measured: how many, where, how fast, how far apart in time,
    // and whether the detector saw anything on the line between them.
    QString facts;
};
// patches: what the detector passed in the recorded frames, from every clip
// of the watch, to tell light seen only at moments from a crossing it
// followed. Watches of more than 5000 triggers are not searched.
[[nodiscard]] std::vector<TriggerLine> triggerLines(const std::vector<TriggerPoint>& triggers,
    const std::vector<PatchPoint>& patches = {}, std::optional<double> arcsecPerPixel = {});
