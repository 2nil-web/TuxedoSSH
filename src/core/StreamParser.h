#pragma once
#include <string>
#include <variant>
#include <vector>

namespace sm {

struct StreamText { std::string text; };
struct StreamBlock { std::string json; };
struct StreamOverflow { int size; };
using StreamEvent = std::variant<StreamText, StreamBlock, StreamOverflow>;

class StreamParser {
public:
    explicit StreamParser(int maxPayload = 1 << 20);
    std::vector<StreamEvent> feed(const std::string& chunk);
private:
    enum class St { NORMAL, HEAD, PAYLOAD, PAYLOAD_ESC };
    static constexpr char ESC = '\x1b';
    static constexpr char BEL = '\x07';
    static inline const std::string prefix = "\x1b]7770;";
    int maxPayload;
    St state = St::NORMAL;
    std::string head;
    std::string payload;
    std::string text;
    int payloadLen = 0;
    bool overflow = false;

    void step(char c, std::vector<StreamEvent>& out);
    void appendPayload(char c);
    void endBlock(std::vector<StreamEvent>& out);
    void flushText(std::vector<StreamEvent>& out);
};

} // namespace sm
