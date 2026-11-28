#pragma once
#include "ui/App.h"
namespace smui { class SettingsDialog { public: explicit SettingsDialog(App& app); void show(); private: App& app; }; } // namespace smui
