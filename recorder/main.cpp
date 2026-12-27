#include "rec.hpp"
#include "texture.hpp"
#include "overlay_layout.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <unistd.h>
#include <sys/stat.h>

namespace rec {
namespace {
using namespace std::chrono_literals;
fs::path location(){
    const auto* xdg=std::getenv("XDG_CONFIG_HOME");
    const auto* home=std::getenv("HOME");
    if (xdg && fs::path(xdg).is_absolute()) return fs::path(xdg)/"FrameORec";
    if (!home) throw std::runtime_error("Missing HOME");
    return fs::path(home)/".config/FrameORec";
}
void click(App& app,int x,int y,bool hand=false) {
    vr::VREvent_t event{};
    event.data.mouse.button=vr::VRMouseButton_Left;
    event.data.mouse.x=float(x);
    event.data.mouse.y=float((hand?wristH:dashH)-y);
    for (auto type:{vr::VREvent_MouseButtonDown,vr::VREvent_MouseButtonUp}) {
        event.eventType=type;
        app.pointer(hand,event,{});
    }
}
void preview(const fs::path& out,Language lang){
    fs::create_directories(out);
    App app(out/".preview",false);
    app.settings=Settings{};
    app.settings.language=lang;
    const std::string suffix=lang==Language::ru?".ppm":lang==Language::en?"-en.ppm":"-de.ppm";
    app.settings.directory="/home/steamos/Videos/FrameORec";
    app.state.cpu=24;app.state.temp=54;app.state.gb=43.2;
    Image d(dashW,dashH),w(wristW,wristH);
    auto page=[&](const std::string& name){
        dashboard(app,d);
        snapshot(out/(name+suffix),d);
    };
    page("general");
    wristPanel(app,w);snapshot(out/("wrist"+suffix),w);
    app.settings.mic=true;
    app.state.phase=Phase::recording;app.state.elapsed=754;app.state.encoder="h264";
    page("active");
    wristPanel(app,w);snapshot(out/("wrist-active"+suffix),w);
    app.state.phase=Phase::idle;
    app.navigate(Page::video);
    page("options");
    app.navigate(Page::fit);
    page("fit");
    click(app,345,254);page("angles");
    click(app,544,254);page("arm");
    app.closePage();app.page=Page::storage;
    app.browser.current="/home/steamos/Videos";
    app.browser.entries={"FrameORec","SteamVR"};
    page("folders");
}
int test(){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("Recorder self-test failed");};
    WristVisibility visibility;
    const auto now=Clock::now();
    require(!visibility.update(true,false,now));
    require(visibility.update(true,true,now));
    require(visibility.update(true,false,now+90ms));
    require(!visibility.update(true,false,now+120ms));
    require(visibility.update(true,true,now+150ms));
    require(!visibility.update(false,true,now+160ms));
    require(!visibility.update(true,false,now+170ms));
    // Test angular placement and the lower edge with the same aspect as the REC image.
    // Exact equality on decimal floats is unreliable on the i686 x87 backend.
    const float halfHeight=indicatorWidth*28.f/150.f;
    const auto& m=indicatorPose.m;
    const float center=m[1][3]/(-m[2][3]);
    const float bottom=(m[1][3]-halfHeight*m[1][1])/(-m[2][3]+halfHeight*m[2][1]);
    require(indicatorWidth>.114f && indicatorWidth<.116f);
    require(center>.539f && center<.541f && bottom>.51f);
    const auto dir=fs::temp_directory_path()/("frameorec-"+std::to_string(getpid())+"-"+std::to_string(Clock::now().time_since_epoch().count()));
    require(fs::create_directory(dir));
    App app(dir,false);
    const Fit expected{104,-30,-14,-30,-46,0,0,1,0,54,-.167858779f,.407454252f};
    require(capture_fit(app.pose)==expected);
    std::ofstream(app.config)<<"FrameORec-1\n\"/home/steamos/Videos/FrameORec\"\n1920 60 3 0 1 0 0 1 0 0\n";
    app.settings=Settings::load(app.config);
    require(app.settings.language==Language::ru && app.settings.quality==3 && !app.settings.mp4);
    Image d(dashW,dashH),w(wristW,wristH);
    dashboard(app,d);wristPanel(app,w);
    {
        // Moving the SteamVR ray must only repaint the control under it.
        Image idle=d;
        const auto controls=app.zones;
        vr::VREvent_t event{};
        event.eventType=vr::VREvent_MouseMove;
        for(const auto& z:controls) {
            event.data.mouse.x=z.x+z.w/2;
            event.data.mouse.y=dashH-(z.y+z.h/2);
            app.pointer(false,event,{});
            require(app.hover==z.id && app.page==Page::home);
            dashboard(app,d);
            require(d.rgba!=idle.rgba);
            // Restore the target and compare the entire remaining panel.
            for(int y=z.y;y<z.y+z.h;++y)
                std::copy_n(idle.pixel(z.x,y),4*z.w,d.pixel(z.x,y));
            if(d.rgba!=idle.rgba)
                throw std::runtime_error("Hover changed pixels outside control "+std::to_string(z.id));
        }
        event.eventType=vr::VREvent_FocusLeave;
        app.pointer(false,event,{});
        require(app.hover==none);
    }
    require(app.hit(false,265,448)==record && app.hit(true,100,178)==record && app.hit(true,383,182)==microphone);
    require(!app.settings.mic && app.settings.wrist);
    const auto args=app.settings.arguments();
    app.updateReadings(15,54,43.21);
    app.dirty=app.wristDirty=false;
    app.updateReadings(17,55,43.22);
    require(!app.dirty && app.wristDirty);
    app.wristDirty=false;
    app.updateReadings(17,55,43.22);
    require(!app.dirty && !app.wristDirty);
    app.updateReadings(17,55,43.08);
    require(app.dirty && app.wristDirty);
    click(app,587,45);
    require(Settings::load(app.config).language==Language::en && app.settings.arguments()==args);
    dashboard(app,d);
    // Both the row label and the entire switch must work with a VR pointer.
    for (int x:{620,854,909}) {
        require(app.hit(false,x,189)==microphone && app.hit(false,x,271)==wrist);
    }
    auto whiteHandle=[](Image& img,int x,int y){
        const auto* p=img.pixel(x,y);
        return p[0]==255 && p[1]==255 && p[2]==255 && p[3]==255;
    };
    require(whiteHandle(d,870,189) && !whiteHandle(d,894,189));
    require(!whiteHandle(d,870,271) && whiteHandle(d,894,271));
    // The wrist gap must not start recording or change the microphone.
    require(app.hit(true,329,181)==record && app.hit(true,342,181)==microphone);
    for(int x=330;x<342;++x)require(app.hit(true,x,181)==none);
    require(whiteHandle(w,435,181) && !whiteHandle(w,459,181));
    click(app,382,181,true);wristPanel(app,w);
    require(app.settings.mic && !whiteHandle(w,435,181) && whiteHandle(w,459,181));
    click(app,459,181,true);
    require(!Settings::load(app.config).mic);
    click(app,870,189);click(app,894,271);dashboard(app,d);
    require(app.settings.mic && !app.settings.wrist);
    require(!whiteHandle(d,870,189) && whiteHandle(d,894,189));
    require(whiteHandle(d,870,271) && !whiteHandle(d,894,271));
    click(app,367,110);dashboard(app,d);
    app.dirty=false;app.updateReadings(18,53,42.1);require(!app.dirty);
    require(app.page==Page::video && app.hit(false,687,277)==codec+2);
    click(app,678,283);click(app,678,227);click(app,678,339);
    click(app,819,395);click(app,762,507);require(app.settings.mp4);
    click(app,423,507);require(!app.settings.mp4);
    click(app,593,563);
    const auto conf=Settings::load(app.config);
    require(conf.mic && !conf.wrist && conf.codec==2 && conf.fps==24 && conf.quality==2 &&
            conf.gop==4 && conf.mp4 && conf.discord==50);
    app.state.phase=Phase::recording;
    click(app,655,45);
    require(app.state.active() && app.settings.language==Language::de && app.settings.mic);
    wristPanel(app,w);
    require(app.hit(true,173,181)==record && whiteHandle(w,459,181));
    app.action(codec);click(app,435,181,true);
    require(app.state.active() && app.settings.codec==2 && !app.settings.mic);
    for(auto phase:{Phase::finishing,Phase::exporting}) {
        app.state.phase=phase;wristPanel(app,w);
        require(app.hit(true,173,181)==none && app.hit(true,419,181)==microphone);
    }
    app.state.phase=Phase::idle;
    auto folder=dir/"Frame тест #1";
    fs::create_directory(folder);
    app.browser.visit(dir);
    app.action(entry);app.action(choose);
    require(Settings::load(app.config).directory==folder);
    dashboard(app,d);
    click(app,740,472);require(app.page==Page::video);
    dashboard(app,d);
    click(app,591,110);require(app.page==Page::storage && app.browser.current==folder);
    app.navigate(Page::home);dashboard(app,d);
    click(app,740,368);require(app.page==Page::storage && app.browser.current==folder);
    app.action(fit);dashboard(app,d);
    auto before=capture_fit(app.pose);
    click(app,521,312);
    click(app,345,254);
    click(app,519,45);
    require(app.settings.language==Language::ru && capture_fit(app.pose)[Width]==before[Width]+1);
    click(app,521,312);require(capture_fit(app.pose)[Spin]==before[Spin]+1);
    app.closePage();require(capture_fit(app.pose)==before);
    app.action(fit);dashboard(app,d);
    click(app,521,312);click(app,525,538);
    app.closePage();app.reloadPose(Profile::frame);
    require(capture_fit(app.pose)[Width]==105);
    app.action(fit);dashboard(app,d);
    click(app,114,538);require(capture_fit(app.pose)==expected);
    click(app,525,538);app.closePage();
    require(read_fit(app.poseFile,Profile::frame)==expected);
    fs::remove(app.poseFile);fs::remove(app.config);fs::remove(folder);fs::remove(dir);
    std::cout<<"FrameORec settings, RU/EN/DE, wrist controls, folders, fit reset and rollback OK\n";return 0;
}
int hardwareTest(App& app,const fs::path& dest) {
    app.settings=Settings{};app.settings.directory=fs::absolute(dest);
    app.session.toggle(app.settings,app.state,6);
    bool muted=false,unmuted=false;
    const auto begin=Clock::now();
    while(app.session.running()&&Clock::now()-begin<30s) {
        app.poll();
        if(app.state.active()) {
            if(app.state.elapsed>=1&&!unmuted) {app.session.mic(true);unmuted=true;}
            if(app.state.elapsed>=3&&!muted) {app.session.mic(false);muted=true;}
        }
        std::this_thread::sleep_for(30ms);
    }
    const auto path=app.settings.directory/app.state.lastFile;
    return app.state.phase==Phase::idle && !app.state.lastFile.empty() && muted&&unmuted&&
        fs::file_size(path)>5000 ? 0:1;
}
}
}
int main(int argc,char** argv) try {
    using namespace rec;
    umask(0077);
    std::string cmd=argc>1?argv[1]:"--left";
    if(cmd=="--version"){
        std::cout<<"FrameORec "<<FRAMEOREC_VERSION<<'\n';
        return 0;
    }
    if(cmd=="--preview"&&argc==3){
        for(auto lang:{Language::ru,Language::en,Language::de})preview(argv[2],lang);
        return 0;
    }
    if(cmd=="--self-test")return test();
    if(cmd=="--test-pattern"&&argc==3){App app(location(),false);return hardwareTest(app,argv[2]);}
    bool autostart=cmd=="--autostart" && argc==3 && (std::string(argv[2])=="on"||
        std::string(argv[2])=="off"||std::string(argv[2])=="remove");
    if(!autostart && (argc>2||(cmd!="--left"&&cmd!="--right"))){
        std::cout<<"FrameORec [--left|--right] | --autostart on|off | --version | --preview DIR | --test-pattern DIR | --self-test\n";
        return cmd=="--help"?0:1;
    }
    // OpenVR may retain Vulkan handles until VR_Shutdown returns.
    OverlayTextures texture;
    vr::EVRInitError error{};
    if(!vr::VR_Init(&error,autostart?vr::VRApplication_Background:vr::VRApplication_Overlay))
        throw std::runtime_error(vr::VR_GetVRInitErrorAsEnglishDescription(error));
    struct Cleanup{~Cleanup(){vr::VR_Shutdown();}} done;
    if(autostart){
        auto api=vr::VRApplications();
        const bool on=std::string(argv[2])=="on";
        // Packaged installations register the stable launcher, outside version directories.
        const char* installed=std::getenv("FRAMEOREC_MANIFEST");
        const auto manifest=installed ? fs::path(installed) : app_directory()/"frameorec.vrmanifest";
        if(api && !on && !api->IsApplicationInstalled(appKey))return 0;
        if(!api || (on && api->AddApplicationManifest(manifest.c_str())) ||
            api->SetApplicationAutoLaunch(appKey,on) || api->GetApplicationAutoLaunch(appKey)!=on)
            throw std::runtime_error("SteamVR autostart change failed");
        if(std::string(argv[2])=="remove" && api->RemoveApplicationManifest(manifest.c_str()))
            throw std::runtime_error("SteamVR manifest removal failed");
        return 0;
    }
    if(!vr::VROverlay()||!vr::VRSystem())throw std::runtime_error("SteamVR overlay unavailable");
    App app(location(),cmd=="--right");
    return run(app,texture);
} catch(const std::exception& e){std::cerr<<"FrameORec: "<<e.what()<<'\n';return 1;}
