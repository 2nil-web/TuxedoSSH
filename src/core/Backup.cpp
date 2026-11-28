#include "core/Backup.h"
#include "i18n/I18n.h"

namespace sm {
std::string Backup::encode(const std::vector<JsonObjectOrdered>& profiles, const std::map<std::string,std::string>& knownHosts) {
    JsonObjectOrdered root;
    root.items.push_back({"app", std::string("TuxedoSSH")});
    root.items.push_back({"format", (long long)FORMAT});
    JsonArray parr;
    for (auto& p : profiles) parr.push_back(p);
    root.items.push_back({"profiles", parr});
    JsonObjectOrdered kh;
    for (auto& kv : knownHosts) kh.items.push_back({kv.first, kv.second});
    root.items.push_back({"knownHosts", kh});
    return Json::write(root);
}
Backup::Decoded Backup::decode(const std::string& text) {
    JsonValue root;
    try { root = Json::parse(text); } catch (...) { throw std::invalid_argument(_("This file is not a TuxedoSSH backup")); }
    if (!root.isObject()) throw std::invalid_argument(_("This file is not a TuxedoSSH backup"));
    auto& o = *root.asObject();
    auto app = o.get("app"); if (!app || !app->isString() || *app->asString() != "TuxedoSSH") throw std::invalid_argument(_("This file is not a TuxedoSSH backup"));
    int format = 0; if (auto f = o.get("format"); f && f->isNumber()) format = (int)f->asNumber();
    if (format < 1 || format > FORMAT) throw std::invalid_argument(std::string(_("Unsupported backup format (version ")) + std::to_string(format) + _("): update the application"));
    Decoded d;
    if (auto pv = o.get("profiles"); pv && pv->isArray()) {
        for (auto& e : *pv->asArray()) if (e.isObject()) d.profiles.push_back(*e.asObject());
    }
    if (auto hv = o.get("knownHosts"); hv && hv->isObject()) {
        for (auto& kv : hv->asObject()->items) if (kv.second.isString()) d.knownHosts[kv.first] = *kv.second.asString();
    }
    return d;
}
} // namespace sm
