#include "forearm.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace foc;
using Pose = vr::HmdMatrix34_t;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr Pose head{{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};
constexpr float rad = .01745329252f;
#define REQUIRE(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

float distance(Axis a, Axis b) {
    float sum = 0;
    for (int i = 0; i < 3; ++i) sum += (a[i]-b[i])*(a[i]-b[i]);
    return std::sqrt(sum);
}
Pose world(const Pose& hand, const Pose& local) {
    Pose result{};
    for (int i = 0; i < 3; ++i) {
        result.m[i][3] = hand.m[i][3];
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 3; ++k)
                result.m[i][j] += hand.m[i][k] * local.m[k][j];
    }
    return result;
}
void check_pose(const Pose& actual, const Pose& expected) {
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            REQUIRE(std::abs(actual.m[i][j]-expected.m[i][j]) < .00005f);
}
// Make a raw controller pose with the hand pointing towards -Z and the
// wrist at a known point, incorporating the controller's actual grip basis.
Pose controller(const Options& o, Axis wrist) {
    const auto frame = hand_frame(o);
    const auto s = o.right ? -1.f : 1.f;
    Pose p{};
    for (int j = 0; j < 3; ++j) {
        p.m[0][j] = s * frame.back[j];
        p.m[1][j] = frame.up[j];
        p.m[2][j] = -s * frame.x[j];
    }
    for (int i = 0; i < 3; ++i) {
        p.m[i][3] = wrist[i];
        for (int j = 0; j < 3; ++j) p.m[i][3] -= p.m[i][j] * frame.wrist[j];
    }
    return p;
}
void exercise(bool right, Profile profile) {
    Options o;
    o.profile = profile;
    o.right = right;
    o.forearm_ik = true;
    o.forearm_mm = 67.f;
    o.thumb_mm = 47.f;
    o.lift_mm = -4;
    o.spin = 7; o.roll = 14.f; o.pitch = -8;
    const auto now = Clock::now();
    const float x = right ? .18f : -.18f;
    const Axis shoulder{x,-.2f,.07f}, bent{x,-.2f,-.33f}, wrist{x,-.2f,-.53f};
    const Axis lateral{1,0,0};
    const auto arm = solve_arm(shoulder, bent, lateral, right, .57f);
    REQUIRE(arm && (right ? arm->elbow[0] > x : arm->elbow[0] < x));
    REQUIRE(arm->elbow[1] < -.2f);
    REQUIRE(std::abs(distance(shoulder,arm->elbow)-.31f) < 1e-5f);
    REQUIRE(std::abs(distance(bent,arm->elbow)-.26f) < 1e-5f);
    REQUIRE(!solve_arm(shoulder, shoulder, lateral, right, .57f));
    REQUIRE(!solve_arm(shoulder, {x,-.2f,std::numeric_limits<float>::quiet_NaN()}, lateral, right, .57f));
    for (float z : {-.50f,-.51f,.46f}) {
        const auto limit = solve_arm(shoulder, {x,-.2f,z}, lateral, right, .57f);
        REQUIRE(limit && std::abs(distance(limit->direction,{})-1) < .0001f);
    }
    const auto hand = controller(o,wrist);
    const auto flexed = Bend{wrist,{30*rad,0,0}}.apply(hand);
    for (const float pct : {0.f,50.f,75.f,100.f}) {
        o.compensation = pct;
        const auto correction = ForearmIK{}.update(o, flexed, head, now);
        const auto expected = Bend{wrist,{30*rad*(1-pct/100),0,0}}.apply(hand);
        const auto pose = mount(o);
        check_pose(world(flexed,correction.apply(pose)),world(expected,pose));
    }
    const auto twisted = Bend{wrist,{0,0,65*rad}}.apply(hand);
    REQUIRE(ForearmIK{}.update(o,twisted,head,now).rotation == Axis{});
    const auto base = mount(o);
    const auto moved = Bend{wrist,{0,-24*rad,0}}.apply(twisted);
    const auto correction = ForearmIK{}.update(o,moved,head,now);
    check_pose(world(moved,correction.apply(base)),world(twisted,base));
    o.forearm_ik = false;
    REQUIRE(ForearmIK{}.update(o,flexed,head,now).rotation == Axis{});
    o.forearm_ik = true;
    ForearmIK ik;
    const auto close = controller(o,bent);
    const auto at_rest = ik.update(o,close,head,now);
    REQUIRE(distance(at_rest.rotation,{}) > 30*rad);
    const auto glance = Bend{{},{0,.8f,0}}.apply(head);
    const auto after_glance = ik.update(o,close,glance,now+20ms);
    check_pose(after_glance.apply(base),at_rest.apply(base));
    REQUIRE(ik.straight());
    o.neutral = *ik.straight();
    check_pose(ik.update(o,close,glance,now+20ms,true).apply(base),base);
    ik.reset();
    REQUIRE(!ik.straight());
    check_pose(ik.update(o,close,head,now).apply(base),base);
    const auto moved_again = Bend{bent,{.25f,0,0}}.apply(close);
    REQUIRE(distance(ik.update(o,moved_again,head,now+50ms).rotation,{}) > .05f);
    check_pose(ik.update(o,close,head,now+1s).apply(base),base);
    REQUIRE(ik.update(o,close,{},now+2s).rotation == Axis{} && !ik.straight());
}
}

int main() {
    for (auto profile : {Profile::frame,Profile::generic})
        for (bool right : {false,true}) exercise(right,profile);
    std::cout << "Forearm IK, wrist pivot, both hands, swing/twist and calibration passed\n";
    Options o;
    o.profile = Profile::frame;
    ForearmIK solver;
    const auto hand = controller(o,{-.18f,-.2f,-.38f});
    const auto panel = mount(o);
    constexpr int samples = 20000;
    float sum = 0;
    const auto begin = Clock::now();
    for (int i = 0; i < samples; ++i) {
        auto p = hand;
        p.m[0][3] += float(i % 200)*.001f;
        const auto bend = solver.update(o,p,head,begin+i*20ms);
        sum += bend.apply(panel).m[1][3];
    }
    const auto us = std::chrono::duration<double, std::micro>(Clock::now()-begin).count()/samples;
    REQUIRE(std::isfinite(sum) && sum != 0);
    std::cout << "IK and panel transform, CPU only, no SteamVR calls: " << us << " us/sample\n";
}
