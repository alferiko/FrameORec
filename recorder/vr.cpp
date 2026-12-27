#include "rec.hpp"
#include "texture.hpp"
#include "overlay_layout.hpp"
#include <csignal>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace rec {
namespace {
using namespace std::chrono_literals;
volatile std::sig_atomic_t quitting=0;
void stop(int) {quitting=1;}
using Target=OverlayTextures::Target;
using Handle=vr::VROverlayHandle_t;
constexpr auto invalid=vr::k_unTrackedDeviceIndexInvalid;

class Overlays {
    vr::IVROverlay& api;
    Handle icon{};
public:
    Handle tab{},wrist{},lamp{};
    Handle iconHandle() const { return icon; }
    explicit Overlays(vr::IVROverlay& a):api(a){}
    ~Overlays(){
        for(auto h:{lamp,wrist,tab,icon}) if(h) {
            if(h==lamp||h==wrist) api.HideOverlay(h);
            api.ClearOverlayTexture(h);
            api.DestroyOverlay(h);
        }
    }
    void check(vr::EVROverlayError err){
        if(err!=vr::VROverlayError_None)throw std::runtime_error(api.GetOverlayErrorNameFromEnum(err));
    }
    void paint(Handle h, Image& image) {
        check(api.SetOverlayRaw(h,image.rgba.data(),image.width,image.height,4));
    }
    void create(){
        check(api.CreateDashboardOverlay(tabKey,"FrameORec",&tab,&icon));
        check(api.SetOverlayWidthInMeters(tab,1.72f));
        check(api.SetOverlayFromFile(icon,(app_directory()/"ui"/FRAMEOREC_TAB_ICON).c_str()));
        check(api.CreateOverlay("frameorec.wrist","FrameORec",&wrist));
        check(api.CreateOverlay("frameorec.indicator","FrameORec REC",&lamp));
        for(auto h:{tab,wrist,lamp}) {
            check(api.SetOverlayTextureColorSpace(h,vr::ColorSpace_Gamma));
            if(h!=tab) {
                check(api.SetOverlayFlag(h,vr::VROverlayFlags_VisibleInDashboard,true));
                check(api.SetOverlayFlag(h,vr::VROverlayFlags_NoBackside,true));
            }
            if(h!=lamp) {
                check(api.SetOverlayInputMethod(h,vr::VROverlayInputMethod_Mouse));
                vr::HmdVector2_t bounds{{float(h==tab?dashW:wristW),float(h==tab?dashH:wristH)}};
                check(api.SetOverlayMouseScale(h,&bounds));
            }
        }
        check(api.SetOverlaySortOrder(lamp,100));
        check(api.SetOverlayWidthInMeters(lamp,indicatorWidth));
        check(api.SetOverlayFlag(lamp,vr::VROverlayFlags_ProtectedContent,true));
        check(api.SetOverlayTransformTrackedDeviceRelative(lamp,vr::k_unTrackedDeviceIndex_Hmd,&indicatorPose));
    }
};
class Pointer {
    bool held=true;
    vr::HmdMatrix34_t tip{{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};
    unsigned controller=invalid;
    Clock::time_point focus{};
public:
    void reset(App& app){
        if(app.wristHover){app.wristHover=0;app.wristDirty=true;}
        held=true;controller=invalid;
    }
    // Outside the Steam dashboard, passively read the opposite trigger only
    // while pointing at this wrist. Never enable global SteamVR laser mode.
    void move(App& app,vr::IVRSystem& sys,vr::IVROverlay& api,Handle h,
              unsigned device,const vr::HmdMatrix34_t& hand) {
        vr::VRControllerState_t state{};
        if(!sys.GetControllerState(device,&state,sizeof(state))) {reset(app);return;}
        if(controller!=device){
            controller=device;
            char model[256]{};
            sys.GetStringTrackedDeviceProperty(device,vr::Prop_RenderModelName_String,model,sizeof(model));
            vr::RenderModel_ControllerMode_State_t mode{};
            vr::RenderModel_ComponentState_t part{};
            auto models=vr::VRRenderModels();
            if(models && models->GetComponentState(model,"tip",&state,&mode,&part))
                tip=part.mTrackingToComponentLocal;
        }
        vr::VROverlayIntersectionParams_t ray{};
        ray.eOrigin=vr::TrackingUniverseStanding;
        for(int i=0;i<3;i++) {
            ray.vSource.v[i]=hand.m[i][3];
            for(int j=0;j<3;j++) {
                ray.vSource.v[i]+=hand.m[i][j]*tip.m[j][3];
                ray.vDirection.v[i]-=hand.m[i][j]*tip.m[j][2];
            }
        }
        vr::VROverlayIntersectionResults_t result{};
        int id=0;
        if(api.ComputeOverlayIntersection(h,&ray,&result) && result.fDistance<.9f)
            id=app.hit(true,result.vUVs.v[0]*wristW,result.vUVs.v[1]*wristH);
        auto now=Clock::now();
        if(id!=app.wristHover){app.wristHover=id;app.wristDirty=true;focus=now;}
        bool down=(state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger))||
                  state.rAxis[1].x>(held?.45f:.80f);
        if(down&&!held&&id && now-focus>90ms) app.action(id);
        held=down;
    }
};
}

int run(App& app,OverlayTextures& texture) {
    std::signal(SIGINT,stop);std::signal(SIGTERM,stop);
    auto& sys=*vr::VRSystem();
    auto& api=*vr::VROverlay();
    Overlays ui(api);ui.create();
    Image panel(dashW,dashH), wrist(wristW,wristH), lamp(150,56);
    indicator(lamp);
    bool lampOn=false, lampUploaded=false, tabOn=false, onHand=false, placeWrist=true;
    Clock::time_point lastTabVisible{};
    WristVisibility wristVisibility;
    ForearmIK solver;
    Meters meters;
    Pointer pointer;
    unsigned wearer=invalid,other=invalid;
    Clock::time_point nextRoles{},nextMeter{},nextPaint{},nextWrist{};
    Fit last{};
    Bend previous{};
    vr::HmdMatrix34_t base{},local{};
    std::cout<<"FrameORec ready, "<<(app.pose.right?"right":"left")<<" wrist. Recording off."<<std::endl;
    while(!quitting){
        const auto now=Clock::now();
        app.poll();
        vr::VREvent_t event{};
        while(sys.PollNextEvent(&event,sizeof(event))) {
            if(event.eventType==vr::VREvent_Quit) {sys.AcknowledgeQuit_Exiting();return 0;}
            if(event.eventType==vr::VREvent_TrackedDeviceRoleChanged) nextRoles={};
        }
        const bool dash=api.IsDashboardVisible();
        const bool tuning=api.IsOverlayVisible(ui.tab)||(dash&&api.IsActiveDashboardOverlay(ui.tab));
        if(tuning) lastTabVisible=now;
        if(tuning && !tabOn){
            tabOn=true;app.dirty=true;nextPaint={};
            texture.reopen(Target::dashboard,api,ui.tab);
        } else if(!tuning && tabOn && now-lastTabVisible>150ms){
            // A transient visibility miss must not discard unsaved calibration.
            tabOn=false;app.closePage();
        }
        if(now>=nextRoles) {
            const auto left=sys.GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand);
            const auto right=sys.GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand);
            const auto id=app.pose.right?right:left;
            other=app.pose.right?left:right;
            if(id!=wearer) {
                wearer=id;
                if(onHand)ui.check(api.HideOverlay(ui.wrist));
                wristVisibility={};onHand=false;solver.reset();pointer.reset(app);
                if(id!=invalid){
                    char name[256]{};
                    sys.GetStringTrackedDeviceProperty(id,vr::Prop_ControllerType_String,name,sizeof(name));
                    auto profile=std::string_view(name)=="frame_controller"?Profile::frame:Profile::generic;
                    if(profile!=app.pose.profile) {app.closePage();app.reloadPose(profile);}
                }
                last={};
            }
            nextRoles=now+500ms;
        }
        const bool wanted=app.settings.wrist||app.page==Page::fit;
        vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
        if(wanted&&wearer<vr::k_unMaxTrackedDeviceCount){
            unsigned lastId=(!dash&&other<vr::k_unMaxTrackedDeviceCount)?std::max(wearer,other):wearer;
            sys.GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,poses,lastId+1);
        }
        auto valid=[&](unsigned i){return i<vr::k_unMaxTrackedDeviceCount && poses[i].bDeviceIsConnected && poses[i].bPoseIsValid;};
        const bool tracked=valid(wearer)&&valid(0);
        const auto& head=poses[0].mDeviceToAbsoluteTracking;
        const auto& hand=poses[tracked?wearer:0].mDeviceToAbsoluteTracking;
        Bend bend{};
        if(tracked && (app.pose.use_ik()||app.fitter))bend=solver.update(app.pose,hand,head,now);
        else solver.reset();
        auto before=capture_fit(app.pose);
        for(auto h:{ui.tab,ui.wrist,ui.lamp,ui.iconHandle()}){
            while(api.PollNextOverlayEvent(h,&event,sizeof(event))){
                if(event.eventType==vr::VREvent_Quit){sys.AcknowledgeQuit_Exiting();return 0;}
                if((h==ui.tab&&tuning)||(h==ui.wrist&&dash&&onHand&&tracked))
                    app.pointer(h==ui.wrist,event,solver.straight());
            }
        }
        auto fit=capture_fit(app.pose);
        if(tracked && before!=fit) bend=solver.update(app.pose,hand,head,now,true);
        const bool changed=fit!=last;
        if(changed) {
            last=fit;
            base=mount(app.pose);
            ui.check(api.SetOverlayWidthInMeters(ui.wrist,fit[Width]*.001f));
        }
        const bool move=changed||bend.differs(previous);
        if(move){local=bend.apply(base);previous=bend;placeWrist=true;}
        const bool seen=tracked && (tuning||in_view(local,hand,head,onHand));
        const bool visible=wristVisibility.update(app.settings.wrist||app.page==Page::fit,seen,now);
        if((visible||tuning)&&now>=nextMeter) {
            State reading;
            meters.update(reading,app.settings.directory);
            app.updateReadings(reading.cpu,reading.temp,reading.gb);
            nextMeter=now+1s;
        }
        if(visible && seen && (!onHand||placeWrist)) {
            ui.check(api.SetOverlayTransformTrackedDeviceRelative(ui.wrist,wearer,&local));
            placeWrist=false;
        }
        if(!dash && visible && seen && valid(other))
            pointer.move(app,sys,api,ui.wrist,other,poses[other].mDeviceToAbsoluteTracking);
        else if(!dash || !visible) pointer.reset(app);
        if(visible && (!onHand||(app.wristDirty&&now>=nextWrist))) {
            if(!onHand) texture.reopen(Target::wrist,api,ui.wrist);
            wristPanel(app,wrist);
            ui.check(texture.submit(Target::wrist,api,ui.wrist,wrist));
            app.wristDirty=false;nextWrist=now+65ms;
        }
        if(visible!=onHand) {
            ui.check(visible?api.ShowOverlay(ui.wrist):api.HideOverlay(ui.wrist));
            onHand=visible;
        }
        if(tuning&&app.dirty&&now>=nextPaint) {
            dashboard(app,panel);
            ui.check(texture.submit(Target::dashboard,api,ui.tab,panel));
            app.dirty=false;nextPaint=now+85ms;
        }
        if(lampOn!=app.state.active()) {
            if(!lampUploaded){ui.paint(ui.lamp,lamp);lampUploaded=true;}
            lampOn=app.state.active();
            ui.check(lampOn?api.ShowOverlay(ui.lamp):api.HideOverlay(ui.lamp));
        }
        auto period=visible?20ms:tuning?32ms:app.session.running()?70ms:125ms;
        std::this_thread::sleep_until(now+period);
    }
    return 0;
}
}
