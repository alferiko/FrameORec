#pragma once
#include "strings.hpp"
#include "forearm.hpp"
#include "cpu.hpp"
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace rec {
using namespace foc;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
constexpr int dashW=960, dashH=640, wristW=512, wristH=232;
constexpr char appKey[]="org.frameorec.recorder", tabKey[]="frameorec.dashboard";

struct Settings {
    fs::path directory;
    Language language=Language::ru;
    int width=1920, fps=60, quality=2, codec=0, gop=1, discord=0;
    bool mic=false, wrist=true, all=false, mp4=true;
    bool valid() const;
    bool save(const fs::path& file) const;
    static Settings load(const fs::path& file);
    std::vector<std::string> arguments() const;
};
enum class Phase { idle, starting, recording, finishing, exporting, error };
struct State {
    Phase phase=Phase::idle;
    ui::Text message{};
    std::string encoder, lastFile;
    int elapsed=0, cpu=-1, temp=-1;
    double gb=-1;
    bool active() const { return phase==Phase::recording; }
    bool busy() const { return phase!=Phase::idle && phase!=Phase::error; }
};
class Session {
    int pid=-1, input=-1, output=-1;
    Clock::time_point start{}, deadline{};
    std::string buffer;
    bool completed=false, warning=false;
    void send(const std::string& command);
    void line(const std::string& response, Settings&, State&);
    void close_pipes();
public:
    Session() = default;
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    void toggle(const Settings&, State&, int fixture=0);
    void mic(bool enabled);
    bool poll(Settings&, State&);
    bool running() const { return pid>0; }
};
class Meters {
    std::vector<fs::path> temperatures;
    CpuTimes previous{};
public:
    Meters();
    void update(State&,const fs::path& folder);
};
enum class Page { home, video, storage, fit };
enum Id { none, home, video, storage, fit, record, microphone, wrist, folder, parent, choose,
          previous, next, userHome, media, downloads, qualityShortcut, entry=20, resolution=30, frequency=40,
          quality=50, codec=60, keyframe=70, cores=80, format=90, discord=100, language=110 };
struct Zone {
    int id, x, y, w, h;
    bool has(float px, float py) const { return px>=x && px<x+w && py>=y && py<y+h; }
};
struct Browser {
    fs::path current;
    std::vector<fs::path> entries;
    int first=0;
    ui::Text error{};
    void visit(const fs::path& path);
};
struct App {
    fs::path config, poseFile;
    Options pose;
    Settings settings;
    State state;
    Session session;
    Browser browser;
    Page page=Page::home;
    std::unique_ptr<FitPanel> fitter;
    std::vector<Zone> zones, wristZones;
    int hover=0, wristHover=0;
    bool dirty=true, wristDirty=true;
    App(const fs::path& root, bool right);
    void reloadPose(Profile profile);
    void closePage();
    void navigate(Page target);
    void updateReadings(int cpu, int temp, double gb);
    void refresh() { dirty=wristDirty=true; }
    void action(int id);
    int hit(bool hand,float x,float y) const;
    void pointer(bool hand, const vr::VREvent_t& event, std::optional<Neutral> straight);
    void poll();
};
void dashboard(App& app,Image& image);
void wristPanel(App& app,Image& image);
void indicator(Image& image);
void snapshot(const fs::path&, const Image&);
class OverlayTextures;
int run(App&,OverlayTextures&);
}
