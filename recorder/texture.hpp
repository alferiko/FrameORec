#pragma once
#include "wrist.hpp"
#include <memory>
#include <string>

namespace rec {
// OpenVR borrows Vulkan resources. The owner must outlive VR_Shutdown.
class OverlayTextures {
    struct Gpu;
    std::unique_ptr<Gpu> gpu;
    std::string appName;
    struct Panel {
        bool compatibility=false;
        std::vector<std::uint8_t> previous;
    };
    Panel panels[2];
public:
    enum class Target { dashboard, wrist };
    explicit OverlayTextures(const char* name = "FrameORec");
    ~OverlayTextures();
    bool usesVulkan(Target target) const { return gpu && !panels[unsigned(target)].compatibility
        && !panels[unsigned(target)].previous.empty(); }
    void reopen(Target target,vr::IVROverlay& api,vr::VROverlayHandle_t handle);
    vr::EVROverlayError submit(Target target,vr::IVROverlay& api,vr::VROverlayHandle_t handle,
                              const foc::Image& image);
};
}
