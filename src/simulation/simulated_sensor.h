#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Feature-118: what the simulated camera needs to know of a sensor, from its
// data sheet or from measurements.
struct SimulatedSensor
{
    std::string name;
    int width{0}, height{0};
    double pixelUm{0};
    int adcBits{12};
    // Electrons that fill the scale at gain 0. The sensor holds no more.
    double fullWellE{0};
    double gainDbPerUnit{0.1};
    int maxGain{100}, startGain{0};
    int maxOffset{20}, startOffset{8};
    double blackAdcPerOffset{16};
    // Read noise: electrons that stay at any gain, and steps of the converter
    // that count at low gain.
    double readNoiseE{0}, readNoiseAdc{0};
    // Or the maker's own curve, gain and electrons. Two points at one gain are a step.
    struct ReadNoise { double gain{0}, electrons{0}; };
    std::vector<ReadNoise> readNoiseCurve;
    // What differs from pixel to pixel and from column to column, in electrons.
    double pixelPatternE{0}, columnPatternE{0};
    double bytesPerSecond{0}; // At full USB bandwidth.
    double rowsPerSecond{0};  // As fast as the sensor itself is read. 0: faster than USB.

    [[nodiscard]] double maxAdc() const { return std::ldexp(1.0, adcBits) - 1; }
    [[nodiscard]] double electronsPerAdc(double gain) const
    {
        return fullWellE / maxAdc() / std::pow(10.0, gain * gainDbPerUnit / 20.0);
    }
    [[nodiscard]] double readNoise(double gain) const
    {
        if (readNoiseCurve.empty()) return std::hypot(readNoiseE, readNoiseAdc * electronsPerAdc(gain));
        for (size_t i = readNoiseCurve.size(); i-- > 0;)
        {
            if (readNoiseCurve[i].gain > gain) continue;
            if (i + 1 == readNoiseCurve.size()) break;
            const ReadNoise &a = readNoiseCurve[i], &b = readNoiseCurve[i + 1];
            return a.electrons + (b.electrons - a.electrons) * (gain - a.gain) / (b.gain - a.gain);
        }
        return readNoiseCurve.back().electrons;
    }
};

// The ZWO ASI120MM Mini. Gain, black level, noise and patterns were measured on
// recordings of 13 and 16 December 2026 at gain 81; between gain 0 and 81 its data
// sheet and time-lapses at gain 0 and 9 agree with this scale within 30 %.
[[nodiscard]] inline SimulatedSensor simulatedAsi120()
{
    return {.name = "Simulated ASI120MM", .width = 1280, .height = 960, .pixelUm = 3.75, .adcBits = 12, .fullWellE = 13100,
        .gainDbPerUnit = 0.364, .maxGain = 100, .startGain = 50, .maxOffset = 20, .startOffset = 8, .blackAdcPerOffset = 14.4,
        .readNoiseE = 3.6, .readNoiseAdc = 1.65, .pixelPatternE = 1.6, .columnPatternE = 0.4, .bytesPerSecond = 43.2e6};
}

// The ZWO ASI178MM, from its data sheet only: small pixels and many of them.
[[nodiscard]] inline SimulatedSensor simulatedAsi178()
{
    return {.name = "Simulated ASI178MM", .width = 3096, .height = 2080, .pixelUm = 2.4, .adcBits = 14, .fullWellE = 15000,
        .gainDbPerUnit = 0.1, .maxGain = 510, .startGain = 200, .maxOffset = 600, .startOffset = 30, .blackAdcPerOffset = 4,
        .readNoiseE = 1.4, .readNoiseAdc = 1.8, .pixelPatternE = 0.6, .columnPatternE = 0.2, .bytesPerSecond = 200e6};
}

// Three more from the maker's manuals: size, full well, the curve of the read noise and
// the frame rates, which follow the number of rows. The black level and the patterns are
// not in them and are assumed. All of them get the light that the ASI120MM was measured
// with, although they turn more of it into electrons.
[[nodiscard]] inline SimulatedSensor simulatedAsi174()
{
    return {.name = "Simulated ASI174MM", .width = 1936, .height = 1216, .pixelUm = 5.86, .adcBits = 12, .fullWellE = 32400,
        .maxGain = 400, .startGain = 200, .maxOffset = 100, .startOffset = 30, .blackAdcPerOffset = 2,
        .readNoiseCurve = {{0, 5.95}, {100, 4.47}, {200, 3.83}, {300, 3.6}, {400, 3.63}},
        .pixelPatternE = 1.5, .columnPatternE = 0.5, .bytesPerSecond = 380e6, .rowsPerSecond = 1216 * 128.0};
}

[[nodiscard]] inline SimulatedSensor simulatedAsi533()
{
    return {.name = "Simulated ASI533MM", .width = 3008, .height = 3008, .pixelUm = 3.76, .adcBits = 14, .fullWellE = 50000,
        .maxGain = 460, .startGain = 200, .maxOffset = 100, .startOffset = 70, .blackAdcPerOffset = 2.5,
        .readNoiseCurve = {{0, 3.87}, {50, 3.56}, {100, 3.27}, {100, 1.5}, {150, 1.43}, {200, 1.31}, {250, 1.25}, {300, 1.18},
            {350, 1.14}, {400, 1.1}, {450, 1.14}, {460, 1.02}},
        .pixelPatternE = 0.5, .columnPatternE = 0.1, .bytesPerSecond = 380e6, .rowsPerSecond = 3008 * 20.0};
}

// The newer model of 2025 is said to be read four times as fast in RAW8. Its curves are not known here.
[[nodiscard]] inline SimulatedSensor simulatedAsi2600()
{
    return {.name = "Simulated ASI2600MM", .width = 6248, .height = 4176, .pixelUm = 3.76, .adcBits = 16, .fullWellE = 50000,
        .maxGain = 450, .startGain = 200, .maxOffset = 100, .startOffset = 50, .blackAdcPerOffset = 10,
        .readNoiseCurve = {{0, 3.38}, {50, 3.3}, {100, 3.22}, {100, 1.45}, {150, 1.39}, {200, 1.38}, {250, 1.31}, {300, 1.28},
            {350, 1.13}, {400, 1.1}, {450, 1.16}},
        .pixelPatternE = 0.5, .columnPatternE = 0.1, .bytesPerSecond = 380e6, .rowsPerSecond = 4176 * 3.51};
}

[[nodiscard]] inline std::vector<SimulatedSensor> simulatedSensors()
{
    return {simulatedAsi120(), simulatedAsi178(), simulatedAsi174(), simulatedAsi533(), simulatedAsi2600()};
}
