#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>

namespace foc {
inline bool cpu_temperature(std::string label) {
    std::transform(label.begin(), label.end(), label.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    for (const char* prefix : {"cpu","k10temp","zenpower","coretemp","x86_pkg_temp","k8temp"})
        if (label.find(prefix) == 0) return true;
    return false;
}

struct CpuTimes { std::uint64_t total, idle; };
inline std::optional<double> cpu_load(CpuTimes before, CpuTimes after) {
    if (after.total <= before.total || after.idle < before.idle) return {};
    const auto ticks = after.total - before.total;
    const auto idle = after.idle - before.idle;
    if (idle > ticks) return {};
    return 100.0 * (ticks - idle) / ticks;
}
}
