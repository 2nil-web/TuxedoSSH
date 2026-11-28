#include "core/IconStyle.h"
#include "core/Naming.h"

namespace sm {
const std::vector<uint32_t> IconStyle::COLORS = {0xFF5E35B1,0xFF1E88E5,0xFF00897B,0xFF43A047,0xFFF4511E,0xFFD81B60,0xFF6D4C41,0xFF3949AB};
const std::vector<std::string> IconStyle::PRESETS = {"🖥️","☁️","🏠","🔒","🗄️","🌐","⚙️","📡","🍓","🐧","📊","🎮","📁","🔧","🛰️","🧪"};

uint32_t IconStyle::color(const std::string& host, int index) {
    if (index >= 0 && index < (int)COLORS.size()) return COLORS[index];
    return COLORS[Naming::colorIndex(host, (int)COLORS.size())];
}

static std::string trim(const std::string& s){ size_t a=0,b=s.size(); while(a<b && (unsigned char)s[a]<=' ')a++; while(b>a && (unsigned char)s[b-1]<=' ')b--; return s.substr(a,b-a); }

std::string IconStyle::sanitize(const std::string& text) {
    std::string t = trim(text);
    // count UTF-8 code points
    int cps = 0; size_t cut = t.size();
    for (size_t i = 0; i < t.size(); ) {
        unsigned char c = (unsigned char)t[i];
        size_t len = 1;
        if ((c & 0x80) == 0) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        if (i + len > t.size()) len = t.size() - i;
        if (cps == MAX_CODE_POINTS) { cut = i; break; }
        cps++; i += len;
    }
    if (cps < MAX_CODE_POINTS) return t;
    return t.substr(0, cut);
}
} // namespace sm
