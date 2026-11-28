#include "core/Terminal.h"
#include <algorithm>

namespace sm {

static const int base16[] = {
    0x2E3436, 0xCC0000, 0x4E9A06, 0xC4A000, 0x3465A4, 0x75507B, 0x06989A, 0xD3D7CF,
    0x555753, 0xEF2929, 0x8AE234, 0xFCE94F, 0x729FCF, 0xAD7FA8, 0x34E2E2, 0xEEEEEC,
};

static int level(int x) { return x == 0 ? 0 : 55 + 40 * x; }

int AnsiColors::rgb(int index) {
    int n = std::clamp(index, 0, 255);
    if (n < 16) return base16[n];
    if (n < 232) {
        int v = n - 16;
        int r = v / 36, g = (v / 6) % 6, b = v % 6;
        return (level(r) << 16) | (level(g) << 8) | level(b);
    }
    int gray = 8 + 10 * (n - 232);
    return (gray << 16) | (gray << 8) | gray;
}

std::string TermLine::plain() const {
    std::string s;
    for (auto& sp : spans) s += sp.text;
    return s;
}

void TerminalBuffer::LineBuf::truncate(size_t n) {
    if (n < chars.size()) { chars.resize(n); styles.resize(n); cached = false; }
}

TerminalBuffer::TerminalBuffer(int maxLines) : maxLines(maxLines) { lines.emplace_back(); }

void TerminalBuffer::write(const std::string& s) { for (char ch : s) put(ch); }

void TerminalBuffer::clear() { lines.clear(); lines.emplace_back(); row = 0; col = 0; }

std::vector<TermLine> TerminalBuffer::snapshot() const {
    std::vector<TermLine> out;
    out.reserve(lines.size());
    for (auto& l : lines) {
        if (!l.cached) { l.cache = build(l); l.cached = true; }
        out.push_back(l.cache);
    }
    return out;
}

TermLine TerminalBuffer::build(const LineBuf& l) const {
    TermLine tl;
    size_t n = l.chars.size();
    size_t start = 0;
    for (size_t i = 1; i <= n; i++) {
        if (i == n || l.styles[i] != l.styles[start]) {
            tl.spans.push_back({l.chars.substr(start, i - start), l.styles[start]});
            start = i;
        }
    }
    return tl;
}

void TerminalBuffer::put(char ch) {
    switch (p) {
        case P::NORMAL: normal(ch); break;
        case P::ESC:
            switch (ch) {
                case '[': csi.clear(); p = P::CSI; break;
                case ']': p = P::OSC; break;
                case '(': case ')': case '*': case '+': p = P::CHARSET; break;
                case '\x1b': p = P::ESC; break;
                default: p = P::NORMAL; break;
            }
            break;
        case P::CSI:
            if (ch == '\x1b') p = P::ESC;
            else if (ch >= '@' && ch <= '~') { p = P::NORMAL; csiFinal(ch); }
            else if (csi.size() < 64) csi += ch;
            break;
        case P::OSC:
            if (ch == '\x07') p = P::NORMAL;
            else if (ch == '\x1b') p = P::OSC_ESC;
            break;
        case P::OSC_ESC:
            p = (ch == '\\') ? P::NORMAL : (ch == '\x1b' ? P::OSC_ESC : P::OSC);
            break;
        case P::CHARSET: p = P::NORMAL; break;
    }
}

void TerminalBuffer::normal(char ch) {
    if (ch == '\x1b') { p = P::ESC; return; }
    if (ch == '\n') { lineFeed(); return; }
    if (ch == '\r') { col = 0; return; }
    if (ch == '\b') { if (col > 0) col--; return; }
    if (ch == '\t') { col = (col / 8 + 1) * 8; return; }
    if ((unsigned char)ch < 0x20 || ch == 0x7f) return;
    putChar(ch);
}

void TerminalBuffer::lineFeed() {
    row++;
    if (row >= (int)lines.size()) {
        lines.emplace_back();
        if ((int)lines.size() > maxLines + 500) {
            int drop = (int)lines.size() - maxLines;
            lines.erase(lines.begin(), lines.begin() + drop);
            row = std::max(0, row - drop);
        }
    }
}

void TerminalBuffer::putChar(char ch) {
    auto& l = lines[row];
    while ((int)l.chars.size() < col) { l.chars += ' '; l.styles.push_back(Style{}); }
    if (col < (int)l.chars.size()) { l.chars[col] = ch; l.styles[col] = cur; }
    else { l.chars += ch; l.styles.push_back(cur); }
    l.invalidate();
    col++;
}

static int argAt(const std::vector<int>& nums, size_t i, int def) {
    if (i < nums.size() && nums[i] > 0) return nums[i];
    return def;
}

void TerminalBuffer::csiFinal(char f) {
    if (!csi.empty() && (csi[0] == '?' || csi[0] == '>' || csi[0] == '=' || csi[0] == '<')) return;
    std::vector<int> nums;
    {
        int curNum = 0; bool has = false;
        for (char ch : csi) {
            if (ch == ';' || ch == ':') { nums.push_back(has ? curNum : 0); curNum = 0; has = false; }
            else if (ch >= '0' && ch <= '9') { curNum = curNum * 10 + (ch - '0'); has = true; }
        }
        nums.push_back(has ? curNum : 0);
    }
    switch (f) {
        case 'm': sgr(nums); break;
        case 'K': eraseLine(nums.empty() ? 0 : nums[0]); break;
        case 'J': eraseDisplay(nums.empty() ? 0 : nums[0]); break;
        case 'A': row = std::max(0, row - argAt(nums, 0, 1)); break;
        case 'B': row = std::min((int)lines.size() - 1, row + argAt(nums, 0, 1)); break;
        case 'C': col += argAt(nums, 0, 1); break;
        case 'D': col = std::max(0, col - argAt(nums, 0, 1)); break;
        case 'G': col = argAt(nums, 0, 1) - 1; break;
        case 'H': case 'f': col = argAt(nums, 1, 1) - 1; break;
        case 'P': {
            auto& l = lines[row];
            if (col < (int)l.chars.size()) {
                int end = std::min((int)l.chars.size(), col + argAt(nums, 0, 1));
                l.chars.erase(col, end - col);
                l.styles.erase(l.styles.begin() + col, l.styles.begin() + end);
                l.invalidate();
            }
            break;
        }
        case 'X': {
            auto& l = lines[row];
            int end = std::min((int)l.chars.size(), col + argAt(nums, 0, 1));
            for (int i = col; i < end; i++) { l.chars[i] = ' '; l.styles[i] = Style{}; }
            l.invalidate();
            break;
        }
        default: break;
    }
}

void TerminalBuffer::eraseLine(int mode) {
    auto& l = lines[row];
    if (mode == 0) l.truncate(col);
    else if (mode == 1) {
        int end = std::min(col + 1, (int)l.chars.size());
        for (int i = 0; i < end; i++) { l.chars[i] = ' '; l.styles[i] = Style{}; }
        l.invalidate();
    } else if (mode == 2) l.truncate(0);
}

void TerminalBuffer::eraseDisplay(int mode) {
    if (mode == 0) { eraseLine(0); if (row + 1 < (int)lines.size()) lines.resize(row + 1); }
    else if (mode == 2 || mode == 3) clear();
}

void TerminalBuffer::sgr(const std::vector<int>& nums) {
    size_t i = 0;
    while (i < nums.size()) {
        int n = nums[i];
        if (n == 0) cur = Style{};
        else if (n == 1) cur.flags |= Style::BOLD;
        else if (n == 2) cur.flags |= Style::DIM;
        else if (n == 3) cur.flags |= Style::ITALIC;
        else if (n == 4) cur.flags |= Style::UNDERLINE;
        else if (n == 7) cur.flags |= Style::REVERSE;
        else if (n == 9) cur.flags |= Style::STRIKE;
        else if (n == 22) cur.flags &= ~(Style::BOLD | Style::DIM);
        else if (n == 23) cur.flags &= ~Style::ITALIC;
        else if (n == 24) cur.flags &= ~Style::UNDERLINE;
        else if (n == 27) cur.flags &= ~Style::REVERSE;
        else if (n == 29) cur.flags &= ~Style::STRIKE;
        else if (n >= 30 && n <= 37) cur.fg = n - 30;
        else if (n == 39) cur.fg = Style::DEFAULT;
        else if (n >= 40 && n <= 47) cur.bg = n - 40;
        else if (n == 49) cur.bg = Style::DEFAULT;
        else if (n >= 90 && n <= 97) cur.fg = n - 90 + 8;
        else if (n >= 100 && n <= 107) cur.bg = n - 100 + 8;
        else if (n == 38 || n == 48) {
            int color = -2;
            int mode = (i + 1 < nums.size()) ? nums[i + 1] : -1;
            if (mode == 5 && i + 2 < nums.size()) { color = std::clamp(nums[i + 2], 0, 255); i += 2; }
            else if (mode == 2 && i + 4 < nums.size()) {
                int r = std::clamp(nums[i + 2], 0, 255), g = std::clamp(nums[i + 3], 0, 255), b = std::clamp(nums[i + 4], 0, 255);
                color = Style::TRUECOLOR | (r << 16) | (g << 8) | b; i += 4;
            }
            if (color != -2) { if (n == 38) cur.fg = color; else cur.bg = color; }
        }
        i++;
    }
}

} // namespace sm
