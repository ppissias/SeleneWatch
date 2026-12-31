#pragma once

#include <optional>
#include <string>
#include <vector>

// Feature-144: one star that the observer chose, with what a catalogue says about it.
// Right ascension and declination are those of J2000 (ICRS), in degrees.
struct KnownStar
{
    // Another star close to it.
    struct Neighbour
    {
        double arcsec{0}, magnitude{0};
        bool operator==(const Neighbour&) const = default;
    };
    std::string name;      // As the observer wrote it.
    std::string catalogue; // Its name in Gaia DR3 or SIMBAD. Empty when only coordinates are known.
    std::string source;    // Who answered.
    double raDeg{0}, decDeg{0};
    double year{2000};     // For which this place holds. Stars move.
    double motionRa{0}, motionDec{0}; // On the sky, in thousandths of an arcsecond a year.
    std::optional<double> magnitude;
    // Within 20 arcseconds. Empty when nobody could be asked.
    std::optional<std::vector<Neighbour>> neighbours;
    bool operator==(const KnownStar&) const = default;
};
