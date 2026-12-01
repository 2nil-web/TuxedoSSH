#pragma once
#include "core/Widgets.h"
#include <functional>
#include <string>
#include <vector>

namespace sm {

// Safe interpolation host: only state/values/event paths and small numeric expressions are evaluated.
// No JavaScript, Python or shell code is ever executed.
struct ScriptContext {
    std::map<std::string, std::string> values;
    Viewport viewport;
};

class ScriptHost {
public:
    virtual ~ScriptHost() = default;
    virtual JsonObjectOrdered& state() = 0;
    virtual const JsonObjectOrdered& values() const = 0;
    virtual const JsonObjectOrdered& event() const = 0;
    virtual std::string screenId() const = 0;
    virtual std::string widgetId() const = 0;
    virtual void setWidget(const std::string& id, const JsonObjectOrdered& patch) = 0;
    virtual void update(const std::string& screenId, const JsonObjectOrdered& patch) = 0;
    virtual void render(const std::vector<std::string>& ids) = 0;
    virtual void emit(const std::string& name, const JsonValue& data) = 0;
    virtual void send(const std::string& text, bool newline) = 0;
    virtual void log(const std::string& level, const std::string& message) = 0;
    virtual void error(const std::string& message) = 0;
    virtual void script(const std::string& data) = 0;
    virtual bool prevented() const = 0;
    virtual void setPrevented(bool v) = 0;
    virtual bool stopped() const = 0;
    virtual void setStopped(bool v) = 0;
    virtual bool json5() const = 0;
    virtual const JsonObjectOrdered& scripts() const = 0;
};

struct Interpolation {
    // Renders a JSON value as display text (numbers without trailing .0, JSON for objects).
    static std::string display(const JsonValue& v);
    // Replaces {{...}} placeholders; invalid expressions are kept verbatim.
    static std::string substitute(const std::string& text, const JsonObjectOrdered& state,
                                  const JsonObjectOrdered& values, const JsonObjectOrdered& event);
    // Evaluates a whole value: a lone {{...}} keeps its JSON type, otherwise placeholders are substituted.
    static JsonValue eval(const JsonValue& v, const JsonObjectOrdered& state,
                          const JsonObjectOrdered& values, const JsonObjectOrdered& event);
};

struct TuxJson {
    static void run(const JsonValue& code, ScriptHost& host);
    static JsonValue call(const JsonObjectOrdered& scripts, const std::string& name, bool json5, bool& found);
    // Applies interpolation to every string of a widget document (text, label, placeholder, alt...).
    static void interpolateWidget(const WidgetPtr& w, const JsonObjectOrdered& state,
                                  const JsonObjectOrdered& values, const JsonObjectOrdered& event);
};

} // namespace sm
