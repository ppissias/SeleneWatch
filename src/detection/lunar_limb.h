#pragma once

#include "detection/detection_result.h"

// Feature-64: a conservative check for a crossing candidate on a moving
// lunar limb. The fit uses the neighbouring arc outside the candidate box
// and the immediately preceding native frame. Both frames are read-only.
[[nodiscard]] bool followsLunarLimb(const Frame& previous, const Frame& current, const DetectionSummary& patch);
