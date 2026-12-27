#pragma once
#include <vector>
#include <optional>
#include <cstdint>
#include <openvr.h>
#include <array>
#include <chrono>
#include <filesystem>
#include <string>

namespace foc {
struct Image {
    int width, height;
    std::vector<std::uint8_t> rgba;
    Image(int w, int h) : width(w), height(h), rgba(w * h * 4) {}
    std::uint8_t* pixel(int x, int y) { return rgba.data() + 4 * (y * width + x); }
};

enum class Profile { automatic, generic, frame };
inline constexpr float model_width_mm = 78.03f;
inline constexpr float frame_width_mm = model_width_mm * 1.30f;
using Axis = std::array<float, 3>;
using Neutral = std::array<float, 2>; // transverse components of the straight forearm direction
struct Options {
    bool right = false;
    Profile profile = Profile::automatic;
    std::optional<float> width_mm, forearm_mm, thumb_mm, roll;
    float lift_mm = 0, spin = 0, pitch = 0;
    std::optional<bool> forearm_ik;
    float compensation = 75, arm_cm = 57;
    Neutral neutral{};
    bool use_ik() const { return forearm_ik.value_or(profile == Profile::frame); }
};
struct HandFrame {
    Axis wrist, x, up, back;
};
HandFrame hand_frame(const Options& options);
std::filesystem::path app_directory();
Image load_layer(const std::string& name, int width, int height);
vr::HmdMatrix34_t mount(const Options& options);
bool in_view(const vr::HmdMatrix34_t& panel, const vr::HmdMatrix34_t& controller,
             const vr::HmdMatrix34_t& head, bool visible);
}
