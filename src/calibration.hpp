#pragma once
#include "wrist.hpp"

namespace foc {
enum Adjustment : std::size_t {
    Width, Along, Across, Lift, Spin, Roll, Pitch,
    ArmMode, Compensation, ArmLength, NeutralUp, NeutralBack, AdjustmentCount
};
struct Limit { float min, max; };
inline constexpr std::array<Limit, AdjustmentCount> limits{{
    {45,180}, {-30,120}, {-80,80}, {-30,80}, {-180,180}, {-180,180}, {-90,90},
    {0,1}, {0,100}, {40,80}, {-1,1}, {-1,1}
}};
using Fit = std::array<float, AdjustmentCount>;
Fit capture_fit(const Options& current);
Fit default_fit(Profile profile);
void apply_fit(Options& current, const Fit& fit);

bool save_fit(const std::filesystem::path& path, const Fit& fit);
std::optional<Fit> read_fit(const std::filesystem::path& path, Profile profile = Profile::generic);

}
