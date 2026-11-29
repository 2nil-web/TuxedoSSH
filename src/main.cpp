#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_ask.H>
#include "i18n/I18n.h"
#include "ui/App.h"
#include "ui/AppIcon.h"
#include <cstdlib>

static smui::App* activeApp = nullptr;

// Échap annule le dialogue modal actif s'il y en a un ; sinon il quitte
// l'application. Le dispatch est installé avant les widgets : aucun widget
// (navigateur, champ de saisie, ...) ne peut détourner la touche.
static int escapeDispatch(int event, Fl_Window* window) {
    if ((event == FL_KEYDOWN || event == FL_SHORTCUT) && Fl::event_key() == FL_Escape) {
        if (Fl_Window* dialog = Fl::modal()) {
            // On passe par le callback (Annuler / croix) pour que chaque dialogue
            // nettoie son état, notamment le sélecteur de fichiers FLTK.
            if (dialog->callback()) dialog->do_callback(); else dialog->hide();
            return 1; // consomme l'événement : pas de FL_SHORTCUT parasite
        }
        if (activeApp) activeApp->saveWindowPositions();
        Fl::hide_all_windows();
        std::_Exit(0); // sortie immédiate, même depuis une boucle Fl::wait()
    }
    return Fl::handle_(event, window);
}

int main(int argc, char** argv) {
    Fl::scheme("gtk+");
    Fl::screen_scale(0, 1.0f);
    Fl::event_dispatch(escapeDispatch);
    smui::installAppIcon();
    smui::App app;
    // La langue enregistrée est appliquée avant toute fenêtre ou message CLI.
    tuxssh::i18n::setLanguage(app.settings().language.c_str());
    activeApp = &app;
    app.run(argc, argv);
    return Fl::run();
}
