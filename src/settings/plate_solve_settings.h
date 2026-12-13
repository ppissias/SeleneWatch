#pragma once

#include <QtCore/QString>

// Shared local solver preferences. Manual sky positions and field overrides
// belong to a single test and are deliberately absent.
struct PlateSolveSettings
{
    QString astap, watney;
    bool useWatney = false;
    bool fallback = false;
    bool fullResolutionForNarrow = true;
    bool automaticExposure = false;
    double longestSeconds = 5;
    int timeoutSeconds = 90;
    bool operator==(const PlateSolveSettings&) const = default;
};

[[nodiscard]] PlateSolveSettings savedPlateSolveSettings();
[[nodiscard]] bool savePlateSolveSettings(const PlateSolveSettings& settings);
