#pragma once

#include "core/frame.h"
#include "core/observing_site.h"
#include "core/point_width.h"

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
    // Positive contributions and signed sum in the trigger's 5 x 5 box, in ADU.
    double positiveAdu{0}, netAdu{0}, thresholdAdu{0};
    bool adjacentFramesAvailable{false};
    // Consecutive frames above threshold, zero if the trigger fails this independent check.
    int framesLit{0};
    bool litBefore{false}, litAfter{false};
    // The brightest pixel's share of the spot's excess light on the trigger
    // frame: about 0.2 for a point blurred to 2 px, more for a sharper spot.
    double peakShare{0};
    // Long over short axis of the excess light on the trigger frame.
    double elongation{1};
    // The light (ADU summed over the box) on each lit frame, in order.
    std::vector<double> light;
    // How far the light's centre moved across the lit frames with at least
    // half the peak light (and the two brightest at least), in pixels.
    double drift{0};
    // The nearest pixel, within kGlareMarginPixels, whose background is
    // above the detector's ceiling (Ignore brighter than), when there is one.
    std::optional<int> glareDistance;
    // Feature-92: pixels of the 5 x 5 box at full scale on the trigger frame.
    int saturatedPixels{0};
};

// frames are the clip's, oldest first. x and y are the trigger's brightest
// pixel on the sensor. ceilingShare is the detector's Ignore brighter than,
// as a share of full scale; zero for none.
[[nodiscard]] SpotCheck checkSpot(const std::vector<FramePtr>& frames, uint64_t triggerFrameIndex, int x, int y,
    double ceilingShare = 0);

// SensorHit: one frame, and a shape no point of light from the sky has:
// sharper than one, or a thin streak (Feature-92: another spot on the frame
// or a pixel that fired before is reported, not a reason). Strong: light on
// two or more consecutive frames at one place, brightest on its first or
// second frame, alone on the frame, away from the glare, not moving and not
// sharper than a point of light. MovingTrack: the clip or event fit places
// this flash on a moving path.
enum class SpotLabel { None, SensorHit, Strong, MovingTrack };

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
// A strong candidate stays in one place, and away from the glare: on
// 13 December 2026, with no margin set, 14 triggers at the horns lit two to
// eight frames in a row within 0-6 px of pixels above the ceiling, and one
// on a passing object moved across the box.
inline constexpr double kMaxDriftPixels = 1.5;
inline constexpr int kGlareMarginPixels = 8;
// Feature-92: a flash is brightest on its first lit frame, or on its second
// when it began late in the first exposure. Light that rises for longer is
// seeing or something moving into the box: on the simulated video of
// 18 December 2026 the one trigger that was no injected flash rose over five
// frames (40 to 57 ADU) and fell again, and was called strong.
inline constexpr int kMaxRisingFrames = 1;

// The largest share of its light a point of light can put in the brightest
// pixel of the 5 x 5 box, centred on that pixel, for a Gaussian of this FWHM.
[[nodiscard]] double sharpestShare(double fwhmPixels);

// The optics' own limit, 1.03 lambda / D at 500 nm, in pixels: nothing from
// the sky is sharper. Needs the aperture, focal length and pixel size.
[[nodiscard]] std::optional<double> diffractionPixels(const ObservingSite& site);

// A measured or typed width may be this much too large before a real flash
// would look sharper than it: seeing changes through a night, and an edge
// overstates it. The NASA recording of 17 March 2013 gave 5.2 px on its
// earthlit limb, while the flash itself had 8-10% of its light in one pixel,
// as a point about 3.6 px wide would; 0.7 would have called it too sharp.
// A single hot pixel puts 60% or more in one pixel: sharper than the
// limit for any width of 2 px or more, but not for a narrower one.
inline constexpr double kWidthAllowance = 0.5;

// Feature-92: with no width for tonight and no diffraction limit, a point of
// light is taken to be at least one pixel wide, which puts at most 58% of
// its light in one pixel. A hot pixel puts 60% or more there. On the
// simulated video of 18 December 2026, with neither, the injected flashes
// had 5-7%; on 16 December, with a limb width, every sensor hit was sharper
// than tonight's limit and half had 33% or more.
inline constexpr double kNarrowestPointPixels = 1.0;

// The sharpness limit for judgeSpot. With tonight's width: the share for
// kWidthAllowance times the width, or the diffraction floor if wider.
// Without it: the diffraction limit when it is known, otherwise
// kNarrowestPointPixels. A default limit has no share: not tested.
struct SharpnessLimit
{
    std::optional<double> share;
    double fwhmPixels{0};
    bool diffraction{false}; // The diffraction limit set it.
    bool widthKnown{false};  // From tonight's width, not only the optics or the floor.
};
[[nodiscard]] SharpnessLimit sharpnessLimit(const PointWidth& width, const ObservingSite& site);

// spotsOnFrame: separate spots on the trigger's frame, this one included.
// earlierAtPixel: triggers within a pixel of it on the sensor earlier in the
// session, reported as a fact. sharpness: the largest share of its light a
// point of light can put in one pixel (item 3); none, and sharpness is not
// tested.
[[nodiscard]] SpotVerdict judgeSpot(const SpotCheck& check, int spotsOnFrame, int earlierAtPixel,
    const SharpnessLimit& sharpness = {});

// "sensor_hit", "moving_track", "strong" or "none", as event.txt records it.
[[nodiscard]] QString spotLabelName(SpotLabel label);
