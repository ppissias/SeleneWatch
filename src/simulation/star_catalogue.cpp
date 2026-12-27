#include "simulation/star_catalogue.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <fstream>
#include <numbers>
#include <stdexcept>

namespace {

constexpr double kDegrees = std::numbers::pi / 180.0;
// Text, and in its last byte how long one record is.
constexpr size_t kHeader = 110, kRecord = 5;
// The cells of each ring, from the south pole to the equator; the north is the same.
constexpr std::array<int, 18> kCells{1, 3, 9, 15, 21, 27, 33, 38, 43, 48, 52, 56, 60, 63, 65, 67, 68, 69};
constexpr int kRings = 2 * static_cast<int>(kCells.size());

int cellsOf(int ring) { return kCells[ring < kRings / 2 ? ring : kRings - 1 - ring]; }

// Where a ring begins. The two caps at the poles are half as high as the others.
double southOf(int ring)
{
    if (ring == 0) return -90;
    if (ring == kRings) return 90;
    return -90 + (ring - 0.5) * 180.0 / (kRings - 1);
}

std::vector<uint8_t> readAll(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    std::vector<uint8_t> bytes(file ? static_cast<size_t>(file.tellg()) : 0);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file || bytes.size() < kHeader || bytes[kHeader - 1] != kRecord)
        throw std::runtime_error("The star database file " + path.filename().string() + " is missing or has another format.");
    return bytes;
}

// A record is a star, or it gives the brightness and the upper part of the declination
// for the stars after it.
void addStars(const std::vector<uint8_t>& bytes, std::vector<CatalogueStar>& stars)
{
    int high = 0;
    double magnitude = 0;
    stars.reserve(stars.size() + bytes.size() / kRecord);
    for (size_t i = kHeader; i + kRecord <= bytes.size(); i += kRecord)
    {
        const uint8_t* record = &bytes[i];
        const int along = record[0] | record[1] << 8 | record[2] << 16;
        if (along == 0xFFFFFF)
        {
            high = record[3] - 128;
            magnitude = (record[4] - 16) / 10.0;
            continue;
        }
        const double ra = along * 2 * std::numbers::pi / 0xFFFFFF;
        const double dec = (high * 65536 + (record[4] << 8) + record[3]) * 90.0 * kDegrees / (128 * 65536 - 1);
        stars.push_back({{std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec)}, magnitude});
    }
}

} // namespace

StarCatalogue::StarCatalogue(const std::filesystem::path& folder)
    : folder_(folder)
{
    // D50 is the one that this was tried with. The others have the same layout.
    for (const char* name : {"d50", "d80", "d20", "d05"})
        if (std::error_code none; std::filesystem::is_regular_file(folder / (std::string(name) + "_0101.1476"), none))
        {
            name_ = name;
            return;
        }
    throw std::runtime_error("The simulated camera has no stars: the star database of ASTAP (for example D50) was not found beside ASTAP. "
        "Install both, and choose ASTAP under Settings, Configure plate solving.");
}

std::vector<CatalogueStar> StarCatalogue::around(const SkyVector& centre, double radiusDeg) const
{
    const double dec = std::asin(std::clamp(centre[2], -1.0, 1.0)) / kDegrees;
    const double ra = std::atan2(centre[1], centre[0]) / kDegrees;
    // How far the circle reaches in right ascension: all around when it holds a pole.
    const double reach = std::abs(dec) + radiusDeg >= 90 ? 180
        : std::asin(std::sin(radiusDeg * kDegrees) / std::cos(dec * kDegrees)) / kDegrees;
    std::vector<CatalogueStar> stars;
    for (int ring = 0; ring < kRings; ++ring)
    {
        if (southOf(ring + 1) < dec - radiusDeg || southOf(ring) > dec + radiusDeg) continue;
        const double width = 360.0 / cellsOf(ring);
        for (int cell = 0; cell < cellsOf(ring); ++cell)
            if (std::abs(std::remainder((cell + 0.5) * width - ra, 360.0)) <= reach + width / 2)
                addStars(readAll(folder_ / std::format("{}_{:02}{:02}.1476", name_, ring + 1, cell + 1)), stars);
    }
    return stars;
}
