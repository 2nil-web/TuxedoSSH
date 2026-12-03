#include "ui/ProfilesWindow.h"
#include "i18n/I18n.h"
#include "ui/WindowLimits.h"
#include "ui/ProfileEditDialog.h"
#include "ui/SettingsDialog.h"
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <functional>

namespace smui {

namespace {
// Fenêtre principale : les boutons gardent une largeur fixe. FLTK peut
// redimensionner la liste, mais layout() rétablit ensuite la géométrie des
// boutons et impose une largeur minimale.
class ProfilesHostWindow : public Fl_Window {
public:
    using Fl_Window::Fl_Window;
    std::function<void()> onResize;
    void resize(int X, int Y, int W, int H) override {
        Fl_Window::resize(X, Y, W, H);
        if (onResize) onResize();
    }
};

// Sans géométrie mémorisée, FLTK place la fenêtre près du pointeur. On préfère
// le centre de l'aire de travail de l'écran principal.
void centerOnScreen(Fl_Window* w) {
    if (!w) return;
    int sx = 0, sy = 0, sw = 0, sh = 0;
    const int primary = Fl::screen_num(0, 0);
    Fl::screen_work_area(sx, sy, sw, sh, primary < 0 ? 0 : primary);
    const int x = sx + (sw > w->w() ? (sw - w->w()) / 2 : 0);
    const int y = sy + (sh > w->h() ? (sh - w->h()) / 2 : 0);
    w->position(x, y);
}
} // namespace

ProfilesWindow::ProfilesWindow(App& app) : app(app) {
    savedPos_ = app.settings().mainWindow;
    bool useSavedSize = savedPos_.valid &&
                        savedPos_.w >= kMinWindowWidth && savedPos_.h >= kMinWindowHeight;
    int W = useSavedSize ? savedPos_.w : 720;
    int H = useSavedSize ? savedPos_.h : 480;
    auto* host = new ProfilesHostWindow(W, H, "TuxedoSSH");
    win_ = host;
    host->onResize = [this]{ layout(); };
    win_->color(windowBackground());
    win_->size_range(kMinWindowWidth, kMinWindowHeight);

    int y = 10;
    title_ = new Fl_Box(10, y, 240, 24, _("SSH connections"));
    title_->labelfont(FL_BOLD); title_->labelsize(18); title_->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
    slogan_ = new Fl_Box(10, y + 26, 480, 18,
                         _("Give your SSH session a smart and fancy look !"));
    slogan_->labelsize(12); slogan_->labelcolor(FL_DARK2);
    slogan_->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
    btnSet = new Fl_Button(600, y, 110, 30, _("Settings")); btnSet->callback(cbSet, this);
    y += 52;
    list_ = new Fl_Hold_Browser(10, y, 700, 350);
    list_->color(windowBackground());
    list_->callback(cbDbl, this);
    list_->when(FL_WHEN_CHANGED | FL_WHEN_RELEASE_ALWAYS);
    y += 360;
    btnConn = new Fl_Button(10, y, 110, 30, _("Connect")); btnConn->callback(cbConn, this);
    btnDebug = new Fl_Button(128, y, 160, 30, _("Debug connection")); btnDebug->callback(cbDebug, this);
    btnAdd = new Fl_Button(296, y, 90, 30, _("Add")); btnAdd->callback(cbAdd, this);
    btnEdit = new Fl_Button(394, y, 90, 30, _("Edit")); btnEdit->callback(cbEdit, this);
    btnDup = new Fl_Button(492, y, 90, 30, _("Duplicate")); btnDup->callback(cbDup, this);
    btnDel = new Fl_Button(590, y, 90, 30, _("Delete")); btnDel->callback(cbDel, this);
    win_->end();
    // La fenêtre reste redimensionnable : c'est la liste qui sert d'ancre.
    // layout() rétablit ensuite la taille fixe des boutons.
    win_->resizable(list_);
    win_->callback([](Fl_Widget*, void* v){ auto* self=(ProfilesWindow*)v; if (Fl::event()==FL_SHORTCUT && Fl::event_key()==FL_Escape) return; self->hide(); }, this);
    layout();
    refresh();
}

ProfilesWindow::~ProfilesWindow() { delete win_; }

void ProfilesWindow::show() {
    win_->show();
    if (savedPos_.valid) win_->position(savedPos_.x, savedPos_.y);
    else centerOnScreen(win_);
}
void ProfilesWindow::hide() { app.saveWindowPositions(); win_->hide(); }

void ProfilesWindow::layout() {
    if (!win_) return;

    // Largeur minimale : la rangée de boutons du bas doit rester entièrement
    // visible, y compris avec des libellés traduits plus longs.
    int needed = 10;
    auto measure = [&](Fl_Button* b, int minW) {
        if (b) needed += fittedButtonWidth(b, minW) + 8;
    };
    measure(btnConn, 100);
    measure(btnDebug, 140);
    measure(btnAdd, 70);
    measure(btnEdit, 70);
    measure(btnDup, 90);
    measure(btnDel, 80);
    const int minW = std::max(kMinWindowWidth, needed + 2);
    // Hauteur minimale : au moins 3 connexions dans la liste + rangée de boutons.
    // La liste commence à y=62 et mesure H-108 : son bas est à H-46.
    // Les boutons sont à y=H-38 (h=30) : 8 px entre la liste et les boutons,
    // et 8 px entre le bas des boutons et le bas de la fenêtre.
    const int minH = std::max(kMinWindowHeight, 200);
    win_->size_range(minW, minH);
    if (win_->w() < minW)
        win_->resize(win_->x(), win_->y(), minW, win_->h());
    if (win_->h() < minH)
        win_->resize(win_->x(), win_->y(), win_->w(), minH);

    const int W = win_->w();
    const int H = win_->h();

    if (btnSet) {
        const int w = fittedButtonWidth(btnSet, 100);
        btnSet->resize(W - 10 - w, 10, w, 30);
    }
    if (list_) list_->resize(10, 62, std::max(20, W - 20), std::max(40, H - 108));

    // Boutons alignés à gauche, chacun à sa largeur de contenu, sans étirement.
    int x = 10;
    const int y = H - 38;
    auto place = [&](Fl_Button* b, int minW) {
        if (!b) return;
        const int w = fittedButtonWidth(b, minW);
        b->resize(x, y, w, 30);
        x += w + 8;
    };
    place(btnConn, 100);
    place(btnDebug, 140);
    place(btnAdd, 70);
    place(btnEdit, 70);
    place(btnDup, 90);
    place(btnDel, 80);
    win_->redraw();
}

std::string ProfilesWindow::selectedId() const {
    int i = list_->value();
    if (i <= 0 || i > (int)app.profiles().size()) return {};
    return app.profiles()[i-1].id;
}

void ProfilesWindow::refresh() {
    std::string sel = selectedId();
    list_->clear();
    for (auto& p : app.profiles()) {
        std::string line = p.displayName() + "  —  " + p.address() +
                           (p.useKey ? _("  [key]") : _("  [password]"));
        if (!p.startCommand.empty()) line += "  ▶ " + p.startCommand;
        list_->add(line.c_str());
    }
    // restore selection
    for (int i=0;i<(int)app.profiles().size();i++) if (app.profiles()[i].id==sel) { list_->value(i+1); break; }
    updateButtons();
}

void ProfilesWindow::retranslate() {
    if (title_) title_->copy_label(_("SSH connections"));
    if (slogan_) slogan_->copy_label(_("Give your SSH session a smart and fancy look !"));
    if (btnSet) btnSet->copy_label(_("Settings"));
    if (btnConn) btnConn->copy_label(_("Connect"));
    if (btnDebug) btnDebug->copy_label(_("Debug connection"));
    if (btnAdd) btnAdd->copy_label(_("Add"));
    if (btnEdit) btnEdit->copy_label(_("Edit"));
    if (btnDup) btnDup->copy_label(_("Duplicate"));
    if (btnDel) btnDel->copy_label(_("Delete"));
    layout();
    refresh();
    if (win_) win_->redraw();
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
    if (fl_choice(_("Delete this connection?"), _("Cancel"), _("Delete"), nullptr)==1) { s->app.deleteProfile(id); s->refresh(); }
}
void ProfilesWindow::cbConn(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; auto id=s->selectedId(); if(id.empty())return; s->app.connectProfile(id); }
void ProfilesWindow::cbDebug(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; auto id=s->selectedId(); if(id.empty())return; s->app.connectProfile(id, true); }
void ProfilesWindow::cbSet(Fl_Widget*, void* v){ auto* s=(ProfilesWindow*)v; SettingsDialog dlg(s->app); dlg.show(); }
void ProfilesWindow::cbDbl(Fl_Widget*, void* v){
    auto* s=(ProfilesWindow*)v; s->updateButtons();
    if (Fl::event_clicks()) { auto id=s->selectedId(); if(!id.empty()) s->app.connectProfile(id); }
}

} // namespace smui
