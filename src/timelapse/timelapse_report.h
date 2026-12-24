#pragma once

#include "timelapse/processing_record.h"
#include "timelapse/timelapse_settings.h"

#include <QtCore/QString>
#include <QtCore/QStringList>

#include <atomic>
#include <functional>
#include <optional>

// What one run of Process time-lapse did, for its report.
struct TimelapseReportRequest
{
    QString sourceDir; // the session or the processed folder the stacks came from
    QString outputDir; // the new folder, which gets the report
    SharpeningSettings sharpening;
    VideoToneSettings tone;
    std::optional<ProcessingRecord> record;
    QStringList keptFiles; // empty: all
    int dropped{0};
    ShakeMeasurement shake;
};

// Writes report.html for a time-lapse of the Moon (Feature-99): the session, the
// Moon's distance and size during it, calculated from the site and the time and
// measured in the original stacks, and the first and the last picture to compare.
// The page needs no network and no other file except the videos it links to.
// Returns its path; nothing for another target (error stays empty) or when it
// failed. The stacks are only read.
[[nodiscard]] QString writeTimelapseReport(const TimelapseReportRequest& request, QString& error,
    const std::function<void(int done, int total)>& progress = {}, const std::atomic<bool>* cancel = nullptr);
