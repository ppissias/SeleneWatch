#pragma once

#include "capture/event_clip.h"

#include <QtCore/QJsonObject>

// Feature-81, updated by Feature-90. After the SER is closed, measure faint
// companions at one trigger. Unlike the independent, fixed-box spot check
// this follows lunar translation, fits a point at the fixed sensor position
// and reserves the entire central seven frames (three on either side plus the
// trigger) from the noise estimate. Returns worksheet data, including an
// explicit reason if unavailable. For the displayed tiles, the control and
// neighbouring frames are aligned to the trigger: sequence[].tile holds the
// aligned background-removed residual tiles, surface holds the aligned raw
// surface tiles, and surfaceLow/surfaceHigh are the shared display range of
// the six quiet frames; before/after and examples use the same aligned residual.
// The measured noise, amplitudes and support keep the fixed-sensor definition.
[[nodiscard]] QJsonObject flashNeighbours(const std::vector<FramePtr>& frames, const ClipTrigger& trigger);
