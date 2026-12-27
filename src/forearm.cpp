#include "forearm.hpp"
#include <algorithm>
#include <cmath>

namespace foc {
namespace {
Axis operator+(Axis a, Axis b) { return {a[0]+b[0], a[1]+b[1], a[2]+b[2]}; }
Axis operator-(Axis a, Axis b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
Axis operator*(Axis a, float k) { return {a[0]*k, a[1]*k, a[2]*k}; }
float dot(Axis a, Axis b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
Axis cross(Axis a, Axis b) {
    return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}
float length(Axis a) { return std::sqrt(dot(a,a)); }
Axis unit(Axis a) { return a*(1.f/length(a)); }
Axis column(const vr::HmdMatrix34_t& pose, int j) {
    return {pose.m[0][j], pose.m[1][j], pose.m[2][j]};
}
Axis point(const vr::HmdMatrix34_t& pose, Axis p) {
    return column(pose,3) + column(pose,0)*p[0] + column(pose,1)*p[1] + column(pose,2)*p[2];
}
constexpr Axis down{0,-1,0};
}

bool Bend::differs(const Bend& previous) const {
    const auto delta = rotation - previous.rotation;
    // Skip sub-0.2 degree jitter, but always restore the exact rigid pose.
    return pivot != previous.pivot || dot(delta,delta) > .0035f*.0035f ||
        (rotation == Axis{} && previous.rotation != Axis{});
}

vr::HmdMatrix34_t Bend::apply(vr::HmdMatrix34_t pose) const {
    const float angle = length(rotation);
    if (angle < 1e-6f) return pose;
    const Axis axis = rotation*(1.f/angle);
    const float c = std::cos(angle), s = std::sin(angle);
    for (int j = 0; j < 4; ++j) {
        const auto origin = j == 3 ? pivot : Axis{};
        const auto v = column(pose,j) - origin;
        const auto rotated = v*c + cross(axis,v)*s + axis*((1-c)*dot(axis,v)) + origin;
        for (int i = 0; i < 3; ++i) pose.m[i][j] = rotated[i];
    }
    return pose;
}

std::optional<ArmSolution> solve_arm(Axis shoulder, Axis wrist, Axis right, bool right_hand,
                                     float length_m) {
    const auto delta = wrist - shoulder;
    const float d = length(delta);
    const float upper = length_m*(31.f/57.f), lower = length_m-upper;
    if (!(d > upper-lower && d < 3.f && lower > 0)) return {};
    const auto ray = delta*(1.f/d);
    // The wrist is the tracked end effector. Beyond reach, straighten both
    // links rather than pulling the panel away from the controller.
    if (d >= length_m) return ArmSolution{wrist-ray*lower, ray};
    const float along = (upper*upper - lower*lower + d*d)/(2*d);
    const float radius = std::sqrt(std::max(0.f, upper*upper-along*along));
    // Transport the elbow pole (down and out) from forward to the shoulder-
    // wrist ray. This also bends the elbow backwards when the arm hangs down.
    const auto forward = cross(right, down);
    const auto pole = down + right*(right_hand ? .65f : -.65f);
    const float denom = 1.f + dot(forward, ray);
    const auto bend = denom > .001f ? pole - (forward+ray)*(dot(pole,ray)/denom)
                                    : pole - ray*dot(pole,ray);
    if (!(length(bend) > .001f)) return {};
    const auto elbow = shoulder + ray*along + unit(bend)*radius;
    return ArmSolution{elbow, unit(wrist-elbow)};
}

Bend ForearmIK::update(const Options& options, const vr::HmdMatrix34_t& hand,
                       const vr::HmdMatrix34_t& head, Clock::time_point now, bool snap) {
    const auto frame = hand_frame(options);
    const auto wrist = point(hand, frame.wrist);
    const float dt = std::chrono::duration<float>(now-last).count();
    const float moved = length(wrist-previous_wrist);
    const bool fresh = !tracking || dt > .3f || dt < 0 || moved > .35f;
    Axis heading{head.m[2][2], 0, -head.m[0][2]};
    if (length(heading) < .15f) {
        if (!fresh) heading = right;
        else heading = {head.m[0][0], 0, head.m[2][0]};
    }
    if (!(length(heading) > .01f)) { reset(); return {}; }
    // Avoid steering the elbow with every glance. Update the torso estimate
    // as the wrist moves, holding it steady for a stationary arm.
    const bool moving = moved > .0015f;
    const float follow = fresh ? 1.f : moving ? 1.f-std::exp(-std::min(dt/.16f, moved/.055f)) : 0.f;
    const auto blended = right*(1-follow) + unit(heading)*follow;
    right = length(blended) > .05f ? unit(blended) : unit(heading);
    const float side = options.right ? 1.f : -1.f;
    const auto target = column(head,3) + down*.20f + right*(side*.18f) - cross(right,down)*.07f;
    shoulder = shoulder*(1-follow) + target*follow;
    const auto arm = solve_arm(shoulder, wrist, right, options.right, options.arm_cm*.01f);
    if (!arm) { reset(); return {}; }
    if (fresh || moving) previous_wrist = wrist;
    tracking = true;
    last = now;
    const Axis local{dot(column(hand,0),arm->direction), dot(column(hand,1),arm->direction),
                     dot(column(hand,2),arm->direction)};
    const auto longitudinal = frame.x*(-side);
    sample.reset();
    if (dot(longitudinal,local) > .26f)
        sample = Neutral{dot(frame.up,local), dot(frame.back,local)};
    if (!options.use_ik() || options.compensation == 0) { filtered = {}; return {}; }
    const auto u = options.neutral[0], v = options.neutral[1];
    const auto straight_axis = longitudinal*std::sqrt(std::max(0.f, 1-u*u-v*v)) + frame.up*u + frame.back*v;
    // The shortest swing cancels flexion and sideways deviation. No rotation
    // about the forearm is inferred from the elbow or the headset.
    const auto axis = cross(straight_axis, local);
    const float sine = length(axis);
    const float cosine = dot(straight_axis, local);
    Axis desired{};
    if (sine > 1e-6f && cosine > -.5f) {
        const float angle = std::min(std::atan2(sine,cosine), 1.22173f); // 70 degrees
        const float confidence = std::min(1.f, (cosine+.5f)*2);
        desired = axis*(angle*confidence*options.compensation*.01f/sine);
    }
    const float alpha = (fresh || snap) ? 1.f : 1.f-std::exp(-dt/.028f);
    filtered = filtered*(1-alpha) + desired*alpha;
    if (length(filtered) < 1e-5f) filtered = {};
    return {frame.wrist, filtered};
}
}
