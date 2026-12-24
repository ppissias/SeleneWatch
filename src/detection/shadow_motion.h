#pragma once

#include "detection/detection_result.h"

#include <optional>

// Feature-76. One detector's bounded, supplemental search for moving dark
// patches. Only the detector thread mutates it. Holds no images or reference.
// The caller supplies consecutive locked frames and discards a limited frame.
class ShadowMotion
{
public:
    static constexpr size_t kPixelLimit = 4096;
    static constexpr int kLimbLimit = 32;

    explicit ShadowMotion(MemoryBudget budget);
    void reset(bool releaseBuffers = false);
    void begin(double intervalSeconds);
    void collect(size_t pixel, double sigma);
    void consider(const DetectionSummary& patch, int referenceX, int referenceY);

    BudgetVector<size_t> pixels;
    BudgetVector<float> strengths;
    std::vector<DetectionSummary> confirmed; // with the speed of their path
    int limbChecks{};
    bool limited{};

private:
    // Native centre for the path, reference box for rejecting continuations.
    struct Patch
    {
        double x, y;
        int area, left, top, width, height;
        bool eligible;
    };
    std::vector<Patch> older_, previous_, current_;
    double interval_{}, previousInterval_{};
    // The speed of the path that ends here, in px per second, if there is one.
    [[nodiscard]] std::optional<double> pathSpeed(const Patch& end) const;
};
