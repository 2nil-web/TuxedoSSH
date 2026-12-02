#pragma once

#include <FL/fl_draw.H>
#include <FL/Fl_Widget.H>
#include <algorithm>

namespace smui {

// Taille minimale commune à toutes les fenêtres redimensionnables.
constexpr int kMinWindowWidth = 64;
constexpr int kMinWindowHeight = 32;

// TuxedoSSH window background: light grey, identical for the profile window
// and for connection windows.
inline Fl_Color windowBackground() { return fl_rgb_color(0xee, 0xee, 0xee); }

// Séparateurs des écrans rendus : nettement plus foncés que le fond.
inline Fl_Color dividerColor() { return fl_rgb_color(0xa6, 0xa6, 0xa6); }

// Largeur nécessaire pour afficher un texte avec la police d'un widget.
inline int fittedTextWidth(const Fl_Widget* w, const char* text, int minWidth) {
    if (!text || !*text) return minWidth;
    const Fl_Font font = (w && w->labelfont()) ? w->labelfont() : FL_HELVETICA;
    const int size = (w && w->labelsize() > 0) ? w->labelsize() : FL_NORMAL_SIZE;
    fl_font(font, size);
    int tw = 0, th = 0;
    fl_measure(text, tw, th, 0);
    return std::max(minWidth, tw);
}

// Largeur fixe d'un bouton, calculée une fois à partir de son libellé. Elle
// n'est jamais étirée avec la fenêtre : c'est la position qui change.
inline int fittedButtonWidth(const Fl_Widget* w, int minWidth) {
    if (!w) return minWidth;
    return fittedTextWidth(w, w->label(), minWidth - 26) + 26;
}

} // namespace smui
