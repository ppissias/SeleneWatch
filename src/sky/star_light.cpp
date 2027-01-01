#include "sky/star_light.h"

#include <cmath>

double middleOf(std::vector<double>& values)
{
    if (values.empty()) return 0;
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::ranges::nth_element(values, middle);
    return *middle;
}

// Begins with the middle value and the scatter below it.
SkyLevel skyOf(std::vector<double>& values)
{
    SkyLevel sky;
    sky.level = middleOf(values);
    double sum = 0;
    size_t count = 0;
    for (const double v : values)
        if (v < sky.level) { sum += (v - sky.level) * (v - sky.level); ++count; }
    // Whole numbers cannot show less noise than their own steps.
    constexpr double kLeast = 0.3;
    sky.noise = std::max(kLeast, count ? std::sqrt(sum / count) : 0.0);
    for (int pass = 0; pass < 3; ++pass)
    {
        double mean = 0, squares = 0;
        count = 0;
        for (const double v : values)
            if (std::abs(v - sky.level) <= 2.5 * sky.noise) { mean += v; squares += v * v; ++count; }
        if (count < 8) break;
        mean /= count;
        // What was cut off at 2.5 times the scatter belongs to it: 6 percent.
        sky.noise = std::max(kLeast, 1.06 * std::sqrt(std::max(0.0, squares / count - mean * mean)));
        sky.level = mean;
    }
    return sky;
}
