#pragma once

#include "timelapse/timelapse_settings.h"

#include <QtCore/QRect>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <optional>
#include <vector>

// Reads the timelapse.txt of a finished session, for the tools that make a new
// session from it (raw_rebuild, combine_exposures).

// One "stack:" line.
struct LoggedStack
{
    QString line;
    QString fits;   // file name only; longExposure tells the folder
    QString rawSer; // empty or "failed": there is none
    int kept{0};
    QString period;
    bool longExposure{false};

    [[nodiscard]] QString path() const { return (longExposure ? "stacks_long/" : "stacks/") + fits; }
};

// The whole file: what was captured, the areas in the pixels of the frames, and the stacks in order.
struct SessionLog
{
    TimelapsePreset preset{TimelapsePreset::Moon};
    bool cropKnown{false};
    std::optional<QRect> crop, lunarAnchor, lockRegion;
    std::vector<LoggedStack> stacks;
    QStringList header; // every line that is not about one stack
};

// The value of name=value or name="value" in a line; empty when it is not there.
[[nodiscard]] QString logField(const QString& line, const QString& name);
// Nothing when there is no timelapse.txt.
[[nodiscard]] std::optional<SessionLog> readSessionLog(const QString& sessionDir);
