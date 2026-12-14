#pragma once

#include "core/frame.h"

#include <QtCore/QString>

#include <cstdint>
#include <optional>
#include <vector>

// Feature-79: what a flash clip's frames show at one trigger's place, and
// the label that follows from it. Measured, never a guess at what it was.
// Runs on the writer thread on the clip's own frames; mono frames only.
//
// The background at each pixel is the median of up to ten frames that end
// two frames before the trigger, and the noise is the robust spread of those
// frames around it. The light on a frame is the sum of its excess in a 5 x 5
// box at the trigger's brightest pixel; the place is lit when that sum is
// five times its noise. The box is fixed to the sensor, so guiding steps of
// a pixel or two stay inside it.
struct SpotCheck
{
    bool measured{false};
    QString unmeasured; // Why not, when not measured.
    // Consecutive frames with light at the place, the trigger frame included.
    int framesLit{0};
    bool litBefore{false}, litAfter{false};
    // The brightest pixel's share of the spot's excess light on the trigger
    // frame: about 0.2 for a point blurred to 2 px, more for a sharper spot.
    double peakShare{0};
    // Long over short axis of the excess light on the trigger frame.
    double elongation{1};
    // The light (ADU summed over the box) on each lit frame, in order.
    std::vector<double> light;
};

// frames are the clip's, oldest first. x and y are the trigger's brightest
// pixel on the sensor.
[[nodiscard]] SpotCheck checkSpot(const std::vector<FramePtr>& frames, uint64_t triggerFrameIndex, int x, int y);

// SensorHit: one frame with a sign of a sensor event. Strong: light on two or
// more consecutive frames at one place, alone on the frame, at a fresh pixel.
enum class SpotLabel { None, SensorHit, Strong };

// The label and the measurements behind it.
struct SpotVerdict
{
    SpotLabel label{SpotLabel::None};
    // What was measured, as phrases, for the report and event.txt.
    QString facts;
};

// Thresholds, open to change as more nights are measured.
inline constexpr double kStreakElongation = 2.0;
// Patches closer than this on one frame are one spot: a large flash can
// split into several (the NASA flash of 17 March 2013 into four within 15 px).
inline constexpr double kSeparateSpotPixels = 20;

// spotsOnFrame: separate spots on the trigger's frame, this one included.
// earlierAtPixel: triggers within a pixel of it on the sensor earlier in the
// session. sharpestShare: the largest share of its light a point of light
// can put in one pixel tonight (item 3); without it sharpness is not tested.
[[nodiscard]] SpotVerdict judgeSpot(const SpotCheck& check, int spotsOnFrame, int earlierAtPixel,
    std::optional<double> sharpestShare = std::nullopt);

// "sensor_hit", "strong" or "none", as event.txt records it.
[[nodiscard]] QString spotLabelName(SpotLabel label);
