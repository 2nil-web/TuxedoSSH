#include "core/Json.h"
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <sstream>

namespace sm {

const JsonValue* JsonObjectOrdered::get(const std::string& k) const {
    for (auto& kv : items) if (kv.first == k) return &kv.second;
    return nullptr;
}
bool JsonObjectOrdered::has(const std::string& k) const { return get(k) != nullptr; }
void JsonObjectOrdered::set(const std::string& k, JsonValue v) {
    for (auto& kv : items) if (kv.first == k) { kv.second = std::move(v); return; }
    items.push_back({k, std::move(v)});
}

double JsonValue::asNumber(double def) const {
    if (auto p = std::get_if<long long>(this)) return (double)*p;
    if (auto p = std::get_if<double>(this)) return *p;
    return def;
}

namespace {
struct Parser {
    const std::string& s;
    size_t pos = 0;
    explicit Parser(const std::string& s) : s(s) {}

    void skipWs() {
        while (pos < s.size()) {
            char c = s[pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') pos++; else break;
        }
    }

    JsonValue readValue(int depth) {
        if (depth > 64) throw JsonException("nesting too deep", pos);
        if (pos >= s.size()) throw JsonException("unexpected end", pos);
        char c = s[pos];
        if (c == '{') return readObject(depth);
        if (c == '[') return readArray(depth);
        if (c == '"') return readString();
        if (c == 't') return literal("true", JsonValue(true));
        if (c == 'f') return literal("false", JsonValue(false));
        if (c == 'n') return literal("null", JsonValue(JsonNull{}));
        if (c == '-' || (c >= '0' && c <= '9')) return readNumber();
        throw JsonException(std::string("unexpected character '") + c + "'", pos);
    }

    JsonValue literal(const char* word, JsonValue value) {
        size_t n = std::string(word).size();
        if (s.compare(pos, n, word) != 0) throw JsonException("unknown value", pos);
        pos += n;
        return value;
    }

    JsonValue readObject(int depth) {
        JsonObjectOrdered obj;
        pos++; // {
        skipWs();
        if (pos < s.size() && s[pos] == '}') { pos++; return obj; }
        while (true) {
            skipWs();
            if (pos >= s.size() || s[pos] != '"') throw JsonException("string key expected", pos);
            std::string key = std::get<std::string>(readString());
            skipWs();
            if (pos >= s.size() || s[pos] != ':') throw JsonException("':' expected", pos);
            pos++;
            skipWs();
            obj.items.push_back({std::move(key), readValue(depth + 1)});
            skipWs();
            if (pos >= s.size()) throw JsonException("unexpected end inside the object", pos);
            char c = s[pos];
            if (c == ',') { pos++; continue; }
            if (c == '}') { pos++; return obj; }
            throw JsonException("',' or '}' expected", pos);
        }
    }

    JsonValue readArray(int depth) {
        JsonArray arr;
        pos++; // [
        skipWs();
        if (pos < s.size() && s[pos] == ']') { pos++; return arr; }
        while (true) {
            skipWs();
            arr.push_back(readValue(depth + 1));
            skipWs();
            if (pos >= s.size()) throw JsonException("unexpected end inside the array", pos);
            char c = s[pos];
            if (c == ',') { pos++; continue; }
            if (c == ']') { pos++; return arr; }
            throw JsonException("',' or ']' expected", pos);
        }
    }

    static int hexVal(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + c - 'a';
        if (c >= 'A' && c <= 'F') return 10 + c - 'A';
        return -1;
    }

    void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
        else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    }

    JsonValue readString() {
        pos++; // "
        std::string out;
        while (true) {
            if (pos >= s.size()) throw JsonException("unterminated string", pos);
            unsigned char c = (unsigned char)s[pos++];
            if (c == '"') return out;
            if (c == '\\') {
                if (pos >= s.size()) throw JsonException("incomplete escape", pos);
                char e = s[pos++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        if (pos + 4 > s.size()) throw JsonException("incomplete \\u sequence", pos);
                        unsigned cp = 0;
                        for (int i = 0; i < 4; i++) { int h = hexVal(s[pos+i]); if (h < 0) throw JsonException("invalid \\u sequence", pos); cp = (cp << 4) | h; }
                        pos += 4;
                        // surrogate pair
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 <= s.size() && s[pos] == '\\' && s[pos+1] == 'u') {
                            unsigned cp2 = 0; bool ok = true;
                            for (int i = 0; i < 4; i++) { int h = hexVal(s[pos+2+i]); if (h < 0) { ok = false; break; } cp2 = (cp2 << 4) | h; }
                            if (ok && cp2 >= 0xDC00 && cp2 <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + (cp2 - 0xDC00); pos += 6; }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: throw JsonException(std::string("unknown escape '\\") + e + "'", pos - 1);
                }
            } else {
                out += (char)c;
            }
        }
    }

    JsonValue readNumber() {
        size_t start = pos;
        bool isFloat = false;
        if (pos < s.size() && s[pos] == '-') pos++;
        while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') pos++;
        if (pos < s.size() && s[pos] == '.') { isFloat = true; pos++; while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') pos++; }
        if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) { isFloat = true; pos++; if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) pos++; while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') pos++; }
        std::string t = s.substr(start, pos - start);
        if (isFloat) {
            try { return std::stod(t); } catch (...) { throw JsonException("invalid number", start); }
        }
        try {
            size_t idx = 0; long long v = std::stoll(t, &idx);
            if (idx == t.size()) return v;
        } catch (...) {}
        try { return std::stod(t); } catch (...) { throw JsonException("invalid number", start); }
    }
};

void writeString(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof(buf), "\\u%04x", c); out += buf; }
                else out += (char)c;
        }
    }
    out += '"';
}

void writeValue(std::string& out, const JsonValue& v) {
    if (std::holds_alternative<JsonNull>(v)) { out += "null"; return; }
    if (auto p = std::get_if<bool>(&v)) { out += *p ? "true" : "false"; return; }
    if (auto p = std::get_if<long long>(&v)) { out += std::to_string(*p); return; }
    if (auto p = std::get_if<double>(&v)) {
        double d = *p;
        if (std::isnan(d) || std::isinf(d)) { out += "null"; return; }
        if (d == std::floor(d) && std::abs(d) < 1e15) { out += std::to_string((long long)d); return; }
        std::ostringstream oss; oss << std::setprecision(15) << d; out += oss.str(); return;
    }
    if (auto p = std::get_if<std::string>(&v)) { writeString(out, *p); return; }
    if (auto p = std::get_if<JsonArray>(&v)) {
        out += '['; bool first = true;
        for (auto& x : *p) { if (!first) out += ','; first = false; writeValue(out, x); }
        out += ']'; return;
    }
    if (auto p = std::get_if<JsonObjectOrdered>(&v)) {
        out += '{'; bool first = true;
        for (auto& kv : p->items) { if (!first) out += ','; first = false; writeString(out, kv.first); out += ':'; writeValue(out, kv.second); }
        out += '}'; return;
    }
}
} // namespace

JsonValue Json::parse(const std::string& text) {
    Parser p(text);
    p.skipWs();
    JsonValue v = p.readValue(0);
    p.skipWs();
    if (p.pos != text.size()) throw JsonException("unexpected content after the JSON value", p.pos);
    return v;
}

std::string Json::write(const JsonValue& v) { std::string out; writeValue(out, v); return out; }

} // namespace sm
