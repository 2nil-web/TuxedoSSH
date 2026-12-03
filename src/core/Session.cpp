#include "core/Session.h"
#include "core/Icons.h"
#include <chrono>
#include <algorithm>
#include <fstream>
#include <sstream>

namespace sm {

void AutoSwitch::onConnected(long long now) { tab = ViewTab::INTERPRETED; baseline = now; armed = true; }
bool AutoSwitch::onValidBlock(long long now) {
    baseline = now; armed = true;
    if (tab == ViewTab::RAW && returnOnJson) { tab = ViewTab::INTERPRETED; return true; }
    return false;
}
void AutoSwitch::onUserActivity(long long now) { baseline = now; armed = true; }
void AutoSwitch::onManualSelect(ViewTab t, long long now) { tab = t; baseline = now; armed = true; }
bool AutoSwitch::tick(long long now) {
    if (tab == ViewTab::INTERPRETED && armed && timeoutMs > 0 && now - baseline >= timeoutMs) { tab = ViewTab::RAW; armed = false; return true; }
    return false;
}

static long long defaultClock() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static std::string toLower(std::string s){ for(char& c:s) c=(char)std::tolower((unsigned char)c); return s; }

// Les widgets peuvent être imbriqués dans des conteneurs column/row/stack.
// La recherche doit donc être récursive pour les événements comme pour les clics.
static const Widget* findWidget(const Screen& screen, const std::string& id) {
    if (id.empty()) return nullptr;
    const Widget* found = nullptr;
    auto walk = [&](const std::vector<WidgetPtr>& widgets, auto&& self) -> void {
        for (auto& w : widgets) {
            if (w && w->id == id) { found = w.get(); return; }
            if (auto c = std::dynamic_pointer_cast<ContainerW>(w)) {
                self(c->children, self);
                if (found) return;
            }
        }
    };
    walk(screen.widgets, walk);
    return found;
}

SessionModel::SessionModel(long long timeoutMs, bool returnOnJson, bool json5, int maxLines, std::function<long long()> clock, CoreText text)
    : terminal(maxLines), autoSwitch(timeoutMs, returnOnJson), json5_(json5),
      clock(clock ? std::move(clock) : std::function<long long()>(defaultClock)), text(std::move(text)) {}

long long SessionModel::now() { return clock(); }

void SessionModel::onConnected() { std::lock_guard<std::mutex> lk(mtx); autoSwitch.onConnected(now()); dirty = true; }
void SessionModel::configure(long long timeoutMs, bool returnOnJson, bool json5) {
    std::lock_guard<std::mutex> lk(mtx);
    autoSwitch.timeoutMs = timeoutMs;
    autoSwitch.returnOnJson = returnOnJson;
    json5_ = json5;
}
void SessionModel::selectTab(ViewTab t) { std::lock_guard<std::mutex> lk(mtx); autoSwitch.onManualSelect(t, now()); dirty = true; }
void SessionModel::userActivity() { std::lock_guard<std::mutex> lk(mtx); autoSwitch.onUserActivity(now()); }
void SessionModel::tick() { std::lock_guard<std::mutex> lk(mtx); if (autoSwitch.tick(now())) dirty = true; }
bool SessionModel::consumeDirty() { std::lock_guard<std::mutex> lk(mtx); bool d = dirty; dirty = false; return d; }

Screen* SessionModel::findScreen(const std::string& id) {
    auto it = screens.find(id);
    return it == screens.end() ? nullptr : &it->second;
}
void SessionModel::putScreen(const Screen& s, bool isNew) {
    screens[s.id] = s;
    if (isNew) screenOrder.push_back(s.id);
}
void SessionModel::removeScreen(const std::string& id) {
    screens.erase(id);
    screenOrder.erase(std::remove(screenOrder.begin(), screenOrder.end(), id), screenOrder.end());
}

Viewport SessionModel::viewport() const {
    std::lock_guard<std::mutex> lk(mtx);
    return viewport_;
}

std::vector<std::string> SessionModel::setViewport(int width, int height) {
    std::lock_guard<std::mutex> lk(mtx);
    int w = std::max(0, width), h = std::max(0, height);
    std::string bp = breakpointOf(w);
    bool changed = viewport_.width != w || viewport_.height != h || viewport_.breakpoint != bp;
    if (!changed) return {};
    std::string oldBp = viewport_.breakpoint;
    viewport_ = Viewport{w, h, bp};
    dirty = true;
    std::vector<std::string> replies;
    if (oldBp != bp) {
        for (const auto& id : screenOrder) {
            Screen* s = findScreen(id);
            if (!s) continue;
            std::string stamp = isoNow();
            dispatch(id, "resize", "", JsonValue(bp), replies);
            s = findScreen(id);
            replies.push_back(Responses::resize(bp, s ? screenValues(*s) : JsonValue(JsonObjectOrdered{}),
                                                 viewport_, stamp));
        }
    }
    return replies;
}

static Screen renderScreen(const Screen& s, const JsonObjectOrdered& state, const JsonValue& values,
                           const std::string& breakpoint) {
    JsonObjectOrdered emptyEvent;
    Screen out = s;
    out.breakpoint = breakpoint;
    out.widgets.clear();
    std::vector<std::string> order;
    std::vector<WidgetPtr> sorted = s.widgets;
    std::stable_sort(sorted.begin(), sorted.end(), [&](const WidgetPtr& a, const WidgetPtr& b) {
        return WidgetParser::orderAt(*a, breakpoint, 0) < WidgetParser::orderAt(*b, breakpoint, 0);
    });
    for (auto& w : sorted) {
        if (!WidgetParser::visibleAt(*w, breakpoint)) continue;
        WidgetPtr copy(w->clone());
        TuxJson::interpolateWidget(copy, state, *values.asObject(), emptyEvent);
        if (auto c = std::dynamic_pointer_cast<ContainerW>(copy)) {
            std::vector<WidgetPtr> children;
            std::stable_sort(c->children.begin(), c->children.end(), [&](const WidgetPtr& a, const WidgetPtr& b) {
                return WidgetParser::orderAt(*a, breakpoint, 0) < WidgetParser::orderAt(*b, breakpoint, 0);
            });
            for (auto& child : c->children)
                if (WidgetParser::visibleAt(*child, breakpoint)) { TuxJson::interpolateWidget(child, state, *values.asObject(), emptyEvent); children.push_back(child); }
            c->children = children;
        }
        out.widgets.push_back(copy);
    }
    if (s.title) out.title = Interpolation::substitute(*s.title, state, *values.asObject(), emptyEvent);
    return out;
}

UiSnapshot SessionModel::snapshot() {
    std::lock_guard<std::mutex> lk(mtx);
    UiSnapshot snap;
    snap.lines = terminal.snapshot();
    snap.tab = autoSwitch.tab;
    snap.focusSeq = focusSeq;
    snap.focusId = focusId;
    snap.version = version;
    snap.viewport = viewport_;
    JsonObjectOrdered emptyEvent;
    for (auto& id : screenOrder) {
        auto it = screens.find(id);
        if (it == screens.end()) continue;
        snap.screens.push_back(renderScreen(it->second, it->second.state, screenValues(it->second),
                                            viewport_.breakpoint));
    }
    return snap;
}

void SessionModel::focus(const std::string& id) { focusSeq++; focusId = id; }

FeedResult SessionModel::feed(const char* data, int n) {
    std::lock_guard<std::mutex> lk(mtx);
    FeedResult r;
    exitRequest.reset();
    auto events = parser.feed(std::string(data, data + n));
    for (auto& e : events) {
        if (auto t = std::get_if<StreamText>(&e)) terminal.write(t->text);
        else if (auto b = std::get_if<StreamBlock>(&e)) {
            if (exitRequest) continue; // a block with exit was seen: ignore later blocks in this batch
            handleBlock(b->json, r.replies, r.resetScreens);
        }
        else if (auto o = std::get_if<StreamOverflow>(&e)) terminal.write("\r\n[TuxedoSSH] " + text.blockTooLarge(o->size) + "\r\n");
        else if (auto i = std::get_if<StreamInvalid>(&e)) terminal.write("\r\n[TuxedoSSH] " + i->reason + "\r\n");
    }
    dirty = true;
    version++;
    r.exit = exitRequest;
    return r;
}

void SessionModel::reportInvalid(const std::string& msg, const std::string& json, std::vector<std::string>& replies) {
    terminal.write("\r\n[TuxedoSSH] " + text.invalidBlockLog(msg) + "\r\n");
    std::string snippet = json.size() > 300 ? json.substr(0,300) + "…" : json;
    bool isNew = (findScreen("_erreur") == nullptr);
    Screen s; s.id = "_erreur"; s.title = text.invalidBlockTitle;
    s.widgets.push_back(std::make_shared<TextW>(msg, "error"));
    s.widgets.push_back(std::make_shared<TextW>(snippet, "code"));
    putScreen(s, isNew);
    if (isNew) focus("_erreur");
    replies.push_back(Responses::error("_erreur", msg, JsonValue(JsonObjectOrdered{}), viewport_));
}

void SessionModel::handleBlock(const std::string& json, std::vector<std::string>& replies,
                               std::vector<std::string>& resets, bool forceJson5) {
    JsonValue root;
    try { root = Json::parse(json, json5_ || forceJson5); }
    catch (const JsonException& e) { reportInvalid(e.what(), json, replies); return; }
    if (!root.isObject()) { reportInvalid(text.mustBeObject, json, replies); return; }
    auto& obj = *root.asObject();

    if (autoSwitch.onValidBlock(now())) dirty = true;
    removeScreen("_erreur");

    if (auto pv = obj.get("ping"); pv && pv->isBool() && *pv->asBool())
        replies.push_back(Responses::hello(viewport_));

    if (auto ev = obj.get("exit")) {
        if (ev->isBool() && *ev->asBool()) { if (!exitRequest) exitRequest = ExitKind::SESSION; }
        else if (ev->isString()) {
            std::string v = toLower(*ev->asString());
            if (v == "app") exitRequest = ExitKind::APP;
            else if (v == "session" && !exitRequest) exitRequest = ExitKind::SESSION;
        }
    }
    if (exitRequest) return; // exit is sent last: no other part of the block is applied

    std::string id = Fields::str(obj, "id", "main"); if (id.empty()) id = "main";
    std::string mode = toLower(Fields::str(obj, "mode", "replace"));
    if (Fields::boolean(obj, "reset")) { resets.push_back(id); clearValues(id); }

    if (mode == "clear") {
        if (auto s = findScreen(id)) {
            JsonValue vals = screenValues(*s);
            auto d = dispatch(id, "unmount", "", JsonValue(JsonNull{}), replies);
            removeScreen(id); clearValues(id);
            replies.push_back(Responses::unmount(id, d.prevented ? vals : vals, viewport_));
        }
        return;
    }
    if (!obj.has("widgets") && !obj.has("type")) return;

    applyUpdate(id, obj, replies, &mode);
    Screen* s = findScreen(id);
    if (!s) return;
    if (!Fields::boolean(obj, "reset")) syncDefaults(id);
    dispatch(id, "mount", "", JsonValue(JsonNull{}), replies);
    replies.push_back(Responses::mount(id, screenValues(*findScreen(id)), viewport_));
    focus(id);
}

void SessionModel::applyUpdate(const std::string& id, const JsonObjectOrdered& patch,
                               std::vector<std::string>& , const std::string* forcedMode) {
    Screen* old = findScreen(id);
    JsonObjectOrdered oldDocument = old ? old->document : JsonObjectOrdered{};
    std::vector<JsonValue> docs = WidgetParser::documentsOf(patch);
    std::string mode = forcedMode ? *forcedMode : toLower(Fields::str(patch, "mode", "replace"));
    std::vector<JsonValue> mergedDocs;
    if (mode == "append" && old) { mergedDocs = old->widgetDocs; mergedDocs.insert(mergedDocs.end(), docs.begin(), docs.end()); }
    else if (mode == "update" && old) {
        mergedDocs = old->widgetDocs;
        for (auto& p : docs) {
            std::string pid = p.isObject() ? Fields::str(*p.asObject(), "id") : "";
            bool found = false;
            if (!pid.empty()) for (auto& d : mergedDocs) {
                if (d.isObject() && Fields::str(*d.asObject(), "id") == pid) {
                    JsonObjectOrdered m = *d.asObject();
                    if (p.asObject()) for (auto& kv : p.asObject()->items) {
                        if (kv.first == "icon" && !kv.second.isNull() && kv.second.isString() &&
                            !Icons::parse(*kv.second.asString())) continue; // keep previous valid icon
                        m.set(kv.first, kv.second);
                    }
                    d = JsonValue(m); found = true; break;
                }
            }
            if (!found) mergedDocs.push_back(p);
        }
    } else mergedDocs = docs;

    Screen ns;
    ns.id = id;
    ns.document = patch;
    ns.widgetDocs = mergedDocs;
    ns.widgets = WidgetParser::parseList(mergedDocs);
    if (patch.has("title")) {
        auto tv = patch.get("title");
        if (tv && !tv->isNull()) ns.title = Fields::display(*tv);
    } else if (old) ns.title = old->title;
    if (patch.has("icon")) {
        auto iv = patch.get("icon");
        if (iv && iv->isString()) {
            auto parsed = Icons::parse(*iv->asString());
            if (parsed) ns.icon = parsed;
            else if (old) ns.icon = old->icon; // invalid icon never removes the previous one
        }
    } else if (old) ns.icon = old->icon;
    if (patch.has("layout") && patch.get("layout")->isObject()) ns.layout = *patch.get("layout")->asObject();
    else if (old) ns.layout = old->layout;
    if (patch.has("theme") && patch.get("theme")->isObject()) ns.theme = *patch.get("theme")->asObject();
    else if (old) ns.theme = old->theme;
    if (patch.has("state") && patch.get("state")->isObject()) ns.state = *patch.get("state")->asObject();
    else if (old) ns.state = old->state;
    if (patch.has("on") && patch.get("on")->isObject()) ns.on = *patch.get("on")->asObject();
    else if (old) ns.on = old->on;
    if (patch.has("scripts") && patch.get("scripts")->isObject()) ns.scripts = *patch.get("scripts")->asObject();
    else if (old) ns.scripts = old->scripts;
    if (old) ns.tabIndex = old->tabIndex;
    putScreen(ns, old == nullptr);
}

void SessionModel::syncDefaults(const std::string& id) {
    Screen* s = findScreen(id);
    if (!s) return;
    JsonValue vals = screenValues(*s);
    for (const auto& w : WidgetParser::parseList(s->widgetDocs)) {
        std::string def;
        if (auto i = std::dynamic_pointer_cast<InputW>(w)) def = i->defaultValue;
        else if (auto sel = std::dynamic_pointer_cast<SelectW>(w)) def = sel->effectiveDefault();
        else if (auto c = std::dynamic_pointer_cast<CheckboxW>(w)) def = c->defaultValue ? "true" : "false";
        else continue;
        auto key = Responses::valueKey(id, w->id);
        if (values_.find(key) == values_.end())
            values_[key] = vals.asObject()->get(w->id) ? Fields::display(*vals.asObject()->get(w->id)).value_or(def) : def;
    }
}

JsonValue SessionModel::screenValues(const Screen& s) const { return Responses::collectValues(s, values_); }

void SessionModel::clearValues(const std::string& id) {
    std::string prefix = id + "/";
    for (auto it = values_.begin(); it != values_.end(); )
        if (it->first.compare(0, prefix.size(), prefix) == 0) it = values_.erase(it); else ++it;
}

void SessionModel::syncValues(const std::string& screenId, const std::map<std::string,std::string>& values) {
    std::lock_guard<std::mutex> lk(mtx);
    clearValues(screenId);
    for (auto& kv : values) values_[Responses::valueKey(screenId, kv.first)] = kv.second;
    dirty = true;
}

std::map<std::string,std::string> SessionModel::currentValues() const {
    std::lock_guard<std::mutex> lk(mtx);
    return values_;
}

bool SessionModel::matches(const std::string& selector, const Widget* widget, const Screen& screen) {
    std::string s = selector;
    trim(s);
    if (s.empty() || s == "*") return true;
    if (s[0] == '#') {
        std::string target = s.substr(1);
        return target == (widget ? widget->id : screen.id);
    }
    if (s[0] == '.') {
        std::string token = s.substr(1);
        if (!widget) return false;
        std::istringstream iss(widget->klass); std::string part;
        while (iss >> part) if (part == token) return true;
        return false;
    }
    return s == widget->type || (!widget && s == screen.id);
}

SessionModel::DispatchResult SessionModel::dispatch(const std::string& screenId, const std::string& type,
                                                    const std::string& widgetId, const JsonValue& value,
                                                    std::vector<std::string>& replies) {
    Screen* screenPtr = findScreen(screenId);
    if (!screenPtr) return {};
    Screen screenCopy = *screenPtr; // stable during handlers (which may replace the screen)
    Screen* screen = &screenCopy;
    JsonObjectOrdered event;
    event.set("type", JsonValue(type));
    event.set("screen", JsonValue(screenId));
    event.set("widget", widgetId.empty() ? JsonValue(JsonNull{}) : JsonValue(widgetId));
    event.set("value", value);
    event.set("values", screenValues(*screen));
    event.set("breakpoint", JsonValue(viewport_.breakpoint));
    event.set("time", JsonValue(isoNow()));

    const Widget* widget = findWidget(*screen, widgetId);
    std::vector<Handler> levels[2];
    if (widget) levels[0] = widget->handlersFor(type);
    if (auto v = screen->on.get(type)) levels[1] = parseHandlers(*v);

    DispatchResult result;
    for (auto& list : levels) {
        for (auto& h : list) {
            if (!matches(h.match, widget, *screen)) continue;
            if (h.lang != "tuxjson") {
                replies.push_back(Responses::error(screenId, "unsupported language: " + h.lang,
                                                   screenValues(*screen), viewport_, Fields::str(event, "time")));
                continue;
            }
            JsonValue code = h.code;
            if (h.call) {
                bool found = false;
                code = TuxJson::call(screen->scripts, *h.call, json5_, found);
                if (!found) {
                    replies.push_back(Responses::error(screenId, "unknown script: " + *h.call,
                                                       screenValues(*screen), viewport_, Fields::str(event, "time")));
                    continue;
                }
            }
            EventHost host(*this, *screen, event, replies);
            TuxJson::run(code, host);
            result.prevented = result.prevented || host.prevented();
            if (host.stopped()) { dirty = true; return result; }
        }
    }
    dirty = true;
    return result;
}

// --------------------------------------------------------------------------- EventHost

SessionModel::EventHost::EventHost(SessionModel& model, const Screen& screen, const JsonObjectOrdered& event,
                                   std::vector<std::string>& replies)
    : model_(model), screenId_(screen.id), screen_(model.findScreen(screen.id)),
      event_(event), replies_(replies) {
    if (!screen_) screen_ = const_cast<Screen*>(&screen);
    values_ = *model.screenValues(*screen_).asObject();
}

std::string SessionModel::EventHost::widgetId() const {
    auto v = event_.get("widget");
    return v && v->isString() ? *v->asString() : "";
}

void SessionModel::EventHost::refreshValues() {
    if (Screen* s = model_.findScreen(screen_->id)) values_ = *model_.screenValues(*s).asObject();
}

void SessionModel::EventHost::setWidget(const std::string& id, const JsonObjectOrdered& patch) {
    JsonObjectOrdered doc;
    for (auto& d : screen_->widgetDocs) {
        if (d.isObject() && Fields::str(*d.asObject(), "id") == id) { doc = *d.asObject(); break; }
    }
    if (doc.items.empty()) doc.set("id", JsonValue(id));
    for (auto& kv : patch.items) doc.set(kv.first, kv.second);
    JsonObjectOrdered wrapper;
    wrapper.set("mode", JsonValue("update"));
    JsonArray one; one.push_back(JsonValue(doc));
    wrapper.set("widgets", JsonValue(one));
    model_.applyUpdate(screen_->id, wrapper, replies_);
    screen_ = model_.findScreen(screen_->id);
    refreshValues();
}

void SessionModel::EventHost::update(const std::string& id, const JsonObjectOrdered& patch) {
    model_.applyUpdate(id, patch, replies_);
    if (model_.findScreen(id)) model_.syncDefaults(id);
    if (id == screen_->id) { screen_ = model_.findScreen(id); refreshValues(); }
}

void SessionModel::EventHost::render(const std::vector<std::string>& ids) {
    model_.dirty = true;
    if (ids.empty()) return;
    for (auto& id : ids) if (auto s = model_.findScreen(id)) s->widgets = WidgetParser::parseList(s->widgetDocs);
}

void SessionModel::EventHost::emit(const std::string& name, const JsonValue& data) {
    replies_.push_back(Responses::custom(screen_->id, widgetId(), name, data, JsonValue(values_), model_.viewport_,
                                         Fields::str(event_, "time")));
}

void SessionModel::EventHost::send(const std::string& text, bool newline) {
    replies_.push_back(text + (newline ? "\n" : ""));
}

void SessionModel::EventHost::log(const std::string& level, const std::string& message) {
    model_.terminal.write("\r\n[tuxjson/" + level + "] " + message + "\r\n");
}

void SessionModel::EventHost::error(const std::string& message) {
    replies_.push_back(Responses::error(screen_->id, message, JsonValue(values_), model_.viewport_,
                                        Fields::str(event_, "time")));
}

void SessionModel::EventHost::script(const std::string& data) {
    replies_.push_back(Responses::script(JsonValue(data), model_.viewport_, Fields::str(event_, "time")));
}

// --------------------------------------------------------------------------- UI events

std::vector<std::string> SessionModel::setValue(const std::string& screenId, const std::string& widgetId, const std::string& value) {
    std::lock_guard<std::mutex> lk(mtx);
    values_[Responses::valueKey(screenId, widgetId)] = value;
    dirty = true;
    std::vector<std::string> replies;
    dispatch(screenId, "input", widgetId, JsonValue(value), replies);
    return replies;
}

std::vector<std::string> SessionModel::commitValue(const std::string& screenId, const std::string& widgetId, const std::string& value) {
    std::lock_guard<std::mutex> lk(mtx);
    values_[Responses::valueKey(screenId, widgetId)] = value;
    dirty = true;
    std::vector<std::string> replies;
    auto d = dispatch(screenId, "change", widgetId, JsonValue(value), replies);
    if (!d.prevented) {
        Screen* s = findScreen(screenId);
        replies.push_back(Responses::change(screenId, widgetId, JsonValue(value),
                                            s ? screenValues(*s) : JsonValue(JsonObjectOrdered{}),
                                            viewport_));
    }
    return replies;
}

std::vector<std::string> SessionModel::focusEvent(const std::string& screenId, const std::string& widgetId, bool focused) {
    std::lock_guard<std::mutex> lk(mtx);
    std::vector<std::string> replies;
    dispatch(screenId, focused ? "focus" : "blur", widgetId, JsonValue(JsonNull{}), replies);
    return replies;
}

std::vector<std::string> SessionModel::submit(const std::string& screenId) {
    std::lock_guard<std::mutex> lk(mtx);
    std::vector<std::string> replies;
    dispatch(screenId, "submit", "", JsonValue(JsonNull{}), replies);
    return replies;
}

std::vector<std::string> SessionModel::onButton(const std::string& screenId, const std::string& widgetId) {
    std::lock_guard<std::mutex> lk(mtx);
    Screen* screen = findScreen(screenId);
    if (!screen) return {};
    const ButtonW* button = dynamic_cast<const ButtonW*>(findWidget(*screen, widgetId));
    if (!button) return {};
    std::vector<std::string> replies;
    auto d = dispatch(screenId, "click", widgetId, JsonValue(widgetId), replies);
    if (!d.prevented) {
        if (button->send) replies.push_back(*button->send + (button->newline ? "\n" : ""));
        else {
            Screen* s = findScreen(screenId);
            replies.push_back(Responses::click(screenId, widgetId, s ? screenValues(*s) : JsonValue(JsonObjectOrdered{}), viewport_));
        }
    }
    return replies;
}

// --------------------------------------------------------------------------- file mode

FeedResult SessionModel::loadDocument(const std::string& content, const std::string& dialect) {
    std::lock_guard<std::mutex> lk(mtx);
    FeedResult r;
    exitRequest.reset();
    std::string d = toLower(dialect);
    if (d == "hjson") reportInvalid("HJSON is not supported", content, r.replies);
    else if (d != "json" && d != "json5") reportInvalid("unknown format: " + dialect, content, r.replies);
    else handleBlock(content, r.replies, r.resetScreens, d == "json5");
    dirty = true;
    version++;
    r.exit = exitRequest;
    return r;
}

FeedResult SessionModel::loadFile(const std::string& path) {
    std::lock_guard<std::mutex> lk(mtx);
    FeedResult r;
    exitRequest.reset();
    try {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("cannot open file");
        std::ostringstream ss; ss << f.rdbuf();
        std::string content = ss.str();
        std::string lower = toLower(path);
        std::string dialect = lower.size() >= 14 && lower.compare(lower.size() - 14, 14, ".tuxedo.json5") == 0 ? "json5"
            : lower.size() >= 14 && lower.compare(lower.size() - 14, 14, ".tuxedo.hjson") == 0 ? "hjson" : "json";
        handleBlock(content, r.replies, r.resetScreens, dialect == "json5");
    } catch (const std::exception& e) {
        reportInvalid(e.what(), path, r.replies);
    }
    dirty = true;
    version++;
    r.exit = exitRequest;
    return r;
}

} // namespace sm
