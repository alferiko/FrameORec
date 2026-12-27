#pragma once
#include "calibration.hpp"

namespace foc {
enum class Language { ru, en, de };
// A single editing session. Only an explicit Save advances the rollback point.
class FitPanel {
    enum class Action { none, placement, angles, arm, minus, slider, plus, minus90, plus90,
                        wrist, forearm, calibrate, clear, reset, undo, save };
    struct Hit {
        Action action = Action::none;
        int row = 0;
        bool operator==(Hit other) const { return action == other.action && row == other.row; }
    };
    enum class Status { changed, saved, error, initial, ready, calibrated, no_pose };
    Profile profile;
    Action page = Action::placement;
    bool right, dirty = true;
    std::optional<Fit> panelDefaults;
    Language language;
    Fit original, values;
    std::filesystem::path file;
    Status status = Status::ready;
    Hit hover{}, pressed{};
    std::uint32_t cursor = 0;
    Image marks, background, output;
    Hit hit(float x, float y) const;
    void drag(float x);
    void change(Adjustment axis, float value);
    Adjustment axis_for(int row) const;
    void select_page(Action next);
    void blit(int x, int y, int sx, int sy, int w, int h);
    void draw_number(Adjustment axis, int cy);
    void draw_slider(int row);
public:
    static constexpr int width = 640, height = 400;
    FitPanel(const Options& current, std::filesystem::path path, std::optional<Fit> defaults = {},
             Language lang = Language::ru);
    void set_language(Language lang);
    const Fit& preview() const { return values; }
    const Fit& committed() const { return original; }
    bool pending() const { return dirty; }
    bool write_error() const { return status == Status::error; }
    void event(const vr::VREvent_t& event, std::optional<Neutral> straight = {});
    Image& draw();
};
}
