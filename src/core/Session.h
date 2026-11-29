#pragma once
#include "core/StreamParser.h"
#include "core/Terminal.h"
#include "core/Widgets.h"
#include "i18n/I18n.h"
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace sm {

enum class ViewTab { INTERPRETED, RAW };
enum class ExitKind { SESSION, APP };

struct FeedResult {
    std::vector<std::string> replies;
    std::vector<std::string> resetScreens;
    std::optional<ExitKind> exit;
};

struct UiSnapshot {
    std::vector<TermLine> lines;
    std::vector<Screen> screens;
    ViewTab tab = ViewTab::INTERPRETED;
    int focusSeq = 0;
    std::string focusId;
    long long version = 0;
};

class AutoSwitch {
public:
    long long timeoutMs;
    bool returnOnJson;
    ViewTab tab = ViewTab::INTERPRETED;
    AutoSwitch(long long timeoutMs, bool returnOnJson) : timeoutMs(timeoutMs), returnOnJson(returnOnJson) {}
    void onConnected(long long now);
    bool onValidBlock(long long now);
    void onUserActivity(long long now);
    void onManualSelect(ViewTab t, long long now);
    bool tick(long long now);
private:
    long long baseline = 0;
    bool armed = true;
};

struct CoreText {
    std::function<std::string(int)> blockTooLarge = [](int n){ return std::string(_("JSON block ignored (too large: ")) + std::to_string(n) + _(" characters)"); };
    std::function<std::string(const std::string&)> invalidBlockLog = [](const std::string& d){ return std::string(_("invalid JSON block: ")) + d; };
    std::string invalidBlockTitle = _("Invalid JSON block");
    std::string mustBeObject = _("the block must be a JSON object");
};

class SessionModel {
public:
    SessionModel(long long timeoutMs, bool returnOnJson, bool json5 = false,
                 int maxLines = 5000, std::function<long long()> clock = {}, CoreText text = {});
    void onConnected();
    void configure(long long timeoutMs, bool returnOnJson, bool json5);
    void selectTab(ViewTab t);
    void userActivity();
    void tick();
    bool consumeDirty();
    UiSnapshot snapshot();
    FeedResult feed(const char* data, int n);
private:
    std::mutex mtx;
    StreamParser parser;
    TerminalBuffer terminal;
    std::map<std::string, Screen> screens; // insertion order matters - use vector for order
    std::vector<std::string> screenOrder;
    AutoSwitch autoSwitch;
    bool json5_ = false;
    std::function<long long()> clock;
    CoreText text;
    int focusSeq = 0;
    std::string focusId;
    long long version = 0;
    bool dirty = true;
    std::optional<ExitKind> exitRequest;

    long long now();
    void focus(const std::string& id);
    void handleBlock(const std::string& json, std::vector<std::string>& replies, std::vector<std::string>& resets);
    void reportInvalid(const std::string& msg, const std::string& json);
    Screen* findScreen(const std::string& id);
    void putScreen(const Screen& s, bool isNew);
    void removeScreen(const std::string& id);
};

} // namespace sm
