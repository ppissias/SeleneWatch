#pragma once

#include <algorithm>
#include <cmath>
#include <string>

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
    // What differs from pixel to pixel and from column to column, in electrons.
    double pixelPatternE{0}, columnPatternE{0};
    double bytesPerSecond{0}; // At full USB bandwidth.

    [[nodiscard]] double maxAdc() const { return std::ldexp(1.0, adcBits) - 1; }
    [[nodiscard]] double electronsPerAdc(double gain) const
    {
        return fullWellE / maxAdc() / std::pow(10.0, gain * gainDbPerUnit / 20.0);
    }
    [[nodiscard]] double readNoise(double gain) const { return std::hypot(readNoiseE, readNoiseAdc * electronsPerAdc(gain)); }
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
