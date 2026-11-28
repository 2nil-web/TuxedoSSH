#include "ui/ProfilesWindow.h"
#include "ui/WindowLimits.h"
#include "ui/ProfileEditDialog.h"
#include "ui/SettingsDialog.h"
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>

namespace smui {

ProfilesWindow::ProfilesWindow(App& app) : app(app) {
    savedPos_ = app.settings().mainWindow;
    bool useSavedSize = savedPos_.valid &&
                        savedPos_.w >= kMinWindowWidth && savedPos_.h >= kMinWindowHeight;
    int W = useSavedSize ? savedPos_.w : 720;
    int H = useSavedSize ? savedPos_.h : 480;
    win_ = new Fl_Window(W, H, "SshMask");
    win_->color(windowBackground());
    win_->size_range(kMinWindowWidth, kMinWindowHeight);

    int y = 10;
    auto* title = new Fl_Box(10, y, 200, 30, "Connexions SSH");
    title->labelfont(FL_BOLD); title->labelsize(18); title->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
    btnSet = new Fl_Button(600, y, 110, 30, "Réglages"); btnSet->callback(cbSet, this);
    y += 40;
    list_ = new Fl_Hold_Browser(10, y, 700, 360);
    list_->color(windowBackground());
    list_->callback(cbDbl, this);
    list_->when(FL_WHEN_CHANGED | FL_WHEN_RELEASE_ALWAYS);
    y += 370;
    btnConn = new Fl_Button(10, y, 110, 30, "Connecter"); btnConn->callback(cbConn, this);
    btnDebug = new Fl_Button(128, y, 160, 30, "Debugger connexion"); btnDebug->callback(cbDebug, this);
    btnAdd = new Fl_Button(296, y, 90, 30, "Ajouter"); btnAdd->callback(cbAdd, this);
    btnEdit = new Fl_Button(394, y, 90, 30, "Modifier"); btnEdit->callback(cbEdit, this);
    btnDup = new Fl_Button(492, y, 90, 30, "Dupliquer"); btnDup->callback(cbDup, this);
    btnDel = new Fl_Button(590, y, 90, 30, "Supprimer"); btnDel->callback(cbDel, this);
    win_->end();
    win_->resizable(list_);
    win_->callback([](Fl_Widget*, void* v){ auto* self=(ProfilesWindow*)v; if (Fl::event()==FL_SHORTCUT && Fl::event_key()==FL_Escape) return; self->hide(); }, this);
    refresh();
}

ProfilesWindow::~ProfilesWindow() { delete win_; }

void ProfilesWindow::show() {
    win_->show();
    // Windows peut replacer une fenêtre au premier show() : on réapplique la
    // position mémorisée une fois la fenêtre réellement créée.
    if (savedPos_.valid) win_->position(savedPos_.x, savedPos_.y);
}
void ProfilesWindow::hide() { app.saveWindowPositions(); win_->hide(); }

std::string ProfilesWindow::selectedId() const {
    int i = list_->value();
    if (i <= 0 || i > (int)app.profiles().size()) return {};
    return app.profiles()[i-1].id;
}

void ProfilesWindow::refresh() {
    std::string sel = selectedId();
    list_->clear();
    for (auto& p : app.profiles()) {
        std::string line = p.displayName() + "  —  " + p.address() + (p.useKey ? "  [clé]" : "  [mdp]");
        if (!p.startCommand.empty()) line += "  ▶ " + p.startCommand;
        list_->add(line.c_str());
    }
    // restore selection
    for (int i=0;i<(int)app.profiles().size();i++) if (app.profiles()[i].id==sel) { list_->value(i+1); break; }
    updateButtons();
}

void ProfilesWindow::updateButtons() {
    bool has = !selectedId().empty();
    btnEdit->deactivate(); btnDup->deactivate(); btnDel->deactivate(); btnConn->deactivate(); btnDebug->deactivate();
    if (has) { btnEdit->activate(); btnDup->activate(); btnDel->activate(); btnConn->activate(); btnDebug->activate(); }
}

void ProfilesWindow::cbAdd(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; ProfileEditDialog dlg(s->app, ""); if (dlg.show()) s->refresh(); }
void ProfilesWindow::cbEdit(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; auto id=s->selectedId(); if(id.empty())return; ProfileEditDialog dlg(s->app, id); if(dlg.show()) s->refresh(); }
void ProfilesWindow::cbDup(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; auto id=s->selectedId(); if(id.empty())return; s->app.duplicateProfile(id); s->refresh(); }
void ProfilesWindow::cbDel(Fl_Widget*, void* v){
    auto* s=(ProfilesWindow*)v; auto id=s->selectedId(); if(id.empty())return;
    if (fl_choice("Supprimer cette connexion ?", "Annuler", "Supprimer", nullptr)==1) { s->app.deleteProfile(id); s->refresh(); }
}
void ProfilesWindow::cbConn(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; auto id=s->selectedId(); if(id.empty())return; s->app.connectProfile(id); }
void ProfilesWindow::cbDebug(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; auto id=s->selectedId(); if(id.empty())return; s->app.connectProfile(id, true); }
void ProfilesWindow::cbSet(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; SettingsDialog dlg(s->app); dlg.show(); }
void ProfilesWindow::cbDbl(Fl_Widget*, void* v){
    auto* s=(ProfilesWindow*)v; s->updateButtons();
    if (Fl::event_clicks()) { auto id=s->selectedId(); if(!id.empty()) s->app.connectProfile(id); }
}

} // namespace smui
