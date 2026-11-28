#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace sm {
struct IconStyle {
    static const std::vector<uint32_t> COLORS;
    static const std::vector<std::string> PRESETS;
    static constexpr int MAX_CODE_POINTS = 6;
    static uint32_t color(const std::string& host, int index);
    static std::string sanitize(const std::string& text);
};
} // namespace sm
