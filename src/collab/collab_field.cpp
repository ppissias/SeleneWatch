#include "collab/collab_field.h"

#include <algorithm>

namespace
{

constexpr int64_t kSampleMs = 1000;
constexpr int64_t kKeepMs = 12LL * 3600 * 1000;
// Longer without a sample means that no image was held, for example while the
// camera was stopped.
constexpr int64_t kLongestGapMs = 3000;

} // namespace

void CollabImageTrack::add(uint64_t generation, int64_t utcMs, QPointF shift)
{
    // A clock set back would put the samples out of order.
    if (generation != generation_ || (!samples_.empty() && utcMs < samples_.back().utcMs)) samples_.clear();
    generation_ = generation;
    if (!samples_.empty() && utcMs - samples_.back().utcMs < kSampleMs) return;
    samples_.push_back({utcMs, shift});
    while (samples_.back().utcMs - samples_.front().utcMs > kKeepMs) samples_.pop_front();
}

std::optional<QPointF> CollabImageTrack::at(uint64_t generation, int64_t utcMs) const
{
    if (generation != generation_ || samples_.empty()) return std::nullopt;
    const auto after = std::lower_bound(samples_.begin(), samples_.end(), utcMs,
        [](const Sample& sample, int64_t time) { return sample.utcMs < time; });
    if (after == samples_.begin())
        return after->utcMs == utcMs ? std::optional(after->shift) : std::nullopt;
    const auto before = after - 1;
    if (after == samples_.end())
        return utcMs - before->utcMs <= kLongestGapMs ? std::optional(before->shift) : std::nullopt;
    const int64_t gap = after->utcMs - before->utcMs;
    if (gap > kLongestGapMs) return std::nullopt;
    const double part = static_cast<double>(utcMs - before->utcMs) / static_cast<double>(gap);
    return before->shift + part * (after->shift - before->shift);
}
