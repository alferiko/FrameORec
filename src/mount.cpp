#include "wrist.hpp"
#include <cmath>

namespace foc {
namespace {
constexpr float radians = .01745329252f;
}

HandFrame hand_frame(const Options& options) {
    const float s = options.right ? -1.f : 1.f;
    Axis x{0, 0, -s}, up{0, -1, 0}, back{-s, 0, 0};
    Axis wrist{0, -.025f, .095f};
    const bool frame = options.profile == Profile::frame;
    if (frame) {
        // Frame controller, WithController / Model, wrist bone #1. The
        // skeleton is controller-relative here, not a live hand tracker.
        // Sampled once on the headset, avoiding a continuous input action.
        wrist = {-.0427f*s, .0374f, .163f};
        x = {.07408994f, -.71328401f*s, -.69694806f*s};
        up = {-.21187087f*s, -.69417288f, .68792059f};
        back = {-.97448520f*s, .09669500f, -.20255533f};
    }
    const float across = options.thumb_mm.value_or(frame ? 40.f : 0.f);
    for (int i = 0; i < 3; ++i)
        wrist[i] += .001f*(-up[i]*across);
    return {wrist, x, up, back};
}

vr::HmdMatrix34_t mount(const Options& options) {
    const auto [wrist, x, up, back] = hand_frame(options);
    const float s = options.right ? -1.f : 1.f;
    const bool frame = options.profile == Profile::frame;
    const float roll = options.roll.value_or(0.f)*radians;
    const float c = std::cos(roll), r = std::sin(roll);
    const float cs = std::cos(options.spin*radians), ss = std::sin(options.spin*radians);
    const float cp = std::cos(options.pitch*radians), sp = std::sin(options.pitch*radians);
    // Preserve the wrist pivot used by existing calibration files.
    const float along = options.forearm_mm.value_or(frame ? 60.f : 0.f);
    const float radius = 33.9f + options.lift_mm + (frame ? 0.f : 5.f);
    vr::HmdMatrix34_t pose{};
    for (int i = 0; i < 3; ++i) {
        const float y = up[i]*c + back[i]*r;
        const float normal = back[i]*c - up[i]*r;
        const float center = wrist[i] + .001f*(-x[i]*s*along
            + normal*radius + (frame ? 0.f : x[i]*8.6f));
        const float tilted = x[i]*cp - normal*sp;
        const float front = normal*cp + x[i]*sp;
        const float right = tilted*cs + y*ss;
        const float top = y*cs - tilted*ss;
        pose.m[i][0] = right;
        pose.m[i][1] = top;
        pose.m[i][2] = front;
        pose.m[i][3] = center;
    }
    return pose;
}

bool in_view(const vr::HmdMatrix34_t& panel, const vr::HmdMatrix34_t& controller,
             const vr::HmdMatrix34_t& head, bool visible) {
    float distance2 = 0, facing = 0, forward = 0;
    for (int i = 0; i < 3; ++i) {
        float delta = controller.m[i][3] - head.m[i][3];
        float normal = 0;
        for (int j = 0; j < 3; ++j) {
            delta += controller.m[i][j] * panel.m[j][3];
            normal += controller.m[i][j] * panel.m[j][2];
        }
        distance2 += delta * delta;
        facing -= normal * delta;
        forward -= head.m[i][2] * delta;
    }
    // Hysteresis prevents flicker and repeated sensor wakeups at the edge.
    const auto distance = std::sqrt(distance2);
    return distance > .06f && distance < (visible ? 1.25f : 1.10f)
        && forward > (visible ? .40f : .52f) * distance
        && facing > (visible ? .18f : .30f) * distance;
}
}
