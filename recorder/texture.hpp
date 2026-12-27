#pragma once
#include "wrist.hpp"
#include <memory>
#include <string>

namespace rec {
// OpenVR borrows Vulkan resources. The owner must outlive VR_Shutdown.
class DashboardTexture {
    struct Gpu;
    std::unique_ptr<Gpu> gpu;
    std::string appName;
    bool compatibility=false;
    std::vector<std::uint8_t> previous;
public:
    explicit DashboardTexture(const char* name = "FrameORec");
    ~DashboardTexture();
    bool usesVulkan() const { return gpu && !compatibility; }
    void reopen(vr::IVROverlay& api,vr::VROverlayHandle_t tab);
    vr::EVROverlayError submit(vr::IVROverlay& api,vr::VROverlayHandle_t tab,const foc::Image& image);
};
}
