#pragma once
#include "core/Widgets.h"
#include "core/Session.h"
#include <FL/Fl_Group.H>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace smui {
using ButtonCb = std::function<void(std::shared_ptr<sm::ButtonW>)>;
using ValueCb = std::function<void(const std::string& widgetId, const std::string& value, bool commit, bool focused)>;

// Marge interne haute et basse d'une carte d'écran rendu.
constexpr int kScreenCardPadding = 8;

int renderScreen(Fl_Group* parent, const sm::Screen& screen, int x, int y, int W, ButtonCb onButton,
                 sm::SessionModel& model, std::map<std::string,std::string>& values, ValueCb onValue = {});
} // namespace smui
