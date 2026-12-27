#pragma once
#include <openvr.h>
#include <chrono>

namespace rec {
// Measured against the 1920 x 1080 Frame mirror at this size and tilt.
// Keep both eyes enabled. ProtectedContent alone does not hide an overlay.
inline constexpr float indicatorWidth = .115f;
inline constexpr vr::HmdMatrix34_t indicatorPose{{
    {1,0,0,.10f}, {0,.879905f,-.475149f,.54f}, {0,.475149f,.879905f,-1}
}};

// Suppress brief tracking or visibility gaps. Hiding explicitly is immediate.
// The caller must only accept input while the current pose is valid.
class WristVisibility {
    using Clock = std::chrono::steady_clock;
    Clock::time_point until{};
public:
    bool update(bool enabled, bool seen, Clock::time_point now) {
        if(!enabled) { until={}; return false; }
        if(seen) until=now+std::chrono::milliseconds(120);
        return seen || now<until;
    }
};
}
