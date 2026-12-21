#pragma once

#include "core/observing_site.h"
#include "sky/sky_schedule.h"

#include <QtCore/QString>
#include <array>
#include <map>
#include <vector>

// Clockwise interval of blocked azimuths in degrees, inclusive. End may
// be less than start for a sector crossing true north.
struct BlockedSector
{
    double start, end;
};

// Limits for the centre of one field in degrees. A closed gap has no view.
struct SkyOpening
{
    double lower, upper;
    bool blocked;
    [[nodiscard]] QString obstruction(double altitude) const;
};

// Independent cyclic profiles for the railing and roof. The margin is in
// each chart coordinate, not angular distance on the sphere or slew safety.
struct Horizon
{
    using Profile = std::map<double, double>;
    Profile lower, upper;
    std::vector<BlockedSector> sectors;
    double margin = 2;
    // Visible clockwise interval, in whole degrees. The default opens
    // the full circle. Reversing the ends keeps the view across north.
    int fromAz = 0, toAz = 360;
    bool visibilityOnly = false; // Existing maps constrain travel until explicitly confirmed.

    [[nodiscard]] SkyOpening opening(double azimuth, double padding) const { return opening(azimuth, padding, padding); }
    [[nodiscard]] SkyOpening opening(double azimuth, double azPadding, double altPadding) const;
    [[nodiscard]] static QString pairs(const Profile& profile);
    [[nodiscard]] QString sectorPairs() const;
};

[[nodiscard]] bool validHorizonSite(const ObservingSite& site);
// One pair per line, with optional # comments.
// An invalid draft has no usable horizon.
[[nodiscard]] std::optional<Horizon> parseHorizon(QString lower, QString upper, QString sectors,
    double margin, QString& error);
// The same two-column file can describe either edge. Require two rows.
[[nodiscard]] std::optional<Horizon::Profile> importHorizonEdge(QString text, QString& error);
[[nodiscard]] std::optional<Horizon> loadHorizon(const ObservingSite& site, QString& error);
[[nodiscard]] bool saveHorizon(const ObservingSite& site, const Horizon& horizon);

// A trial field centre assuming perfect polar alignment and sidereal
// tracking. Positive turn increases hour angle (west). No mount access.
[[nodiscard]] SkyDirection trialField(SkyDirection first, double latitudeDeg,
    double turnDeg, std::chrono::seconds elapsed);

// Sight lines only, at each solve and the end of the adjustment.
// The spacing is between local field centres in degrees, including drift.
struct VisibilityTrial
{
    SkyDirection sun, moon;
    std::vector<SkyDirection> fields;
    std::vector<std::chrono::minutes> times;
    double spacing;
    bool daylight;
};

[[nodiscard]] VisibilityTrial visibilityTrial(double latitude, double longitude,
    std::chrono::system_clock::time_point start, SkyDirection first, double step,
    std::chrono::minutes interval, std::chrono::minutes adjustment, bool extraChecks = false);
