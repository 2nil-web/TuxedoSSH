#pragma once

#include <FL/fl_draw.H>

namespace smui {

// Taille minimale commune à toutes les fenêtres redimensionnables.
constexpr int kMinWindowWidth = 64;
constexpr int kMinWindowHeight = 32;

// TuxedoSSH window background: light grey, identical for the profile window
// and for connection windows.
inline Fl_Color windowBackground() { return fl_rgb_color(0xee, 0xee, 0xee); }

// Séparateurs des écrans rendus : nettement plus foncés que le fond.
inline Fl_Color dividerColor() { return fl_rgb_color(0xa6, 0xa6, 0xa6); }

} // namespace smui
