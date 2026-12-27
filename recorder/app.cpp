#include "rec.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unistd.h>

namespace rec {
namespace {
fs::path user() {
    if (auto h=std::getenv("HOME"); h && *h) return h;
    return fs::current_path();
}
bool oneOf(int value, std::initializer_list<int> values) {
    return std::find(values.begin(),values.end(),value)!=values.end();
}
Fit panelDefaults(Profile profile) {
    if (profile!=Profile::frame) return default_fit(profile);
    // Steam Frame reference fit, in Adjustment order. Keep the saved IK neutral
    // even with compensation off so increasing it restores the calibrated bend.
    return {104, -30, -14, -30, -46, 0, 0, 1, 0, 54, -.167858779f, .407454252f};
}
std::string read(const fs::path& path) {
    std::string line;
    std::getline(std::ifstream(path),line);
    return line;
}
}
bool Settings::valid() const {
    return directory.is_absolute() && directory.string().find_first_of("\r\n")==std::string::npos
        && oneOf(width,{1280,1920}) && oneOf(fps,{20,24,30,60}) && quality>=0 && quality<4
        && codec>=0 && codec<4 && oneOf(gop,{1,2,4}) && oneOf(discord,{0,20,50,100,200})
        && std::size_t(language)<ui::languages.size();
}
Settings Settings::load(const fs::path& file) {
    std::ifstream in(file);
    Settings result;
    std::string header, dir;
    if ((in>>header>>std::quoted(dir)>>result.width>>result.fps>>result.quality
        >>result.codec>>result.gop>>result.discord>>result.mic>>result.wrist>>result.all>>result.mp4)
        && (header=="FrameORec-1" || header=="FrameORec-2")) {
        result.directory=dir;
        if (header=="FrameORec-2") {
            std::string code;
            in>>code;
            const auto it=std::find(ui::languages.begin(),ui::languages.end(),code);
            result.language=Language(it-ui::languages.begin());
        }
        in>>std::ws;
        if (in.eof() && result.valid()) return result;
    }
    result=Settings{};
    result.directory=user()/"Videos"/"FrameORec";
    return result;
}
bool Settings::save(const fs::path& file) const {
    if (!valid()) return false;
    std::error_code ec;
    fs::create_directories(file.parent_path(),ec);
    if (ec) return false;
    const auto temp=file.string()+".tmp."+std::to_string(getpid());
    std::ofstream out(temp,std::ios::trunc);
    out<<"FrameORec-2\n"<<std::quoted(directory.string())<<'\n'<<width<<' '<<fps<<' '<<quality
       <<' '<<codec<<' '<<gop<<' '<<discord<<' '<<mic<<' '<<wrist<<' '<<all<<' '<<mp4
       <<' '<<ui::languages[std::size_t(language)]<<'\n';
    out.close();
    if (out) {
        fs::rename(temp,file,ec);
        if (!ec) return true;
    }
    fs::remove(temp,ec);
    return false;
}
std::vector<std::string> Settings::arguments() const {
    if (!valid()) throw std::invalid_argument("Invalid FrameORec configuration");
    static constexpr const char* names[]={"auto","h264","hevc","x264"};
    std::vector<std::string> args={"python3","-I","-u",(app_directory()/"engine/capture.py").string(),
        directory.string(),"--width",std::to_string(width),"--fps",std::to_string(fps),
        "--codec",names[codec],"--quality",std::to_string(quality),"--gop",std::to_string(gop),
        "--discord",std::to_string(mp4?discord:0)};
    if (mic) args.emplace_back("--mic");
    if (all) args.emplace_back("--all-cores");
    if (!mp4) args.emplace_back("--mkv-only");
    return args;
}

Meters::Meters() {
    std::error_code ec;
    for (const auto& entry:fs::directory_iterator("/sys/class/thermal",ec))
        if (entry.path().filename().string().find("thermal_zone")==0 &&
            cpu_temperature(read(entry.path()/"type")))
            temperatures.push_back(entry.path()/"temp");
    for (const auto& entry:fs::directory_iterator("/sys/class/hwmon",ec)) {
        auto path=entry.path();
        if (!cpu_temperature(read(path/"name"))) continue;
        for (const auto& item:fs::directory_iterator(path,ec)) {
            const auto name=item.path().filename().string();
            if (name.find("temp")==0 && name.find("_input")!=std::string::npos)
                temperatures.push_back(item.path());
        }
    }
}
void Meters::update(State& state,const fs::path& folder) {
    state.temp=-1;
    for (const auto& path:temperatures) {
        int value{};
        if (std::ifstream(path)>>value && value>0 && value<150000)
            state.temp=std::max(state.temp,(value+500)/1000);
    }
    std::istringstream stat(read("/proc/stat"));
    std::string name;
    stat>>name;
    CpuTimes current{};
    for (int i=0;i<8;i++) {
        std::uint64_t t{};
        stat>>t;
        current.total+=t;
        if (i==3||i==4) current.idle+=t;
    }
    auto load=cpu_load(previous,current);
    state.cpu=load&&previous.total?int(std::lround(*load)):-1;
    previous=current;
    std::error_code ec;
    auto p=folder;
    while (p.has_relative_path() && !fs::exists(p,ec)) p=p.parent_path();
    const auto space=fs::space(p,ec);
    state.gb=ec?-1.:space.available/1.e9;
}

void Browser::visit(const fs::path& path) {
    std::error_code ec;
    auto target=fs::canonical(path,ec);
    if (ec||!fs::is_directory(target,ec)||access(target.c_str(),R_OK|X_OK)) {
        error=ui::noFolder;
        return;
    }
    current=target;
    first=0;
    entries.clear();
    error={};
    fs::directory_iterator it(current,fs::directory_options::skip_permission_denied,ec);
    for (;!ec && it!=fs::directory_iterator{};it.increment(ec)) {
        std::error_code check;
        if (it->path().filename().string()[0]!='.' && it->is_directory(check)) entries.push_back(it->path());
    }
    std::sort(entries.begin(),entries.end());
}

App::App(const fs::path& root,bool right):config(root/"recorder.conf"),settings(Settings::load(config)) {
    pose.right=right;
    reloadPose(Profile::frame);
}
void App::reloadPose(Profile profile) {
    pose.profile=profile;
    const std::string prefix = profile == Profile::frame ? "frame-" : "generic-";
    poseFile=config.parent_path()/(prefix + (pose.right ? "right.fit" : "left.fit"));
    apply_fit(pose,read_fit(poseFile,profile).value_or(panelDefaults(profile)));
}
void App::closePage() {
    if (fitter) { apply_fit(pose,fitter->committed()); fitter.reset(); }
    page=Page::home;
    hover=0;
    dirty=true;
}
void App::updateReadings(int cpu,int temp,double gb) {
    // Disk space is displayed in tenths of a GB. Small filesystem writes and
    // wrist-only CPU telemetry do not change any pixels on the dashboard.
    gb=gb<0?-1:std::round(gb*10.)/10.;
    if (state.gb!=gb && page==Page::home) dirty=true;
    if (state.cpu!=cpu || state.temp!=temp || state.gb!=gb) wristDirty=true;
    state.cpu=cpu;state.temp=temp;state.gb=gb;
}
void App::navigate(Page target) {
    if (target==page) return;
    closePage();
    page=target;
    if (page==Page::fit) fitter=std::make_unique<FitPanel>(pose,poseFile,panelDefaults(pose.profile),settings.language);
    if (page==Page::storage) {
        std::error_code ec;
        auto dir=settings.directory;
        while (dir.has_relative_path() && !fs::exists(dir,ec)) dir=dir.parent_path();
        browser.visit(dir);
    }
}
void App::action(int id) {
    if (!id) return;
    refresh();
    if (id>=home && id<=fit) { navigate(Page(id-home)); return; }
    if (id==qualityShortcut) { navigate(Page::video); return; }
    if (id==record) { session.toggle(settings,state); return; }
    const bool switching=id>=language && id<language+int(ui::languages.size());
    if (state.busy() && id!=microphone && id!=wrist && !switching) return;
    if (id==folder) { navigate(Page::storage); return; }
    if (id==parent) { browser.visit(browser.current.parent_path()); return; }
    if (id==previous) { browser.first=std::max(0,browser.first-5); return; }
    if (id==next) { if (browser.first+5<int(browser.entries.size())) browser.first+=5; return; }
    if (id==userHome) { browser.visit(user()); return; }
    if (id==media) { browser.visit("/run/media"); return; }
    if (id==downloads) {
        const auto dir=user()/"Videos"/"FrameORec";
        std::error_code ec;
        fs::create_directories(dir,ec);
        browser.visit(dir);
        return;
    }
    if (id>=entry && id<entry+5) {
        auto index=browser.first+id-entry;
        if (index<int(browser.entries.size())) browser.visit(browser.entries[index]);
        return;
    }
    auto changed=settings;
    if (switching) {
        if (settings.language==Language(id-language)) return;
        changed.language=Language(id-language);
    } else if (id==choose) {
        if (access(browser.current.c_str(),W_OK|X_OK)) { browser.error=ui::noAccess; return; }
        changed.directory=browser.current;
    } else if (id==microphone) changed.mic=!changed.mic;
    else if (id==wrist) changed.wrist=!changed.wrist;
    else if (id>=resolution && id<resolution+2) changed.width=id==resolution?1920:1280;
    else if (id>=frequency && id<frequency+4) changed.fps=std::array{60,30,24,20}[id-frequency];
    else if (id>=quality && id<quality+4) changed.quality=id-quality;
    else if (id>=codec && id<codec+4) changed.codec=id-codec;
    else if (id>=keyframe && id<keyframe+3) changed.gop=1<<(id-keyframe);
    else if (id==cores || id==cores+1) changed.all=id==cores+1;
    else if (id==format || id==format+1) {
        changed.mp4=id==format+1;
        if (!changed.mp4) changed.discord=0;
    } else if (id>=discord && id<discord+5) {
        changed.discord=std::array{0,20,50,100,200}[id-discord];
        if (changed.discord) changed.mp4=true;
    } else return;
    if (!changed.save(config)) { state.message=ui::noConfig; return; }
    settings=changed;
    if (switching) {
        if (fitter) fitter->set_language(settings.language);
        return;
    }
    if (id==microphone) session.mic(settings.mic);
    if (id==choose) { state.gb=-1; navigate(Page::home); }
    if (!state.busy()) { state.phase=Phase::idle; state.message={}; }
}
int App::hit(bool hand,float x,float y) const {
    for (const auto& zone:hand?wristZones:zones) if (zone.has(x,y)) return zone.id;
    return none;
}
void App::pointer(bool hand,const vr::VREvent_t& e,std::optional<Neutral> straight) {
    auto& cursor=hand?wristHover:hover;
    bool& repaint=hand?wristDirty:dirty;
    const int height=hand?wristH:dashH;
    const auto& m=e.data.mouse;
    const bool pointerEvent=e.eventType==vr::VREvent_MouseMove ||
        e.eventType==vr::VREvent_MouseButtonDown || e.eventType==vr::VREvent_MouseButtonUp;
    if (e.eventType==vr::VREvent_FocusLeave && cursor) {cursor=0;repaint=true;}
    if (!hand && fitter && (pointerEvent||e.eventType==vr::VREvent_FocusLeave)) {
        auto local=e;
        if (pointerEvent) {
            local.data.mouse.x=m.x-24;
            local.data.mouse.y=m.y-(dashH-172-400);
        }
        fitter->event(local,straight);
        apply_fit(pose,fitter->preview());
        if (fitter->pending()) dirty=true;
    }
    if (!pointerEvent) return;
    auto id=hit(hand,m.x,height-m.y);
    if (id!=cursor) { cursor=id; repaint=true; }
    if (e.eventType==vr::VREvent_MouseButtonDown && m.button==vr::VRMouseButton_Left)
        action(id);
}
void App::poll() {
    const bool oldMic=settings.mic;
    if (session.poll(settings,state)) refresh();
    if (oldMic!=settings.mic) settings.save(config);
}
}
