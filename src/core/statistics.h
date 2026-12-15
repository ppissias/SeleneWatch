#pragma once

#include <algorithm>
#include <vector>

// Reorders scratch samples. For an even count take the upper middle value.
// No samples contribute zero, matching the empty noise grid rule.
template<class T, class Allocator>
[[nodiscard]] T upperMedian(std::vector<T, Allocator>& values)
{
    if (values.empty()) return {};
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}
