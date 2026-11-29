#include "core/Session.h"
#include <chrono>
#include <algorithm>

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

UiSnapshot SessionModel::snapshot() {
    std::lock_guard<std::mutex> lk(mtx);
    UiSnapshot snap;
    snap.lines = terminal.snapshot();
    for (auto& id : screenOrder) { auto it = screens.find(id); if (it != screens.end()) snap.screens.push_back(it->second); }
    snap.tab = autoSwitch.tab;
    snap.focusSeq = focusSeq;
    snap.focusId = focusId;
    snap.version = version;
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
        else if (auto b = std::get_if<StreamBlock>(&e)) handleBlock(b->json, r.replies, r.resetScreens);
        else if (auto o = std::get_if<StreamOverflow>(&e)) terminal.write("\r\n[TuxedoSSH] " + text.blockTooLarge(o->size) + "\r\n");
    }
    dirty = true;
    version++;
    r.exit = exitRequest;
    return r;
}

static std::string toLower(std::string s){ for(char& c:s) c=(char)std::tolower((unsigned char)c); return s; }

void SessionModel::handleBlock(const std::string& json, std::vector<std::string>& replies, std::vector<std::string>& resets) {
    JsonValue root;
    try { root = Json::parse(json, json5_); } catch (const JsonException& e) { reportInvalid(e.what(), json); return; }
    if (!root.isObject()) { reportInvalid(text.mustBeObject, json); return; }
    auto& obj = *root.asObject();

    if (autoSwitch.onValidBlock(now())) dirty = true;
    removeScreen("_erreur");

    if (auto pv = obj.get("ping"); pv && pv->isBool() && *pv->asBool()) replies.push_back(Responses::hello());

    if (auto ev = obj.get("exit")) {
        if (ev->isBool() && *ev->asBool()) { if (!exitRequest) exitRequest = ExitKind::SESSION; }
        else if (ev->isString()) {
            std::string v = toLower(*ev->asString());
            if (v == "app") exitRequest = ExitKind::APP;
            else if (v == "session" && !exitRequest) exitRequest = ExitKind::SESSION;
        }
    }

    std::string id = Fields::str(obj, "id", "main"); if (id.empty()) id = "main";
    std::string mode = toLower(Fields::str(obj, "mode", "replace"));
    if (Fields::boolean(obj, "reset")) resets.push_back(id);

    if (mode == "clear") { if (findScreen(id)) { removeScreen(id); resets.push_back(id); } return; }
    if (!obj.has("widgets") && !obj.has("type")) return;

    auto widgets = WidgetParser::widgetsOf(obj);
    Screen* old = findScreen(id);
    std::optional<std::string> title;
    if (obj.has("title")) {
        auto tv = obj.get("title");
        if (tv && !tv->isNull()) title = Fields::display(*tv);
        else title = std::nullopt;
    } else if (old) title = old->title;

    std::optional<IconRef> icon;
    if (obj.has("icon")) { auto iv = obj.get("icon"); if (iv && iv->isString()) icon = Icons::parse(*iv->asString()); else icon = std::nullopt; }
    else if (old) icon = old->icon;

    if (mode == "append" && old) {
        Screen ns = *old;
        ns.title = title; ns.icon = icon;
        ns.widgets.insert(ns.widgets.end(), widgets.begin(), widgets.end());
        screens[id] = ns;
    } else {
        bool isNew = (old == nullptr);
        Screen ns; ns.id = id; ns.title = title; ns.widgets = std::move(widgets); ns.icon = icon;
        putScreen(ns, isNew);
        if (isNew) focus(id);
    }
}

void SessionModel::reportInvalid(const std::string& msg, const std::string& json) {
    terminal.write("\r\n[TuxedoSSH] " + text.invalidBlockLog(msg) + "\r\n");
    std::string snippet = json.size() > 300 ? json.substr(0,300) + "…" : json;
    bool isNew = (findScreen("_erreur") == nullptr);
    Screen s; s.id = "_erreur"; s.title = text.invalidBlockTitle;
    s.widgets.push_back(std::make_shared<TextW>(msg, "error"));
    s.widgets.push_back(std::make_shared<TextW>(snippet, "code"));
    putScreen(s, isNew);
    if (isNew) focus("_erreur");
}

} // namespace sm
