#include "core/Naming.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <regex>

namespace sm {
std::string Naming::copyName(const std::string& label, const std::vector<std::string>& existing, const std::string& word) {
    static const std::regex re(R"(^(.*) \((?:copy|copie|copia)(?: \d+)?\)$)", std::regex::icase);
    std::smatch m;
    std::string base = label;
    if (std::regex_match(label, m, re) && m[1].length() > 0) base = m[1].str();
    auto has = [&](const std::string& s){ return std::find(existing.begin(), existing.end(), s) != existing.end(); };
    std::string first = base + " (" + word + ")";
    if (!has(first)) return first;
    int n = 2;
    while (has(base + " (" + word + " " + std::to_string(n) + ")")) n++;
    return base + " (" + word + " " + std::to_string(n) + ")";
}
int Naming::colorIndex(const std::string& key, int n) {
    if (n <= 0) return 0;
    // Java String.hashCode compatible enough? Kotlin/Java uses 31*h+c over UTF-16 units.
    // For stability with same host strings (ASCII mostly), use simple hash.
    int32_t h = 0;
    for (unsigned char c : key) h = h * 31 + c;
    int m = h % n;
    if (m < 0) m += n;
    return m;
}
} // namespace sm
