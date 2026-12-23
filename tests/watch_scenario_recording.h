#pragma once

#include "tests/watch_scenario_sky.h"

#include <QtCore/QString>

// Feature-97: a clip from a real Moon watch as the sky of one station. The clip
// lasts only some seconds, so its quiet frames before the first trigger are
// played forwards and backwards. What the telescope really saw in it, such as a
// satellite, comes once, at a chosen time. Flashes are drawn into the copy; the
// clip itself is only read.
struct RealClip
{
    QString file;
    int trigger{0};     // The first frame of what was really seen.
    int quietFrom{0};   // The frames after it that can be repeated until the end.
    int quietTo{0};
};

// Writes the recording that this station plays, and the list of its frames in
// the form of ScenarioCamera. The times of the flashes count from its first
// frame. The flash that is marked as real tells when the trigger comes.
// Returns why it was not possible, or nothing. Any thread.
[[nodiscard]] QString makeRecording(const RealClip& clip, const ScenarioTelescope& telescope,
    const QList<ScenarioFlash>& flashes, double seconds, const QString& recording, const QString& frameList);
