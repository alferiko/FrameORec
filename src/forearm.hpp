#pragma once
#include "wrist.hpp"

namespace foc {
// A swing in controller space, about the anatomical wrist. SteamVR still
// tracks the controller between updates, including axial twist.
struct Bend {
    Axis pivot{}, rotation{}; // rotation vector, radians
    vr::HmdMatrix34_t apply(vr::HmdMatrix34_t pose) const;
    bool differs(const Bend& previous) const;
};

struct ArmSolution {
    Axis elbow, direction; // tracking space, elbow -> wrist
};
std::optional<ArmSolution> solve_arm(Axis shoulder, Axis wrist, Axis right, bool right_hand,
                                     float length_m);

class ForearmIK {
    using Clock = std::chrono::steady_clock;
    Clock::time_point last{};
    Axis shoulder{}, right{}, previous_wrist{}, filtered{};
    bool tracking = false;
    std::optional<Neutral> sample;
public:
    void reset() { *this = {}; }
    std::optional<Neutral> straight() const { return sample; }
    Bend update(const Options& options, const vr::HmdMatrix34_t& hand,
                const vr::HmdMatrix34_t& head, Clock::time_point now, bool snap = false);
};
}
