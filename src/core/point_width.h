#pragma once

#include <string>

// Feature-79: how wide a point of light is on the sensor tonight, so that a
// spot sharper than that can be told apart from a flash. It comes from the
// seeing the observer typed, or from a measurement on the Moon's limb or on
// a star. Zero pixels means not known, and the sharpness test is skipped.
struct PointWidth
{
    double fwhmPixels{0};
    // "typed", "limb", "earthlit limb" or "star".
    std::string source;
    // What it was taken from, as recorded: for example "2.5 arcsec at 1.10
    // arcsec per pixel", or the measurement's time and spread.
    std::string detail;

    [[nodiscard]] bool known() const { return fwhmPixels > 0; }
    bool operator==(const PointWidth&) const = default;
};
