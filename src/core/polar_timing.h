#pragma once

#include <chrono>

// Feature-78. The route and the guide thread allow the same time for a
// requested move, including the final standstill check.
inline constexpr std::chrono::minutes kPolarDepartureLimit{1};
inline constexpr std::chrono::minutes kPolarTurnLimit{3};
