#include "core/KeyFormat.h"
#include "core/Base64.h"
#include <algorithm>
#include <cctype>
#include <cstdint>

namespace sm {

static bool contains(const std::string& s, const std::string& n) { return s.find(n) != std::string::npos; }

bool KeyFormat::isEncrypted(const std::string& pem) {
    if (contains(pem, "-----BEGIN ENCRYPTED PRIVATE KEY-----")) return true;
    // Proc-Type: 4,ENCRYPTED (case insensitive, spaces)
    {
        std::string low; low.reserve(pem.size());
        for (char c : pem) low += (char)std::tolower((unsigned char)c);
        // crude check: "proc-type" and "4,encrypted"
        if (contains(low, "proc-type") && contains(low, "4,encrypted")) return true;
    }
    const std::string OB = "-----BEGIN OPENSSH PRIVATE KEY-----";
    const std::string OE = "-----END OPENSSH PRIVATE KEY-----";
    if (contains(pem, OB)) {
        auto s = pem.find(OB) + OB.size();
        auto e = pem.find(OE, s);
        std::string body = pem.substr(s, (e == std::string::npos ? pem.size() : e) - s);
        std::string b64;
        for (char c : body) if (!std::isspace((unsigned char)c)) b64 += c;
        // decode prefix
        std::string pref = b64.substr(0, (size_t)(96 - (96 % 4)));
        auto b = Base64::decode(pref);
        const std::string magic = "openssh-key-v1";
        if (b.size() < magic.size() + 1 + 4) return true;
        for (size_t i = 0; i < magic.size(); i++) if (b[i] != (uint8_t)magic[i]) return true;
        if (b[magic.size()] != 0) return true;
        size_t p2 = magic.size() + 1;
        uint32_t len = ((uint32_t)b[p2] << 24) | ((uint32_t)b[p2+1] << 16) | ((uint32_t)b[p2+2] << 8) | (uint32_t)b[p2+3];
        p2 += 4;
        if (len > 64 || p2 + len > b.size()) return true;
        std::string cipher(b.begin() + p2, b.begin() + p2 + len);
        return cipher != "none";
    }
    // PEM / PKCS#8 clear: contains PRIVATE KEY----- but not ENCRYPTED
    return !contains(pem, "PRIVATE KEY-----");
}

} // namespace sm
