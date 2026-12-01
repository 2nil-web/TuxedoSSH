#include "core/StreamParser.h"

namespace sm {

StreamParser::StreamParser(int maxPayload) : maxPayload(maxPayload) {}

std::vector<StreamEvent> StreamParser::feed(const std::string& chunk) {
    std::vector<StreamEvent> out;
    for (char c : chunk) step(c, out);
    flushText(out);
    return out;
}

void StreamParser::step(char c, std::vector<StreamEvent>& out) {
    switch (state) {
        case St::NORMAL:
            if (c == ESC) { head.clear(); head += c; state = St::HEAD; }
            else text += c;
            break;
        case St::HEAD: {
            size_t idx = head.size();
            if (idx < prefix.size() && c == prefix[idx]) {
                head += c;
                if (head.size() == prefix.size()) {
                    head.clear(); flushText(out);
                    payload.clear(); payloadLen = 0; overflow = false; state = St::PAYLOAD;
                }
            } else {
                text += head; head.clear(); state = St::NORMAL; step(c, out);
            }
            break;
        }
        case St::PAYLOAD:
            if (c == BEL) endBlock(out);
            else if (c == ESC) state = St::PAYLOAD_ESC;
            else appendPayload(c);
            break;
        case St::PAYLOAD_ESC:
            if (c == '\\') endBlock(out);
            else {
                // A raw ESC can only terminate the block: keeping it would make
                // the payload invalid and could swallow the following escape
                // sequence. Drop the partial payload and resume in normal mode.
                flushText(out);
                out.emplace_back(StreamInvalid{"raw ESC in OSC payload"});
                payload.clear(); payloadLen = 0; overflow = false; state = St::NORMAL;
                step(c, out);
            }
            break;
    }
}

void StreamParser::appendPayload(char c) {
    payloadLen++;
    if (overflow) return;
    if ((int)payload.size() >= maxPayload) { overflow = true; payload.clear(); }
    else payload += c;
}

void StreamParser::endBlock(std::vector<StreamEvent>& out) {
    if (overflow) out.emplace_back(StreamOverflow{payloadLen});
    else out.emplace_back(StreamBlock{payload});
    payload.clear(); payloadLen = 0; overflow = false; state = St::NORMAL;
}

void StreamParser::flushText(std::vector<StreamEvent>& out) {
    if (!text.empty()) { out.push_back(StreamText{text}); text.clear(); }
}

} // namespace sm
