#pragma once

#include "sources/frame_source.h"

#include <algorithm>
#include <cmath>
#include <map>

// Feature-141. What the camera families share for a request that changes the
// exposure and nothing else. All of them count exposures in microseconds.

template <class Profile>
[[nodiscard]] bool takesExposure(const Profile& profile, double seconds)
{
    const double us = std::round(seconds * 1e6);
    return std::isfinite(us) && std::any_of(profile.controls.begin(), profile.controls.end(), [us](const auto& control) {
        if constexpr (requires { control.writable; })
            if (!control.writable) return false;
        using Kind = decltype(control.kind);
        return control.kind == Kind::Exposure && us >= static_cast<double>(control.minimum) && us <= static_cast<double>(control.maximum);
    });
}

template <class Control, class Value>
[[nodiscard]] std::map<Control, Value> exposureRequest(double seconds)
{
    return {{Control::Exposure, static_cast<Value>(std::round(seconds * 1e6))}};
}

// On the camera's worker, just before a request is applied.
template <class Control, class Value>
[[nodiscard]] bool requestAllowed(const std::map<Control, Value>& request, const FrameSourceListener& listener)
{
    if (request.size() == 1 && request.begin()->first == Control::Exposure)
        return listener.exposureEditable(static_cast<double>(request.begin()->second) / 1e6);
    return listener.cameraSettingsEditable();
}
