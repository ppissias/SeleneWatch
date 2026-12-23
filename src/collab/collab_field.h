#pragma once

// Whether a reported flash falls in this station's image, and where. Pure
// calculations for the group watch's event list and the observer's report.

#include <QtCore/QPointF>

#include <cstdint>
#include <deque>
#include <optional>

// Where one event falls in this station's image. It stays unknown without
// locked lunar coordinates, or when the image was not held by the same
// stabilization reference when the flash happened.
struct CollabFieldAnswer
{
    bool known{false};
    bool inside{false};
    std::optional<QPointF> pixel; // The expected pixel, when inside.
};

// The image's shift over time while one stabilization reference holds it. An
// event can arrive seconds or minutes after its flash, and the lunar
// coordinates can be locked later still, so the shift at the time of the flash
// is looked up here. One sample a second is kept for the last 12 hours.
class CollabImageTrack
{
public:
    // Adds the shift measured now. A new stabilizer generation is a new
    // reference, so everything known before it is forgotten.
    void add(uint64_t generation, int64_t utcMs, QPointF shift);
    // The shift at a time, or none when this reference did not hold the image then.
    [[nodiscard]] std::optional<QPointF> at(uint64_t generation, int64_t utcMs) const;

private:
    struct Sample
    {
        int64_t utcMs{0};
        QPointF shift;
    };
    uint64_t generation_{0};
    std::deque<Sample> samples_;
};
