#pragma once

#include "recording/clip_groups.h"
#include <QtCore/QDir>
#include <QtCore/QMap>

namespace EventMetadata {
// Shared read-only view of a saved clip for nightly reports and the meteor filter.
// Only video analysis requests the source frame numbers in SER order.
struct Clip
{
    QString name, path;
    QMap<QString, QString> info;
    std::vector<uint64_t> frameIndices;
    QStringList triggers;
    QStringList spotLabels; // One per trigger, after fitting the whole event.
    // Feature-92: one per trigger, when the report moved it onto a line of
    // triggers across the watch: that line's facts.
    QStringList spotNotes;
    // Feature-75: the detector's patch lines, when the clip has them.
    QStringList patches;
    // Feature-145: the lines of the lights traced in the clip's frames.
    QStringList traces;
    // Feature-86: the frame ledger's count and first time, even when the
    // individual frame indices are not read, for the report's evidence summary.
    uint64_t frameCount{0};
    QString firstFrameTime;
    // The time on the frame ledger's last line.
    QString lastFrameTime;
};

QString field(const QString& line, const QString& key);
Clip inspect(const QDir& root, const QString& path, const QString& metadata, bool readLedger = false);
std::optional<double> arcsecPerPixelOf(const Clip& clip);
std::optional<std::vector<PatchPoint>> patchesOf(const Clip& clip, const ClipSpan& span);
std::vector<StreakTrace> tracesOf(const Clip& clip, const ClipSpan& span);
ClipSpan spanOf(const Clip& clip);
} // namespace EventMetadata
