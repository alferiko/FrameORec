#include "calibration.hpp"
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>

namespace foc {
namespace fs = std::filesystem;
namespace {
bool valid(const Fit& fit) {
    for (std::size_t i = 0; i < fit.size(); ++i)
        if (!(fit[i] >= limits[i].min && fit[i] <= limits[i].max)) return false;
    return (fit[ArmMode] == 0 || fit[ArmMode] == 1) &&
        fit[NeutralUp]*fit[NeutralUp] + fit[NeutralBack]*fit[NeutralBack] <= .94f;
}
}

Fit capture_fit(const Options& current) {
    const bool frame = current.profile == Profile::frame;
    return {current.width_mm.value_or(frame ? frame_width_mm : model_width_mm),
            current.forearm_mm.value_or(frame ? 60.f : 0.f), current.thumb_mm.value_or(frame ? 40.f : 0.f),
            current.lift_mm, current.spin, current.roll.value_or(0.f), current.pitch,
            current.use_ik() ? 1.f : 0.f, current.compensation, current.arm_cm,
            current.neutral[0], current.neutral[1]};
}
Fit default_fit(Profile profile) {
    Options defaults;
    defaults.profile = profile;
    return capture_fit(defaults);
}
void apply_fit(Options& current, const Fit& fit) {
    current.width_mm = fit[Width];
    current.forearm_mm = fit[Along];
    current.thumb_mm = fit[Across];
    current.lift_mm = fit[Lift];
    current.spin = fit[Spin];
    current.roll = fit[Roll];
    current.pitch = fit[Pitch];
    current.forearm_ik = fit[ArmMode] == 1;
    current.compensation = fit[Compensation];
    current.arm_cm = fit[ArmLength];
    current.neutral = {fit[NeutralUp], fit[NeutralBack]};
}

// Keep the original format so users retain their wrist calibration after upgrading.
std::optional<Fit> read_fit(const fs::path& path, Profile profile) {
    std::ifstream in(path);
    in.imbue(std::locale::classic());
    std::string version;
    auto fit = default_fit(profile);
    if (!(in >> std::setw(20) >> version)) return {};
    const auto count = version == "FrameOClock-1" ? ArmMode : AdjustmentCount;
    if (version != "FrameOClock-1" && version != "FrameOClock-2") return {};
    for (std::size_t i = 0; i < count; ++i) if (!(in >> fit[i])) return {};
    in >> std::ws;
    if (!in.eof() || !valid(fit)) return {};
    return fit;
}

bool save_fit(const fs::path& path, const Fit& fit) {
    if (!valid(fit)) return false;
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    if (ec) return false;
    // Replace only after a complete write. A full disk must not erase the old fit.
    auto temporary = path;
    temporary += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    std::ofstream out(temporary, std::ios::trunc);
    if (!out) return false;
    out.imbue(std::locale::classic());
    out << "FrameOClock-2\n" << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (float value : fit) out << value << '\n';
    out.close();
    if (out) {
        fs::rename(temporary, path, ec);
        if (!ec) return true;
    }
    fs::remove(temporary, ec);
    return false;
}
}
