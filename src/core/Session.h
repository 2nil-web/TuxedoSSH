#pragma once
#include "core/StreamParser.h"
#include "core/Scripting.h"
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
    std::vector<Screen> screens;  // already interpolated, layout-filtered and ordered
    ViewTab tab = ViewTab::INTERPRETED;
    int focusSeq = 0;
    std::string focusId;
    long long version = 0;
    Viewport viewport;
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

    // Viewport / events / file mode.
    std::vector<std::string> setViewport(int width, int height);
    Viewport viewport() const;
    void syncValues(const std::string& screenId, const std::map<std::string,std::string>& values);
    std::map<std::string,std::string> currentValues() const;
    std::vector<std::string> setValue(const std::string& screenId, const std::string& widgetId, const std::string& value);
    std::vector<std::string> commitValue(const std::string& screenId, const std::string& widgetId, const std::string& value);
    std::vector<std::string> focusEvent(const std::string& screenId, const std::string& widgetId, bool focused);
    std::vector<std::string> submit(const std::string& screenId);
    std::vector<std::string> onButton(const std::string& screenId, const std::string& widgetId);
    FeedResult loadDocument(const std::string& content, const std::string& dialect = "json");
    FeedResult loadFile(const std::string& path);

private:
    mutable std::mutex mtx;
    StreamParser parser;
    TerminalBuffer terminal;
    std::map<std::string, Screen> screens;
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
    Viewport viewport_;
    std::map<std::string,std::string> values_;

    long long now();
    void focus(const std::string& id);
    void handleBlock(const std::string& json, std::vector<std::string>& replies, std::vector<std::string>& resets,
                     bool forceJson5 = false);
    void reportInvalid(const std::string& msg, const std::string& json, std::vector<std::string>& replies);
    Screen* findScreen(const std::string& id);
    void putScreen(const Screen& s, bool isNew);
    void removeScreen(const std::string& id);
    void applyUpdate(const std::string& id, const JsonObjectOrdered& patch, std::vector<std::string>& replies,
                     const std::string* mode = nullptr);
    void syncDefaults(const std::string& id);
    JsonValue screenValues(const Screen& s) const;
    void clearValues(const std::string& id);

    struct DispatchResult {
        std::vector<std::string> replies;
        bool prevented = false;
    };
    DispatchResult dispatch(const std::string& screenId, const std::string& type, const std::string& widgetId,
                            const JsonValue& value, std::vector<std::string>& replies);
    static bool matches(const std::string& selector, const Widget* widget, const Screen& screen);

    // Execution host for tuxjson actions; must be used while mtx is held.
    class EventHost : public ScriptHost {
    public:
        EventHost(SessionModel& model, const Screen& screen, const JsonObjectOrdered& event, std::vector<std::string>& replies);
        JsonObjectOrdered& state() override {
            if (Screen* s = model_.findScreen(screenId_)) screen_ = s;
            return screen_->state;
        }
        const JsonObjectOrdered& values() const override { return values_; }
        const JsonObjectOrdered& event() const override { return event_; }
        std::string screenId() const override { return screen_->id; }
        std::string widgetId() const override;
        void setWidget(const std::string& id, const JsonObjectOrdered& patch) override;
        void update(const std::string& id, const JsonObjectOrdered& patch) override;
        void render(const std::vector<std::string>& ids) override;
        void emit(const std::string& name, const JsonValue& data) override;
        void send(const std::string& text, bool newline) override;
        void log(const std::string& level, const std::string& message) override;
        void error(const std::string& message) override;
        void script(const std::string& data) override;
        bool prevented() const override { return prevented_; }
        void setPrevented(bool v) override { prevented_ = v; }
        bool stopped() const override { return stopped_; }
        void setStopped(bool v) override { stopped_ = v; }
        bool json5() const override { return model_.json5_; }
        const JsonObjectOrdered& scripts() const override {
            if (Screen* s = model_.findScreen(screenId_)) screen_ = s;
            return screen_->scripts;
        }
    private:
        void refreshValues();
        SessionModel& model_;
        std::string screenId_;
        mutable Screen* screen_;
        const JsonObjectOrdered& event_;
        JsonObjectOrdered values_;
        std::vector<std::string>& replies_;
        bool prevented_ = false, stopped_ = false;
    };
};

} // namespace sm
