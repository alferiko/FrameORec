#include "panel.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace foc {
namespace {
constexpr int track_left = 257, track_right = 449, first_y = 140, gap = 54;
Image texture(const char* name, int width, int height, Language lang) {
    std::string file = name;
    if (lang == Language::en) file += "_en";
    if (lang == Language::de) file += "_de";
    return load_layer(file, width, height);
}
void dot(Image& image, int cx, int cy, int radius, std::array<int, 3> color) {
    for (int y = -radius; y <= radius; ++y)
        for (int x = -radius; x <= radius; ++x) {
            const float a = std::clamp(radius + .5f - std::sqrt(float(x*x + y*y)), 0.f, 1.f);
            auto* p = image.pixel(cx+x, cy+y);
            for (int c = 0; c < 3; ++c) p[c] = std::uint8_t(p[c] + a*(color[c]-p[c]));
        }
}
}

FitPanel::FitPanel(const Options& current, std::filesystem::path path, std::optional<Fit> defaults, Language lang)
    : profile(current.profile), right(current.right), panelDefaults(defaults), language(lang),
      original(capture_fit(current)), values(original), file(std::move(path)),
      marks(texture("marks", 288, 416, lang)), background(texture("placement", width, height, lang)),
      output(width, height) {}

void FitPanel::set_language(Language lang) {
    if (lang == language) return;
    marks = texture("marks", 288, 416, lang);
    language = lang;
    const auto current = page;
    page = Action::none;
    select_page(current);
}

FitPanel::Hit FitPanel::hit(float x, float y) const {
    if (x < 20 || x >= 620 || y < 59 || y >= 388) return {};
    if (y < 108) return {x < 221 ? Action::placement : x < 419 ? Action::angles : Action::arm};
    if (y >= 344) {
        if (x < 192) return {Action::reset};
        if (x >= 204 && x < 376) return {Action::undo};
        if (x >= 388) return {Action::save};
        return {};
    }
    if (x < 183 || y < first_y-24 || y > first_y+gap*3+24) return {};
    int row = int(y - first_y + gap/2) / gap;
    if (std::abs(y - (first_y+gap*row)) > 24) return {};
    if (page == Action::arm && (row == 0 || row == 3)) {
        if (x < 397) return {row == 0 ? Action::wrist : Action::calibrate};
        if (x >= 408) return {row == 0 ? Action::forearm : Action::clear};
        return {};
    }
    if (page == Action::angles && row == 3) {
        if (x < 397) return {Action::minus90};
        if (x >= 408) return {Action::plus90};
        return {};
    }
    if (x < 235) return {Action::minus, row};
    if (x >= 240 && x <= 466) return {Action::slider, row};
    if (x >= 471 && x < 523) return {Action::plus, row};
    return {};
}

Adjustment FitPanel::axis_for(int row) const {
    const auto first = page == Action::arm ? ArmMode : page == Action::angles ? Spin : Width;
    return Adjustment(first + row);
}

void FitPanel::select_page(Action next) {
    if (page == next) return;
    const char* name = next == Action::arm ? "arm" : next == Action::angles ? "angles" : "placement";
    background = texture(name, width, height, language);
    page = next;
    dirty = true;
}

void FitPanel::change(Adjustment axis, float value) {
    const auto range = limits[axis];
    value = std::clamp(value, range.min, range.max);
    if (values[axis] == value) return;
    values[axis] = value;
    status = values == original ? Status::ready : Status::changed;
    dirty = true;
}

void FitPanel::drag(float x) {
    const auto axis = axis_for(pressed.row);
    const auto range = limits[axis];
    const float t = std::clamp((x-track_left)/(track_right-track_left), 0.f, 1.f);
    change(axis, std::round(range.min + t*(range.max-range.min)));
}

void FitPanel::event(const vr::VREvent_t& event, std::optional<Neutral> straight) {
    if (event.eventType == vr::VREvent_FocusLeave || event.eventType == vr::VREvent_OverlayHidden) {
        dirty |= hover.action != Action::none;
        hover = pressed = {};
        return;
    }
    if (event.eventType != vr::VREvent_MouseMove && event.eventType != vr::VREvent_MouseButtonDown &&
        event.eventType != vr::VREvent_MouseButtonUp) return;
    const auto& mouse = event.data.mouse;
    if (pressed.action != Action::none && mouse.cursorIndex != cursor) return;
    if (event.eventType == vr::VREvent_MouseButtonUp) {
        if (!mouse.button || mouse.button == vr::VRMouseButton_Left) pressed = {};
        return;
    }
    // OpenVR reports overlay coordinates from the bottom left.
    const float x = mouse.x, y = height - mouse.y;
    if (!std::isfinite(x) || !std::isfinite(y)) return;
    const auto target = hit(x, y);
    if (!(hover == target)) { hover = target; dirty = true; }
    if (event.eventType == vr::VREvent_MouseMove) {
        if (pressed.action == Action::slider) drag(x);
        return;
    }
    if (mouse.button != vr::VRMouseButton_Left || pressed.action != Action::none) return;
    pressed = target;
    cursor = mouse.cursorIndex;
    const auto axis = axis_for(target.row);
    switch (target.action) {
    case Action::placement: case Action::angles: case Action::arm:
        select_page(target.action); break;
    case Action::wrist: change(ArmMode, 0); break;
    case Action::forearm: change(ArmMode, 1); break;
    case Action::calibrate:
        if (straight) {
            change(ArmMode, 1);
            change(NeutralUp, (*straight)[0]);
            change(NeutralBack, (*straight)[1]);
            status = Status::calibrated;
        } else status = Status::no_pose;
        dirty = true;
        break;
    case Action::clear:
        change(NeutralUp, 0);
        change(NeutralBack, 0);
        status = values == original ? Status::ready : Status::changed;
        dirty = true;
        break;
    case Action::minus: change(axis, values[axis]-1); break;
    case Action::plus: change(axis, values[axis]+1); break;
    case Action::slider: drag(x); break;
    case Action::minus90: case Action::plus90: {
        float angle = values[Spin] + (target.action == Action::plus90 ? 90.f : -90.f);
        if (angle > 180) angle -= 360;
        if (angle < -180) angle += 360;
        change(Spin, angle);
        break;
    }
    case Action::reset:
        values = panelDefaults.value_or(default_fit(profile));
        status = values == original ? Status::initial : Status::changed;
        dirty = true;
        break;
    case Action::undo:
        values = original;
        status = Status::ready;
        dirty = true;
        break;
    case Action::save:
        if (save_fit(file, values)) {
            original = values;
            status = Status::saved;
        } else status = Status::error;
        dirty = true;
        break;
    default: break;
    }
}

void FitPanel::blit(int x, int y, int sx, int sy, int w, int h) {
    for (int j = 0; j < h; ++j) {
        auto* p = output.pixel(x,y+j);
        auto* src = marks.pixel(sx,sy+j);
        for (int i = 0; i < w; ++i, p+=4, src+=4)
            for (int c = 0; c < 3; ++c)
                p[c] = std::uint8_t((p[c]*(255-src[3]) + src[c]*src[3])/255);
    }
}

void FitPanel::draw_number(Adjustment axis, int cy) {
    const float value = values[axis];
    const int units = int(std::round(std::abs(value)*10));
    std::string number = value < 0 && units ? "-" : "";
    number += std::to_string(units/10);
    if (units%10) number += "," + std::to_string(units%10);
    number += axis == Compensation ? " %" : axis == ArmLength ? " cm" : axis >= Spin ? "*" : " mm";
    const auto advance = [](char ch) {
        if (ch == ',' || ch == ' ') return 6;
        if (ch == 'm') return 15;
        if (ch == '%') return 18;
        return ch == '*' ? 10 : 13;
    };
    int total = 0;
    for (char ch : number) total += advance(ch);
    int x = 572-total/2;
    for (char ch : number) {
        const auto idx = std::string_view("0123456789-,*m%c").find(ch);
        if (idx != std::string_view::npos)
            blit(x+advance(ch)/2-8, cy-16, int(idx)*18, 0, 18, 32);
        x += advance(ch);
    }
}
void FitPanel::draw_slider(int row) {
    const auto axis = axis_for(row);
    const auto range = limits[axis];
    const int y = first_y+gap*row;
    const float t = (values[axis]-range.min)/(range.max-range.min);
    const int thumb = track_left + int(std::round((track_right-track_left)*std::clamp(t,0.f,1.f)));
    for (int j = y-3; j < y+3; ++j) {
        for (int i = track_left; i < thumb; ++i) {
            auto* p = output.pixel(i,j);
            p[0] = panelDefaults ? 26 : 192;
            p[1] = panelDefaults ? 159 : 131;
            p[2] = panelDefaults ? 255 : 254;
        }
    }
    const bool focused = hover == Hit{Action::slider,row};
    if (panelDefaults) {
        dot(output, thumb, y, focused ? 13 : 11, {255,255,255});
    } else {
        dot(output, thumb, y, focused ? 13 : 10, {196,136,255});
        dot(output, thumb, y, 6, {249,236,255});
    }
    draw_number(axis, y);
}
Image& FitPanel::draw() {
    if (!dirty) return output;
    output.rgba = background.rgba;
    blit(248, 14, 0, right ? 64 : 32, 132, 32);
    blit(364, 14, 0, 96+int(status)*32, 256, 32);
    if (page == Action::arm) {
        const bool ik = values[ArmMode] == 1;
        blit(ik ? 407 : 184, 117, 0, ik ? 368 : 320, 214, 46);
        draw_slider(1);
        draw_slider(2);
    } else {
        for (int row = 0; row < (page == Action::angles ? 3 : 4); ++row) draw_slider(row);
    }
    // Highlight the target under the laser, once per control transition.
    if (hover.action != Action::none && hover.action != Action::slider) {
        for (int y = 59; y < 388; ++y)
            for (int x = 20; x < 620; ++x)
                if (hit(float(x),float(y)) == hover) {
                    auto* p = output.pixel(x,y);
                    for (int i = 0; i < 3; ++i) p[i] += (255-p[i])/7;
                }
    }
    dirty = false;
    return output;
}
}
