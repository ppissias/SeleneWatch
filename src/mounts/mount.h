#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

// A guide pulse direction, as ASCOM numbers them.
enum class GuideDirection
{
    North = 0,
    South = 1,
    East = 2,
    West = 3
};

[[nodiscard]] constexpr const char* guideDirectionName(GuideDirection direction)
{
    switch (direction)
    {
    case GuideDirection::North:
        return "north";
    case GuideDirection::South:
        return "south";
    case GuideDirection::East:
        return "east";
    case GuideDirection::West:
        return "west";
    }
    return "unknown";
}

enum class PierSide
{
    Unknown,
    East,
    West,
    NotApplicable // ASCOM algPolar, no German pier side
};

[[nodiscard]] constexpr const char* pierSideName(PierSide side)
{
    return side == PierSide::East ? "east" : side == PierSide::West ? "west" :
        side == PierSide::NotApplicable ? "n/a" : "unknown";
}

// What the mount reports. A value the driver does not provide stays empty.
struct MountState
{
    bool connected{false};
    bool tracking{false};
    bool slewing{false};
    bool parked{false};
    bool canPulseGuide{false};
    bool pulseGuiding{false};
    // Feature-32: tracking can be stopped at the end of a session.
    bool canSetTracking{false};
    PierSide pierSide{PierSide::Unknown};
    // True for an alt-azimuth mount, which this step refuses to guide.
    bool altAzimuth{false};
    // Degrees per second, as the driver reports them.
    std::optional<double> guideRateRa, guideRateDec;
    bool nonGermanEquatorial = false;
};

// One read-only setup snapshot. Angles in degrees, east longitude positive.
// UTC is the driver's clock. Missing or unsupported reads give no snapshot.
struct MountPointing
{
    double azimuth, altitude, latitude, longitude;
    std::chrono::system_clock::time_point utc;
    bool sidereal, canSlewAsync;
    double raDeg, decDeg;
    int equatorialSystem;
    PierSide pier;
    bool slewing;
    // ASCOM setup only. Local sidereal angle minus RA, in degrees.
    std::optional<double> hourAngleDeg{};
    // Set by the guide thread, for a mount that can be aligned. A replacement
    // connection invalidates a plan even if it reports exactly the same coordinates.
    std::uint64_t setupConnection = 0;
    // Feature-129. Only in a reading for a slew: the side of the pier on which the driver
    // expects to arrive. Unknown when it does not say.
    std::optional<PierSide> destination{};
    // Feature-143. In such a reading too: the driver can be told where the telescope looks.
    bool canSync = false;
};

// Borrowed on the guide thread during supervised slews only: polar setup and Go to…. Coordinates are
// degrees in the driver's own equatorial system. Abort needs confirmation.
class SetupMotion
{
public:
    virtual ~SetupMotion() = default;
    [[nodiscard]] virtual PierSide destinationSide(double raDeg, double decDeg) = 0;
    virtual void slewAsync(double raDeg, double decDeg) = 0;
    virtual void abortSlew() = 0;
    // Feature-143: tells the mount that it looks at this place now. Nothing moves.
    [[nodiscard]] virtual bool canSync() { return false; }
    virtual void sync(double, double) { throw std::runtime_error("This mount has no Sync."); }
};

// A mount that can be connected, asked for its state, and sent guide pulses.
// The session can also stop tracking at an automatic end (Feature-32).
//
// Two implementations: SimulatedMount for tests and the synthetic source,
// and AscomMount for real drivers. All calls are made on the guide thread.
// Errors from the mount are thrown as std::runtime_error with the reason.
class Mount
{
public:
    virtual ~Mount() = default;

    // What the observer chose, for the window and the log.
    [[nodiscard]] virtual std::string name() const = 0;
    // Only a program: nothing real can move. Known from the driver itself, never from what a window shows.
    [[nodiscard]] virtual bool simulator() const { return false; }
    virtual void connect() = 0;
    virtual void disconnect() = 0;
    [[nodiscard]] virtual MountState state() = 0;
    [[nodiscard]] virtual std::optional<MountPointing> pointing() { return {}; }
    // Empty for a mount that cannot take supervised slews.
    [[nodiscard]] virtual SetupMotion* liveMotion() { return nullptr; }
    // May return before the pulse ends; state().pulseGuiding tells when it has.
    virtual void pulseGuide(GuideDirection direction, int milliseconds) = 0;
    // Only when state().canSetTracking.
    virtual void stopTracking() = 0;
};
