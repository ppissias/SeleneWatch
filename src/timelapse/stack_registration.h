#pragma once

#include "timelapse/stack_processor.h"

#include <optional>

// Puts the stacks of one session onto each other, one after the other, while the
// session runs or when its stacks are rebuilt from the raw recordings. The first
// stack is the reference; a much sharper one among the first few takes its place,
// already in position, so the picture does not jump. Stacks of a second, longer
// exposure (Feature-141) go onto the short ones.
class StackRegistration
{
public:
    // anchor: the steady lunar area in the pixels of the stacks, if one is set.
    explicit StackRegistration(TimelapsePreset preset = TimelapsePreset::Moon, std::optional<QRect> anchor = {});

    // quality: the mean sharpness of the burst's frames.
    SessionAlignResult add(BurstStackResult burst, double quality, bool longExposure = false);
    // The area that every stack so far covers.
    [[nodiscard]] const QRect& commonOverlap() const { return commonOverlap_; }

private:
    TimelapsePreset preset_;
    std::optional<QRect> anchor_;
    std::optional<FitsImage> reference_;
    double referenceQuality_{0};
    bool referenceIsLong_{false}; // only until the first short one
    int stacks_{0}; // without the long ones
    QRect commonOverlap_;
};
