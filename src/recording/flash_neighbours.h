#pragma once

#include "capture/event_clip.h"

#include <QtCore/QJsonObject>

// Feature-81. After the SER is closed, measure faint companions at one
// trigger. Unlike the independent, fixed-box spot check this follows lunar
// translation, fits a point and reserves the entire central seven frames
// (three on either side plus the trigger) from the noise estimate.
// Returns worksheet data, including an explicit reason if unavailable.
[[nodiscard]] QJsonObject flashNeighbours(const std::vector<FramePtr>& frames, const ClipTrigger& trigger);
