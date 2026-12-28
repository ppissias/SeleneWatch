#pragma once

#include "core/frame.h"
#include "core/observing_site.h"
#include "core/stream_info.h"

#include <QtCore/QDateTime>
#include <QtCore/QString>
#include <QtCore/QTextStream>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

// Text shared by the records the writers keep: a clip's event.txt, a
// recording's recording.txt, and the candidate log. Writer threads only.

[[nodiscard]] QDateTime utcDateTime(std::chrono::system_clock::time_point time);
// 20261116-214307-512, the name of a clip's or a recording's folder.
[[nodiscard]] QString utcStamp(std::chrono::system_clock::time_point time);
// ISO 8601 with milliseconds and Z.
[[nodiscard]] QString utcText(std::chrono::system_clock::time_point time);
[[nodiscard]] QString captureUtcText(std::chrono::system_clock::time_point time, bool known);
// An undated source counts from zero. Keep the offset separate from absolute UTC.
[[nodiscard]] QString sourceOffsetText(std::chrono::system_clock::time_point time);
[[nodiscard]] QString orUnknown(const std::string& text);

// The stream and, when given, the frame layout: source, camera, settings,
// what the frame time and index mean, and the sample layout.
void writeStreamLines(QTextStream& out, const StreamInfo& stream, const Frame* layout);

// Feature-14: who observed, from where, and with what. Fields not entered
// are written as "not entered".
void writeSiteLines(QTextStream& out, const ObservingSite& site);
// The same on one line, as quoted fields for the candidate log.
[[nodiscard]] QString siteFields(const ObservingSite& site);

// The free bytes on the drive that holds a folder, or of its nearest
// existing parent before the folder is made. None when unknown.
[[nodiscard]] std::optional<uint64_t> freeBytesAt(const QString& folder);

// Feature-79: what is wrong with the clock, from a clock check's record (a
// clip's clock_check line, or the session start's clock_check field, whose
// inner quotes are single), in plain words with the way to fix it; empty
// when nothing is: the Windows time service not running, no time-server
// comparison, one that failed, or a PC clock more than kClockWarningMs from
// the server. Advice only: it never blocks a watch.
inline constexpr double kClockWarningMs = 100;
[[nodiscard]] std::string clockWarning(const std::string& record);
// Concise one-line summary built only from structured clock-check fields
// (time of check, server minus PC offset, round trip, and NTP/service state).
// Never parses localized w32tm output and never includes NTP server addresses.
[[nodiscard]] std::string clockCheckSummary(const std::string& record);
