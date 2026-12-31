#include "timelapse/stack_registration.h"

#include <algorithm>
#include <utility>

StackRegistration::StackRegistration(TimelapsePreset preset, std::optional<QRect> anchor)
    : preset_(preset), anchor_(std::move(anchor))
{
}

SessionAlignResult StackRegistration::add(BurstStackResult burst, double quality, bool longExposure)
{
    if (!longExposure) ++stacks_;
    // The burst's own borders move with the stack when it is aligned.
    burst.stack.meta.validArea = burst.validOverlap;
    SessionAlignResult out;
    if (preset_ == TimelapsePreset::FixedCamera || !reference_)
    {
        if (preset_ != TimelapsePreset::FixedCamera)
        {
            reference_ = burst.stack;
            referenceQuality_ = quality;
            referenceIsLong_ = longExposure;
        }
        out.aligned = std::move(burst.stack);
        out.validOverlap = commonOverlap_ = burst.validOverlap;
        return out;
    }

    out = alignStackToReference(burst.stack, *reference_, preset_, anchor_);
    const QRect shared = commonOverlap_.intersected(out.validOverlap);
    if (commonOverlap_.isEmpty()) commonOverlap_ = out.validOverlap;
    else if (shared.width() >= 16 && shared.height() >= 16) commonOverlap_ = shared;
    // A cloudy or smeared opening stack is a poor reference: let later stacks lock
    // onto crisp detail instead.
    if (!longExposure && (referenceIsLong_ || (stacks_ <= 4 && quality > std::max(referenceQuality_ * 2.0, 1e-4))))
    {
        reference_ = out.aligned;
        referenceQuality_ = quality;
        referenceIsLong_ = false;
    }
    return out;
}
