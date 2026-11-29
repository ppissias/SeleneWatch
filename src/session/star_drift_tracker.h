#pragma once

#include "session/frame_stabilizer.h"

#include <vector>

// Estimates the common subpixel displacement of several stars, using bounded
// templates in unmasked camera pixels. A template finds each star to about a
// pixel; a windowed centroid of the star, per colour plane on a raw mosaic,
// gives its subpixel position. Owned by the source thread. Coordinates are
// native frame pixels and speeds are pixels per second of source time.
class StarDriftTracker
{
public:
    explicit StarDriftTracker(MemoryBudget budget = {});
    void reset();
    [[nodiscard]] FrameStabilizer::StepResult step(const Frame& frame, const DetectionMask& mask);

private:
    void findAnchors(const Frame& frame);
    [[nodiscard]] bool clearRegion(int x, int y, int size) const;

    // One star: its template and its centroid on the frame the template was taken from.
    struct Anchor
    {
        FeatureLock lock;
        double starX{0}, starY{0};
    };

    std::vector<Anchor> anchors_;
    DetectionMask mask_;
    BudgetVector<uint8_t> excluded_;
    int width_{0}, height_{0};
    double anchorX_{0}, anchorY_{0};
    double shiftX_{0}, shiftY_{0};
    double speedX_{0}, speedY_{0};
    double sinceAnchors_{0}, lostSeconds_{0};
    int consecutiveMatches_{0};
    int speedSamples_{0};
    std::optional<std::chrono::system_clock::time_point> lastTime_;
    StabilizationState state_{StabilizationState::Off};
};
