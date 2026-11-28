#pragma once
#include <string>
#include <vector>
namespace sm {
struct Naming {
    static std::string copyName(const std::string& label, const std::vector<std::string>& existing, const std::string& word = "copy");
    static int colorIndex(const std::string& key, int n);
};
} // namespace sm
