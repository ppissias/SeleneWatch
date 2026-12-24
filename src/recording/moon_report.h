#pragma once

#include "sky/moon_position.h"

#include <QtCore/QString>

#include <chrono>
#include <optional>

class QTextStream;

// What the reports say about the Moon during a watch or a time-lapse, calculated
// from the site and the time alone (Feature-99). The nightly report and the
// time-lapse report show the same table.
namespace MoonReport {

// The Moon at the start and at the end.
struct Period
{
    MoonMoment from;
    MoonMoment to;

    [[nodiscard]] double minutes() const;
    // Too short for a change that means anything: the report gives one moment.
    [[nodiscard]] bool isShort() const { return minutes() < kShortestMinutes; }
    // For at least part of the period.
    [[nodiscard]] bool aboveHorizon() const { return from.direction.altitude > 0 || to.direction.altitude > 0; }

    static constexpr double kShortestMinutes = 15;
};
[[nodiscard]] Period period(std::chrono::system_clock::time_point from, std::chrono::system_clock::time_point to,
    double latitudeDeg, double longitudeDeg, double heightM);

// The table, and one sentence on why the size changed. With a scale, the size is
// also given in pixels across the whole disk; scaleFrom says where it comes from.
void write(QTextStream& out, const Period& period, std::optional<double> arcsecPerPixel, const QString& scaleFrom);

// "−5.5", with a real minus sign and always a sign.
[[nodiscard]] QString signedNumber(double value, int decimals);

} // namespace MoonReport
