#pragma once

// Offline local lunar plate solver using public-domain NASA LRO (LROC WAC 8K
// albedo + LOLA 16 px/deg DEM) nearside reference maps, Meeus Ch. 47/53 lunar
// ephemeris (libration, sub-solar point, distance, and phase), orthographic
// shaded/albedo rendering, and OpenCV SIFT + 2D similarity RANSAC + NCC
// verification. Plain core code with no Qt Widgets or Qt Network dependencies.

#include "display/lunar_atlas.h"

#include <QtCore/QString>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// Selenographic ephemeris computed from UTC time and optional observing site.
struct LunarEphemeris
{
    double lon0Deg{0.0};         // Sub-Earth selenographic longitude, deg East
    double lat0Deg{0.0};         // Sub-Earth selenographic latitude, deg North
    double sunLonDeg{0.0};       // Sub-solar selenographic longitude, deg East
    double sunLatDeg{0.0};       // Sub-solar selenographic latitude, deg North
    double distanceKm{384400.0}; // Earth-Moon center distance in km
    double kmPerArcsec{1.864};   // Surface scale at distanceKm (km/arcsec)
    double phaseAngleDeg{0.0};   // Sun-Moon-Earth phase angle (0=Full, 180=New)
    double phaseFraction{1.0};   // Illuminated fraction (0..1)
    bool waxing{true};
    QString phaseName;
};

// Options guiding an offline local lunar plate solve.
struct LocalLunarSolveOptions
{
    std::chrono::system_clock::time_point utc{};
    bool timestampReliable{true}; // False when source carries no real UTC (e.g. legacy AVI)
    std::optional<double> arcsecPerPixel;
    std::optional<double> observerLatDeg;
    std::optional<double> observerLonDeg;
    bool allowHighResShaded{true};      // Enables 2220 px close-up shaded render (disable for fast earthshine-only solve)
    bool allowAlbedoFallback{true};     // Enables earthshine / full-disk / blind-date albedo solve
    bool allowBlindPhaseFallback{true}; // Sweeps solar phase angles when timestampReliable is false
    // Optional generation token checked between passes so superseded/cancelled solves stop early.
    const std::atomic<uint64_t>* activeGeneration{nullptr};
    uint64_t expectedGeneration{0};
};

// Computes sub-Earth libration (with optional topocentric parallax when site
// coordinates are provided), sub-solar point, distance, and lunar phase for UTC.
[[nodiscard]] LunarEphemeris computeLunarEphemeris(std::chrono::system_clock::time_point utc,
    std::optional<double> observerLatDeg = std::nullopt,
    std::optional<double> observerLonDeg = std::nullopt);

// Locates the bundled data/lunar_atlas directory beside the executable (and, when
// allowSourceFallback is true, in the build/source tree); returns empty if absent.
[[nodiscard]] QString defaultLunarMapDirectory(bool allowSourceFallback = true);

// Where the Moon stands in a picture: its centre and radius in pixels, turned
// counter-clockwise from north up, and mirrored left to right with parity -1.
struct MoonPlacement
{
    double centreX{0}, centreY{0};
    double radiusPx{0};
    double rotationDeg{0};
    int parity{1};
};

// The light that comes from each place of the Moon, for the simulated camera
// (Feature-118), row by row. Linear, not stretched for display.
struct MoonLight
{
    int width{0}, height{0};
    // Light of the Earth: how bright the ground is, 1 for the average of the near side.
    std::vector<float> ground;
    // Light of the Sun: 1 is the average of the full Moon. Real slopes, and the
    // shadows that mountains cast.
    std::vector<float> sunlit;
};

// Thread-safe offline lunar plate solver that loads the bundled NASA LROC/LOLA
// nearside maps once, caches the synthetic rendered Moon and its features across
// consecutive solves in the same session, and returns a standard LunarView.
class LocalLunarSolver
{
public:
    LocalLunarSolver();
    ~LocalLunarSolver();

    // Optional explicit map directory override used when loadMaps() is called
    // with an empty path (e.g. isolated scratch map copies in automated tests).
    void setDefaultMapDirectory(QString mapDir);

    // Loads lunar_albedo.jpg and lunar_dem.png from mapDir (defaults to
    // configured override or defaultLunarMapDirectory() when empty). Safe to call
    // repeatedly; no-op once already loaded from the same directory.
    bool loadMaps(const QString& mapDir = {}, QString* errorOut = nullptr);

    // True when the NASA reference maps are loaded and ready.
    [[nodiscard]] bool isReady() const;

    // Solves a stacked lunar image offline and returns a LunarView in native
    // camera frame pixel coordinates. Lazily loads maps on first call.
    [[nodiscard]] LunarView solve(const MoonSolveStack& stack, const LocalLunarSolveOptions& options = {});

    // Renders an orthographic synthetic Moon (shaded or albedo-only) into a base64 JPEG
    // at disk radius radiusPx inside a (width x height) frame, for package self-check and tests.
    [[nodiscard]] QByteArray renderSyntheticMoonJpeg(const LunarEphemeris& eph,
        double radiusPx, int width, int height, bool shaded = true,
        double rotationDeg = 0.0, int parity = 1);

    // The Moon's light at any scale, without the limits of the picture above. The
    // maps have a point every 1.3 km for the ground and every 1.9 km for the
    // relief. False when they could not be loaded. Takes a second for the shadows
    // of a new Sun direction, less afterwards.
    [[nodiscard]] bool moonLight(const LunarEphemeris& eph, const MoonPlacement& placement,
        int width, int height, MoonLight& out);

    // Thread-safe, non-blocking LOLA elevation query (km relative to 1737.4 km mean sphere).
    // Returns empty if the NASA maps are not loaded yet or the point is outside nearside bounds.
    [[nodiscard]] std::optional<double> sampleElevationKm(double lonDeg, double latDeg) const;

    // Thread-safe, non-blocking NASA LRO/LOLA close-up topography and shaded reference patch
    // centered on (lonDeg, latDeg) for the Lunar Atlas feature inspector.
    [[nodiscard]] LunarFeatureSurfaceData inspectRegion(double lonDeg, double latDeg,
        double diameterKm, const LunarView* view = nullptr, int patchSizePx = 156) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
