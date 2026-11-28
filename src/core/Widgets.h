#pragma once
#include "core/Icons.h"
#include "core/Json.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sm {

struct Widget { virtual ~Widget() = default; std::string type; };
using WidgetPtr = std::shared_ptr<Widget>;

struct TextW : Widget { std::string text; std::string style; TextW(std::string t, std::string s):text(std::move(t)),style(std::move(s)){type="text";} };
struct DividerW : Widget { DividerW(){type="divider";} };
struct TableW : Widget { std::vector<std::string> columns; std::vector<std::vector<std::string>> rows; TableW(){type="table";} };
struct KvW : Widget { std::vector<std::pair<std::string,std::string>> items; KvW(){type="kv";} };
struct ButtonW : Widget {
    std::string id, label; std::optional<std::string> send; bool newline=true; std::string style="primary";
    std::optional<std::string> confirm; std::optional<IconRef> icon;
    ButtonW(){type="button";}
};
struct InputW : Widget {
    std::string id,label,placeholder,defaultValue; bool secret=false,numeric=false;
    InputW(){type="input";}
};
struct Option { std::string label,value; };
struct SelectW : Widget {
    std::string id,label,defaultValue; std::vector<Option> options;
    SelectW(){type="select";}
    std::string effectiveDefault() const { if (!defaultValue.empty()) return defaultValue; return options.empty()?"":options[0].value; }
};
struct CheckboxW : Widget { std::string id,label; bool defaultValue=false; CheckboxW(){type="checkbox";} };
struct ProgressW : Widget { std::string label,text; std::optional<float> fraction; ProgressW(){type="progress";} };
struct UnknownW : Widget { UnknownW(std::string t){type=std::move(t);} };

struct Screen { std::string id; std::optional<std::string> title; std::vector<WidgetPtr> widgets; std::optional<IconRef> icon; };

struct Fields {
    static std::optional<std::string> display(const JsonValue& v);
    static std::string str(const JsonObjectOrdered& m, const std::string& key, const std::string& def="");
    static bool boolean(const JsonObjectOrdered& m, const std::string& key, bool def=false);
    static std::optional<double> num(const JsonObjectOrdered& m, const std::string& key);
};

struct WidgetParser {
    static std::vector<WidgetPtr> widgetsOf(const JsonObjectOrdered& block);
    static WidgetPtr parse(const JsonObjectOrdered& m);
};

struct Responses {
    static constexpr int PROTOCOL = 1;
    static std::string hello();
    static std::string click(const std::string& screenId, const std::string& buttonId, const JsonValue& values);
    static std::string valueKey(const std::string& screenId, const std::string& widgetId);
    static JsonValue collectValues(const Screen& screen, const std::map<std::string,std::string>& stored);
};

} // namespace sm
