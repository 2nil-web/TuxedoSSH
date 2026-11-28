#include "core/Widgets.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace sm {

std::optional<std::string> Fields::display(const JsonValue& v) {
    if (std::holds_alternative<JsonNull>(v)) return std::nullopt;
    if (auto p = std::get_if<std::string>(&v)) return *p;
    if (auto p = std::get_if<bool>(&v)) return *p ? std::string("true") : std::string("false");
    if (auto p = std::get_if<long long>(&v)) return std::to_string(*p);
    if (auto p = std::get_if<double>(&v)) {
        double d = *p;
        if (d == std::floor(d) && std::abs(d) < 1e15) return std::to_string((long long)d);
        // match JS-like toString roughly
        std::ostringstream oss; oss << d; return oss.str();
    }
    return Json::write(v);
}

std::string Fields::str(const JsonObjectOrdered& m, const std::string& key, const std::string& def) {
    auto v = m.get(key);
    if (!v) return def;
    return display(*v).value_or(def);
}
bool Fields::boolean(const JsonObjectOrdered& m, const std::string& key, bool def) {
    auto v = m.get(key);
    if (!v) return def;
    if (auto b = v->asBool()) return *b;
    return def;
}
std::optional<double> Fields::num(const JsonObjectOrdered& m, const std::string& key) {
    auto v = m.get(key);
    if (!v) return std::nullopt;
    if (v->isNumber()) return v->asNumber();
    return std::nullopt;
}

static std::string toLower(std::string s){ for(char& c:s) c=(char)std::tolower((unsigned char)c); return s; }

std::vector<WidgetPtr> WidgetParser::widgetsOf(const JsonObjectOrdered& block) {
    auto wv = block.get("widgets");
    if (!wv || !wv->isArray()) {
        if (block.has("type")) return {parse(block)};
        return {};
    }
    std::vector<WidgetPtr> out;
    for (auto& e : *wv->asArray()) {
        if (e.isObject()) out.push_back(parse(*e.asObject()));
        else out.push_back(std::make_shared<UnknownW>("?"));
    }
    return out;
}

static std::optional<Option> parseOption(const JsonValue& o) {
    if (o.isNull()) return std::nullopt;
    if (o.isObject()) {
        auto& m = *o.asObject();
        std::string value = Fields::str(m, "value", Fields::str(m, "label"));
        return Option{Fields::str(m, "label", value), value};
    }
    auto d = Fields::display(o);
    if (!d) return std::nullopt;
    return Option{*d, *d};
}

static std::vector<std::pair<std::string,std::string>> parseKv(const JsonValue* items) {
    std::vector<std::pair<std::string,std::string>> out;
    if (!items) return out;
    if (items->isObject()) {
        for (auto& kv : items->asObject()->items) out.push_back({kv.first, Fields::display(kv.second).value_or("")});
        return out;
    }
    if (items->isArray()) {
        for (auto& e : *items->asArray()) {
            if (e.isObject()) { auto& m = *e.asObject(); out.push_back({Fields::str(m,"k"), Fields::str(m,"v")}); }
            else if (e.isArray()) { auto& a = *e.asArray(); out.push_back({a.size()>0?Fields::display(a[0]).value_or(""):"", a.size()>1?Fields::display(a[1]).value_or(""):""}); }
        }
    }
    return out;
}

WidgetPtr WidgetParser::parse(const JsonObjectOrdered& m) {
    std::string typ = toLower(Fields::str(m, "type"));
    if (typ == "text") return std::make_shared<TextW>(Fields::str(m,"text"), toLower(Fields::str(m,"style","normal")));
    if (typ == "divider") return std::make_shared<DividerW>();
    if (typ == "table") {
        auto t = std::make_shared<TableW>();
        if (auto c = m.get("columns"); c && c->isArray()) for (auto& x : *c->asArray()) t->columns.push_back(Fields::display(x).value_or(""));
        if (auto r = m.get("rows"); r && r->isArray()) for (auto& row : *r->asArray()) {
            std::vector<std::string> rr;
            if (row.isArray()) for (auto& x : *row.asArray()) rr.push_back(Fields::display(x).value_or(""));
            else rr.push_back(Fields::display(row).value_or(""));
            t->rows.push_back(std::move(rr));
        }
        return t;
    }
    if (typ == "kv") { auto k = std::make_shared<KvW>(); k->items = parseKv(m.get("items")); return k; }
    if (typ == "button") {
        auto b = std::make_shared<ButtonW>();
        b->label = Fields::str(m, "label");
        b->id = Fields::str(m, "id", b->label);
        if (b->label.empty()) b->label = b->id;
        if (m.has("send")) b->send = Fields::str(m, "send");
        b->newline = Fields::boolean(m, "newline", true);
        b->style = toLower(Fields::str(m, "style", "primary"));
        if (auto cv = m.get("confirm")) {
            if (cv->isNull() || (cv->isBool() && !*cv->asBool())) { /* no confirm */ }
            else if (cv->isBool() && *cv->asBool()) b->confirm = std::string("");
            else b->confirm = Fields::display(*cv);
        }
        if (auto iv = m.get("icon"); iv && iv->isString()) b->icon = Icons::parse(*iv->asString());
        return b;
    }
    if (typ == "input") {
        auto i = std::make_shared<InputW>();
        i->id = Fields::str(m,"id"); i->label = Fields::str(m,"label"); i->placeholder = Fields::str(m,"placeholder");
        i->defaultValue = Fields::str(m,"default"); i->secret = Fields::boolean(m,"secret"); i->numeric = Fields::boolean(m,"numeric");
        return i;
    }
    if (typ == "select") {
        auto s = std::make_shared<SelectW>();
        s->id = Fields::str(m,"id"); s->label = Fields::str(m,"label"); s->defaultValue = Fields::str(m,"default");
        if (auto ov = m.get("options"); ov && ov->isArray()) for (auto& o : *ov->asArray()) if (auto op = parseOption(o)) s->options.push_back(*op);
        return s;
    }
    if (typ == "checkbox") { auto c = std::make_shared<CheckboxW>(); c->id=Fields::str(m,"id"); c->label=Fields::str(m,"label"); c->defaultValue=Fields::boolean(m,"default"); return c; }
    if (typ == "progress") {
        auto p = std::make_shared<ProgressW>();
        p->label = Fields::str(m,"label"); p->text = Fields::str(m,"text");
        auto v = Fields::num(m,"value");
        if (!v) { auto pct = Fields::num(m,"percent"); if (pct) v = *pct / 100.0; }
        if (v) p->fraction = (float)std::clamp(*v, 0.0, 1.0);
        return p;
    }
    return std::make_shared<UnknownW>(typ);
}

std::string Responses::hello() {
    JsonObjectOrdered o; o.items = {{"event","hello"},{"app","TuxedoSSH"},{"protocol",(long long)PROTOCOL}};
    return Json::write(o) + "\n";
}
std::string Responses::click(const std::string& screenId, const std::string& buttonId, const JsonValue& values) {
    JsonObjectOrdered o; o.items = {{"event","click"},{"screen",screenId},{"button",buttonId},{"values",values}};
    return Json::write(o) + "\n";
}
std::string Responses::valueKey(const std::string& screenId, const std::string& widgetId) { return screenId + "/" + widgetId; }

JsonValue Responses::collectValues(const Screen& screen, const std::map<std::string,std::string>& stored) {
    JsonObjectOrdered out;
    for (auto& w : screen.widgets) {
        if (auto i = std::dynamic_pointer_cast<InputW>(w)) {
            if (!i->id.empty()) { auto it = stored.find(valueKey(screen.id, i->id)); out.items.push_back({i->id, it!=stored.end()?JsonValue(it->second):JsonValue(i->defaultValue)}); }
        } else if (auto s = std::dynamic_pointer_cast<SelectW>(w)) {
            if (!s->id.empty()) { auto it = stored.find(valueKey(screen.id, s->id)); out.items.push_back({s->id, it!=stored.end()?JsonValue(it->second):JsonValue(s->effectiveDefault())}); }
        } else if (auto c = std::dynamic_pointer_cast<CheckboxW>(w)) {
            if (!c->id.empty()) { auto it = stored.find(valueKey(screen.id, c->id)); bool val = it!=stored.end() ? (it->second=="true") : c->defaultValue; out.items.push_back({c->id, val}); }
        }
    }
    return out;
}

} // namespace sm
