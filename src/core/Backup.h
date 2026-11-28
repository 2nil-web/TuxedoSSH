#pragma once
#include "core/Json.h"
#include <stdexcept>
#include <string>
#include <vector>
#include <map>

namespace sm {
struct Backup {
    static constexpr int FORMAT = 1;
    struct Decoded { std::vector<JsonObjectOrdered> profiles; std::map<std::string,std::string> knownHosts; };
    static std::string encode(const std::vector<JsonObjectOrdered>& profiles, const std::map<std::string,std::string>& knownHosts);
    static Decoded decode(const std::string& text);
};
} // namespace sm
