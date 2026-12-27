#include "rec.hpp"
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <iostream>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
extern char** environ;

namespace rec {
using namespace std::chrono_literals;
namespace {
ui::Text problem(const std::string& code) {
    if (code=="MIRROR") return ui::noMirror;
    if (code=="HARDWARE") return ui::noHardware;
    if (code=="TOOLS") return ui::noTools;
    if (code=="SPACE") return ui::noSpace;
    if (code=="AUDIO") return ui::noAudio;
    if (code=="INTERRUPTED") return ui::interrupted;
    if (code=="FILE") return ui::noFrames;
    if (code=="START") return ui::checkCodec;
    return ui::cannotStart;
}
}
void Session::close_pipes(){
    if (input>=0) close(input);
    if (output>=0) close(output);
    input=output=-1;
}
Session::~Session() {
    if (running()) {
        send("STOP");
        // Give the worker time to close the recoverable MKV, even on SteamVR quit.
        for(int i=0;i<110;++i) {
            if (waitpid(pid,nullptr,WNOHANG)==pid) {pid=-1;break;}
            std::this_thread::sleep_for(100ms);
        }
        if (running()) {
            kill(-pid,SIGTERM);
            std::this_thread::sleep_for(400ms);
            if (waitpid(pid,nullptr,WNOHANG)==0) {kill(-pid,SIGKILL);waitpid(pid,nullptr,0);}
        }
    }
    close_pipes();
}
void Session::send(const std::string& command) {
    if (input<0) return;
    auto msg=command+"\n";
    while (write(input,msg.data(),msg.size())<0 && errno==EINTR) {}
}
void Session::mic(bool enabled) {
    if (running()) send(enabled?"MIC 1":"MIC 0");
}
void Session::toggle(const Settings& settings,State& state,int fixture) {
    if (running()) {
        if (state.active() || state.phase==Phase::starting) {
            send("STOP");
            state.phase=Phase::finishing;
            deadline=Clock::now()+15s;
        }
        return;
    }
    if (state.busy()) return;
    state.message={};state.lastFile.clear();state.elapsed=0;state.encoder.clear();
    auto args=settings.arguments();
    if (fixture) {
        args.emplace_back("--test-pattern");args.push_back(std::to_string(fixture));
        args.emplace_back("--controlled");
    }
    std::vector<char*> argv;
    for (auto& arg:args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    std::signal(SIGPIPE,SIG_IGN);
    int in[2]={-1,-1},out[2]={-1,-1};
    if (pipe2(in,O_CLOEXEC) || pipe2(out,O_CLOEXEC)) {
        if(in[0]>=0){close(in[0]);close(in[1]);}
        state.phase=Phase::error;state.message=ui::noPipe;return;
    }
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files,in[0],STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&files,out[1],STDOUT_FILENO);
    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    posix_spawnattr_setflags(&attr,POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&attr,0);
    int result=posix_spawnp(&pid,argv[0],&files,&attr,argv.data(),environ);
    posix_spawn_file_actions_destroy(&files);posix_spawnattr_destroy(&attr);
    close(in[0]);close(out[1]);
    input=in[1];output=out[0];
    if (result) {
        pid=-1;close_pipes();
        state.phase=Phase::error;state.message=ui::noPython;return;
    }
    fcntl(output,F_SETFL,fcntl(output,F_GETFL)|O_NONBLOCK);
    fcntl(input,F_SETFL,fcntl(input,F_GETFL)|O_NONBLOCK);
    completed=warning=false;buffer.clear();
    deadline=Clock::now()+32s;
    state.phase=Phase::starting;
}
void Session::line(const std::string& response,Settings& settings,State& state) {
    std::cerr<<"FrameORec "<<response<<'\n';
    if (response.find("READY ")==0 && state.phase==Phase::starting) {
        state.encoder=response.substr(6);
        state.phase=Phase::recording;
        start=Clock::now();deadline={};
    } else if (response=="FINISH") {
        state.phase=Phase::finishing;deadline=Clock::now()+28s;
    } else if (response=="EXPORT") {
        state.phase=Phase::exporting;deadline={};
    } else if (response=="MIC_ERROR") {
        settings.mic=false;
        state.message=ui::noMic;
    } else if (response=="MIC 1") state.message={};
    else if (response=="LOW_SPACE" || response=="MKV_ONLY" || response=="SIZE_LIMIT") {
        warning=true;
        state.message=response=="LOW_SPACE"?ui::lowSpace:
            response=="SIZE_LIMIT"?ui::limit:ui::mkvOnly;
    } else if (response.find("DONE ")==0 || response=="CANCEL") {
        completed=true;
        if (response!="CANCEL") state.lastFile=response.substr(5);
        if (!warning) state.message=response=="CANCEL"?ui::cancelled:ui::saved;
    } else if (response.find("ERROR ")==0) {
        state.phase=Phase::error;state.message=problem(response.substr(6));
    }
}
bool Session::poll(Settings& settings, State& state) {
    if (!running()) return false;
    bool changed=false;
    const auto now=Clock::now();
    if (state.active()) {
        const auto secs=int(std::chrono::duration_cast<std::chrono::seconds>(now-start).count());
        changed=state.elapsed!=secs;state.elapsed=secs;
    }
    const auto drain=[&] {
        char data[2048];
        ssize_t n=0;
        while ((n=::read(output,data,sizeof(data)))>0) {
            buffer.append(data,n);
            for (auto end=buffer.find('\n');end!=std::string::npos;end=buffer.find('\n')) {
                line(buffer.substr(0,end),settings,state);buffer.erase(0,end+1);changed=true;
            }
        }
    };
    drain();
    int status=0;
    if (waitpid(pid,&status,WNOHANG)==pid) {
        drain();
        if (completed && WIFEXITED(status) && WEXITSTATUS(status)==0) state.phase=Phase::idle;
        else if (state.phase!=Phase::error) {state.phase=Phase::error;state.message=ui::died;}
        pid=-1;close_pipes();return true;
    }
    if (deadline!=Clock::time_point{} && now>=deadline) {
        kill(-pid,SIGKILL);
        deadline={};state.phase=Phase::error;state.message=ui::timeout;return true;
    }
    return changed;
}
}
