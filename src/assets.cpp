#include "wrist.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace foc {
namespace fs = std::filesystem;

fs::path app_directory() {
    return fs::read_symlink("/proc/self/exe").parent_path();
}

Image load_layer(const std::string& name, int width, int height) {
    Image image(width, height);
    const auto path = app_directory() / "fit" / (name + ".tga");
    std::ifstream input(path, std::ios::binary);
    // Only the fixed, uncompressed BGRA layout emitted by bake_panel.py.
    unsigned char header[18]{};
    if (!input.read(reinterpret_cast<char*>(header), sizeof(header)) || header[0] || header[1]
        || header[2] != 2 || header[16] != 32 || header[17] != 8
        || (header[12] + 256 * header[13]) != width
        || (header[14] + 256 * header[15]) != height)
        throw std::runtime_error("Missing or invalid calibration asset: " + path.u8string());
    for (int y = height - 1; y >= 0; --y) {
        auto* row = image.pixel(0, y);
        if (!input.read(reinterpret_cast<char*>(row), image.width * 4))
            throw std::runtime_error("Truncated calibration asset: " + path.u8string());
        for (int x = 0; x < image.width * 4; x += 4) std::swap(row[x], row[x+2]);
    }
    return image;
}
}
