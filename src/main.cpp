#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include "i18n/I18n.h"
#include "ui/App.h"
#include "ui/AppIcon.h"
#include <cstdlib>

static smui::App* activeApp = nullptr;

// Échap quitte l'application, y compris depuis une fenêtre modale ou une
// fenêtre de message CLI. Le dispatch est installé avant les widgets : aucun
// widget (navigateur, champ de saisie, ...) ne peut consommer la touche.
static int escapeDispatch(int event, Fl_Window* window) {
    if ((event == FL_KEYDOWN || event == FL_SHORTCUT) && Fl::event_key() == FL_Escape) {
        if (activeApp) activeApp->saveWindowPositions();
        Fl::hide_all_windows();
        std::_Exit(0); // sortie immédiate, même depuis une boucle Fl::wait() modale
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
