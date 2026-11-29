#pragma once

#include "session/frame_stabilizer.h"

#include <vector>

// Estimates the common subpixel displacement of several stars, using bounded
// templates in unmasked camera pixels. A template finds each star to about a
// pixel; a windowed centroid of the star, per colour plane on a raw mosaic,
// gives its subpixel position.
//
// Each star keeps the shift at which it was taken (its origin). About once a
// second at most two stars are replaced: ones that stopped matching or
// agreeing, are about to leave the view, or have aged. A new star is first
// measured against the others for a few frames and only then counts, so the
// reference does not step or wander as the stars change.
//
// Owned by the source thread. Coordinates are native frame pixels and speeds
// are pixels per second of source time.
class StarDriftTracker
{
public:
    explicit StarDriftTracker(MemoryBudget budget = {});
    void reset();
    [[nodiscard]] FrameStabilizer::StepResult step(const Frame& frame, const DetectionMask& mask);

private:
    // One star: its template, its centroid on the frame the template was
    // taken from, and the shift of that frame in reference coordinates.
    struct Anchor
    {
        FeatureLock lock;
        double starX{0}, starY{0};
        double originX{0}, originY{0};
        double seconds{0}; // since the template was taken
        // A new star's origin is the mean of its first measurements against
        // the others; until then it does not count.
        bool calibrated{true};
        int samples{0};
        double sampledSeconds{0}, sumX{0}, sumY{0};
        // This frame: whether it was found, where, and whether it agreed.
        bool matched{false}, agrees{false};
        double dx{0}, dy{0};
    };

    // Adds stars in the tiles that hold none. With asReference the new set
    // is the reference, kept only when it has enough stars.
    void addAnchors(const Frame& frame, bool asReference);
    void replaceAnchors(const Frame& frame);
    void moveOrigins(double x, double y);
    [[nodiscard]] bool clearRegion(int x, int y, int size) const;

    std::vector<Anchor> anchors_;
    DetectionMask mask_;
    BudgetVector<uint8_t> excluded_;
    int width_{0}, height_{0};
    double shiftX_{0}, shiftY_{0};
    double speedX_{0}, speedY_{0};
    double sinceAnchors_{0}, lostSeconds_{0};
    int consecutiveMatches_{0};
    int speedSamples_{0};
    std::optional<std::chrono::system_clock::time_point> lastTime_;
    StabilizationState state_{StabilizationState::Off};
};
