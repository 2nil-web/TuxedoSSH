#include "data/Store.h"
#include "i18n/I18n.h"
#include "core/Backup.h"
#include "core/IconStyle.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace sm {

static std::string homeDir() {
#if defined(_WIN32)
    // Sous Windows, la référence est USERPROFILE (HOME peut être défini par
    // MSYS2/Cygwin et pointer ailleurs). HOME reste un repli si besoin.
    if (const char* h = std::getenv("USERPROFILE"); h && *h) return h;
#endif
    if (const char* h = std::getenv("HOME"); h && *h) return h;
    return ".";
}

Store::Store(std::string dir) {
    if (dir.empty()) dir = (fs::path(homeDir()) / ".config" / "tuxssh").string();
    baseDir = dir;
    fs::create_directories(baseDir);
    fs::create_directories(keysDir());
}

std::string Store::keysDir() const { return baseDir + "/keys"; }
std::string Store::profilesPath() const { return baseDir + "/profiles.json"; }
std::string Store::settingsPath() const { return baseDir + "/settings.json"; }
std::string Store::knownHostsPath() const { return baseDir + "/known_hosts.json"; }

std::string Store::readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::ostringstream ss; ss << f.rdbuf();
    return ss.str();
}
bool Store::writeFile(const std::string& path, const std::string& content) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << content;
    return true;
}
bool Store::fileExists(const std::string& path) { return fs::exists(path); }

std::string Store::genId() {
    static std::mt19937_64 rng{std::random_device{}()};
    static const char* hex = "0123456789abcdef";
    std::string s(32, '0');
    for (int i = 0; i < 32; i++) s[i] = hex[rng() % 16];
    return s;
}

static WindowPosition readWindowPosition(const JsonObjectOrdered& o) {
    WindowPosition p;
    const JsonValue* x = o.get("x");
    const JsonValue* y = o.get("y");
    if (x && y && x->isNumber() && y->isNumber()) {
        p.x = (int)x->asNumber(0);
        p.y = (int)y->asNumber(0);
        p.valid = true;
    }
    const JsonValue* w = o.get("w");
    const JsonValue* h = o.get("h");
    if (w && h && w->isNumber() && h->isNumber()) {
        p.w = (int)w->asNumber(0);
        p.h = (int)h->asNumber(0);
    }
    const JsonValue* mode = o.get("mode");
    if (mode && mode->isString()) {
        const std::string value = *mode->asString();
        if (value == "fullscreen" || value == "full-screen") p.mode = "full-screen";
        else if (value == "full-height") p.mode = "maximized-height";
        else if (value == "maximized") p.mode = "maximized-screen";
        else if (value == "maximized-vertical") p.mode = "maximized-height";
        else if (value == "maximized-height" || value == "maximized-screen") p.mode = value;
        else if (value == "minimized" || value == "normal") p.mode = value;
    }
    return p;
}

static JsonValue writeWindowPosition(const WindowPosition& p) {
    JsonObjectOrdered o;
    o.items = {{"x",(long long)p.x},{"y",(long long)p.y},{"w",(long long)p.w},{"h",(long long)p.h},
               {"mode",p.mode}};
    return o;
}

static std::string sanitizeLanguage(const std::string& code) {
    for (const auto& l : tuxssh::i18n::availableLanguages())
        if (code == l.code) return code;
    return "system";
}

std::vector<Profile> Store::loadProfiles() {
    std::vector<Profile> out;
    std::string txt = readFile(profilesPath());
    if (txt.empty()) return out;
    try {
        JsonValue v = Json::parse(txt);
        if (!v.isArray()) return out;
        for (auto& e : *v.asArray()) {
            if (!e.isObject()) continue;
            auto& m = *e.asObject();
            Profile p;
            if (auto x=m.get("id"); x&&x->isString()) p.id=*x->asString(); else continue;
            if (auto x=m.get("name"); x&&x->isString()) p.name=*x->asString();
            if (auto x=m.get("host"); x&&x->isString()) p.host=*x->asString();
            if (auto x=m.get("port"); x&&x->isNumber()) p.port=(int)x->asNumber(22);
            if (auto x=m.get("user"); x&&x->isString()) p.user=*x->asString();
            if (auto x=m.get("useKey"); x&&x->isBool()) p.useKey=*x->asBool();
            if (auto x=m.get("keyFile"); x&&x->isString()) p.keyFile=*x->asString();
            if (auto x=m.get("keyLabel"); x&&x->isString()) p.keyLabel=*x->asString();
            if (auto x=m.get("startCommand"); x&&x->isString()) p.startCommand=*x->asString();
            if (auto x=m.get("icon"); x&&x->isString()) p.icon=IconStyle::sanitize(*x->asString());
            if (auto x=m.get("iconColor"); x&&x->isNumber()) p.iconColor=(int)x->asNumber(-1);
            if (auto x=m.get("json5"); x&&x->isBool()) p.json5=*x->asBool();
            out.push_back(std::move(p));
        }
    } catch (...) {}
    return out;
}

void Store::saveProfiles(const std::vector<Profile>& list) {
    JsonArray arr;
    for (auto& p : list) {
        JsonObjectOrdered o;
        o.items = {{"id",p.id},{"name",p.name},{"host",p.host},{"port",(long long)p.port},{"user",p.user},
                   {"useKey",p.useKey},{"keyFile", p.keyFile.empty()?JsonValue(JsonNull{}):JsonValue(p.keyFile)},
                   {"keyLabel", p.keyLabel.empty()?JsonValue(JsonNull{}):JsonValue(p.keyLabel)},
                   {"startCommand",p.startCommand},{"icon",p.icon},{"iconColor",(long long)p.iconColor},
                   {"json5", p.json5 ? JsonValue(*p.json5) : JsonValue(JsonNull{})}};
        arr.push_back(o);
    }
    writeFile(profilesPath(), Json::write(arr));
}

Settings Store::loadSettings() {
    Settings s;
    std::string txt = readFile(settingsPath());
    if (txt.empty()) return s;
    try {
        JsonValue v = Json::parse(txt);
        if (!v.isObject()) return s;
        auto& m = *v.asObject();
        if (auto x=m.get("autoSwitchSeconds"); x&&x->isNumber()) s.autoSwitchSeconds=(int)x->asNumber(s.autoSwitchSeconds);
        if (auto x=m.get("returnOnJson"); x&&x->isBool()) s.returnOnJson=*x->asBool();
        if (auto x=m.get("json5"); x&&x->isBool()) s.json5=*x->asBool();
        if (auto x=m.get("fontSize"); x&&x->isNumber()) s.fontSize=(int)x->asNumber(s.fontSize);
        if (auto x=m.get("ptyCols"); x&&x->isNumber()) s.ptyCols=(int)x->asNumber(s.ptyCols);
        if (auto x=m.get("viewMode"); x&&x->isString()) s.viewMode=*x->asString();
        if (auto x=m.get("language"); x&&x->isString()) s.language=sanitizeLanguage(*x->asString());
        if (auto w=m.get("windows"); w&&w->isObject()) {
            auto& wm = *w->asObject();
            if (auto x=wm.get("main"); x&&x->isObject()) s.mainWindow = readWindowPosition(*x->asObject());
            if (auto x=wm.get("sessions"); x&&x->isObject()) {
                for (auto& kv : x->asObject()->items)
                    if (kv.second.isObject()) s.sessionWindows[kv.first] = readWindowPosition(*kv.second.asObject());
            }
        }
    } catch (...) {}
    return s;
}

void Store::saveSettings(const Settings& s) {
    JsonObjectOrdered o;
    o.items = {{"autoSwitchSeconds",(long long)s.autoSwitchSeconds},{"returnOnJson",s.returnOnJson},
               {"json5",s.json5},
               {"fontSize",(long long)s.fontSize},{"ptyCols",(long long)s.ptyCols},{"viewMode",s.viewMode},
               {"language",sanitizeLanguage(s.language)}};
    JsonObjectOrdered windows;
    if (s.mainWindow.valid) windows.set("main", writeWindowPosition(s.mainWindow));
    JsonObjectOrdered sessions;
    for (auto& kv : s.sessionWindows)
        if (kv.second.valid) sessions.set(kv.first, writeWindowPosition(kv.second));
    if (!sessions.items.empty()) windows.set("sessions", sessions);
    if (!windows.items.empty()) o.items.push_back({"windows", windows});
    writeFile(settingsPath(), Json::write(o));
}

std::map<std::string,std::string> Store::readKnownHosts() {
    std::map<std::string,std::string> m;
    std::string txt = readFile(knownHostsPath());
    if (txt.empty()) return m;
    try { JsonValue v = Json::parse(txt); if (v.isObject()) for (auto& kv : v.asObject()->items) if (kv.second.isString()) m[kv.first]=*kv.second.asString(); } catch(...) {}
    return m;
}
void Store::writeKnownHosts(const std::map<std::string,std::string>& m) {
    JsonObjectOrdered o; for (auto& kv : m) o.items.push_back({kv.first, kv.second}); writeFile(knownHostsPath(), Json::write(o));
}
std::string Store::knownHost(const std::string& hostPort) { auto m = readKnownHosts(); auto it=m.find(hostPort); return it==m.end()?std::string():it->second; }
void Store::saveKnownHost(const std::string& hostPort, const std::string& value) { auto m=readKnownHosts(); m[hostPort]=value; writeKnownHosts(m); }

std::pair<std::string,std::string> Store::importKeyFile(const std::string& path) {
    std::string data = readFile(path);
    if (data.empty()) throw std::runtime_error(_("Cannot read key file"));
    if (data.size() > 65536) throw std::runtime_error(_("Key file too big"));
    if (data.find("PRIVATE KEY") == std::string::npos) throw std::runtime_error(_("Not a private key"));
    std::string name = genId();
    writeFile(keysDir() + "/" + name, data);
    std::string label = fs::path(path).filename().string();
    if (label.empty()) label = _("key");
    return {name, label};
}

std::string Store::readKey(const std::string& name) {
    if (name.find('/')!=std::string::npos || name.find('\\')!=std::string::npos) throw std::runtime_error(_("Invalid key name"));
    std::string p = keysDir() + "/" + name;
    std::string d = readFile(p);
    if (d.empty()) throw std::runtime_error(_("Key file missing"));
    return d;
}
void Store::deleteKey(const std::string& name) {
    if (name.find('/')!=std::string::npos || name.find('\\')!=std::string::npos) return;
    std::error_code ec; fs::remove(keysDir() + "/" + name, ec);
}
std::string Store::duplicateKey(const std::string& name) {
    if (name.find('/')!=std::string::npos || name.find('\\')!=std::string::npos) return {};
    std::string src = keysDir() + "/" + name;
    if (!fileExists(src)) return {};
    std::string copy = genId();
    std::error_code ec; fs::copy_file(src, keysDir() + "/" + copy, ec);
    if (ec) return {};
    return copy;
}

std::string Store::exportBackup(const std::vector<Profile>& profiles, bool includeKeys) {
    std::vector<JsonObjectOrdered> maps;
    for (auto& p : profiles) {
        JsonObjectOrdered m;
        m.items = {{"id",p.id},{"name",p.name},{"host",p.host},{"port",(long long)p.port},{"user",p.user},{"useKey",p.useKey},
                   {"keyLabel", p.keyLabel.empty()?JsonValue(JsonNull{}):JsonValue(p.keyLabel)},
                   {"startCommand",p.startCommand},{"icon",p.icon},{"iconColor",(long long)p.iconColor},
                   {"json5", p.json5 ? JsonValue(*p.json5) : JsonValue(JsonNull{})}};
        if (includeKeys && !p.keyFile.empty()) { try { m.items.push_back({"keyData", readKey(p.keyFile)}); } catch(...) {} }
        maps.push_back(std::move(m));
    }
    return Backup::encode(maps, readKnownHosts());
}

Store::ImportResult Store::importBackup(const std::string& text, const std::vector<Profile>& existing) {
    auto d = Backup::decode(text);
    ImportResult r;
    r.profiles = existing;
    std::vector<std::string> ids;
    for (auto& p : existing) ids.push_back(p.id);
    auto hasId = [&](const std::string& id){ return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    for (auto& m : d.profiles) {
        std::string id; if (auto x=m.get("id"); x&&x->isString()) id=*x->asString(); else id=genId();
        if (hasId(id)) { r.skipped++; continue; }
        std::string keyData; if (auto x=m.get("keyData"); x&&x->isString()) keyData=*x->asString();
        std::string keyFile;
        if (!keyData.empty() && keyData.find("PRIVATE KEY") != std::string::npos) { keyFile = genId(); writeFile(keysDir()+"/"+keyFile, keyData); }
        bool useKey = false; if (auto x=m.get("useKey"); x&&x->isBool()) useKey=*x->asBool();
        if (useKey && keyFile.empty()) r.keysMissing++;
        Profile p; p.id=id; p.useKey=useKey; p.keyFile=keyFile;
        if (auto x=m.get("name"); x&&x->isString()) p.name=*x->asString();
        if (auto x=m.get("host"); x&&x->isString()) p.host=*x->asString();
        if (auto x=m.get("port"); x&&x->isNumber()) p.port=(int)x->asNumber(22);
        if (auto x=m.get("user"); x&&x->isString()) p.user=*x->asString();
        if (auto x=m.get("keyLabel"); x&&x->isString() && !keyFile.empty()) p.keyLabel=*x->asString();
        if (auto x=m.get("startCommand"); x&&x->isString()) p.startCommand=*x->asString();
        if (auto x=m.get("icon"); x&&x->isString()) p.icon=IconStyle::sanitize(*x->asString());
        if (auto x=m.get("iconColor"); x&&x->isNumber()) p.iconColor=(int)x->asNumber(-1);
        if (auto x=m.get("json5"); x&&x->isBool()) p.json5=*x->asBool();
        r.profiles.push_back(std::move(p));
        ids.push_back(id);
        r.added++;
    }
    if (!d.knownHosts.empty()) {
        auto known = readKnownHosts();
        for (auto& kv : d.knownHosts) if (known.find(kv.first)==known.end()) known[kv.first]=kv.second;
        writeKnownHosts(known);
    }
    saveProfiles(r.profiles);
    return r;
}

} // namespace sm
