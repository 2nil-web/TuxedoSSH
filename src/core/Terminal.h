#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace sm {

struct Style {
    static constexpr int DEFAULT = -1;
    static constexpr int TRUECOLOR = 0x01000000;
    static constexpr int BOLD = 1;
    static constexpr int ITALIC = 2;
    static constexpr int UNDERLINE = 4;
    static constexpr int REVERSE = 8;
    static constexpr int DIM = 16;
    static constexpr int STRIKE = 32;
    int fg = DEFAULT;
    int bg = DEFAULT;
    int flags = 0;
    bool operator==(const Style& o) const { return fg == o.fg && bg == o.bg && flags == o.flags; }
    bool operator!=(const Style& o) const { return !(*this == o); }
};

struct Span { std::string text; Style style; };
struct TermLine {
    std::vector<Span> spans;
    std::string plain() const;
};

struct AnsiColors {
    static int rgb(int index);
};

class TerminalBuffer {
public:
    explicit TerminalBuffer(int maxLines = 5000);
    void write(const std::string& s);
    void clear();
    std::vector<TermLine> snapshot() const;
private:
    struct LineBuf {
        std::string chars;
        std::vector<Style> styles;
        mutable bool cached = false;
        mutable TermLine cache;
        void truncate(size_t n);
        void invalidate() { cached = false; }
    };
    enum class P { NORMAL, ESC, CSI, OSC, OSC_ESC, CHARSET };
    int maxLines;
    std::vector<LineBuf> lines;
    int row = 0;
    int col = 0;
    Style cur;
    P p = P::NORMAL;
    std::string csi;

    void put(char ch);
    void normal(char ch);
    void lineFeed();
    void putChar(char ch);
    void csiFinal(char f);
    void eraseLine(int mode);
    void eraseDisplay(int mode);
    void sgr(const std::vector<int>& nums);
    TermLine build(const LineBuf& l) const;
};

} // namespace sm
