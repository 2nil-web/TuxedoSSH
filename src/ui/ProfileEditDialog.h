#pragma once
#include "ui/App.h"
#include <string>

namespace smui {
class ProfileEditDialog {
public:
    ProfileEditDialog(App& app, std::string id);
    bool show(); // true if saved
private:
    App& app; std::string id;
};
} // namespace smui
